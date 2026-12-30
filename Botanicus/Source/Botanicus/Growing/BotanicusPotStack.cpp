#include "Growing/BotanicusPotStack.h"

#include "Growing/BotanicusPlantPotActor.h"
#include "Sales/BotanicusSalePotActor.h"

bool BotanicusPotStack::SupportsItem(FName ItemKey)
{
	static const TSet<FName> Keys = {
		TEXT("SalePot"), TEXT("SalePotSquare"), TEXT("PlantPot"), TEXT("PlantPotSquare"),
		TEXT("PlantPotFire"), TEXT("PlantPotWater"), TEXT("PlantPotIce"), TEXT("PlantPotShadow")
	};
	return Keys.Contains(ItemKey);
}

bool BotanicusPotStack::IsEmpty(const ABotanicusPlaceableItemActor* Pot)
{
	if (!IsValid(Pot) || !SupportsItem(Pot->GetItemKey()) || Pot->GetQuantity() != 1)
		return false;

	if (const auto* SalePot = Cast<ABotanicusSalePotActor>(Pot))
		return SalePot->IsEmptyForNesting();

	const auto* PlantPot = Cast<ABotanicusPlantPotActor>(Pot);
	return PlantPot && !PlantPot->HasSoil() && PlantPot->GetPlantKey().IsNone() &&
		!PlantPot->HasReservedCarnivore() &&
		!PlantPot->GetSoilLevels().ContainsByPredicate([](float Level) { return Level > 0.f; });
}

ABotanicusPlaceableItemActor* BotanicusPotStack::GetSupport(const ABotanicusPlaceableItemActor* Pot)
{
	if (!IsValid(Pot) || !SupportsItem(Pot->GetItemKey()))
		return nullptr;

	auto* Parent = Cast<ABotanicusPlaceableItemActor>(Pot->GetAttachParentActor());
	return IsValid(Parent) && Parent->GetItemKey() == Pot->GetItemKey() ? Parent : nullptr;
}

bool BotanicusPotStack::HasPotAbove(const ABotanicusPlaceableItemActor* Pot,
	const ABotanicusPlaceableItemActor* IgnoredPot)
{
	if (!IsValid(Pot) || !SupportsItem(Pot->GetItemKey()))
		return false;

	TArray<AActor*> Attached;
	Pot->GetAttachedActors(Attached);
	return Attached.ContainsByPredicate([Pot, IgnoredPot](const AActor* Actor)
	{
		const auto* Child = Cast<ABotanicusPlaceableItemActor>(Actor);
		return Child != IgnoredPot && GetSupport(Child) == Pot;
	});
}

bool BotanicusPotStack::IsStacked(const ABotanicusPlaceableItemActor* Pot)
{
	return GetSupport(Pot) || HasPotAbove(Pot);
}
