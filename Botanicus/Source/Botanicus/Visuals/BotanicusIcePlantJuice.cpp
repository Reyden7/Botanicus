#include "Visuals/BotanicusJuiceWorldSubsystem.h"

#include "Components/DecalComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NiagaraComponent.h"
#include "ProceduralMeshComponent.h"
#include "Visuals/BotanicusPotSoilVisualActor.h"
#include "Visuals/BotanicusJuiceSettings.h"

namespace
{
constexpr int32 MaxVisibleIcePlants = 12;
constexpr double IceDisplayDistance = 1300.0;
constexpr double GroundFrostReach = 50.0;

void DestroyIceVisual(FBotanicusIcePlantVisual& Visual)
{
	if (IsValid(Visual.Snow))
	{
		Visual.Snow->DestroyComponent();
	}
	if (IsValid(Visual.Mist))
	{
		Visual.Mist->DestroyComponent();
	}
	for (UNiagaraComponent* Flakes : Visual.Flakes)
	{
		if (IsValid(Flakes))
		{
			Flakes->DestroyComponent();
		}
	}
}

UStaticMeshComponent* MakeIceMesh(UWorld& World, USceneComponent& Anchor,
	UStaticMesh& Mesh, UMaterialInterface& Material)
{
	auto* Component = NewObject<UStaticMeshComponent>(&World);
	Component->SetMobility(EComponentMobility::Movable);
	Component->SetStaticMesh(&Mesh);
	Component->SetMaterial(0, &Material);
	Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Component->SetGenerateOverlapEvents(false);
	Component->SetCastShadow(false);
	Component->SetReceivesDecals(false);
	Component->SetupAttachment(&Anchor);
	Component->SetAbsolute(false, true, true);
	return Component;
}

double SnowHeight(const FVector2D& UV, double MaximumRelief)
{
	const FVector2D Point = (UV - FVector2D(0.5)) * 2.0;
	const double BroadDrift = FMath::Exp(-5.4 * (Point - FVector2D(-0.25, 0.11)).SizeSquared());
	const double SmallDrift = 0.72 * FMath::Exp(-8.2 * (Point - FVector2D(0.31, -0.23)).SizeSquared());
	const double BackDrift = 0.51 * FMath::Exp(-10.2 * (Point - FVector2D(0.04, 0.46)).SizeSquared());
	const double Edge = 1.0 - FMath::SmoothStep(0.47, 0.88, Point.Size());
	return 0.16 + MaximumRelief * Edge * (0.10 + FMath::Max3(BroadDrift, SmallDrift, BackDrift));
}

FProcMeshSection MakeFlatSoil(const FVector2D& Radii)
{
	FProcMeshSection Flat;
	for (const FVector2D& UV : {FVector2D(0, 0), FVector2D(0, 1), FVector2D(1, 0), FVector2D(1, 1)})
	{
		auto& Vertex = Flat.ProcVertexBuffer.AddDefaulted_GetRef();
		Vertex.Position = FVector((UV - FVector2D(0.5)) * Radii * 2.0, 0);
		Vertex.Normal = FVector::UpVector;
		Vertex.UV0 = UV;
		Flat.SectionLocalBox += Vertex.Position;
	}
	Flat.ProcIndexBuffer = {0, 1, 2, 1, 3, 2};
	return Flat;
}

FProcMeshSection MakeSnowDrifts(const FProcMeshSection& Soil, int32 Steps)
{
	FProcMeshSection Snow;
	const FVector2D Size(Soil.SectionLocalBox.GetSize());
	const double MaximumRelief = FMath::Clamp(FMath::Min(Size.X, Size.Y) * 0.10, 0.75, 4.2);
	constexpr double SampleStep = 0.006;
	const auto RowStart = [Steps](int32 Row)
	{
		return Row * (2 * Steps + 3 - Row) / 2;
	};
	for (int32 Index = 0; Index + 2 < Soil.ProcIndexBuffer.Num(); Index += 3)
	{
		const FProcMeshVertex& A = Soil.ProcVertexBuffer[Soil.ProcIndexBuffer[Index]];
		const FProcMeshVertex& B = Soil.ProcVertexBuffer[Soil.ProcIndexBuffer[Index + 1]];
		const FProcMeshVertex& C = Soil.ProcVertexBuffer[Soil.ProcIndexBuffer[Index + 2]];
		if (A.Normal.Z <= 0.1 || B.Normal.Z <= 0.1 || C.Normal.Z <= 0.1)
		{
			continue;
		}
		const int32 Start = Snow.ProcVertexBuffer.Num();
		// Subdivide the soil triangles so the snow can have a curved shape of its own.
		for (int32 Row = 0; Row <= Steps; ++Row)
		{
			for (int32 Col = 0; Col <= Steps - Row; ++Col)
			{
				const double U = static_cast<double>(Row) / Steps;
				const double V = static_cast<double>(Col) / Steps;
				const double W = 1.0 - U - V;
				FProcMeshVertex& Vertex = Snow.ProcVertexBuffer.AddDefaulted_GetRef();
				Vertex.Position = A.Position * W + B.Position * U + C.Position * V;
				Vertex.UV0 = A.UV0 * W + B.UV0 * U + C.UV0 * V;
				const double Height = SnowHeight(Vertex.UV0, MaximumRelief);
				Vertex.Position.Z += Height;
				const FVector Normal = (A.Normal * W + B.Normal * U + C.Normal * V).GetSafeNormal();
				const double SlopeX = (SnowHeight(Vertex.UV0 + FVector2D(SampleStep, 0), MaximumRelief) -
					SnowHeight(Vertex.UV0 - FVector2D(SampleStep, 0), MaximumRelief)) /
					(2.0 * SampleStep * FMath::Max(Size.X, 1.0));
				const double SlopeY = (SnowHeight(Vertex.UV0 + FVector2D(0, SampleStep), MaximumRelief) -
					SnowHeight(Vertex.UV0 - FVector2D(0, SampleStep), MaximumRelief)) /
					(2.0 * SampleStep * FMath::Max(Size.Y, 1.0));
				Vertex.Normal = FVector(Normal.X - Normal.Z * SlopeX, Normal.Y - Normal.Z * SlopeY, Normal.Z).GetSafeNormal();
				const double Crest = FMath::SmoothStep(0.08, 0.88, (Height - 0.16) / MaximumRelief);
				const double Recess = FMath::Clamp(FVector2D(SlopeX, SlopeY).Size() * 1.65, 0.0, 1.0);
				Vertex.Color = FMath::Lerp(FLinearColor(0.51f, 0.64f, 0.77f), FLinearColor::White,
					0.18 + 0.68 * Crest + 0.14 * (1.0 - Recess)).ToFColor(false);
				Snow.SectionLocalBox += Vertex.Position;
			}
		}
		for (int32 Row = 0; Row < Steps; ++Row)
		{
			for (int32 Col = 0; Col < Steps - Row; ++Col)
			{
				const uint32 Current = Start + RowStart(Row) + Col;
				const uint32 Next = Start + RowStart(Row + 1) + Col;
				Snow.ProcIndexBuffer.Append({Current, Next, Current + 1});
				if (Col < Steps - Row - 1)
				{
					Snow.ProcIndexBuffer.Append({Next, Next + 1, Current + 1});
				}
			}
		}
	}
	return Snow;
}
}

void UBotanicusJuiceWorldSubsystem::SetIcePlant(UStaticMeshComponent* Foliage, UStaticMeshComponent* Pot,
	bool bActive, const FVector& SoilCentre, const FVector2D& SoilRadii, const ABotanicusPotSoilVisualActor* SoilShape)
{
	if (!IsValid(Foliage) || !Foliage->GetWorld() || Foliage->GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	if (auto* Juice = Foliage->GetWorld()->GetSubsystem<UBotanicusJuiceWorldSubsystem>())
	{
		if (bActive && IsValid(Pot))
		{
			FBotanicusIcePlantSurface& Surface = Juice->IcePlantCandidates.FindOrAdd(Foliage);
			Surface.Pot = Pot;
			Surface.SoilMesh = SoilShape ? SoilShape->GetSurfaceMesh() : nullptr;
			Surface.LocalSoilCentre = Foliage->GetOwner()->GetActorTransform().InverseTransformPosition(SoilCentre);
			Surface.SoilRadii = SoilRadii;
		}
		else
		{
			Juice->IcePlantCandidates.Remove(Foliage);
		}
	}
}

void UBotanicusJuiceWorldSubsystem::ClearIcePlants()
{
	for (auto& Pair : IcePlantVisuals)
	{
		DestroyIceVisual(Pair.Value);
	}
	for (auto& Pair : IceGroundVisuals)
	{
		if (IsValid(Pair.Value.Decal))
		{
			Pair.Value.Decal->DestroyComponent();
		}
	}
	IcePlantVisuals.Reset();
	IceGroundVisuals.Reset();
}

void UBotanicusJuiceWorldSubsystem::UpdateIceGround(UStaticMeshComponent& Pot, double Now)
{
	if (!IceGroundMaterial || !Pot.GetStaticMesh())
	{
		return;
	}
	FBotanicusIceGroundVisual& Ground = IceGroundVisuals.FindOrAdd(&Pot);
	const FBoxSphereBounds& Bounds = Pot.Bounds;
	const FVector PotBase = Bounds.Origin - FVector(0, 0, Bounds.BoxExtent.Z);
	const FVector Extent = Pot.GetStaticMesh()->GetBoundingBox().GetExtent() * Pot.GetComponentScale().GetAbs();
	const FVector2D Footprint(FMath::Max(2.0, Extent.X), FMath::Max(2.0, Extent.Y));
	const float Yaw = Pot.GetComponentRotation().Yaw;
	if (Now < Ground.NextTrace && Ground.LastBase.Equals(PotBase, 0.4) &&
		Ground.Footprint.Equals(Footprint, 0.1) && FMath::IsNearlyEqual(Ground.Yaw, Yaw, 0.5f))
	{
		return;
	}
	Ground.LastBase = PotBase;
	Ground.Footprint = Footprint;
	Ground.Yaw = Yaw;
	Ground.NextTrace = Now + 0.55;

	FHitResult Hit;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(IcePlantFrost), true, Pot.GetOwner());
	const AActor* Parent = Pot.GetOwner()->GetAttachParentActor();
	while (Parent && !Parent->IsA<APawn>())
	{
		Parent = Parent->GetAttachParentActor();
	}
	const bool bOnGround = !Parent && GetWorld()->LineTraceSingleByChannel(Hit,
		PotBase + FVector(0, 0, 7), PotBase - FVector(0, 0, 14), ECC_Visibility, Query) &&
		Hit.ImpactNormal.Z > 0.63 && !Cast<APawn>(Hit.GetActor());

	if (!bOnGround)
	{
		if (Ground.Decal)
		{
			Ground.Decal->SetVisibility(false);
		}
		return;
	}
	if (!Ground.Decal)
	{
		Ground.Decal = NewObject<UDecalComponent>(GetWorld());
		Ground.Decal->SetDecalMaterial(IceGroundMaterial);
		Ground.Decal->SetFadeScreenSize(0.005f);
		Ground.Decal->RegisterComponentWithWorld(GetWorld());
		Ground.Material = Ground.Decal->CreateDynamicMaterialInstance();
	}
	const FVector DecalSize(4.0, Footprint.Y + GroundFrostReach, Footprint.X + GroundFrostReach);
	if (!Ground.Decal->DecalSize.Equals(DecalSize, 0.1))
	{
		Ground.Decal->DecalSize = DecalSize;
		Ground.Decal->MarkRenderStateDirty();
		if (Ground.Material)
		{
			Ground.Material->SetVectorParameterValue(TEXT("PotFootprint"),
				FLinearColor(Footprint.X, Footprint.Y, GroundFrostReach, 1));
		}
	}
	const FQuat Projection = FQuat::FindBetweenNormals(FVector::UpVector, Hit.ImpactNormal) *
		FRotator(-90.f, Yaw, 0.f).Quaternion();
	Ground.Decal->SetWorldLocationAndRotation(Hit.ImpactPoint, Projection);
	Ground.Decal->SetVisibility(true);
}

void UBotanicusJuiceWorldSubsystem::UpdateIceSnow(FBotanicusIcePlantVisual& Visual,
	const FBotanicusIcePlantSurface& Surface, UStaticMeshComponent& Pot, const FTransform& OwnerTransform)
{
	if (!IceSnowMaterial || Surface.SoilRadii.GetMin() <= 0.0)
	{
		return;
	}
	UProceduralMeshComponent* SoilMesh = Surface.SoilMesh.Get();
	const FProcMeshSection* Soil = SoilMesh && SoilMesh->IsVisible() ? SoilMesh->GetProcMeshSection(0) : nullptr;
	USceneComponent* Anchor = Soil ? static_cast<USceneComponent*>(SoilMesh) : &Pot;
	if (Visual.Snow && Visual.Snow->GetAttachParent() != Anchor)
	{
		Visual.Snow->DestroyComponent();
		Visual.Snow = nullptr;
		Visual.SoilBounds = FBox(ForceInit);
	}
	if (!Visual.Snow)
	{
		auto* Snow = NewObject<UProceduralMeshComponent>(GetWorld());
		Snow->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Snow->SetGenerateOverlapEvents(false);
		Snow->SetCastShadow(true);
		Snow->SetReceivesDecals(false);
		Snow->SetMaterial(0, IceSnowMaterial);
		Snow->SetupAttachment(Anchor);
		Snow->SetAbsolute(false, !Soil, !Soil);
		Snow->RegisterComponentWithWorld(GetWorld());
		Visual.Snow = Snow;
	}

	const FBox SourceBounds = Soil ? Soil->SectionLocalBox :
		FBox(FVector(-Surface.SoilRadii, 0), FVector(Surface.SoilRadii, 0));
	if (!Visual.SoilBounds.Equals(SourceBounds, 0.02))
	{
		Visual.Snow->SetProcMeshSection(0, Soil ? MakeSnowDrifts(*Soil, 3) : MakeSnowDrifts(MakeFlatSoil(Surface.SoilRadii), 16));
		Visual.SoilBounds = SourceBounds;
	}
	if (!Soil)
	{
		Visual.Snow->SetWorldLocationAndRotation(
			OwnerTransform.TransformPosition(Surface.LocalSoilCentre), OwnerTransform.GetRotation());
		Visual.Snow->SetWorldScale3D(OwnerTransform.GetScale3D().GetAbs());
	}
}

void UBotanicusJuiceWorldSubsystem::UpdateIcePlants()
{
	if (!GetDefault<UBotanicusJuiceSettings>()->bEnabled)
	{
		ClearIcePlants();
		return;
	}

	const FVector CameraLocation = ListenerPosition();
	TArray<TPair<double, UStaticMeshComponent*>, TInlineAllocator<MaxVisibleIcePlants>> Nearby;
	for (auto Candidate = IcePlantCandidates.CreateIterator(); Candidate; ++Candidate)
	{
		UStaticMeshComponent* Foliage = Candidate.Key().Get();
		if (!IsValid(Foliage) || !IsValid(Foliage->GetOwner()) || !Candidate.Value().Pot.IsValid())
		{
			Candidate.RemoveCurrent();
			continue;
		}
		const AActor* Owner = Foliage->GetOwner();
		const double DistanceSquared = FVector::DistSquared(CameraLocation, Foliage->Bounds.Origin);
		if (Foliage->IsVisible() && !Owner->IsHidden() && !Owner->ActorHasTag(TEXT("BotanicusPlacementPreview")) &&
			DistanceSquared < FMath::Square(IceDisplayDistance))
		{
			Nearby.Emplace(DistanceSquared, Foliage);
		}
	}
	Nearby.Sort([](const auto& Left, const auto& Right) { return Left.Key < Right.Key; });
	if (Nearby.Num() > MaxVisibleIcePlants)
	{
		Nearby.SetNum(MaxVisibleIcePlants, EAllowShrinking::No);
	}
	for (auto Active = IcePlantVisuals.CreateIterator(); Active; ++Active)
	{
		if (!Nearby.ContainsByPredicate([&Active](const auto& Plant) { return Active.Key().Get() == Plant.Value; }))
		{
			DestroyIceVisual(Active.Value());
			Active.RemoveCurrent();
		}
	}

	TSet<TWeakObjectPtr<UStaticMeshComponent>> NearbyPots;
	const double Now = GetWorld()->GetTimeSeconds();
	for (const auto& Plant : Nearby)
	{
		UStaticMeshComponent* Foliage = Plant.Value;
		const FBotanicusIcePlantSurface& Surface = IcePlantCandidates.FindChecked(Foliage);
		UStaticMeshComponent* Pot = Surface.Pot.Get();
		bool bPotAlreadyUpdated = false;
		NearbyPots.Add(Pot, &bPotAlreadyUpdated);
		if (!bPotAlreadyUpdated)
		{
			UpdateIceGround(*Pot, Now);
		}
		// Sale displays use the atlas directly instead of binding a living material instance.
		if (IceFoliageCatalog)
		{
			for (int32 Index = 0; Index < Foliage->GetNumMaterials(); ++Index)
			{
				const auto* Frost = IceFoliageCatalog->Variants.Find(Foliage->GetMaterial(Index));
				if (Frost && *Frost)
				{
					Foliage->SetMaterial(Index, Frost->Get());
				}
			}
		}
		FBotanicusIcePlantVisual& Visual = IcePlantVisuals.FindOrAdd(Foliage);
		UpdateIceSnow(Visual, Surface, *Pot, Foliage->GetOwner()->GetActorTransform());

		const FBoxSphereBounds& Bounds = Foliage->Bounds;
		const double Width = FMath::Clamp(FMath::Max(Bounds.BoxExtent.X, Bounds.BoxExtent.Y) + 17.0, 23.0, 66.0);
		const FVector Radii(Width, Width, FMath::Max(20.0, Bounds.BoxExtent.Z + 9.0));
		if (!Visual.Mist && PlantEffectSphere && IceMistMaterial)
		{
			Visual.Mist = MakeIceMesh(*GetWorld(), *Foliage, *PlantEffectSphere, *IceMistMaterial);
			Visual.Mist->SetTranslucentSortPriority(-1);
			Visual.Mist->RegisterComponentWithWorld(GetWorld());
			Visual.MistMaterial = Visual.Mist->CreateDynamicMaterialInstance(0);
			if (Visual.MistMaterial)
			{
				FRandomStream Random(static_cast<int32>(Foliage->GetUniqueID()));
				Visual.MistMaterial->SetVectorParameterValue(TEXT("MistProfile"),
					FLinearColor(Random.FRandRange(0.86f, 1.12f), Random.FRandRange(0.76f, 0.98f),
						Random.FRandRange(0.f, 18.f), 1.f));
			}
		}
		if (Visual.Mist)
		{
			Visual.Mist->SetWorldLocation(Bounds.Origin);
			if (!Visual.MistRadii.Equals(Radii, 0.05))
			{
				Visual.Mist->SetWorldScale3D(Radii * (1.025 / 50.0));
				Visual.MistRadii = Radii;
				if (Visual.MistMaterial)
				{
					Visual.MistMaterial->SetVectorParameterValue(TEXT("VolumeRadii"), FLinearColor(Radii));
				}
			}
		}

		if (!IceFlakeSystem || Now < Visual.NextRelease)
		{
			continue;
		}
		const int32 Layer = Visual.NextLayer;
		if (!Visual.Flakes[Layer])
		{
			Visual.Flakes[Layer] = CreateEffect(IceFlakeSystem);
		}
		if (UNiagaraComponent* Flakes = Visual.Flakes[Layer])
		{
			Flakes->SetWorldLocation(Bounds.Origin + FVector(0, 0,
				Bounds.BoxExtent.Z * (Layer - 1) * 0.73));
			Flakes->SetVariableInt(TEXT("User.BurstCount"), Layer == 1 ? 5 : 4);
			Flakes->SetVariableFloat(TEXT("User.Lifetime"), 3.6f);
			Flakes->SetVariableFloat(TEXT("User.Size"), Layer == 0 ? 3.3f : 2.45f);
			Flakes->SetVariableFloat(TEXT("User.Radius"), FMath::Clamp(FMath::Max(Width * 0.54, Bounds.BoxExtent.Z * 0.47), 12.0, 48.0));
			Flakes->SetVariableLinearColor(TEXT("User.Tint"), Layer == 0
				? FLinearColor(0.74f, 0.88f, 1.f, 0.9f)
				: FLinearColor(0.65f, 0.78f, 0.89f, 0.75f));
			Flakes->SetVariableVec3(TEXT("User.Velocity"), FVector(Layer == 0 ? 2.9 : -2.4, 1.6, -2.8));
			Flakes->SetVariableVec3(TEXT("User.Gravity"), FVector(0, 0, -0.42));
			Flakes->Activate(true);
		}
		Visual.NextLayer = (Layer + 1) % UE_ARRAY_COUNT(Visual.Flakes);
		Visual.NextRelease = Now + FMath::FRandRange(1.10f, 1.22f);
	}
	for (auto Active = IceGroundVisuals.CreateIterator(); Active; ++Active)
	{
		if (!NearbyPots.Contains(Active.Key()))
		{
			if (IsValid(Active.Value().Decal))
			{
				Active.Value().Decal->DestroyComponent();
			}
			Active.RemoveCurrent();
		}
	}
}

