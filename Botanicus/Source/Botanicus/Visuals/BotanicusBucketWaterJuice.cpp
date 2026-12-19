#include "Visuals/BotanicusJuiceWorldSubsystem.h"

#include "BotanicusCharacter.h"
#include "Growing/BotanicusWateringCanActor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"
#include "Visuals/BotanicusJuiceSettings.h"

namespace
{
constexpr int32 BlobRings = 12;
constexpr int32 BlobSides = 16;
constexpr int32 BlobStride = BlobSides + 1;
constexpr float BucketWaterRadius = 15.f;

TArray<int32> MakeBlobIndices()
{
    TArray<int32> Indices;
    Indices.Reserve(BlobRings * BlobSides * 6);
    for (int32 Ring = 0; Ring < BlobRings; ++Ring)
    {
        for (int32 Side = 0; Side < BlobSides; ++Side)
        {
            const int32 A = Ring * BlobStride + Side;
            const int32 B = A + BlobStride;
            Indices.Append({A, A + 1, B + 1, A, B + 1, B});
        }
    }
    return Indices;
}

void DrawBlob(UProceduralMeshComponent& Mesh, int32 Section, const FVector& Position,
    const FQuat& Rotation, const FVector& Size, float Phase)
{
    TArray<FVector> Vertices, Normals;
    TArray<FVector2D> UVs;
    Vertices.Reserve((BlobRings + 1) * BlobStride);
    Normals.Reserve((BlobRings + 1) * BlobStride);
    UVs.Reserve((BlobRings + 1) * BlobStride);
    const FVector Origin = Position - Mesh.GetComponentLocation();

    for (int32 Ring = 0; Ring <= BlobRings; ++Ring)
    {
        const float V = static_cast<float>(Ring) / BlobRings;
        const float Polar = PI * V;
        for (int32 Side = 0; Side <= BlobSides; ++Side)
        {
            const float U = static_cast<float>(Side) / BlobSides;
            const float Longitude = 2.f * PI * U;
            const FVector Radial(FMath::Sin(Polar) * FMath::Cos(Longitude), FMath::Sin(Polar) * FMath::Sin(Longitude), FMath::Cos(Polar));
            const float Wobble = 1.f + .10f * FMath::Sin(4.5f * Radial.X + 2.7f * Radial.Z + Phase)
                + .06f * FMath::Cos(5.2f * Radial.Y - Phase * .75f);
            Vertices.Add(Origin + Rotation.RotateVector(Radial * Size * Wobble));
            Normals.Add(Rotation.RotateVector((Radial / Size).GetSafeNormal()));
            UVs.Emplace(U, V);
        }
    }

    if (Section < Mesh.GetNumSections())
    {
        Mesh.UpdateMeshSection_LinearColor(Section, Vertices, Normals, UVs, {}, {});
    }
    else
    {
        static const TArray<int32> Indices = MakeBlobIndices();
        Mesh.CreateMeshSection_LinearColor(Section, Vertices, Indices, Normals, UVs, {}, {}, false);
        Mesh.SetMaterial(Section, Mesh.GetMaterial(0));
    }
}
}

UProceduralMeshComponent* UBotanicusJuiceWorldSubsystem::CreateWaterMesh(bool bBucket)
{
    auto* Component = NewObject<UProceduralMeshComponent>(GetWorld());
    Component->ComponentTags.Add(bBucket ? TEXT("BotanicusBucketWater") : TEXT("BotanicusWaterStream"));
    Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Component->SetCanEverAffectNavigation(false);
    Component->SetCastShadow(false);
    UMaterialInterface* Material = !bBucket && WateringCanFlowMaterial
        ? WateringCanFlowMaterial.Get() : WaterStreamMaterial.Get();
    if (bBucket && Material)
    {
        auto* Liquid = UMaterialInstanceDynamic::Create(Material, Component);
        Liquid->SetScalarParameterValue(TEXT("Center Opacity"), .70f);
        Liquid->SetScalarParameterValue(TEXT("Edge Opacity"), .90f);
        Liquid->SetScalarParameterValue(TEXT("White Edge Strength"), .96f);
        Liquid->SetScalarParameterValue(TEXT("Emissive Strength"), .16f);
        Material = Liquid;
    }
    Component->SetMaterial(0, Material);
    Component->RegisterComponentWithWorld(GetWorld());
    ++WaterStarts;
    return Component;
}

void UBotanicusJuiceWorldSubsystem::UpdateBucketWater(FBotanicusWaterJuice& Visual, ABotanicusCharacter& Character,
    ABotanicusWateringCanActor* Can)
{
    const FBotanicusBucketPour& Pour = Character.GetBucketPour();
    const float Age = Pour.Age(Character.GetRobotActionTime());
    if (Age < FBotanicusBucketPour::ReleaseAt || Age >= FBotanicusBucketPour::SplashEnd
        || (!Pour.bHit && Age >= FBotanicusBucketPour::FirstImpact))
    {
        if (Visual.Stream)
            Visual.Stream->SetVisibility(false);
        return;
    }

    if (Visual.BucketReleaseAt != Pour.StartedAt)
    {
        Visual.BucketReleaseAt = Pour.StartedAt;
        Visual.bBucketImpactPlayed = false;
        Visual.BucketLaunch = IsValid(Can) && Can->IsBucket() && !Can->IsHidden()
            ? Can->GetJuiceNozzleLocation()
            : Character.GetPawnViewLocation() + Character.GetBaseAimRotation().Vector() * 48.f - FVector(0, 0, 24);
        if (Visual.Stream)
            Visual.Stream->ClearAllMeshSections();
    }
    if (!Visual.Stream)
        Visual.Stream = CreateWaterMesh(true);

    auto& Mesh = *Visual.Stream;
    const FVector Impact = Pour.Target;
    const FVector Normal = FVector(Pour.Normal).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
    Mesh.SetWorldLocation(Impact);
    Mesh.SetVisibility(true);

    if (Age < FBotanicusBucketPour::FirstImpact)
    {
        const float T = FMath::GetMappedRangeValueClamped(
            FVector2f(FBotanicusBucketPour::ReleaseAt, FBotanicusBucketPour::FirstImpact), FVector2f(0.f, 1.f), Age);
        const FVector End = Impact + Normal * (BucketWaterRadius * .55f);
        const FVector Span = End - Visual.BucketLaunch;
        const double Lift = FBotanicusBucketPour::GetArcLift(Span);
        const FVector Centre = FBotanicusBucketPour::GetArcPosition(Visual.BucketLaunch, Span, Lift, T);
        const FVector Velocity = Span + FVector::UpVector * (Lift * (1.f - 2.f * T));
        const FQuat Axis = FRotationMatrix::MakeFromX(Velocity.GetSafeNormal(UE_SMALL_NUMBER, Character.GetActorForwardVector())).ToQuat();
        const FVector Shape = FMath::Lerp(FVector(.90, .90, .78), FVector(1.13, .86, .78), T) * BucketWaterRadius;
        DrawBlob(Mesh, 0, Centre, Axis, Shape, 16.f * Age);
        return;
    }

    const auto* Settings = GetDefault<UBotanicusJuiceSettings>();
    if (!Visual.bBucketImpactPlayed)
    {
        Visual.bBucketImpactPlayed = true;
        if (Settings->bSplashes)
            SpawnBurst(IsValid(Pour.Surface) ? Pour.Surface.Get() : &Character, Impact + Normal * 2.f,
                Settings->WaterTint, 16, Settings->DropletSize * 1.35f, .32f, 130.f, &Character);
    }

    const float Seconds = Age - FBotanicusBucketPour::FirstImpact;
    const float Burst = FMath::Clamp(Seconds / (FBotanicusBucketPour::SplashEnd - FBotanicusBucketPour::FirstImpact), 0.f, 1.f);
    const FQuat SurfaceFrame = FRotationMatrix::MakeFromZ(Normal).ToQuat();
    // Flatten the main mass at contact, then let the droplets carry the motion outwards.
    const float Flattened = FMath::Clamp(Burst / .48f, 0.f, 1.f);
    const float Spread = FMath::Lerp(1.12f, 1.85f, Flattened);
    const float Remaining = 1.f - Flattened;
    if (Remaining > 0.02f)
    {
        DrawBlob(Mesh, 0, Impact + Normal * FMath::Lerp(5.f, 1.5f, Flattened), SurfaceFrame,
            FVector(Spread, Spread * .87, .36f) * (BucketWaterRadius * Remaining), 14.f * Age);
        Mesh.SetMeshSectionVisible(0, true);
    }
    else
    {
        // A late viewer may first see the droplets, before there is a main puddle section.
        if (Mesh.GetNumSections() == 0)
            DrawBlob(Mesh, 0, Impact, SurfaceFrame, FVector(1), 0.f);
        Mesh.SetMeshSectionVisible(0, false);
    }

    constexpr int32 Chunks = 6;
    for (int32 Index = 0; Index < Chunks; ++Index)
    {
        const float Angle = Index * (2.f * PI / Chunks) + .25f * FMath::Sin(Index * 2.7f);
        const FVector Radial = SurfaceFrame.RotateVector(FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0));
        const FVector Travel = Radial * (94.f + 14.f * (Index % 3)) + Normal * (104.f + 21.f * (Index % 4));
        const FVector Centre = Impact + Normal * 4.f + Radial * 7.f + Travel * Seconds + FVector(0, 0, -235.f) * FMath::Square(Seconds);
        const FVector Direction = Travel + FVector(0, 0, -470.f) * Seconds;
        const FQuat Axis = FRotationMatrix::MakeFromX(Direction).ToQuat();
        const float Radius = (5.7f - .46f * Index) * FMath::Square(1.f - Burst) + .35f;
        DrawBlob(Mesh, Index + 1, Centre, Axis, FVector(1.28, .81, .86) * Radius, 12.f * Seconds + Index);
    }
}
