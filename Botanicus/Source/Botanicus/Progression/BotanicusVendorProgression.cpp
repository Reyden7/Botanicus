#include "Progression/BotanicusVendorProgression.h"

#define LOCTEXT_NAMESPACE "BotanicusVendor"

namespace BotanicusUpgrades
{
	TConstArrayView<FBotanicusUpgradeStep> GetSteps(EBotanicusUpgradeTrack Track)
	{
		static const FBotanicusUpgradeStep Watering[] = {
			{LOCTEXT("Well", "Puits"), LOCTEXT("WellDetail", "Installé automatiquement derrière la boutique, près de la plateforme de livraison."), 120, NAME_None},
			{LOCTEXT("Can", "Arrosoir"), LOCTEXT("CanDetail", "Plus d’eau par remplissage. À commander à la borne."), 260, TEXT("WateringCan")},
			{LOCTEXT("LakeTank", "Réserve reliée au lac"), LOCTEXT("LakeTankDetail", "Réserve à robinet alimentée lentement par un tuyau."), 500, TEXT("LakeWaterReserve")},
			{LOCTEXT("MainsTank", "Réserve sur eau courante"), LOCTEXT("MainsTankDetail", "La cuve se remplit rapidement et automatiquement."), 900, TEXT("WaterReserve")}
		};
		static const FBotanicusUpgradeStep Hunting[] = {
			{LOCTEXT("Slingshot", "Lance-pierre"), LOCTEXT("SlingshotDetail", "Plus de portée qu’un lancer à la main. À commander à la borne."), 100, TEXT("HuntingRifle")},
			{LOCTEXT("Trajectory", "Viseur du lance-pierre"), LOCTEXT("TrajectoryDetail", "Équipe le lance-pierre d’un viseur et débloque la prévisualisation de trajectoire."), 210, NAME_None},
			{LOCTEXT("Rifle", "Fusil à lunette"), LOCTEXT("RifleDetail", "Débloque le fusil à la borne."), 450, TEXT("ScopedHuntingRifle")},
			{LOCTEXT("Trap", "Piège à pigeons"), LOCTEXT("TrapDetail", "Filet qui étourdit les pigeons dans un rayon horizontal de 3 m."), 740, TEXT("PigeonTrap")}
		};
		static const FBotanicusUpgradeStep Visitors[] = {
			{LOCTEXT("Capacity6", "6 visiteurs"), FText::GetEmpty(), 150, NAME_None},
			{LOCTEXT("Capacity8", "8 visiteurs"), FText::GetEmpty(), 290, NAME_None},
			{LOCTEXT("Capacity10", "10 visiteurs"), FText::GetEmpty(), 480, NAME_None},
			{LOCTEXT("Capacity15", "15 visiteurs"), FText::GetEmpty(), 820, NAME_None}
		};
		static const FBotanicusUpgradeStep Delivery[] = {
			{LOCTEXT("Delivery90", "Vieille camionnette réparée · 1 min 30"), FText::GetEmpty(), 130, NAME_None},
			{LOCTEXT("Delivery60", "Camionnette standard · 1 min"), FText::GetEmpty(), 260, NAME_None},
			{LOCTEXT("Delivery40", "Camionnette rapide · 40 s"), FText::GetEmpty(), 420, NAME_None},
			{LOCTEXT("Delivery20", "Camionnette très rapide · 20 s"), FText::GetEmpty(), 620, NAME_None},
			{LOCTEXT("Delivery5", "Drone supersonique · 5 s"), FText::GetEmpty(), 1000, NAME_None}
		};

		switch (Track)
		{
		case EBotanicusUpgradeTrack::Watering: return Watering;
		case EBotanicusUpgradeTrack::Hunting: return Hunting;
		case EBotanicusUpgradeTrack::Visitors: return Visitors;
		case EBotanicusUpgradeTrack::Delivery: return Delivery;
		}
		return {};
	}

	FText GetTrackName(EBotanicusUpgradeTrack Track)
	{
		switch (Track)
		{
		case EBotanicusUpgradeTrack::Watering: return LOCTEXT("Watering", "Arrosage");
		case EBotanicusUpgradeTrack::Hunting: return LOCTEXT("Hunting", "Chasse");
		case EBotanicusUpgradeTrack::Visitors: return LOCTEXT("Visitors", "Capacité de la boutique");
		case EBotanicusUpgradeTrack::Delivery: return LOCTEXT("Delivery", "Livraison des colis");
		}
		return FText::GetEmpty();
	}
}

int32 FBotanicusVendorProgression::GetLevel(EBotanicusUpgradeTrack Track) const
{
	switch (Track)
	{
	case EBotanicusUpgradeTrack::Watering: return Watering;
	case EBotanicusUpgradeTrack::Hunting: return Hunting;
	case EBotanicusUpgradeTrack::Visitors: return Visitors;
	case EBotanicusUpgradeTrack::Delivery: return Delivery;
	}
	return 0;
}

void FBotanicusVendorProgression::SetLevel(EBotanicusUpgradeTrack Track, int32 Level)
{
	const uint8 Clamped = FMath::Clamp(Level, 0, BotanicusUpgrades::GetSteps(Track).Num());
	switch (Track)
	{
	case EBotanicusUpgradeTrack::Watering: Watering = Clamped; break;
	case EBotanicusUpgradeTrack::Hunting: Hunting = Clamped; break;
	case EBotanicusUpgradeTrack::Visitors: Visitors = Clamped; break;
	case EBotanicusUpgradeTrack::Delivery: Delivery = Clamped; break;
	}
}

bool FBotanicusVendorProgression::CanOrder(FName ItemKey) const
{
	if (ItemKey.IsNone())
		return false;

	for (const auto Track : {EBotanicusUpgradeTrack::Watering, EBotanicusUpgradeTrack::Hunting})
	{
		const auto Steps = BotanicusUpgrades::GetSteps(Track);
		for (int32 Index = 0; Index < Steps.Num(); ++Index)
		{
			if (Steps[Index].CatalogItem == ItemKey)
				return GetLevel(Track) > Index;
		}
	}
	return true;
}

int32 FBotanicusVendorProgression::GetVisitorCapacity() const
{
	static constexpr int32 Capacity[] = {4, 6, 8, 10, 15};
	return Capacity[FMath::Min<int32>(Visitors, UE_ARRAY_COUNT(Capacity) - 1)];
}

float FBotanicusVendorProgression::DeliverySecondsForTier(uint8 Tier)
{
	static constexpr float Seconds[] = {120.f, 90.f, 60.f, 40.f, 20.f, 5.f};
	return Seconds[FMath::Min<int32>(Tier, UE_ARRAY_COUNT(Seconds) - 1)];
}

#undef LOCTEXT_NAMESPACE
