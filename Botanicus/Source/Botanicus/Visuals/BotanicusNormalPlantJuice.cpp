#include "Visuals/BotanicusJuiceWorldSubsystem.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "NiagaraComponent.h"
#include "Visuals/BotanicusJuiceSettings.h"

namespace
{
constexpr int32 MaxNearbyNormalPlants = 12;
constexpr double PollenDisplayDistance = 1150.0;
constexpr float FirstPollenGrowth = 0.39f;

struct FPollenStyle
{
	float BloomHeight;
	float Spread;
	float Interval;
	float Size;
	int32 Count;
	FLinearColor Tint;
};

FPollenStyle GetPollenStyle(FName PlantKey)
{
	if (PlantKey == TEXT("CoraliaPerchee"))
	{
		return {0.82f, 0.46f, 2.12f, 1.65f, 4, FLinearColor(1.f, .82f, .43f, .84f)};
	}
	if (PlantKey == TEXT("CoraliaPompon"))
	{
		return {0.61f, 0.68f, 1.83f, 1.70f, 6, FLinearColor(1.f, .77f, .40f, .82f)};
	}
	if (PlantKey == TEXT("Iralia"))
	{
		return {0.73f, 0.59f, 2.29f, 1.87f, 4, FLinearColor(1.f, .90f, .56f, .84f)};
	}
	if (PlantKey == TEXT("LumineaFlorae"))
	{
		return {0.64f, 0.55f, 2.04f, 1.58f, 5, FLinearColor(1.f, .85f, .48f, .84f)};
	}
	if (PlantKey == TEXT("VerdelaCommune"))
	{
		return {0.54f, 0.49f, 2.40f, 1.44f, 3, FLinearColor(.97f, .85f, .49f, .77f)};
	}
	if (PlantKey == TEXT("Dionea"))
	{
		return {0.27f, 0.68f, 2.56f, 1.57f, 3, FLinearColor(.96f, .77f, .40f, .79f)};
	}
	return {0.66f, 0.59f, 2.20f, 1.75f, 4, FLinearColor(1.f, .87f, .47f, .82f)};
}

void DestroyPollen(FBotanicusNormalPlantVisual& Visual)
{
	for (UNiagaraComponent* Pollen : Visual.Pollen)
	{
		if (IsValid(Pollen))
		{
			Pollen->DestroyComponent();
		}
	}
}
}

void UBotanicusJuiceWorldSubsystem::SetNormalPlant(UStaticMeshComponent* Foliage, FName PlantKey, float Growth)
{
	if (!IsValid(Foliage) || !Foliage->GetWorld() || Foliage->GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	if (auto* Juice = Foliage->GetWorld()->GetSubsystem<UBotanicusJuiceWorldSubsystem>())
	{
		if (PlantKey.IsNone())
		{
			Juice->NormalPlantCandidates.Remove(Foliage);
		}
		else
		{
			Juice->NormalPlantCandidates.FindOrAdd(Foliage) = {PlantKey, Growth};
		}
	}
}

void UBotanicusJuiceWorldSubsystem::ClearNormalPlants()
{
	for (auto& Pair : NormalPlantVisuals)
	{
		DestroyPollen(Pair.Value);
	}
	NormalPlantVisuals.Reset();
}

void UBotanicusJuiceWorldSubsystem::UpdateNormalPlants()
{
	if (!GetDefault<UBotanicusJuiceSettings>()->bEnabled)
	{
		ClearNormalPlants();
		return;
	}

	const FVector CameraLocation = ListenerPosition();
	TArray<TPair<double, UStaticMeshComponent*>, TInlineAllocator<MaxNearbyNormalPlants>> Nearby;
	for (auto Candidate = NormalPlantCandidates.CreateIterator(); Candidate; ++Candidate)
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
			DistanceSquared < FMath::Square(PollenDisplayDistance))
		{
			Nearby.Emplace(DistanceSquared, Foliage);
		}
	}
	Nearby.Sort([](const auto& Left, const auto& Right) { return Left.Key < Right.Key; });
	if (Nearby.Num() > MaxNearbyNormalPlants)
	{
		Nearby.SetNum(MaxNearbyNormalPlants, EAllowShrinking::No);
	}
	for (auto Active = NormalPlantVisuals.CreateIterator(); Active; ++Active)
	{
		if (!Nearby.ContainsByPredicate([&Active](const auto& Plant) { return Active.Key().Get() == Plant.Value; }))
		{
			DestroyPollen(Active.Value());
			Active.RemoveCurrent();
		}
	}

	const double Now = GetWorld()->GetTimeSeconds();
	for (const auto& Plant : Nearby)
	{
		UStaticMeshComponent* Foliage = Plant.Value;
		// Sale pots and displays use atlas materials directly.
		if (NormalPlantCatalog)
		{
			for (int32 Index = 0; Index < Foliage->GetNumMaterials(); ++Index)
			{
				const auto* Breeze = NormalPlantCatalog->Variants.Find(Foliage->GetMaterial(Index));
				if (Breeze && *Breeze)
				{
					Foliage->SetMaterial(Index, Breeze->Get());
				}
			}
		}

		const FBotanicusNormalPlantSource& Source = NormalPlantCandidates.FindChecked(Foliage);
		if (!NormalPollenSystem || Source.Growth < FirstPollenGrowth)
		{
			if (auto* Visual = NormalPlantVisuals.Find(Foliage))
			{
				DestroyPollen(*Visual);
				NormalPlantVisuals.Remove(Foliage);
			}
			continue;
		}
		FBotanicusNormalPlantVisual& Visual = NormalPlantVisuals.FindOrAdd(Foliage);
		if (Visual.PlantKey != Source.PlantKey)
		{
			DestroyPollen(Visual);
			Visual = FBotanicusNormalPlantVisual();
			Visual.PlantKey = Source.PlantKey;
			Visual.Random.Initialize(static_cast<int32>(Foliage->GetUniqueID()));
			Visual.NextRelease = Now + Visual.Random.FRandRange(0.f, 1.20f);
		}
		if (Now < Visual.NextRelease)
		{
			continue;
		}

		const FPollenStyle Style = GetPollenStyle(Source.PlantKey);
		const FBoxSphereBounds& Bounds = Foliage->Bounds;
		const double Width = FMath::Max(Bounds.BoxExtent.X, Bounds.BoxExtent.Y);
		const float Bloom = FMath::GetMappedRangeValueClamped(FVector2f(FirstPollenGrowth, 1.f),
			FVector2f(0.52f, 1.f), Source.Growth);
		const int32 Layer = Visual.NextLayer;
		if (!Visual.Pollen[Layer])
		{
			Visual.Pollen[Layer] = CreateEffect(NormalPollenSystem);
		}
		if (UNiagaraComponent* Pollen = Visual.Pollen[Layer])
		{
			const double Angle = Visual.Random.FRandRange(0.f, UE_TWO_PI);
			const FVector Toward(FMath::Cos(Angle), FMath::Sin(Angle), 0);
			const FVector Centre = Bounds.Origin + Toward * FMath::Min(Width * 0.23, 9.0) +
				FVector(0, 0, Bounds.BoxExtent.Z * Style.BloomHeight);
			Pollen->SetWorldLocation(Centre);
			Pollen->SetVariableInt(TEXT("User.BurstCount"), FMath::Max(2, FMath::RoundToInt(Style.Count * Bloom)));
			Pollen->SetVariableFloat(TEXT("User.Lifetime"), 3.9f);
			Pollen->SetVariableFloat(TEXT("User.Size"), Style.Size * Visual.Random.FRandRange(0.82f, 1.19f));
			Pollen->SetVariableFloat(TEXT("User.Radius"), FMath::Clamp(Width * Style.Spread + 2.5, 6.0, 18.0));
			Pollen->SetVariableLinearColor(TEXT("User.Tint"), Style.Tint);
			Pollen->SetVariableVec3(TEXT("User.Velocity"), Toward * Visual.Random.FRandRange(1.3f, 2.6f) +
				FVector(0, 0, Visual.Random.FRandRange(1.4f, 2.5f)));
			Pollen->SetVariableVec3(TEXT("User.Gravity"), FVector(0, 0, -0.23));
			Pollen->Activate(true);
		}
		Visual.NextLayer = 1 - Layer;
		Visual.NextRelease = Now + Style.Interval * Visual.Random.FRandRange(0.95f, 1.14f);
	}
}

