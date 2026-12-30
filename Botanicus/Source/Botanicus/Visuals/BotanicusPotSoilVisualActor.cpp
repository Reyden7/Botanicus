// Copyright Epic Games, Inc. All Rights Reserved.

#include "Visuals/BotanicusPotSoilVisualActor.h"
#include "Visuals/BotanicusJuiceWorldSubsystem.h"

#include "Components/SceneComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"
#include "UObject/ConstructorHelpers.h"

ABotanicusPotSoilVisualActor::ABotanicusPotSoilVisualActor()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = false;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("Scene Root"));
	SetRootComponent(SceneRoot);

	SoilMesh = CreateDefaultSubobject<UProceduralMeshComponent>(
		TEXT("Procedural Soil"));
	SoilMesh->SetupAttachment(SceneRoot);
	SoilMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SoilMesh->SetCastShadow(true);

	static ConstructorHelpers::FObjectFinder<UMaterialInterface> MaterialFinder(
		TEXT("/Game/Botanicus/Materials/Soil/M_BotanicusSoilWetPatchesV2.M_BotanicusSoilWetPatchesV2"));
	if (MaterialFinder.Succeeded())
	{
		SoilMaterial = MaterialFinder.Object;
		SoilMesh->SetMaterial(0, SoilMaterial);
	}
}

void ABotanicusPotSoilVisualActor::OnConstruction(
	const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	RebuildSoilMesh();
}

void ABotanicusPotSoilVisualActor::ConfigureSoilShape(
	const FVector2D& BottomRadii,
	const FVector2D& TopRadii,
	float FullHeight,
	float FillAlpha,
	bool bVisible,
	bool bSquareProfile,
	float Wetness)
{
	const bool bShapeChanged = !CurrentBottomRadii.Equals(BottomRadii) || !CurrentTopRadii.Equals(TopRadii) ||
		!FMath::IsNearlyEqual(CurrentFullHeight, FullHeight) || !FMath::IsNearlyEqual(CurrentFillAlpha, FillAlpha) ||
		bCurrentVisible != bVisible || bCurrentSquareProfile != bSquareProfile;
	CurrentBottomRadii = FVector2D(
		FMath::Max(0.5f, BottomRadii.X),
		FMath::Max(0.5f, BottomRadii.Y));
	CurrentTopRadii = FVector2D(
		FMath::Max(0.5f, TopRadii.X),
		FMath::Max(0.5f, TopRadii.Y));
	CurrentFullHeight = FMath::Max(0.5f, FullHeight);
	CurrentFillAlpha = FMath::Clamp(FillAlpha, 0.0f, 1.0f);
	bCurrentVisible = bVisible;
	bCurrentSquareProfile = bSquareProfile;
	CurrentWetness = FMath::Clamp(Wetness, 0.0f, 1.0f);
	// Retain the surface dimensions for authoritative event placement, without rendering soil on a server.
	if (GetNetMode() == NM_DedicatedServer) return;
	if (bShapeChanged) RebuildSoilMesh();
	else RefreshSoilMaterial();
}

void ABotanicusPotSoilVisualActor::RefreshSoilMaterial()
{
	if (GetNetMode() == NM_DedicatedServer || !SoilMesh || !SoilMaterial)
	{
		return;
	}
	if (!SoilDynamicMaterial)
	{
		SoilDynamicMaterial =
			UMaterialInstanceDynamic::Create(SoilMaterial, this);
	}
	if (SoilDynamicMaterial)
	{
		UBotanicusJuiceWorldSubsystem::SetSoilWetness(this, SoilDynamicMaterial, CurrentWetness,
			FMath::Clamp(WetnessResponseExponent, 0.1f, 2.0f));
		SoilMesh->SetMaterial(0, SoilDynamicMaterial);
	}
}

void ABotanicusPotSoilVisualActor::RebuildSoilMesh()
{
	if (GetNetMode() == NM_DedicatedServer) return;
	if (!SoilMesh)
	{
		return;
	}

	SoilMesh->ClearAllMeshSections();
	SoilMesh->SetVisibility(bCurrentVisible);
	if (!bCurrentVisible)
	{
		return;
	}

	const int32 Segments = FMath::Clamp(RadialSegments, 12, 128);
	const float EffectiveFill = FMath::Lerp(
		FMath::Clamp(MinimumFillFraction, 0.001f, 0.25f),
		1.0f,
		CurrentFillAlpha);
	const float CurrentHeight = CurrentFullHeight * EffectiveFill;
	const FVector2D FilledTopRadii = FMath::Lerp(
		CurrentBottomRadii,
		CurrentTopRadii,
		EffectiveFill);
	const float SkirtBottomZ = FMath::Max(
		0.0f,
		CurrentHeight - FMath::Clamp(SurfaceThickness, 0.0f, 5.0f));
	const FVector2D SkirtBottomRadii = FMath::Lerp(
		CurrentBottomRadii, CurrentTopRadii, SkirtBottomZ / CurrentFullHeight);
	const auto GetProfilePoint =
		[this](float CosAngle, float SinAngle, const FVector2D& Radii)
		{
			if (bCurrentSquareProfile)
			{
				const float Divisor = FMath::Max(
					FMath::Abs(CosAngle),
					FMath::Abs(SinAngle));
				return FVector2D(
					Radii.X * CosAngle / FMath::Max(KINDA_SMALL_NUMBER, Divisor),
					Radii.Y * SinAngle / FMath::Max(KINDA_SMALL_NUMBER, Divisor));
			}
			return FVector2D(
				Radii.X * CosAngle,
				Radii.Y * SinAngle);
		};

	TArray<FVector> Vertices;
	TArray<int32> Triangles;
	TArray<FVector> Normals;
	TArray<FVector2D> UVs;
	TArray<FLinearColor> Colors;
	TArray<FProcMeshTangent> Tangents;
	constexpr int32 TopRingCount = 3;
	const int32 VertexCount = Segments * (2 + TopRingCount) + 1;
	Vertices.Reserve(VertexCount);
	Normals.Reserve(VertexCount);
	UVs.Reserve(VertexCount);
	Colors.Reserve(VertexCount);
	Tangents.Reserve(VertexCount);

	// Follow the pot profile so the thicker soil edge stays inside tapered pots.
	for (int32 Ring = 0; Ring < 2; ++Ring)
	{
		const float Z = Ring == 0 ? SkirtBottomZ : CurrentHeight;
		for (int32 Index = 0; Index < Segments; ++Index)
		{
			const float Angle =
				2.0f * PI * static_cast<float>(Index) /
				static_cast<float>(Segments);
			const float CosAngle = FMath::Cos(Angle);
			const float SinAngle = FMath::Sin(Angle);
			const FVector2D ProfilePoint =
				GetProfilePoint(CosAngle, SinAngle, Ring == 0 ? SkirtBottomRadii : FilledTopRadii);
			Vertices.Add(FVector(
				ProfilePoint.X,
				ProfilePoint.Y,
				Z));
			Normals.Add(FVector(CosAngle, SinAngle, 0.0f).GetSafeNormal());
			UVs.Add(FVector2D(
				static_cast<float>(Index) / static_cast<float>(Segments),
				static_cast<float>(Ring)));
			Colors.Add(FLinearColor::White);
			Tangents.Add(FProcMeshTangent(-SinAngle, CosAngle, 0.0f));
		}
	}

	// Keep the rim and planting centre at the fill height. Shape the soil between them.
	const int32 TopCapRingStart = Vertices.Num();
	const double Relief = FMath::Min3(2.4, CurrentHeight * 0.22, FilledTopRadii.GetMin() * 0.10);
	for (int32 Ring = 1; Ring <= TopRingCount; ++Ring)
	{
		const double RadiusFraction = static_cast<double>(Ring) / TopRingCount;
		for (int32 Index = 0; Index < Segments; ++Index)
		{
			const double Angle = 2.0 * UE_DOUBLE_PI * Index / Segments;
			const FVector2D Point = RadiusFraction *
				GetProfilePoint(FMath::Cos(Angle), FMath::Sin(Angle), FilledTopRadii);
			const double Shape = 0.55 + 0.26 * FMath::Sin(3.0 * Angle + 0.4) +
				0.17 * FMath::Cos(5.0 * Angle - 0.7);
			const double Offset = Ring == TopRingCount
				? 0.0 : Relief * FMath::Sin(UE_DOUBLE_PI * RadiusFraction) * Shape;
			Vertices.Add(FVector(Point.X, Point.Y, CurrentHeight + Offset));
			Normals.Add(FVector::ZeroVector);
			UVs.Add(FVector2D(
				0.5 + Point.X / FilledTopRadii.X * 0.5,
				0.5 + Point.Y / FilledTopRadii.Y * 0.5));
			Colors.Add(FLinearColor::White);
			Tangents.Add(FProcMeshTangent(1.0f, 0.0f, 0.0f));
		}
	}

	const int32 TopCenter = Vertices.Add(FVector(0.0, 0.0, CurrentHeight));
	Normals.Add(FVector::ZeroVector);
	UVs.Add(FVector2D(0.5, 0.5));
	Colors.Add(FLinearColor::White);
	Tangents.Add(FProcMeshTangent(1.0f, 0.0f, 0.0f));

	const auto AddTopTriangle = [&](int32 A, int32 B, int32 C)
	{
		Triangles.Append({A, B, C});
		const FVector Normal = FVector::CrossProduct(Vertices[C] - Vertices[A], Vertices[B] - Vertices[A]);
		Normals[A] += Normal;
		Normals[B] += Normal;
		Normals[C] += Normal;
	};

	for (int32 Index = 0; Index < Segments; ++Index)
	{
		const int32 Next = (Index + 1) % Segments;
		const int32 LowerA = Index;
		const int32 LowerB = Next;
		const int32 UpperA = Segments + Index;
		const int32 UpperB = Segments + Next;
		Triangles.Append({LowerA, UpperB, UpperA, LowerA, LowerB, UpperB});

		AddTopTriangle(TopCenter, TopCapRingStart + Next, TopCapRingStart + Index);
		for (int32 Ring = 0; Ring < TopRingCount - 1; ++Ring)
		{
			const int32 Inner = TopCapRingStart + Ring * Segments;
			const int32 Outer = Inner + Segments;
			AddTopTriangle(Inner + Index, Outer + Next, Outer + Index);
			AddTopTriangle(Inner + Index, Inner + Next, Outer + Next);
		}
	}

	for (int32 Index = TopCapRingStart; Index < Normals.Num(); ++Index)
	{
		Normals[Index].Normalize();
	}

	SoilMesh->CreateMeshSection_LinearColor(
		0,
		Vertices,
		Triangles,
		Normals,
		UVs,
		Colors,
		Tangents,
		false);
	RefreshSoilMaterial();
}

bool ABotanicusPotSoilVisualActor::IntersectSurface(const FVector& Start, const FVector& End, double& Fraction) const
{
	if (!bCurrentVisible)
		return false;

	const FTransform Transform = GetActorTransform();
	const FVector LocalStart = Transform.InverseTransformPosition(Start);
	const FVector LocalEnd = Transform.InverseTransformPosition(End);
	const double Drop = LocalStart.Z - LocalEnd.Z;
	if (Drop <= UE_SMALL_NUMBER)
		return false;

	const float Fill = FMath::Lerp(FMath::Clamp(MinimumFillFraction, .001f, .25f), 1.f, CurrentFillAlpha);
	const double At = (LocalStart.Z - CurrentFullHeight * Fill) / Drop;
	if (At < -UE_KINDA_SMALL_NUMBER || At > 1. + UE_KINDA_SMALL_NUMBER)
		return false;

	const FVector Point = FMath::Lerp(LocalStart, LocalEnd, At);
	const FVector2D Radii = FMath::Lerp(CurrentBottomRadii, CurrentTopRadii, Fill);
	const FVector2D Normalized(Point.X / Radii.X, Point.Y / Radii.Y);
	const bool bInside = bCurrentSquareProfile
		? FMath::Max(FMath::Abs(Normalized.X), FMath::Abs(Normalized.Y)) <= 1.
		: Normalized.SizeSquared() <= 1.;
	if (bInside)
		Fraction = FMath::Clamp(At, 0., 1.);
	return bInside;
}

UProceduralMeshComponent* ABotanicusPotSoilVisualActor::GetSurfaceMesh() const
{
	return SoilMesh;
}

FVector ABotanicusPotSoilVisualActor::GetSurfaceCentre() const
{
	const float Fill = FMath::Lerp(FMath::Clamp(MinimumFillFraction, .001f, .25f), 1.f, CurrentFillAlpha);
	return GetActorTransform().TransformPosition(FVector(0, 0, CurrentFullHeight * Fill));
}
