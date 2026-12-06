#pragma once

#include "Deliveroohrooh/BotanicusDeliveryOrderTypes.h"
#include "GameFramework/Actor.h"
#include "TimerManager.h"
#include "BotanicusDeliveryOrderManager.generated.h"

class ABotanicusGameState;
class ABotanicusDeliveryPickupZone;
class ABotanicusDeliveryDrone;
class ABotanicusDeliveryOrderPigeon;
class ABotanicusDeliveryOrderBoard;
class ABotanicusDeliveryOrderPaper;
class ABotanicusPlaceableItemActor;
class ABotanicusCharacter;
class ABotanicusDeliveryOrderFlightRoute;
class UBotanicusDeliveryOrderSettings;
class UBotanicusItemCatalogSubsystem;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FBotanicusDeliveryOrdersChanged);

UCLASS(Blueprintable)
class BOTANICUS_API ABotanicusDeliveryOrderManager : public AActor
{
	GENERATED_BODY()

public:
	ABotanicusDeliveryOrderManager();
	virtual void BeginPlay() override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	static ABotanicusDeliveryOrderManager* Find(const UWorld* World);
	static bool CanUseDevelopmentButton(const UWorld* World);
	static const FName ShipmentLockedTag;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Deliveroohrooh")
	TObjectPtr<UBotanicusDeliveryOrderSettings> Settings;

	UPROPERTY(BlueprintAssignable, Category="Deliveroohrooh")
	FBotanicusDeliveryOrdersChanged OnOrdersChanged;

	UFUNCTION(BlueprintPure, Category="Deliveroohrooh")
	bool GetOrder(FGuid Id, FBotanicusDeliveryOrder& OutOrder) const;

	UFUNCTION(BlueprintPure, Category="Deliveroohrooh")
	TArray<FBotanicusDeliveryOrder> GetOpenOrders() const;

	UFUNCTION(BlueprintPure, Category="Deliveroohrooh")
	int32 GetCapacity() const;

	UFUNCTION(BlueprintPure, Category="Deliveroohrooh")
	double GetRemainingSeconds(FGuid OrderId) const;

	UFUNCTION(BlueprintPure, Category="Deliveroohrooh")
	FText GetTimerText(FGuid OrderId, FLinearColor& Color) const;

	EBotanicusDeliveryOrderResult Generate(bool bDevelopment, FGuid& OutId);
	EBotanicusDeliveryOrderResult GenerateAndDispatch(bool bDevelopment, FGuid& OutId);
	bool ResolveCourierShot(FGuid OrderId, FGuid CarrierId, bool bHasDelivered, bool& bPenalized);
	void CourierRemoved(ABotanicusDeliveryOrderPigeon& Pigeon);
	static FText GetGenerationMessage(EBotanicusDeliveryOrderResult Result, const FBotanicusDeliveryOrder* Order);

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Deliveroohrooh")
	bool StartCarrierApproach(FGuid OrderId, FGuid CarrierId);

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Deliveroohrooh")
	bool CarrierAwaitingPickup(FGuid OrderId, FGuid CarrierId);

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Deliveroohrooh")
	bool CollectOrder(FGuid OrderId, FGuid CarrierId);

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Deliveroohrooh")
	bool RegisterPaper(FGuid OrderId, AActor* Paper);

	bool TryDisplayOrder(ABotanicusDeliveryOrderBoard& Board, ABotanicusDeliveryOrderPaper& Paper,
		const ABotanicusCharacter& Holder, int32 Slot);
	bool GetBoardOrder(FName BoardId, int32 Slot, FBotanicusDeliveryOrder& OutOrder) const;

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Deliveroohrooh")
	bool CarrierDestroyed(FGuid OrderId, FGuid CarrierId);

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Deliveroohrooh")
	bool CancelOrder(FGuid OrderId);

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Deliveroohrooh")
	bool DepositPlant(FName ZoneId, FGuid PlantId, AActor* Plant, FGuid& OutOrderId);
	EBotanicusDeliveryDepositResult EvaluateDeposit(FName ZoneId, FName PlantKey,
		EBotanicusOrderPackagingRequirement Packaging) const;
	const FBotanicusDeliveryDeposit* GetDeposit(FGuid PlantId) const;
	TArray<AActor*> GetPendingPickupActors(FName ZoneId) const;
	void ReconcilePlatform(ABotanicusDeliveryPickupZone& Zone);
	void RestorePlatformOccupants();

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Deliveroohrooh")
	bool WithdrawPlant(FGuid PlantId);

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Deliveroohrooh")
	bool RebindDepositedPlant(FGuid PlantId, AActor* Plant);

	UFUNCTION(BlueprintPure, Category="Deliveroohrooh")
	bool GetShipment(FName ZoneId, FBotanicusDeliveryShipment& OutShipment) const;

	void CaptureSnapshot(FBotanicusDeliveryOrderSnapshot& OutSnapshot) const;
	void RestoreSnapshot(const FBotanicusDeliveryOrderSnapshot& Snapshot);
	void RestorePaperHolder(AController* Controller);
	void ReleasePaperHolder(AController* Controller);

private:
	friend class ABotanicusDeliveryDrone;
	bool BeginLoading(ABotanicusDeliveryPickupZone& Zone, FGuid& ShipmentId, TArray<FGuid>& OrderIds,
		TArray<ABotanicusPlaceableItemActor*>& Plants);
	bool CancelLoading(FGuid ShipmentId);
	bool MarkShipmentInTransit(FGuid ShipmentId);
	bool CompleteShipment(const ABotanicusDeliveryDrone& Drone);
	void RetryPickup(FName ZoneId);
	bool CollectValidOrderPlants(const FBotanicusDeliveryOrder& Order, const ABotanicusDeliveryPickupZone& Zone,
		TArray<ABotanicusPlaceableItemActor*>& Plants) const;
	ABotanicusGameState* Shop() const;
	double ServerNow() const;
	FBotanicusDeliveryOrder* FindOrder(FGuid Id);
	const FBotanicusDeliveryOrder* FindOrder(FGuid Id) const;
	EBotanicusDeliveryOrderResult CheckGeneration(bool bDevelopment, FGuid ExistingOrder = {}) const;
	bool DispatchCourier(FGuid OrderId, const ABotanicusDeliveryOrderFlightRoute& Route);
	bool IsArrivalDaylight() const;
	bool BuildOrder(FName TemplateId, const FBotanicusDeliveryOrderTemplate& Model, FBotanicusDeliveryOrder& Order) const;
	static bool IsTerminal(EBotanicusDeliveryOrderState State);
	static bool IsCarrierState(EBotanicusDeliveryOrderState State);
	static bool IsPreparing(EBotanicusDeliveryOrderState State);
	static bool IsComplete(const FBotanicusDeliveryOrder& Order);
	EBotanicusDeliveryDepositResult ResolveAssignment(FName ZoneId, FName PlantKey,
		EBotanicusOrderPackagingRequirement Packaging, int32& OrderIndex, int32& LineIndex) const;
	bool HasValidDeposit(const FBotanicusDeliveryDeposit& Entry, const ABotanicusDeliveryPickupZone& Zone) const;
	void SetDepositLocked(FBotanicusDeliveryDeposit& Entry, bool bLocked);
	const ABotanicusDeliveryPickupZone* FindPickupZone(FName ZoneId) const;
	void ChangeOrder(FBotanicusDeliveryOrder& Order, EBotanicusDeliveryOrderState State);
	void EndOrder(FBotanicusDeliveryOrder& Order, EBotanicusDeliveryOrderState State, int32 Reputation, bool bConsumePlants);
	void UpdateZone(FName ZoneId);
	void Maintain();
	bool ExpireOrders();
	void RestoreDisplayedPapers();
	void CapturePhysicalPapers(FBotanicusDeliveryOrderSnapshot& Snapshot) const;
	void RestorePhysicalPapers(const TArray<FBotanicusSavedDeliveryPaper>& SavedPapers);
	void RestoreCourier(const FBotanicusDeliveryOrderSnapshot& Snapshot);
	void ReleaseAbsentPapers();
	bool RestorePaper(const FBotanicusSavedDeliveryPaper& Saved, ABotanicusCharacter* Holder = nullptr);
	TArray<FBotanicusSavedDeliveryPaper> PendingHeldPapers;
	FTimerHandle AbsentPaperTimer;

	UFUNCTION()
	void OnRep_Data();
	void BroadcastServerChange();

	UPROPERTY(ReplicatedUsing=OnRep_Data)
	TArray<FBotanicusDeliveryOrder> Orders;

	UPROPERTY(ReplicatedUsing=OnRep_Data)
	TArray<FBotanicusDeliveryShipment> Shipments;

	UPROPERTY(ReplicatedUsing=OnRep_Data)
	TArray<FBotanicusDeliveryDeposit> Deposits;

	TMap<FGuid, TWeakObjectPtr<AActor>> Papers;
	TMap<FGuid, TWeakObjectPtr<AActor>> DepositActors;
	TWeakObjectPtr<ABotanicusDeliveryOrderPigeon> ActiveCourier;
	FGuid RestoredPendingOrder;
	double NextArrivalSeconds = 0.;
	bool bFeedbackQueued = false;
	FTimerHandle MaintenanceTimer;
};
