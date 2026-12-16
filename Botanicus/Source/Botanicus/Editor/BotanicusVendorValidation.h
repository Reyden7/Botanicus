#pragma once

#include "Kismet/BlueprintFunctionLibrary.h"
#include "Progression/BotanicusVendorProgression.h"
#include "BotanicusVendorValidation.generated.h"

class ABotanicusPlayerController;
class ABotanicusUpgradeVendor;
class ABotanicusWaterReserveActor;

UCLASS()
class UBotanicusVendorValidation : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, meta=(DevelopmentOnly), Category="Botanicus|Upgrades|Diagnostics")
	static void Press(ABotanicusPlayerController* Controller, FName KeyName, bool bReleased = false);

	UFUNCTION(BlueprintCallable, meta=(DevelopmentOnly), Category="Botanicus|Upgrades|Diagnostics")
	static void Purchase(ABotanicusPlayerController* Controller, ABotanicusUpgradeVendor* Vendor,
		EBotanicusUpgradeTrack Track, int32 Level);

	UFUNCTION(BlueprintCallable, meta=(DevelopmentOnly), Category="Botanicus|Upgrades|Diagnostics")
	static ABotanicusWaterReserveActor* StageReserve(ABotanicusPlayerController* Controller, FVector Location, bool bLakeFed);

	UFUNCTION(BlueprintPure, Category="Botanicus|Upgrades|Diagnostics")
	static FVector ReadReserve(const ABotanicusWaterReserveActor* Reserve);
};
