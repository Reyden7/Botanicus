#include "Visuals/BotanicusJuiceWorldSubsystem.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "NiagaraComponent.h"
#include "Visuals/BotanicusJuiceSettings.h"

namespace
{
constexpr int32 MaxVisibleShadowPlants = 12;
constexpr double ShadowDisplayDistance = 1400.0;

void DestroyShadowVisual(FBotanicusShadowPlantVisual& Visual)
{
	if (IsValid(Visual.Penumbra))
	{
		Visual.Penumbra->DestroyComponent();
	}
	for (UNiagaraComponent* Motes : Visual.Motes)
	{
		if (IsValid(Motes))
		{
			Motes->DestroyComponent();
		}
	}
}
}

void UBotanicusJuiceWorldSubsystem::SetShadowPlant(UStaticMeshComponent* Foliage, bool bActive)
{
	if (!IsValid(Foliage) || !Foliage->GetWorld() || Foliage->GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	if (auto* Juice = Foliage->GetWorld()->GetSubsystem<UBotanicusJuiceWorldSubsystem>())
	{
		if (bActive)
		{
			Juice->ShadowPlantCandidates.Add(Foliage);
		}
		else
		{
			Juice->ShadowPlantCandidates.Remove(Foliage);
		}
	}
}

void UBotanicusJuiceWorldSubsystem::ClearShadowPlants()
{
	for (auto& Pair : ShadowPlantVisuals)
	{
		DestroyShadowVisual(Pair.Value);
	}
	ShadowPlantVisuals.Reset();
}

void UBotanicusJuiceWorldSubsystem::UpdateShadowPlants()
{
	if (!GetDefault<UBotanicusJuiceSettings>()->bEnabled)
	{
		ClearShadowPlants();
		return;
	}

	const FVector CameraLocation = ListenerPosition();
	TArray<TPair<double, UStaticMeshComponent*>, TInlineAllocator<MaxVisibleShadowPlants>> Nearby;
	for (auto Candidate = ShadowPlantCandidates.CreateIterator(); Candidate; ++Candidate)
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
			DistanceSquared < FMath::Square(ShadowDisplayDistance))
		{
			Nearby.Emplace(DistanceSquared, Foliage);
		}
	}
	Nearby.Sort([](const auto& Left, const auto& Right) { return Left.Key < Right.Key; });
	if (Nearby.Num() > MaxVisibleShadowPlants)
	{
		Nearby.SetNum(MaxVisibleShadowPlants, EAllowShrinking::No);
	}
	for (auto Active = ShadowPlantVisuals.CreateIterator(); Active; ++Active)
	{
		if (!Nearby.ContainsByPredicate([&Active](const auto& Plant) { return Active.Key().Get() == Plant.Value; }))
		{
			DestroyShadowVisual(Active.Value());
			Active.RemoveCurrent();
		}
	}

	const double Now = GetWorld()->GetTimeSeconds();
	for (const auto& Plant : Nearby)
	{
		UStaticMeshComponent* Foliage = Plant.Value;
		FBotanicusShadowPlantVisual& Visual = ShadowPlantVisuals.FindOrAdd(Foliage);
		const FBoxSphereBounds& Bounds = Foliage->Bounds;
		const double Width = FMath::Clamp(FMath::Max(Bounds.BoxExtent.X, Bounds.BoxExtent.Y) + 17.0, 24.0, 87.0);
		const FVector Radii(Width, Width, FMath::Clamp(Bounds.BoxExtent.Z + 13.0, 19.0, 120.0));
		const FVector Centre = Bounds.Origin - FVector(0, 0, Bounds.BoxExtent.Z * 0.1);

		if (!Visual.Penumbra && PlantEffectSphere && ShadowPlantMaterial)
		{
			Visual.Penumbra = NewObject<UStaticMeshComponent>(GetWorld());
			UStaticMeshComponent* Penumbra = Visual.Penumbra;
			Penumbra->SetMobility(EComponentMobility::Movable);
			Penumbra->SetStaticMesh(PlantEffectSphere);
			Penumbra->SetMaterial(0, ShadowPlantMaterial);
			Penumbra->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Penumbra->SetGenerateOverlapEvents(false);
			Penumbra->SetCastShadow(false);
			Penumbra->SetReceivesDecals(false);
			Penumbra->SetTranslucentSortPriority(-1);
			Penumbra->SetupAttachment(Foliage);
			Penumbra->SetAbsolute(false, true, true);
			Penumbra->RegisterComponentWithWorld(GetWorld());
		}
		if (Visual.Penumbra)
		{
			Visual.Penumbra->SetWorldLocation(Centre);
			if (!Visual.Radii.Equals(Radii, 0.05))
			{
				// The engine sphere has a 50 cm radius. Enlarge the proxy slightly to contain the smooth ellipsoid.
				Visual.Penumbra->SetWorldScale3D(Radii * (1.025 / 50.0));
				Visual.Penumbra->SetVectorParameterValueOnMaterials(TEXT("VolumeRadii"), Radii);
				Visual.Radii = Radii;
			}
		}

		if (!SporeSystem || Now < Visual.NextRelease)
		{
			continue;
		}
		const int32 Colour = Visual.NextColour;
		if (!Visual.Motes[Colour])
		{
			Visual.Motes[Colour] = CreateEffect(SporeSystem);
		}
		if (UNiagaraComponent* Motes = Visual.Motes[Colour])
		{
			const bool bBlue = Colour == 1;
			Motes->SetWorldLocation(Centre + FVector(0, 0, Visual.bUpperLayer ? Radii.Z * 0.36 : -Radii.Z * 0.27));
			Motes->SetVariableInt(TEXT("User.BurstCount"), 4);
			Motes->SetVariableFloat(TEXT("User.Lifetime"), 3.6f);
			Motes->SetVariableFloat(TEXT("User.Size"), bBlue ? 3.0f : 3.8f);
			Motes->SetVariableFloat(TEXT("User.Radius"), FMath::Min(Width * 0.66, Radii.Z * 0.82));
			Motes->SetVariableLinearColor(TEXT("User.Tint"), bBlue
				? FLinearColor(0.009f, 0.027f, 0.088f, 0.84f)
				: FLinearColor(0.001f, 0.001f, 0.003f, 0.91f));
			Motes->SetVariableVec3(TEXT("User.Velocity"), FVector(bBlue ? 2.7 : -2.0, 1.4, 3.5));
			Motes->SetVariableVec3(TEXT("User.Gravity"), FVector::ZeroVector);
			Motes->Activate(true);
		}
		Visual.NextRelease = Now + FMath::FRandRange(1.7f, 1.85f);
		Visual.NextColour = 1 - Colour;
		if (Visual.NextColour == 0)
		{
			Visual.bUpperLayer = !Visual.bUpperLayer;
		}
	}
}

