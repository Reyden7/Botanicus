#include "Visuals/BotanicusJuiceWorldSubsystem.h"

#include "Audio/BotanicusAudioRelay.h"
#include "BotanicusCharacter.h"
#include "BotanicusPlayerController.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Growing/BotanicusWateringCanActor.h"
#include "Growing/BotanicusWateringCanFlow.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"
#include "Visuals/BotanicusJuiceSettings.h"

namespace
{
constexpr int32 StreamRings = 25;
constexpr int32 StreamSides = 12;
constexpr int32 RingStride = StreamSides + 1;

TArray<int32> MakeStreamIndices()
{
    TArray<int32> Indices;
    Indices.Reserve((StreamRings - 1) * StreamSides * 6);
    for (int32 Ring = 0; Ring < StreamRings - 1; ++Ring)
    {
        for (int32 Side = 0; Side < StreamSides; ++Side)
        {
            const int32 A = Ring * RingStride + Side;
            const int32 B = A + RingStride;
            Indices.Append({A, B, B + 1, A, B + 1, A + 1});
        }
    }
    return Indices;
}

void DrawWaterArc(UProceduralMeshComponent& Stream, const FBotanicusWateringCanFlow& Flow,
    const FBotanicusWateringCanContact& Contact, const FVector& Nozzle, double Now)
{
    TArray<FVector> Vertices, Normals;
    TArray<FVector2D> UVs;
    Vertices.Reserve(StreamRings * RingStride);
    Normals.Reserve(StreamRings * RingStride);
    UVs.Reserve(StreamRings * RingStride);

    const float BaseRadius = FMath::Lerp(.50f, 4.f, Flow.Strength);
    // Each viewer sees the start at the actual rose on their held model.
    // Fit its visible fall to the common collision point while keeping gravity.
    const FVector Span = Contact.Point - Nozzle;
    const double Drop = FMath::Max(0., -Span.Z);
    const double DownSpeed = -Flow.Velocity.Z;
    const double Flight = 2. * Drop / (FMath::Sqrt(FMath::Square(DownSpeed) + 2. * Flow.Gravity * Drop) + DownSpeed);
    const FVector PlanarSpan(Span.X, Span.Y, 0.);
    const FVector Sideways = FVector::CrossProduct(FVector::UpVector, Span).GetSafeNormal2D(UE_SMALL_NUMBER, FVector::RightVector);
    const float Phase = static_cast<float>(FMath::Fmod(Now, 600.)) * 13.f;

    for (int32 Ring = 0; Ring < StreamRings; ++Ring)
    {
        const float Along = static_cast<float>(Ring) / (StreamRings - 1);
        const float T = Along * Contact.Time;
        const double Time = Along * Flight;
        const FVector Centre = PlanarSpan * Along - FVector::UpVector * (DownSpeed * Time + .5 * Flow.Gravity * FMath::Square(Time));
        const FVector Tangent = (PlanarSpan - FVector::UpVector * ((DownSpeed + Flow.Gravity * Time) * Flight)).GetSafeNormal();
        const FVector Up = FVector::CrossProduct(Tangent, Sideways).GetSafeNormal();
        const FVector Across = FVector::CrossProduct(Up, Tangent).GetSafeNormal();
        const float Travel = T * 30.f - Phase;
        const float Swell = 1.f + .26f * FMath::Sin(Travel) + .13f * FMath::Sin(Travel * 1.83f + 1.f);
        const float Rise = FMath::Lerp(.76f, 1.f, FMath::SmoothStep(0.f, .09f, T));
        const float Taper = FMath::Lerp(1.f, Contact.Surface ? .77f : .16f, FMath::SmoothStep(.80f, 1.f, Along));
        const float Radius = BaseRadius * Swell * Rise * Taper;
        for (int32 Side = 0; Side <= StreamSides; ++Side)
        {
            const float Around = static_cast<float>(Side) / StreamSides;
            const float Angle = 2.f * PI * Around;
            const FVector Normal = Across * FMath::Cos(Angle) + Up * FMath::Sin(Angle);
            const float Contour = 1.f + .21f * FMath::Sin(Angle * 2.f + Travel * .62f)
                + .10f * FMath::Cos(Angle * 3.f - Travel * .38f);
            Vertices.Add(Centre + Normal * (Radius * Contour));
            Normals.Add(Normal);
            UVs.Emplace(Around, T);
        }
    }

    Stream.SetWorldLocation(Nozzle);
    if (Stream.GetNumSections() == 0)
    {
        static const TArray<int32> Indices = MakeStreamIndices();
        Stream.CreateMeshSection_LinearColor(0, Vertices, Indices, Normals, UVs, {}, {}, false);
    }
    else
    {
        Stream.UpdateMeshSection_LinearColor(0, Vertices, Normals, UVs, {}, {});
    }
}
}

void UBotanicusJuiceWorldSubsystem::ReconcileWater()
{
    UpdateMotionParameters();
    UpdateNoctiflores();
    const auto* Settings = GetDefault<UBotanicusJuiceSettings>();
    for (auto& Pair : Water)
        Pair.Value.bDesired = false;
    if (!Settings->bEnabled || !Settings->bWaterDrops)
        return;

    if (!AudioRelay.IsValid())
        for (TActorIterator<ABotanicusAudioRelay> It(GetWorld()); It; ++It)
        {
            AudioRelay = *It;
            break;
        }
    const FVector Listener = ListenerPosition();
    const double RangeSquared = FMath::Square(Settings->WaterDisplayDistance);
    if (AudioRelay.IsValid())
    {
        for (const auto& Entry : AudioRelay->GetWaterStates())
        {
            auto* Character = Cast<ABotanicusCharacter>(Entry.Source);
            if (!IsValid(Character) || Character->GetRobotActionItemKey() == TEXT("WaterBucket")
                || FVector::DistSquared(Listener, Character->GetActorLocation()) > RangeSquared)
                continue;
            const auto* PC = Cast<ABotanicusPlayerController>(Character->GetController());
            if (Character->IsLocallyControlled() && PC && !PC->IsJuiceWaterInputHeld())
                continue;
            Water.FindOrAdd(Character).bDesired = true;
        }
    }

    for (TActorIterator<ABotanicusCharacter> It(GetWorld()); It; ++It)
    {
        if (It->GetBucketPour().Age(It->GetRobotActionTime()) < FBotanicusBucketPour::SplashEnd
            && FVector::DistSquared(Listener, It->GetActorLocation()) <= RangeSquared)
            Water.FindOrAdd(*It).bDesired = true;
    }
}

void UBotanicusJuiceWorldSubsystem::UpdateWater(float DeltaTime)
{
    const auto* Settings = GetDefault<UBotanicusJuiceSettings>();
    const double Now = GetWorld()->GetTimeSeconds();
    for (auto It = Water.CreateIterator(); It; ++It)
    {
        auto& Visual = It.Value();
        auto* Character = Cast<ABotanicusCharacter>(It.Key().Get());
        ABotanicusWateringCanActor* Can = nullptr;
        const bool bActive = IsValid(Character) && Visual.bDesired && Settings->bEnabled && Settings->bWaterDrops;
        const bool bBucket = bActive && Character->GetBucketPour().Age(Character->GetRobotActionTime()) < FBotanicusBucketPour::Duration;
        if (bActive)
        {
            Can = Character->GetHeldWateringCan();
            if (!Can)
                Can = Cast<ABotanicusWateringCanActor>(Character->GetObservedQuickBarItem());
            if (Character->IsLocallyControlled() && !Can)
            {
                if (auto* PC = Cast<ABotanicusPlayerController>(Character->GetController()))
                    Can = PC->GetJuiceWateringCan();
            }
            else if (!Character->IsLocallyControlled() && !Can && !bBucket && Settings->bRemoteHeldCan)
            {
                if (!IsValid(Visual.RemoteCan))
                {
                    if (UClass* Class = Settings->WateringCanClass.LoadSynchronous())
                    {
                        Visual.RemoteCan = GetWorld()->SpawnActor<ABotanicusWateringCanActor>(Class);
                        if (Visual.RemoteCan)
                        {
                            Visual.RemoteCan->Tags.Add(TEXT("BotanicusJuiceRemotePreview"));
                            Visual.RemoteCan->Tags.Add(TEXT("BotanicusPlacementPreview"));
                            Visual.RemoteCan->InitializePlacedItem(TEXT("WateringCan"), 1);
                            Visual.RemoteCan->ConfigureAsLocalPreview(true);
                            Visual.RemoteCan->ConfigureAsLocalInspection();
                        }
                    }
                }
                Can = Visual.RemoteCan;
                if (Can)
                {
                    const FRotator View = Character->GetBaseAimRotation();
                    const FRotationMatrix Basis(View);
                    const float Forward = FMath::Clamp(70.f + Can->GetPlacementBoxExtent().GetAbs().GetMax() * .35f, 75.f, 130.f);
                    Can->SetActorLocationAndRotation(Character->GetPawnViewLocation() + View.Vector() * Forward
                        + Basis.GetUnitAxis(EAxis::Y) * 24.f - Basis.GetUnitAxis(EAxis::Z) * 24.f, FRotator(0, View.Yaw + 180, 0));
                }
            }
        }

        if (IsValid(Visual.RemoteCan) && Can != Visual.RemoteCan)
        {
            Visual.RemoteCan->Destroy();
            Visual.RemoteCan = nullptr;
        }
        if (!bActive)
        {
            if (Visual.Stream)
                Visual.Stream->DestroyComponent();
            It.RemoveCurrent();
            continue;
        }

        if (Visual.Stream && Visual.bBucketMesh != bBucket)
        {
            Visual.Stream->DestroyComponent();
            Visual.Stream = nullptr;
            Visual.NextSplash = 0.;
        }
        Visual.bBucketMesh = bBucket;

        if (bBucket)
        {
            UpdateBucketWater(Visual, *Character, Can);
            continue;
        }
        if (!IsValid(Can) || Can->IsBucket() || Can->IsHidden())
        {
            if (Visual.Stream)
                Visual.Stream->SetVisibility(false);
            continue;
        }

        const FBotanicusWateringCanFlow Flow = FBotanicusWateringCanFlow::Make(*Character);
        const FBotanicusWateringCanContact Contact = Flow.Trace(*Character);
        const FVector Nozzle = Can->GetJuiceNozzleLocation();
        if (Contact.Time < .01f || Contact.Point.Z >= Nozzle.Z)
        {
            if (Visual.Stream)
                Visual.Stream->SetVisibility(false);
            continue;
        }

        if (!Visual.Stream)
            Visual.Stream = CreateWaterMesh(false);
        Visual.Stream->SetVisibility(true);
        DrawWaterArc(*Visual.Stream, Flow, Contact, Nozzle, Now);

        if (IsValid(Contact.Surface) && Settings->bSplashes && Now >= Visual.NextSplash)
        {
            const int32 Count = FMath::Clamp(FMath::RoundToInt(Settings->SplashCount * FMath::Lerp(.65f, 2.f, Flow.Strength)), 2, 12);
            SpawnBurst(Contact.Surface, Contact.Point + Contact.Normal * 1.5f, Settings->WaterTint, Count,
                Settings->DropletSize * FMath::Lerp(.60f, 1.1f, Flow.Strength), Settings->SplashLifetime,
                FMath::Lerp(35.f, 76.f, Flow.Strength), Can);
            Visual.NextSplash = Now + FMath::Max(.08f, Settings->SplashInterval);
        }
    }
}
