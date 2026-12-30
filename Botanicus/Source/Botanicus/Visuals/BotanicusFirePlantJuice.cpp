#include "Visuals/BotanicusJuiceWorldSubsystem.h"

#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Visuals/BotanicusJuiceSettings.h"

namespace
{
constexpr int32 MaxVisibleFirePlants = 10;
constexpr double FireDisplayDistance = 1250.0;

void DestroyFireVisual(FBotanicusFirePlantVisual& Visual)
{
	if (IsValid(Visual.Plume))
	{
		Visual.Plume->DestroyComponent();
	}
	if (IsValid(Visual.Glow))
	{
		Visual.Glow->DestroyComponent();
	}
}
}

void UBotanicusJuiceWorldSubsystem::SetFirePlant(UStaticMeshComponent* Foliage, bool bActive)
{
	if (!IsValid(Foliage) || !Foliage->GetWorld() || Foliage->GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	if (auto* Juice = Foliage->GetWorld()->GetSubsystem<UBotanicusJuiceWorldSubsystem>())
	{
		if (bActive)
		{
			Juice->FirePlantCandidates.Add(Foliage);
		}
		else
		{
			Juice->FirePlantCandidates.Remove(Foliage);
		}
	}
}

void UBotanicusJuiceWorldSubsystem::ClearFirePlants()
{
	for (auto& Pair : FirePlantVisuals)
	{
		DestroyFireVisual(Pair.Value);
	}
	FirePlantVisuals.Reset();
}

void UBotanicusJuiceWorldSubsystem::UpdateFirePlants()
{
	if (!GetDefault<UBotanicusJuiceSettings>()->bEnabled)
	{
		ClearFirePlants();
		return;
	}

	const FVector CameraLocation = ListenerPosition();
	TArray<TPair<double, UStaticMeshComponent*>, TInlineAllocator<MaxVisibleFirePlants>> Nearby;
	for (auto Candidate = FirePlantCandidates.CreateIterator(); Candidate; ++Candidate)
	{
		UStaticMeshComponent* Foliage = Candidate->Get();
		if (!IsValid(Foliage) || !IsValid(Foliage->GetOwner()))
		{
			Candidate.RemoveCurrent();
			continue;
		}
		const AActor* Owner = Foliage->GetOwner();
		const double DistanceSquared = FVector::DistSquared(CameraLocation, Foliage->Bounds.Origin);
		if (Foliage->IsVisible() && !Owner->IsHidden() && !Owner->ActorHasTag(TEXT("BotanicusPlacementPreview")) &&
			DistanceSquared < FMath::Square(FireDisplayDistance))
		{
			Nearby.Emplace(DistanceSquared, Foliage);
		}
	}
	Nearby.Sort([](const auto& Left, const auto& Right) { return Left.Key < Right.Key; });
	if (Nearby.Num() > MaxVisibleFirePlants)
	{
		Nearby.SetNum(MaxVisibleFirePlants, EAllowShrinking::No);
	}
	for (auto Active = FirePlantVisuals.CreateIterator(); Active; ++Active)
	{
		if (!Nearby.ContainsByPredicate([&Active](const auto& Plant) { return Active.Key().Get() == Plant.Value; }))
		{
			DestroyFireVisual(Active.Value());
			Active.RemoveCurrent();
		}
	}

	const double Now = GetWorld()->GetTimeSeconds();
	for (const auto& Plant : Nearby)
	{
		UStaticMeshComponent* Foliage = Plant.Value;
		// Sale pots and displays use the atlas directly instead of binding a living material instance.
		ApplyMagmoraLava(*Foliage);
		FBotanicusFirePlantVisual& Visual = FirePlantVisuals.FindOrAdd(Foliage);
		const FBoxSphereBounds& Bounds = Foliage->Bounds;
		const FVector FlowerTop = Bounds.Origin + FVector(0, 0, Bounds.BoxExtent.Z);
		if (!Visual.Glow)
		{
			// A source keeps its own profile when the view distance culls and recreates its effects.
			FRandomStream Random(static_cast<int32>(Foliage->GetUniqueID()));
			Visual.Strength = Random.FRandRange(0.73f, 1.37f);
			Visual.Speed = Random.FRandRange(0.74f, 1.32f);
			Visual.Phase = Random.FRandRange(0.f, 19.f);
			Visual.Glow = NewObject<UPointLightComponent>(GetWorld());
			Visual.Glow->SetMobility(EComponentMobility::Movable);
			Visual.Glow->SetCastShadows(false);
			Visual.Glow->SetSourceRadius(10.f);
			Visual.Glow->SetUseInverseSquaredFalloff(false);
			Visual.Glow->SetLightFalloffExponent(3.0f);
			Visual.Glow->SetLightColor(FLinearColor(1.0f, Random.FRandRange(0.23f, 0.48f), 0.075f));
			Visual.Glow->SetVolumetricScatteringIntensity(0.f);
			Visual.Glow->SetupAttachment(Foliage);
			Visual.Glow->SetAbsolute(false, true, true);
			Visual.Glow->RegisterComponentWithWorld(GetWorld());
		}
		const double Size = FMath::Clamp(Bounds.BoxExtent.Z / 38.0, 0.25, 1.0);
		const double Pulse = 1.0 + 0.09 * FMath::Sin(Now * 4.0 * Visual.Speed + Visual.Phase) +
			0.04 * FMath::Sin(Now * 7.3 + Visual.Phase * 2.0);
		Visual.Glow->SetWorldLocation(FlowerTop - FVector(0, 0, 11.0 + Bounds.BoxExtent.Z * 0.48));
		Visual.Glow->SetAttenuationRadius(FMath::Lerp(68.0, 121.0, Size) * FMath::Sqrt(Visual.Strength));
		Visual.Glow->SetIntensity(FMath::Lerp(6.0, 23.0, Size) * Visual.Strength * Pulse);

		const double Width = FMath::Clamp(FMath::Max(Bounds.BoxExtent.X, Bounds.BoxExtent.Y) * 0.72 + 9.0, 16.0, 51.0);
		const FVector Radii(Width, Width, (23.0 + 34.0 * Size) * FMath::Sqrt(Visual.Strength));
		if (!Visual.Plume && PlantEffectSphere && FirePlantMaterial)
		{
			Visual.Plume = NewObject<UStaticMeshComponent>(GetWorld());
			UStaticMeshComponent* Plume = Visual.Plume;
			Plume->SetMobility(EComponentMobility::Movable);
			Plume->SetStaticMesh(PlantEffectSphere);
			Plume->SetMaterial(0, FirePlantMaterial);
			Plume->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Plume->SetGenerateOverlapEvents(false);
			Plume->SetCastShadow(false);
			Plume->SetReceivesDecals(false);
			Plume->SetupAttachment(Foliage);
			Plume->SetAbsolute(false, true, true);
			Plume->RegisterComponentWithWorld(GetWorld());
			Visual.PlumeMaterial = Plume->CreateDynamicMaterialInstance(0);
		}
		if (Visual.Plume)
		{
			Visual.Plume->SetWorldLocation(FlowerTop + FVector(0, 0, Radii.Z * 0.55));
			if (!Visual.Radii.Equals(Radii, 0.05))
			{
				Visual.Plume->SetWorldScale3D(Radii * (1.025 / 50.0));
				Visual.Radii = Radii;
				if (Visual.PlumeMaterial)
				{
					Visual.PlumeMaterial->SetVectorParameterValue(TEXT("VolumeRadii"), FLinearColor(Radii));
					Visual.PlumeMaterial->SetVectorParameterValue(TEXT("HeatProfile"),
						FLinearColor(Visual.Strength * FMath::Lerp(0.55, 1.0, Size), Visual.Speed, Visual.Phase, 1.0f));
				}
			}
		}
	}
}

