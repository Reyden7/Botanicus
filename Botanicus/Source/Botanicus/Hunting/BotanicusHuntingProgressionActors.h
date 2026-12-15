#pragma once

#include "Delivery/BotanicusPlaceableItemActor.h"
#include "BotanicusHuntingProgressionActors.generated.h"

UCLASS()
class BOTANICUS_API ABotanicusLooseStone : public ABotanicusPlaceableItemActor
{
	GENERATED_BODY()

public:
	ABotanicusLooseStone();
	virtual void BeginPlay() override;
};

UCLASS()
class BOTANICUS_API ABotanicusPigeonTrap : public ABotanicusPlaceableItemActor
{
	GENERATED_BODY()

public:
	ABotanicusPigeonTrap();
	virtual void BeginPlay() override;

private:
	void CheckForPigeons();

	UPROPERTY(EditDefaultsOnly, Category="Trap")
	float AttractionHeight = 1600.f;

	FTimerHandle CheckTimer;
};
