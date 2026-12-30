#pragma once

#include "CoreMinimal.h"

class ABotanicusCharacter;
class ABotanicusPlaceableItemActor;

namespace BotanicusTransplantPresentation
{
	bool Configure(ABotanicusPlaceableItemActor& Item, ABotanicusCharacter& Carrier, FName PlantKey,
		float Growth, float VisualSize);
}
