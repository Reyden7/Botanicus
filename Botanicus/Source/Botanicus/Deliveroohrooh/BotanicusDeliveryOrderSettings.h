#pragma once

#include "Engine/DataAsset.h"
#include "BotanicusDeliveryOrderSettings.generated.h"

class UDataTable;
class ABotanicusDeliveryOrderPigeon;
class ABotanicusDeliveryOrderPaper;

UCLASS(BlueprintType)
class BOTANICUS_API UBotanicusDeliveryOrderSettings : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Commande")
	TObjectPtr<UDataTable> Templates;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Commande")
	bool bEnabled = true;

	/** Active on maps with an authored courier route. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Arrivées")
	TSubclassOf<ABotanicusDeliveryOrderPigeon> PigeonClass;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Arrivées")
	TSubclassOf<ABotanicusDeliveryOrderPaper> PaperClass;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Arrivées")
	bool bScheduleOrders = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Arrivées")
	bool bOnlyArriveDuringDay = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Arrivées", meta=(ClampMin=".1", Units="s"))
	float MinimumOrderSpawnInterval = 180.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Arrivées", meta=(ClampMin=".1", Units="s"))
	float MaximumOrderSpawnInterval = 420.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Arrivées", meta=(ClampMin="1"))
	int32 UnlockShopLevel = 1;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Arrivées", meta=(ClampMin="0", ClampMax="1"))
	int32 MaxActiveCarriers = 1;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Commande")
	TMap<int32, int32> CapacityByLevel{{1, 3}, {2, 4}, {3, 8}};

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Expédition", meta=(ClampMin=".1", Units="s"))
	float DroneDelaySeconds = 5.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Expédition", meta=(ClampMin="1", ClampMax="1"))
	int32 MaxActiveDronesPerZone = 1;

	/** Hundredths of a star. The current carrier rule requires 20. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Réputation", meta=(ClampMin="20", ClampMax="20"))
	int32 CarrierLossReputationPoints = 20;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Réputation")
	bool bPenalizeAfterHandoff = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Arrivées")
	bool bCourierDropsMeat = false;

	/** Optional commercial meat actor used only when courier drops are enabled. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Arrivées", meta=(EditCondition="bCourierDropsMeat"))
	TSoftClassPtr<class ABotanicusMeatBlockout> CourierMeatClass;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Blockout", meta=(ClampMin="1", Units="cm"))
	float InteractionDistance = 250.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Commande", meta=(ClampMin="1", Units="s"))
	float TimerWarningSeconds = 60.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Développement")
	bool bAllowPIETestOrders = true;

	int32 GetCapacity(int32 ShopLevel) const;
	float DrawArrivalDelay() const;
};
