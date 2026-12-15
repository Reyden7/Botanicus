#pragma once

#include "Interaction/BotanicusInteractableActor.h"
#include "Progression/BotanicusVendorProgression.h"
#include "BotanicusUpgradeVendor.generated.h"

class ABotanicusPlayerController;

UCLASS()
class BOTANICUS_API ABotanicusUpgradeVendor : public ABotanicusInteractableActor
{
	GENERATED_BODY()

public:
	ABotanicusUpgradeVendor();
	bool CanTrade(const ABotanicusPlayerController& Controller) const;

	UFUNCTION(BlueprintCallable, Category="Botanicus|Upgrades")
	void RequestUpgrade(ABotanicusPlayerController* Controller, EBotanicusUpgradeTrack Track, int32 TargetLevel);
	virtual void Interact_Implementation(AActor* Interactor) override;
};
