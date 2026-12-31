// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Delivery/BotanicusParcelPackaging.h"
#include "Gardening/BotanicusGardeningTypes.h"
#include "GameFramework/SaveGame.h"
#include "Deliveroohrooh/BotanicusDeliveryOrderTypes.h"
#include "Growing/BotanicusPlantCatalog.h"
#include "QuickBar/BotanicusQuickBarComponent.h"
#include "Progression/BotanicusVendorProgression.h"
#include "Hunting/BotanicusPigeon.h"
#include "Sales/Checkout/BotanicusCheckoutTypes.h"
#include "Sales/BotanicusSalesShelfTypes.h"
#include "IllegalTrade/BotanicusIllegalPreparationTableActor.h"
#include "BotanicusWorldSaveGame.generated.h"

USTRUCT()
struct BOTANICUS_API FBotanicusSavedBuildingActor
{
	GENERATED_BODY()

	UPROPERTY()
	FName ActorName = NAME_None;

	UPROPERTY()
	FSoftClassPath ActorClass;

	UPROPERTY()
	FTransform Transform = FTransform::Identity;

	UPROPERTY()
	bool bRuntimeSpawned = false;

	UPROPERTY()
	int32 ElementalGreenhouseLevel = 1;

	/** Unified greenhouse state introduced in save version 27. */
	UPROPERTY()
	int32 GreenhouseLevel = 1;

	UPROPERTY()
	float GreenhouseTemperatureCelsius = 20.0f;

	UPROPERTY()
	float GreenhouseAirHumidityPercent = 50.0f;

	UPROPERTY()
	float GreenhouseLuminosityPercent = 50.0f;

};

USTRUCT()
struct BOTANICUS_API FBotanicusSavedPlayerInventory
{
	GENERATED_BODY()

	UPROPERTY()
	FString PlayerKey;

	UPROPERTY()
	TArray<FBotanicusQuickBarSlot> Slots;

	UPROPERTY()
	int32 SelectedSlotIndex = 0;

	UPROPERTY()
	bool bHasPawnTransform = false;

	UPROPERTY()
	FTransform PawnTransform = FTransform::Identity;

	UPROPERTY()
	FName CarriedTransplantPlantKey = NAME_None;

	UPROPERTY()
	FName CarriedTransplantItemKey = NAME_None;

	UPROPERTY()
	float CarriedTransplantGrowth = 0.0f;

	UPROPERTY()
	float CarriedTransplantVisualSize = 0.0f;

	UPROPERTY()
	float CarriedTransplantCare = 0.0f;

	UPROPERTY()
	int32 CarriedTransplantWateringCount = 0;

	UPROPERTY()
	bool bCarriedTransplantElementalDead = false;

	UPROPERTY()
	FBotanicusCarnivoreState CarriedTransplantCarnivore;

	UPROPERTY()
	FBotanicusPlantDiseaseState CarriedTransplantDisease;
};

USTRUCT()
struct BOTANICUS_API FBotanicusSavedPendingOrder
{
	GENERATED_BODY()

	UPROPERTY()
	FGuid OrderId;

	UPROPERTY()
	FName ItemKey = NAME_None;

	UPROPERTY()
	int32 Quantity = 1;

	UPROPERTY()
	int32 ChargedPrice = 0;

	/** Duration still to wait when the save was captured. */
	UPROPERTY()
	float RemainingDeliverySeconds = 0.1f;

	UPROPERTY()
	uint8 DeliveryTier = 0;
};

USTRUCT()
struct BOTANICUS_API FBotanicusSavedPlayerEconomy
{
	GENERATED_BODY()

	UPROPERTY()
	FString PlayerKey;

	UPROPERTY()
	int32 AvailableFunds = 0;

	UPROPERTY()
	int32 BuildingProgressionLevel = 1;

	UPROPERTY()
	TArray<FBotanicusSavedPendingOrder> PendingOrders;
};

USTRUCT()
struct BOTANICUS_API FBotanicusSavedPath
{
	GENERATED_BODY()

	UPROPERTY()
	TArray<FVector_NetQuantize10> Points;

	UPROPERTY()
	TArray<FVector_NetQuantize10> JunctionPoints;

	UPROPERTY()
	uint8 PathType = 0;
};

USTRUCT()
struct BOTANICUS_API FBotanicusSavedVisitorZone
{
	GENERATED_BODY()

	UPROPERTY()
	FTransform Transform = FTransform::Identity;

	UPROPERTY()
	uint8 ZoneType = 1;

	UPROPERTY()
	FVector BoxExtent = FVector(500.0f, 400.0f, 8.0f);
};

USTRUCT()
struct BOTANICUS_API FBotanicusSavedRefundZone
{
	GENERATED_BODY()

	UPROPERTY()
	FTransform Transform = FTransform::Identity;

	UPROPERTY()
	FVector BoxExtent = FVector(220.0f, 150.0f, 6.0f);
};

USTRUCT()
struct BOTANICUS_API FBotanicusSavedWorldItem
{
	GENERATED_BODY()

	UPROPERTY() int32 PotStackSupportIndex = INDEX_NONE;

	UPROPERTY() FGuid BotanistBookInstanceId;
	UPROPERTY() FGuid DeliveryObjectId;
	UPROPERTY() FName DeliveryPlatform;
	UPROPERTY() int32 DeliverySlot = INDEX_NONE;
	UPROPERTY() FBotanicusCarnivoreState LooseCarnivore;
    UPROPERTY() FBotanicusGardeningSave GardeningRobot;
    UPROPERTY() TArray<FBotanicusSavedSalesShelfSlot> SalesShelfSlots;
    UPROPERTY() FGuid DisplayedPotInstanceId;

	UPROPERTY()
	FSoftClassPath ActorClass;

	UPROPERTY()
	FTransform Transform = FTransform::Identity;

	UPROPERTY()
	FName ItemKey = NAME_None;
    UPROPERTY() FGuid SaleLotId;
	UPROPERTY()
	int32 Quantity = 1;

	UPROPERTY()
	uint16 ParcelCutCoverageMask = 0;

	UPROPERTY()
	bool bParcelOpened = false;

	UPROPERTY()
	FBotanicusParcelPackaging ParcelPackaging;

	UPROPERTY()
	bool bPlantPotHasSoil = false;
    UPROPERTY() TArray<float> SoilFillLevels;

	UPROPERTY()
	FName PlantKey = NAME_None;

	UPROPERTY()
	float PlantWaterLevel = 0.0f;

	UPROPERTY()
	float PlantGrowthProgress = 0.0f;

	UPROPERTY()
	float PlantVisualSize = 0.0f;

	UPROPERTY()
	float PlantCareScore = 0.0f;

	UPROPERTY()
	int32 PlantWateringCount = 0;

	UPROPERTY()
	bool bPlantElementalDead = false;

	UPROPERTY()
	int32 MultiPlanterSoilUnits = 0;

	UPROPERTY()
	TArray<FName> MultiPlanterPlantKeys;

    UPROPERTY() TArray<FVector> PlanterPlantPlacementVariations;

	UPROPERTY()
	TArray<float> MultiPlanterWaterLevels;

	UPROPERTY()
	TArray<float> MultiPlanterGrowthProgress;

	UPROPERTY()
	TArray<float> MultiPlanterPlantVisualSizes;

	UPROPERTY()
	TArray<float> MultiPlanterCareScores;

	UPROPERTY()
	TArray<int32> MultiPlanterWateringCounts;

	UPROPERTY()
	TArray<bool> MultiPlanterElementalDead;

	UPROPERTY()
	TArray<FBotanicusPlantDiseaseState> MultiPlanterDiseaseStates;

	UPROPERTY()
	FBotanicusPlantDiseaseState PlantDiseaseState;

	UPROPERTY()
	TArray<FBotanicusCarnivoreState> MultiPlanterCarnivores;

	UPROPERTY()
	FBotanicusCarnivoreState PlantCarnivore;

	UPROPERTY()
	FName DisplayedPlantItemKey = NAME_None;

	UPROPERTY()
	FName DisplayedSoilItemKey = NAME_None;

	UPROPERTY()
	FName DisplayedPotItemKey = TEXT("SalePot");

	UPROPERTY()
	float WateringCanWaterLevel = 1.0f;

	UPROPERTY() FGuid WellBucketId;
	UPROPERTY() float WellBucketWaterLevel = 0.f;

	UPROPERTY() float ReserveStoredWater = 4.f;
	UPROPERTY() bool bReserveLakeHose = false;
	UPROPERTY() FVector ReserveHoseEnd = FVector::ZeroVector;
	UPROPERTY() TArray<FVector> ReserveHoseRoute;

	UPROPERTY()
	FName SalePotSoilItemKey = NAME_None;

	UPROPERTY()
	FName SalePotPlantItemKey = NAME_None;

	UPROPERTY()
	FBotanicusCarnivoreState SaleCarnivore;

	UPROPERTY()
	int32 PreparationWorkbenchLevel = 1;

	UPROPERTY()
	FBotanicusIllegalPreparationState IllegalPreparation;

	/** Climate furniture state introduced in save version 28. */
	UPROPERTY()
	bool bClimateDeviceEnabled = true;

	UPROPERTY()
	float ClimateDeviceInfluenceRadius = 500.0f;

	UPROPERTY()
	float ClimateDeviceMaximumEffectStrength = 0.0f;

	UPROPERTY()
	float ClimateDevicePowerLevel = 1.0f;

	UPROPERTY()
	int32 IllegalPlanterLevel = 1;

	UPROPERTY()
	int32 IllegalPlanterSoilUnits = 0;

	UPROPERTY()
	float IllegalPlanterWaterAmount = 0.0f;

	UPROPERTY()
	TArray<float> IllegalPlanterSlotWaterAmounts;

	UPROPERTY()
	TArray<FName> IllegalPlanterPlantIds;

	UPROPERTY()
	TArray<float> IllegalPlanterGrowthProgress;
};

/** Server-owned persistent state for one Botanicus map. */
UCLASS()
class BOTANICUS_API UBotanicusWorldSaveGame : public USaveGame
{
	GENERATED_BODY()

public:
	UPROPERTY()
	int32 SaveVersion = 39;

    UPROPERTY() bool bElectricWhipUnlocked=false;
	UPROPERTY() bool bGrantedCarnivoreRifle = false;

	UPROPERTY()
	FString MapName;

	/** Nursery-wide wallet introduced in save version 10. */
	UPROPERTY()
	int32 SharedFunds = -1;

	UPROPERTY()
	int32 MainShopLevel = 1;

	UPROPERTY()
	FBotanicusVendorProgression VendorProgression;

	UPROPERTY()
	bool bMainShopOpen = false;

	UPROPERTY()
	int32 CurrentDayNumber = 1;

	UPROPERTY()
	bool bShopDayActive = false;

	UPROPERTY()
	int32 DailyPlantsSold = 0;

	UPROPERTY()
	int32 DailyRevenue = 0;

	UPROPERTY()
	int32 DailySatisfactionTotal = 0;

	UPROPERTY()
	int32 DailyReviewCount = 0;

	UPROPERTY()
	int32 DayStartReputation = 300;

	UPROPERTY()
	float DayTimeMinutes = 420.0f;

	UPROPERTY()
	int32 Suspicion = 0;

	UPROPERTY()
	int32 TotalPlantsSold = 0;

	UPROPERTY()
	int32 TotalCatalogOrders = 0;

	UPROPERTY()
	int32 ShopReputationPoints = 300;

	UPROPERTY()
	int32 LastVisitorSatisfaction = 60;

	UPROPERTY()
	int32 TotalVisitorReviews = 0;

	UPROPERTY()
	FName TrendColorTag = NAME_None;

	UPROPERTY()
	FName TrendTypeTag = NAME_None;

	UPROPERTY()
	FName TrendQualityTag = NAME_None;

	UPROPERTY()
	float TrendRemainingSeconds = 600.0f;

	UPROPERTY()
	TArray<FName> DiscoveredDiseaseKeys;

	UPROPERTY()
	TArray<FBotanicusSavedBuildingActor> BuildingActors;

	// Legacy construction records remain serialized for old save slots.
	// Runtime loading ignores their transforms and uses the level's actors.
	UPROPERTY()
	TArray<FName> RemovedBuildingActorNames;

	UPROPERTY()
	TArray<FTransform> CommunicationDoors;

	UPROPERTY()
	TArray<FBotanicusSavedPlayerInventory> PlayerInventories;

	UPROPERTY()
	TArray<FBotanicusSavedPlayerEconomy> PlayerEconomies;

	UPROPERTY()
	TArray<FBotanicusSavedPath> Paths;

	UPROPERTY()
	TArray<FBotanicusSavedVisitorZone> VisitorZones;

	UPROPERTY()
	TArray<FBotanicusSavedRefundZone> RefundZones;

	UPROPERTY()
	bool bHasDeliveryZone = false;

	UPROPERTY()
	FTransform DeliveryZoneTransform = FTransform::Identity;

	UPROPERTY()
	TArray<FBotanicusSavedWorldItem> WorldItems;

	UPROPERTY()
	TArray<FBotanicusSavedHuntedPigeon> HuntedPigeons;

	/** Logical Deliveroohrooh data only. Physical rebinding is a subsequent stage. */
	UPROPERTY(SaveGame)
	FBotanicusDeliveryOrderSnapshot DeliveryOrderSnapshot;
    UPROPERTY() TArray<FBotanicusSavedCashRegister> CashRegisters;
};
