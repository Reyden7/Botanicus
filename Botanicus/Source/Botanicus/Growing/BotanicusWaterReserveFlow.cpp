#include "Growing/BotanicusWaterReserveActor.h"

#include "Algo/BinarySearch.h"
#include "Components/AudioComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "ProceduralMeshComponent.h"
#include "Sound/SoundBase.h"

namespace
{
constexpr double PulseInterval = 3.2;
constexpr float PulseHalfLength = 30.f;
constexpr float PulseHeight = 10.f;
constexpr float MinPulseSpeed = 230.f;
constexpr float MaxTravelTime = 16.f;
constexpr float WaterPerPulse = .1f;
constexpr float SleeveTipRadius = 2.35f;
constexpr int32 PulseRings = 17;
constexpr int32 RingSides = 16;
constexpr int32 RingStride = RingSides + 1;
}

void ABotanicusWaterReserveActor::RefreshLakeFlowRoute()
{
    const bool bRouted = IsRealStation() && UsesLakeWater() && Hose.bConnected && RoundedLakeRoute.Num() >= 2;
    const double Epoch = bRouted ? Hose.FlowStartedAt : -1.0;
    const int32 PointCount = bRouted ? RoundedLakeRoute.Num() : 0;
    if (LakeFlowEpoch == Epoch && LakeFlowDistances.Num() == PointCount)
        return;

    LakeFlowEpoch = Epoch;
    DeliveredLakePulses = 0;
    LakeFlowDistances.Reset(PointCount);
    if (bRouted)
    {
        LakeFlowDistances.Add(0.f);
        for (int32 Index = 1; Index < PointCount; ++Index)
        {
            const float Span = FVector::Distance(RoundedLakeRoute[Index - 1], RoundedLakeRoute[Index]);
            LakeFlowDistances.Add(LakeFlowDistances.Last() + Span);
        }
    }

    if (GetNetMode() != NM_DedicatedServer)
    {
        LastLakePulse = INDEX_NONE;
        VisibleLakePulses = 0;
        LakeFlowMesh->ClearAllMeshSections();
        LakePulseAudio->Stop();
        if (bRouted)
            LakePulseAudio->SetWorldLocation(RoundedLakeRoute.Last());
    }
}

FVector ABotanicusWaterReserveActor::SampleLakeFlowRoute(float Distance) const
{
    const int32 Next = Algo::UpperBound(LakeFlowDistances, Distance);
    if (Next == 0)
        return RoundedLakeRoute[0];
    if (Next == LakeFlowDistances.Num())
        return RoundedLakeRoute.Last();

    const float Start = LakeFlowDistances[Next - 1];
    const float Span = LakeFlowDistances[Next] - Start;
    return FMath::Lerp(RoundedLakeRoute[Next - 1], RoundedLakeRoute[Next], (Distance - Start) / Span);
}

void ABotanicusWaterReserveActor::SetLakeFlowStart(double StartedAt)
{
    Hose.FlowStartedAt = StartedAt;
    RefreshLakeFlowRoute();
    ForceNetUpdate();
}

void ABotanicusWaterReserveActor::UpdateLakeFlow()
{
    if (LakeFlowDistances.Num() < 2 || LakeFlowDistances.Last() < UE_KINDA_SMALL_NUMBER)
        return;

    const bool bAuthority = HasAuthority();
    const double Now = GetFaucetServerTime();
    if (bAuthority && LakeFlowEpoch < 0.0 && StoredWater < WaterCapacity)
        SetLakeFlowStart(Now);
    if (LakeFlowEpoch < 0.0)
        return;

    const float Length = LakeFlowDistances.Last();
    const float Speed = FMath::Max(MinPulseSpeed, Length / MaxTravelTime);
    const double Elapsed = FMath::Max(0.0, Now - LakeFlowEpoch);
    const double TravelTime = (Length + 2.0 * PulseHalfLength) / Speed;
    const int32 ArrivedPulses = Elapsed >= TravelTime ? 1 + FMath::FloorToInt((Elapsed - TravelTime) / PulseInterval) : 0;
    if (bAuthority && ArrivedPulses > DeliveredLakePulses)
    {
        StoredWater = FMath::Min(WaterCapacity, StoredWater + WaterPerPulse * (ArrivedPulses - DeliveredLakePulses));
        DeliveredLakePulses = ArrivedPulses;
        if (FMath::IsNearlyEqual(StoredWater, WaterCapacity, UE_KINDA_SMALL_NUMBER))
        {
            StoredWater = WaterCapacity;
            SetLakeFlowStart(-1.0);
        }
        else
        {
            ForceNetUpdate();
        }
        UpdateSupplyVisual();
    }

    if (LakeFlowEpoch < 0.0 || GetNetMode() == NM_DedicatedServer)
        return;

    const int32 NewestPulse = FMath::FloorToInt(Elapsed / PulseInterval);
    const double NewestAge = Elapsed - NewestPulse * PulseInterval;
    if (NewestPulse > LastLakePulse)
    {
        LastLakePulse = NewestPulse;
        const USoundBase* Sound = LakePulseAudio->GetSound();
        if (Sound && NewestAge < Sound->GetDuration())
            LakePulseAudio->Play(static_cast<float>(NewestAge));
    }

    // The points are stored from the tank to the lake, so each pulse travels toward distance zero.
    int32 VisibleCount = 0;
    for (int32 Pulse = NewestPulse; Pulse >= ArrivedPulses; --Pulse)
    {
        const double Age = Elapsed - Pulse * PulseInterval;
        const float Center = Length + PulseHalfLength - Age * Speed;
        if (Center < Length + PulseHalfLength)
            DrawLakeFlowPulse(VisibleCount++, Center, Length);
    }
    for (int32 Section = VisibleCount; Section < VisibleLakePulses; ++Section)
        LakeFlowMesh->SetMeshSectionVisible(Section, false);
    VisibleLakePulses = VisibleCount;
}

void ABotanicusWaterReserveActor::DrawLakeFlowPulse(int32 Section, float Center, float Length)
{
    const float Start = FMath::Max(0.f, Center - PulseHalfLength);
    const float End = FMath::Min(Length, Center + PulseHalfLength);
    const FTransform& MeshTransform = LakeFlowMesh->GetComponentTransform();
    TArray<FVector> Vertices, Normals;
    TArray<FVector2D> UVs;
    TArray<FProcMeshTangent> Tangents;
    Vertices.Reserve(PulseRings * RingStride);
    Normals.Reserve(PulseRings * RingStride);
    UVs.Reserve(PulseRings * RingStride);
    Tangents.Reserve(PulseRings * RingStride);
    FVector RingAxis = FVector::ZeroVector;

    for (int32 Ring = 0; Ring < PulseRings; ++Ring)
    {
        const float Along = static_cast<float>(Ring) / (PulseRings - 1);
        const float Distance = FMath::Lerp(Start, End, Along);
        const FVector Point = SampleLakeFlowRoute(Distance);
        FVector Forward = (SampleLakeFlowRoute(Distance + 4.f) - SampleLakeFlowRoute(Distance - 4.f)).GetSafeNormal();
        if (Forward.IsNearlyZero())
            Forward = FVector::ForwardVector;
        RingAxis = FVector::VectorPlaneProject(RingAxis, Forward).GetSafeNormal();
        FVector Side;
        if (RingAxis.IsNearlyZero())
            Forward.FindBestAxisVectors(RingAxis, Side);
        Side = FVector::CrossProduct(Forward, RingAxis);

        const float Angle = PI * (Distance - Center) / PulseHalfLength;
        const float EndFade = FMath::Clamp(FMath::Min(Distance, Length - Distance) / 8.f, 0.f, 1.f);
        const float Growth = PulseHeight * EndFade * (0.5f + 0.5f * FMath::Cos(Angle));
        const float Slope = -PulseHeight * EndFade * PI / (2.f * PulseHalfLength) * FMath::Sin(Angle);
        const FVector Lift = FVector::VectorPlaneProject(FVector::UpVector, Forward) * (0.75f * Growth);

        for (int32 Vertex = 0; Vertex <= RingSides; ++Vertex)
        {
            const float Around = static_cast<float>(Vertex) / RingSides;
            const float Azimuth = 2.f * PI * Around;
            const FVector Radial = RingAxis * FMath::Cos(Azimuth) + Side * FMath::Sin(Azimuth);
            Vertices.Add(MeshTransform.InverseTransformPosition(Point + Lift + Radial * (SleeveTipRadius + Growth)));
            Normals.Add(MeshTransform.InverseTransformVectorNoScale((Radial - Forward * Slope).GetSafeNormal()));
            UVs.Emplace(Around, (Distance - Center) / (2.f * PulseHalfLength) + 0.5f);
            const FVector AroundTangent = FVector::CrossProduct(Forward, Radial);
            Tangents.Emplace(MeshTransform.InverseTransformVectorNoScale(AroundTangent), false);
        }
    }

    if (Section < LakeFlowMesh->GetNumSections())
    {
        LakeFlowMesh->UpdateMeshSection_LinearColor(Section, Vertices, Normals, UVs, {}, Tangents);
        if (Section >= VisibleLakePulses)
            LakeFlowMesh->SetMeshSectionVisible(Section, true);
        return;
    }

    TArray<int32> Triangles;
    Triangles.Reserve((PulseRings - 1) * RingSides * 6);
    for (int32 Ring = 0; Ring < PulseRings - 1; ++Ring)
    {
        for (int32 Vertex = 0; Vertex < RingSides; ++Vertex)
        {
            const int32 A = Ring * RingStride + Vertex;
            const int32 B = A + RingStride;
            Triangles.Append({A, B, B + 1, A, B + 1, A + 1});
        }
    }
    LakeFlowMesh->CreateMeshSection_LinearColor(Section, Vertices, Triangles, Normals, UVs, {}, Tangents, false);
    LakeFlowMesh->SetMaterial(Section, SupplyHose->GetMaterial(0));
}
