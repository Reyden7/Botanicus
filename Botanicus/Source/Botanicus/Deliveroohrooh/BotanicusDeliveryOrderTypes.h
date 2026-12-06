#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "BotanicusDeliveryOrderTypes.generated.h"

UENUM(BlueprintType)
enum class EBotanicusDeliveryOrderState : uint8
{
	Generated, Incoming, AwaitingPickup, Collected, Active, Preparing, ReadyForPickup, DroneIncoming,
	Loading, InTransit, Completed, Destroyed, Expired, Cancelled
};

UENUM(BlueprintType)
enum class EBotanicusDeliveryOrderResult : uint8
{
	Success, Disabled, NotAuthority, Locked, Night, CarrierBusy, AtCapacity, NoEligibleTemplate, SpawnUnavailable
};

UENUM(BlueprintType)
enum class EBotanicusOrderPackagingRequirement : uint8
{
	HarvestedOnly UMETA(DisplayName="Sans pot de vente"),
	SalePotRequired UMETA(DisplayName="Pot de vente obligatoire"),
};

UENUM(BlueprintType)
enum class EBotanicusDeliveryDepositResult : uint8
{
	Accepted, InvalidItem, Immature, EmptyPot, Escaped, NeedsSalePot, NeedsNoPot,
	NotRequested, QuantityReached, Occupied, Locked
};

USTRUCT(BlueprintType)
struct FBotanicusDeliveryPlantRequest
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, SaveGame, Category="Commande")
	FName PlantKey;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, SaveGame, Category="Commande", meta=(ClampMin="1"))
	int32 Quantity = 1;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, SaveGame, Category="Commande")
	EBotanicusOrderPackagingRequirement Packaging = EBotanicusOrderPackagingRequirement::HarvestedOnly;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, SaveGame, Category="Commande", meta=(Units="Percent"))
	int32 RequiredGrowthPercent = 100;
};

USTRUCT(BlueprintType)
struct FBotanicusDeliveryOrderTemplate : public FTableRowBase
{
	GENERATED_BODY()

	/** The DataTable row name is the persistent template identifier. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Commande")
	FText Customer;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Commande")
	TArray<FBotanicusDeliveryPlantRequest> Plants;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Commande", meta=(ClampMin="1"))
	int32 MinimumShopLevel = 1;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Commande", meta=(ClampMin="0"))
	float SelectionWeight = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Commande", meta=(ClampMin="1", Units="s"))
	float DurationSeconds = 600.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Récompenses", meta=(ClampMin="0"))
	int32 BonusCredits = 0;

	/** Reputation points are hundredths of one star. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Récompenses", meta=(ClampMin="0"))
	int32 SuccessReputationPoints = 5;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Récompenses", meta=(ClampMin="0"))
	int32 ExpiryReputationPoints = 10;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Commande")
	bool bEnabled = true;
};

USTRUCT(BlueprintType)
struct FBotanicusDeliveryOrderLine
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, SaveGame, Category="Commande")
	FName PlantKey;

	UPROPERTY(BlueprintReadOnly, SaveGame, Category="Commande")
	FText PlantName;

	UPROPERTY(BlueprintReadOnly, SaveGame, Category="Commande")
	int32 Required = 0;

	UPROPERTY(BlueprintReadOnly, SaveGame, Category="Commande")
	int32 Deposited = 0;

	UPROPERTY(BlueprintReadOnly, SaveGame, Category="Commande")
	int32 UnitSaleValue = 0;
	UPROPERTY(BlueprintReadOnly, SaveGame, Category="Commande")
	EBotanicusOrderPackagingRequirement Packaging = EBotanicusOrderPackagingRequirement::HarvestedOnly;
};

USTRUCT(BlueprintType)
struct FBotanicusDeliveryOrder
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, SaveGame, Category="Commande")
	FGuid Id;

	UPROPERTY(BlueprintReadOnly, SaveGame, Category="Commande")
	FName TemplateId;

	UPROPERTY(BlueprintReadOnly, SaveGame, Category="Commande")
	FText Customer;

	UPROPERTY(BlueprintReadOnly, SaveGame, Category="Commande")
	EBotanicusDeliveryOrderState State = EBotanicusDeliveryOrderState::Generated;

	UPROPERTY(BlueprintReadOnly, SaveGame, Category="Commande")
	TArray<FBotanicusDeliveryOrderLine> Lines;

	UPROPERTY(BlueprintReadOnly, SaveGame, Category="Commande")
	int32 PlantValueCredits = 0;

	UPROPERTY(BlueprintReadOnly, SaveGame, Category="Commande")
	int32 BonusCredits = 0;

	UPROPERTY(BlueprintReadOnly, SaveGame, Category="Commande")
	int32 TotalCredits = 0;

	UPROPERTY(BlueprintReadOnly, SaveGame, Category="Commande")
	int32 SuccessReputationPoints = 0;

	UPROPERTY(BlueprintReadOnly, SaveGame, Category="Commande")
	int32 ExpiryReputationPoints = 0;

	UPROPERTY(BlueprintReadOnly, SaveGame, Category="Commande")
	float DurationSeconds = 0.f;

	/** Shared game-world timestamp. Assign only on collecting the paper. */
	UPROPERTY(BlueprintReadOnly, Category="Commande")
	double DeadlineServerSeconds = 0.;

	UPROPERTY(BlueprintReadOnly, Category="Commande")
	double LockedRemainingSeconds = 0.;

	UPROPERTY(BlueprintReadOnly, SaveGame, Category="Commande")
	FGuid CarrierId;

	UPROPERTY(BlueprintReadOnly, SaveGame, Category="Commande")
	FGuid PaperId;

	UPROPERTY(BlueprintReadOnly, SaveGame, Category="Commande")
	int32 BoardSlot = INDEX_NONE;
	UPROPERTY(BlueprintReadOnly, SaveGame, Category="Commande")
	FName BoardId;

	UPROPERTY(BlueprintReadOnly, SaveGame, Category="Commande")
	FName ZoneId;

	UPROPERTY(BlueprintReadOnly, SaveGame, Category="Commande")
	FGuid ShipmentId;
};

USTRUCT(BlueprintType)
struct FBotanicusDeliveryDeposit
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, SaveGame, Category="Commande")
	FGuid PlantId;

	UPROPERTY(BlueprintReadOnly, SaveGame, Category="Commande")
	FGuid OrderId;

	UPROPERTY(BlueprintReadOnly, SaveGame, Category="Commande")
	FName PlantKey;

	UPROPERTY(BlueprintReadOnly, SaveGame, Category="Commande")
	bool bLocked = false;
	UPROPERTY(BlueprintReadOnly, SaveGame, Category="Commande")
	int32 LineIndex = INDEX_NONE;
	UPROPERTY(BlueprintReadOnly, SaveGame, Category="Commande")
	EBotanicusOrderPackagingRequirement Packaging = EBotanicusOrderPackagingRequirement::HarvestedOnly;
	UPROPERTY(BlueprintReadOnly, SaveGame, Category="Commande")
	FGuid PotId;
	UPROPERTY(BlueprintReadOnly, SaveGame, Category="Commande")
	int32 Slot = INDEX_NONE;
};

USTRUCT(BlueprintType)
struct FBotanicusDeliveryShipment
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, SaveGame, Category="Commande")
	FName ZoneId;

	UPROPERTY(BlueprintReadOnly, SaveGame, Category="Commande")
	FGuid Id;

	UPROPERTY(BlueprintReadOnly, SaveGame, Category="Commande")
	TArray<FGuid> OrderIds;

	UPROPERTY(BlueprintReadOnly, Category="Commande")
	double PickupServerSeconds = 0.;
};

USTRUCT()
struct FBotanicusDeliveryOrderSaveEntry
{
	GENERATED_BODY()

	UPROPERTY(SaveGame)
	FBotanicusDeliveryOrder Order;

	UPROPERTY(SaveGame)
	double RemainingSeconds = 0.;
};

USTRUCT()
struct FBotanicusScheduledDeliveryPickup
{
	GENERATED_BODY()

	UPROPERTY(SaveGame) FName ZoneId;
	UPROPERTY(SaveGame) double RemainingSeconds = 0.;
};

USTRUCT()
struct FBotanicusSavedDeliveryPaper
{
	GENERATED_BODY()

	UPROPERTY(SaveGame) FGuid OrderId;
	UPROPERTY(SaveGame) FTransform WorldTransform = FTransform::Identity;
	UPROPERTY(SaveGame) FString HolderKey;
	UPROPERTY(SaveGame) bool bUnrolled = false;
};

USTRUCT()
struct FBotanicusDeliveryOrderSnapshot
{
	GENERATED_BODY()

	UPROPERTY(SaveGame)
	TArray<FBotanicusDeliveryOrderSaveEntry> Orders;

	UPROPERTY(SaveGame)
	TArray<FBotanicusDeliveryDeposit> Deposits;

	UPROPERTY(SaveGame)
	TArray<FBotanicusScheduledDeliveryPickup> PendingPickups;

	UPROPERTY(SaveGame) TArray<FBotanicusSavedDeliveryPaper> UnmountedPapers;
	UPROPERTY(SaveGame) FGuid DepartingCourierOrder;
	UPROPERTY(SaveGame) FTransform DepartingCourierTransform = FTransform::Identity;
};
