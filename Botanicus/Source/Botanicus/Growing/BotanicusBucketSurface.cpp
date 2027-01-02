#include "Growing/BotanicusBucketSurface.h"
#include "Growing/BotanicusWateringCanActor.h"

#include "BotanicusCharacter.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
// Calibrated against the interior rings of sceau1, in its mesh-local units.
constexpr float InnerBottom = 18.f;
constexpr float FullHeight = 488.f;
constexpr float BottomRadius = 265.f;
constexpr float FullRadius = 328.f;
constexpr int32 SurfaceSides = 48;
}

UMaterialInterface* BotanicusBucketSurface::LoadMaterial()
{
    static ConstructorHelpers::FObjectFinderOptional<UMaterialInterface> Material(
        TEXT("/Game/Botanicus/Materials/Effects/M_BotanicusBucketWater.M_BotanicusBucketWater"));
    return Material.Get();
}

UProceduralMeshComponent* BotanicusBucketSurface::Create(USceneComponent& Parent, UMaterialInterface& Material,
    FName Name, bool bSquare)
{
    AActor* Owner = Parent.GetOwner();
    auto* Surface = NewObject<UProceduralMeshComponent>(Owner, Name);
    Surface->SetupAttachment(&Parent);
    Surface->SetRelativeTransform(FTransform::Identity);
    Surface->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Surface->SetCanEverAffectNavigation(false);
    Surface->SetCastShadow(false);
    Surface->ComponentTags.Add(TEXT("BotanicusInteractionHighlightExclude"));
    Owner->AddInstanceComponent(Surface);
    Surface->RegisterComponent();

    TArray<FVector> Vertices {FVector::ZeroVector};
    TArray<FVector> Normals {FVector::UpVector};
    TArray<FVector2D> UVs {FVector2D(.5, .5)};
    TArray<int32> Indices;
    Vertices.Reserve(SurfaceSides + 1);
    Normals.Reserve(SurfaceSides + 1);
    UVs.Reserve(SurfaceSides + 1);
    Indices.Reserve(SurfaceSides * 3);
    for (int32 Index = 0; Index < SurfaceSides; ++Index)
    {
        const double Angle = (2. * PI * Index) / SurfaceSides;
        const double Cos = FMath::Cos(Angle);
        const double Sin = FMath::Sin(Angle);
        const double Divisor = bSquare ? FMath::Max(FMath::Abs(Cos), FMath::Abs(Sin)) : 1.;
        const double X = Cos / Divisor;
        const double Y = Sin / Divisor;
        Vertices.Emplace(X, Y, 0.);
        Normals.Add(FVector::UpVector);
        UVs.Emplace(.5 + X * .5, .5 + Y * .5);
        Indices.Append({0, 1 + (Index + 1) % SurfaceSides, 1 + Index});
    }
    Surface->CreateMeshSection_LinearColor(0, Vertices, Indices, Normals, UVs, {}, {}, false);
    Surface->SetMaterial(0, &Material);
    return Surface;
}

void BotanicusBucketSurface::SetFill(UProceduralMeshComponent& Surface, float Fill)
{
    const float Height = FMath::Lerp(InnerBottom, FullHeight, Fill);
    const float Radius = FMath::Lerp(BottomRadius, FullRadius, Fill);
    Surface.SetRelativeLocation(FVector(0, 0, Height));
    Surface.SetRelativeScale3D(FVector(Radius, Radius, 1));
}

void ABotanicusWateringCanActor::OnRep_WaterLevel()
{
    UpdateBucketWaterSurface(WaterLevel);
}

void ABotanicusWateringCanActor::UpdateHeldBucketWater(const ABotanicusCharacter& Character)
{
    const FBotanicusBucketPour& Pour = Character.GetBucketPour();
    const float WaterBeforeThrow = Pour.Age(Character.GetRobotActionTime()) < FBotanicusBucketPour::ReleaseAt
        ? Pour.FillBeforeRelease / 255.f : 0.f;
    UpdateBucketWaterSurface(FMath::Max(WaterLevel, WaterBeforeThrow));
}

void ABotanicusWateringCanActor::UpdateBucketWaterSurface(float Fill)
{
    const bool bShow = IsBucket() && Mesh && Mesh->GetStaticMesh() && Fill > KINDA_SMALL_NUMBER
        && GetWorld() && GetWorld()->IsGameWorld() && GetNetMode() != NM_DedicatedServer
        && !ActorHasTag(TEXT("BotanicusPlacementPreview"));
    if (!bShow)
    {
        if (BucketWaterSurface)
            BucketWaterSurface->SetVisibility(false);
        return;
    }

    if (!BucketWaterSurface)
    {
        if (!BucketWaterMaterial)
            return;

        BucketWaterSurface = BotanicusBucketSurface::Create(*Mesh, *BucketWaterMaterial);
    }

    BucketWaterSurface->SetVisibility(true);
    if (!FMath::IsNearlyEqual(Fill, DisplayedBucketWater))
    {
        DisplayedBucketWater = Fill;
        BotanicusBucketSurface::SetFill(*BucketWaterSurface, Fill);
    }
}
