#include "Visuals/BotanicusJuiceWorldSubsystem.h"

#include "BotanicusCharacter.h"
#include "Growing/BotanicusWateringCanActor.h"
#include "ProceduralMeshComponent.h"
#include "Visuals/BotanicusJuiceSettings.h"

namespace
{
constexpr int32 BlobRings = 12;
constexpr int32 BlobSides = 16;
constexpr int32 DropCount = 32;
constexpr int32 DropRings = 5;
constexpr int32 DropSides = 8;
constexpr float BucketWaterRadius = 22.f;

struct FWaterGeometry
{
    TArray<FVector> Vertices;
    TArray<FVector> Normals;
    TArray<FVector2D> UVs;

    explicit FWaterGeometry(int32 VertexCount)
    {
        Vertices.Reserve(VertexCount);
        Normals.Reserve(VertexCount);
        UVs.Reserve(VertexCount);
    }
};

TArray<int32> MakeBlobIndices(int32 Count, int32 Rings, int32 Sides)
{
    const int32 Stride = Sides + 1;
    const int32 VerticesPerBlob = (Rings + 1) * Stride;
    TArray<int32> Indices;
    Indices.Reserve(Count * Rings * Sides * 6);
    for (int32 Blob = 0; Blob < Count; ++Blob)
    {
        for (int32 Ring = 0; Ring < Rings; ++Ring)
        {
            for (int32 Side = 0; Side < Sides; ++Side)
            {
                const int32 A = Blob * VerticesPerBlob + Ring * Stride + Side;
                const int32 B = A + Stride;
                Indices.Append({A, A + 1, B + 1, A, B + 1, B});
            }
        }
    }
    return Indices;
}

void AppendBlob(FWaterGeometry& Geometry, int32 Rings, int32 Sides, const FVector& Origin,
    const FQuat& Rotation, const FVector& Size, float Phase)
{
    for (int32 Ring = 0; Ring <= Rings; ++Ring)
    {
        const float V = static_cast<float>(Ring) / Rings;
        const float Polar = PI * V;
        const float SinPolar = FMath::Sin(Polar);
        const float CosPolar = FMath::Cos(Polar);
        for (int32 Side = 0; Side <= Sides; ++Side)
        {
            const float U = static_cast<float>(Side) / Sides;
            const float Longitude = 2.f * PI * U;
            const FVector Radial(SinPolar * FMath::Cos(Longitude), SinPolar * FMath::Sin(Longitude), CosPolar);
            const float Wobble = 1.f + .10f * FMath::Sin(4.5f * Radial.X + 2.7f * Radial.Z + Phase)
                + .06f * FMath::Cos(5.2f * Radial.Y - Phase * .75f);
            Geometry.Vertices.Add(Origin + Rotation.RotateVector(Radial * Size * Wobble));
            Geometry.Normals.Add(Rotation.RotateVector((Radial / Size).GetSafeNormal()));
            Geometry.UVs.Emplace(U, V);
        }
    }
}

void DrawBlobSection(UProceduralMeshComponent& Mesh, int32 Section, const FWaterGeometry& Geometry,
    const TArray<int32>& Indices)
{
    if (Section < Mesh.GetNumSections())
    {
        Mesh.UpdateMeshSection_LinearColor(Section, Geometry.Vertices, Geometry.Normals, Geometry.UVs, {}, {});
    }
    else
    {
        Mesh.CreateMeshSection_LinearColor(Section, Geometry.Vertices, Indices, Geometry.Normals, Geometry.UVs, {}, {}, false);
        Mesh.SetMaterial(Section, Mesh.GetMaterial(0));
    }
}

void DrawMainBlob(UProceduralMeshComponent& Mesh, const FVector& Position,
    const FQuat& Rotation, const FVector& Size, float Phase)
{
    FWaterGeometry Geometry((BlobRings + 1) * (BlobSides + 1));
    AppendBlob(Geometry, BlobRings, BlobSides, Position - Mesh.GetComponentLocation(), Rotation, Size, Phase);
    static const TArray<int32> Indices = MakeBlobIndices(1, BlobRings, BlobSides);
    DrawBlobSection(Mesh, 0, Geometry, Indices);
}

void DrawSplashDrops(UProceduralMeshComponent& Mesh, const FVector& Normal, const FQuat& SurfaceFrame,
    const FVector& Incoming, float Seconds)
{
    FWaterGeometry Geometry(DropCount * (DropRings + 1) * (DropSides + 1));
    FRandomStream Pattern(193);
    const FVector Drift = FVector::VectorPlaneProject(Incoming, Normal) * 55.f;
    const FVector Gravity(0., 0., -980.);
    for (int32 Index = 0; Index < DropCount; ++Index)
    {
        const float Angle = Index * 2.39996323f;
        const FVector Radial = SurfaceFrame.RotateVector(FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.));
        const FVector Velocity = Radial * Pattern.FRandRange(80.f, 220.f)
            + Normal * Pattern.FRandRange(100.f, 275.f) + Drift;
        const FVector Centre = Normal * 4.f + Radial * Pattern.FRandRange(2.f, 8.f)
            + Velocity * Seconds + Gravity * (.5f * FMath::Square(Seconds));
        const float BaseRadius = Pattern.FRandRange(.65f, 3.1f);
        const float Lifetime = Pattern.FRandRange(.24f, .40f);
        const float Fade = 1.f - FMath::SmoothStep(Lifetime * .52f, Lifetime, Seconds);
        // Fade drops on re-entering the surface so the crown stays on the impact side.
        const float Clearance = FMath::SmoothStep(0.f, 4.f, static_cast<float>(FVector::DotProduct(Centre, Normal)));
        const float Radius = FMath::Max(.01f, BaseRadius * Fade * Clearance);
        const FVector Direction = (Velocity + Gravity * Seconds).GetSafeNormal(UE_SMALL_NUMBER, Normal);
        const FQuat Axis = FRotationMatrix::MakeFromX(Direction).ToQuat();
        AppendBlob(Geometry, DropRings, DropSides, Centre, Axis, FVector(1.48, .85, .85) * Radius, 10.f * Seconds + Index);
    }
    static const TArray<int32> Indices = MakeBlobIndices(DropCount, DropRings, DropSides);
    DrawBlobSection(Mesh, 1, Geometry, Indices);
}
}

UProceduralMeshComponent* UBotanicusJuiceWorldSubsystem::CreateWaterMesh(bool bBucket)
{
    auto* Component = NewObject<UProceduralMeshComponent>(GetWorld());
    Component->ComponentTags.Add(bBucket ? TEXT("BotanicusBucketWater") : TEXT("BotanicusWaterStream"));
    Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Component->SetCanEverAffectNavigation(false);
    Component->SetCastShadow(false);
    Component->SetMaterial(0, WateringCanFlowMaterial ? WateringCanFlowMaterial.Get() : WaterStreamMaterial.Get());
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
        const FVector End = Impact + Normal * (BucketWaterRadius * .88f);
        const FVector Span = End - Visual.BucketLaunch;
        const double Lift = FBotanicusBucketPour::GetArcLift(Span);
        const FVector Centre = FBotanicusBucketPour::GetArcPosition(Visual.BucketLaunch, Span, Lift, T);
        const FVector Velocity = Span + FVector::UpVector * (Lift * (1.f - 2.f * T));
        const FQuat Axis = FRotationMatrix::MakeFromX(Velocity.GetSafeNormal(UE_SMALL_NUMBER, Character.GetActorForwardVector())).ToQuat();
        const FVector Shape = FMath::Lerp(FVector(.90, .90, .78), FVector(1.13, .86, .78), T) * BucketWaterRadius;
        DrawMainBlob(Mesh, Centre, Axis, Shape, 16.f * Age);
        return;
    }

    const auto* Settings = GetDefault<UBotanicusJuiceSettings>();
    if (!Visual.bBucketImpactPlayed)
    {
        Visual.bBucketImpactPlayed = true;
        if (Settings->bSplashes)
            SpawnBurst(IsValid(Pour.Surface) ? Pour.Surface.Get() : &Character, Impact + Normal * 2.f,
                Settings->WaterTint, 32, Settings->DropletSize * .85f, .32f, 145.f, &Character);
    }

    const float Seconds = Age - FBotanicusBucketPour::FirstImpact;
    const FQuat SurfaceFrame = FRotationMatrix::MakeFromZ(Normal).ToQuat();
    const float Flattened = FMath::SmoothStep(0.f, .12f, Seconds);
    const float Remaining = 1.f - FMath::SmoothStep(.075f, .18f, Seconds);
    if (Remaining > .02f)
    {
        const float Spread = FMath::Lerp(1.02f, 1.70f, Flattened) * Remaining;
        const float Thickness = FMath::Lerp(.58f, .12f, Flattened) * Remaining;
        DrawMainBlob(Mesh, Impact + Normal * (Thickness * BucketWaterRadius), SurfaceFrame,
            FVector(Spread, Spread * .86f, Thickness) * BucketWaterRadius, 14.f * Age);
        Mesh.SetMeshSectionVisible(0, true);
    }
    else
    {
        // A client can receive the pour after the main splash has already flattened.
        if (Mesh.GetNumSections() == 0)
            DrawMainBlob(Mesh, Impact, SurfaceFrame, FVector(1.), 0.f);
        Mesh.SetMeshSectionVisible(0, false);
    }

    if (Settings->bSplashes)
    {
        const FVector Incoming = (Impact - Visual.BucketLaunch).GetSafeNormal();
        DrawSplashDrops(Mesh, Normal, SurfaceFrame, Incoming, Seconds);
    }
}
