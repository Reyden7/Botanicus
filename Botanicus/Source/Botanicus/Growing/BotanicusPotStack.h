#pragma once

#include "CoreMinimal.h"

class ABotanicusPlaceableItemActor;

namespace BotanicusPotStack
{
	bool SupportsItem(FName ItemKey);
	bool IsEmpty(const ABotanicusPlaceableItemActor* Pot);
	ABotanicusPlaceableItemActor* GetSupport(const ABotanicusPlaceableItemActor* Pot);
	bool HasPotAbove(const ABotanicusPlaceableItemActor* Pot,
		const ABotanicusPlaceableItemActor* IgnoredPot = nullptr);
	bool IsStacked(const ABotanicusPlaceableItemActor* Pot);
}
