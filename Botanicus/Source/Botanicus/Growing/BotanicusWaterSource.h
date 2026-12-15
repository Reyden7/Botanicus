#pragma once

#include "Delivery/BotanicusPlaceableItemActor.h"
#include "BotanicusWaterSource.generated.h"

UCLASS()
class BOTANICUS_API ABotanicusWaterSource : public ABotanicusPlaceableItemActor
{
	GENERATED_BODY()

public:
	ABotanicusWaterSource();
	bool IsLake() const { return bLake; }
	static bool CanPlaceWell(UWorld& World, const FVector& Position, const AActor* Ignore);
	virtual bool CanInteract_Implementation(AActor* Interactor) const override;

private:
	UPROPERTY(EditInstanceOnly, Category="Water Source")
	bool bLake = false;
};
