#include "Visuals/BotanicusJuiceWorldSubsystem.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Visuals/BotanicusJuiceSettings.h"

namespace
{
constexpr int32 MaxVisibleWaterPlants = 12;
constexpr double WaterMistDisplayDistance = 1150.0;

struct FWaterMistStyle
{
	double Spread;
	double Height;
	float Density;
	float Drift;
};

FWaterMistStyle GetMistStyle(FName PlantKey)
{
	if (PlantKey == TEXT("CoralyneBrumes"))
	{
		return {1.28, 0.81, 1.62f, 0.61f};
	}
	if (PlantKey == TEXT("HydreaLagunaire"))
	{
		return {0.91, 0.70, 0.97f, 1.12f};
	}
	if (PlantKey == TEXT("NerelisEventail"))
	{
		return {1.18, 0.62, 1.18f, 0.87f};
	}
	return {0.84, 1.15, 1.21f, 1.03f}; // Ondélia: narrower fronds and taller eddies.
}

void DestroyMist(FBotanicusWaterPlantVisual& Visual)
{
	if (IsValid(Visual.Mist))
	{
		Visual.Mist->DestroyComponent();
	}
}
}

void UBotanicusJuiceWorldSubsystem::SetWaterPlant(UStaticMeshComponent* Foliage, FName PlantKey)
{
	if (!IsValid(Foliage) || !Foliage->GetWorld() || Foliage->GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	if (auto* Juice = Foliage->GetWorld()->GetSubsystem<UBotanicusJuiceWorldSubsystem>())
	{
		if (PlantKey.IsNone())
		{
			Juice->WaterPlantCandidates.Remove(Foliage);
		}
		else
		{
			Juice->WaterPlantCandidates.FindOrAdd(Foliage) = PlantKey;
		}
	}
}

void UBotanicusJuiceWorldSubsystem::ClearWaterPlants()
{
	for (auto& Pair : WaterPlantVisuals)
	{
		DestroyMist(Pair.Value);
	}
	WaterPlantVisuals.Reset();
}

void UBotanicusJuiceWorldSubsystem::UpdateWaterPlants()
{
	if (!GetDefault<UBotanicusJuiceSettings>()->bEnabled)
	{
		ClearWaterPlants();
		return;
	}

	const FVector CameraLocation = ListenerPosition();
	TArray<TPair<double, UStaticMeshComponent*>, TInlineAllocator<MaxVisibleWaterPlants>> Nearby;
	for (auto Candidate = WaterPlantCandidates.CreateIterator(); Candidate; ++Candidate)
	{
		UStaticMeshComponent* Foliage = Candidate.Key().Get();
		if (!IsValid(Foliage) || !IsValid(Foliage->GetOwner()))
		{
			Candidate.RemoveCurrent();
			continue;
		}
		const AActor* Owner = Foliage->GetOwner();
		const double DistanceSquared = FVector::DistSquared(CameraLocation, Foliage->Bounds.Origin);
		if (Foliage->IsVisible() && !Owner->IsHidden() && !Owner->ActorHasTag(TEXT("BotanicusPlacementPreview")) &&
			DistanceSquared < FMath::Square(WaterMistDisplayDistance))
		{
			Nearby.Emplace(DistanceSquared, Foliage);
		}
	}
	Nearby.Sort([](const auto& Left, const auto& Right) { return Left.Key < Right.Key; });
	if (Nearby.Num() > MaxVisibleWaterPlants)
	{
		Nearby.SetNum(MaxVisibleWaterPlants, EAllowShrinking::No);
	}
	for (auto Active = WaterPlantVisuals.CreateIterator(); Active; ++Active)
	{
		if (!Nearby.ContainsByPredicate([&Active](const auto& Plant) { return Active.Key().Get() == Plant.Value; }))
		{
			DestroyMist(Active.Value());
			Active.RemoveCurrent();
		}
	}

	for (const auto& Plant : Nearby)
	{
		UStaticMeshComponent* Foliage = Plant.Value;
		// Sale pots and displays use the atlas directly instead of binding a living material instance.
		if (WaterPlantCatalog)
		{
			for (int32 Index = 0; Index < Foliage->GetNumMaterials(); ++Index)
			{
				const auto* Material = WaterPlantCatalog->Variants.Find(Foliage->GetMaterial(Index));
				if (Material && *Material)
				{
					Foliage->SetMaterial(Index, Material->Get());
				}
			}
		}

		if (!WaterPlantMist || !PlantEffectSphere)
		{
			continue;
		}
		const FName PlantKey = WaterPlantCandidates.FindChecked(Foliage);
		const FWaterMistStyle Style = GetMistStyle(PlantKey);
		FBotanicusWaterPlantVisual& Visual = WaterPlantVisuals.FindOrAdd(Foliage);
		if (!Visual.Mist)
		{
			Visual.Mist = NewObject<UStaticMeshComponent>(GetWorld());
			UStaticMeshComponent* Mist = Visual.Mist;
			Mist->SetMobility(EComponentMobility::Movable);
			Mist->SetStaticMesh(PlantEffectSphere);
			Mist->SetMaterial(0, WaterPlantMist);
			Mist->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Mist->SetGenerateOverlapEvents(false);
			Mist->SetCastShadow(false);
			Mist->SetReceivesDecals(false);
			Mist->SetTranslucentSortPriority(-1);
			Mist->SetupAttachment(Foliage);
			Mist->SetAbsolute(false, true, true);
			Mist->RegisterComponentWithWorld(GetWorld());
			Visual.MistMaterial = Mist->CreateDynamicMaterialInstance(0);
		}

		const FBoxSphereBounds& Bounds = Foliage->Bounds;
		const double Width = FMath::Clamp(FMath::Max(Bounds.BoxExtent.X, Bounds.BoxExtent.Y) + 18.0, 25.0, 74.0);
		const FVector Radii(Width * Style.Spread, Width * Style.Spread, (Bounds.BoxExtent.Z * 0.55 + 15.0) * Style.Height);
		Visual.Mist->SetWorldLocation(Bounds.Origin - FVector(0, 0, Bounds.BoxExtent.Z * 0.33));
		if (!Visual.Radii.Equals(Radii, 0.05))
		{
			Visual.Mist->SetWorldScale3D(Radii * (1.025 / 50.0));
			Visual.Radii = Radii;
			if (Visual.MistMaterial)
			{
				Visual.MistMaterial->SetVectorParameterValue(TEXT("VolumeRadii"), FLinearColor(Radii));
			}
		}
		if (Visual.MistMaterial && Visual.PlantKey != PlantKey)
		{
			FRandomStream Random(static_cast<int32>(Foliage->GetUniqueID()));
			Visual.MistMaterial->SetVectorParameterValue(TEXT("MistProfile"),
				FLinearColor(Style.Density * Random.FRandRange(0.86f, 1.14f),
					Style.Drift * Random.FRandRange(0.90f, 1.10f), Random.FRandRange(0.f, 19.f), 1.f));
			Visual.PlantKey = PlantKey;
		}
	}
}

