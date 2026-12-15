#pragma once

#include "CoreMinimal.h"
#include "BotanicusVendorProgression.generated.h"

UENUM(BlueprintType)
enum class EBotanicusUpgradeTrack : uint8
{
	Watering,
	Hunting,
	Visitors,
	Delivery
};

USTRUCT()
struct FBotanicusVendorProgression
{
	GENERATED_BODY()

	UPROPERTY() uint8 Watering = 0;
	UPROPERTY() uint8 Hunting = 0;
	UPROPERTY() uint8 Visitors = 0;
	UPROPERTY() uint8 Delivery = 0;

	int32 GetLevel(EBotanicusUpgradeTrack Track) const;
	void SetLevel(EBotanicusUpgradeTrack Track, int32 Level);
	bool CanOrder(FName ItemKey) const;
	int32 GetVisitorCapacity() const;
	float GetDeliverySeconds() const { return DeliverySecondsForTier(Delivery); }
	static float DeliverySecondsForTier(uint8 Tier);
};

struct FBotanicusUpgradeStep
{
	FText Name;
	FText Description;
	int32 Cost;
	FName CatalogItem;
};

namespace BotanicusUpgrades
{
	TConstArrayView<FBotanicusUpgradeStep> GetSteps(EBotanicusUpgradeTrack Track);
	FText GetTrackName(EBotanicusUpgradeTrack Track);
}
