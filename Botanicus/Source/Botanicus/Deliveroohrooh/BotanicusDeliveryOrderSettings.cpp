#include "Deliveroohrooh/BotanicusDeliveryOrderSettings.h"

int32 UBotanicusDeliveryOrderSettings::GetCapacity(int32 ShopLevel) const
{
	int32 LatestLevel = 0;
	int32 Capacity = 0;
	for (const auto& Entry : CapacityByLevel)
	{
		if (Entry.Key > LatestLevel && Entry.Key <= ShopLevel)
		{
			LatestLevel = Entry.Key;
			Capacity = FMath::Max(0, Entry.Value);
		}
	}
	return Capacity;
}

float UBotanicusDeliveryOrderSettings::DrawArrivalDelay() const
{
	const float Minimum = FMath::Max(.1f, MinimumOrderSpawnInterval);
	return FMath::FRandRange(Minimum, FMath::Max(Minimum, MaximumOrderSpawnInterval));
}
