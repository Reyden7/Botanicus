// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "BotanicusGameMode.generated.h"

class AController;
class APlayerController;
struct FBotanicusSavedWorldItem;
class UBotanicusWorldSaveGame;

/**
 * Server-authoritative game mode with automatic world persistence.
 */
UCLASS(abstract)
class ABotanicusGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ABotanicusGameMode();

	virtual void InitGame(
		const FString& MapName,
		const FString& Options,
		FString& ErrorMessage) override;
	virtual void BeginPlay() override;
	void ReturnBotanistBookFrom(AController* Controller);
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void PostLogin(APlayerController* NewPlayer) override;
	void TryGrantCarnivoreRifle(APlayerController* EligiblePlayer);
	virtual AActor* ChoosePlayerStart_Implementation(AController* Player) override;
	virtual APawn* SpawnDefaultPawnAtTransform_Implementation(AController* NewPlayer, const FTransform& SpawnTransform) override;
	virtual void RestartPlayer(AController* NewPlayer) override;
	bool ResetPlayerPosition(APlayerController& Player);
	virtual void Logout(AController* Exiting) override;

	/** Saves the current authoritative state immediately. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Exec, Category="Botanicus|Save")
	bool BotanicusSaveNow();

	/** Coalesces inventory mutations into one save on the next server tick. */
	void ScheduleInventoryAutosave();

	bool EnsureShopWell();
	bool IsCatalogDeliveryPending(FGuid OrderId) const;
	void FinishCatalogDelivery(FGuid OrderId, bool bDelivered);

	UFUNCTION(Exec)
	void SetTime(float Hour);

	UFUNCTION(Exec)
	void SetSuspicion(int32 Value);

	UFUNCTION(Exec)
	void SpawnIllegalCustomer();

	UFUNCTION(Exec)
	void SetIllegalPlantGrowth(float Percent);

	UFUNCTION(Exec)
	void FillIllegalPlanterWater();

private:
    friend class UBotanicusSalesShelfValidation;
	friend class ABotanicusDeliveryOrderManager;
	FString GetAutosaveSlotName() const;
	FString GetPlayerSaveKey(const AController* Controller);
	bool LoadAutosave();
	void SpawnStarterBucket();
	void InitializeSharedEconomy();
	void RestoreWorldState();
	int32 RestoreBotanistBook();
	static bool IsSavedBotanistBook(const FBotanicusSavedWorldItem& Item);
	bool HasSavedBotanistBookInInventory() const;
	void CapturePlayerInventory(const AController* Controller);
	void RestoreRestartedPlayer(AController* Controller, bool bRestorePosition);
	void RestorePlayerInventory(AController* Controller, bool bRestorePosition = true);
	void CapturePlayerEconomy(const AController* Controller);
	void RestorePlayerEconomy(AController* Controller);
	void EnsureStarterFixtures(AController* Controller);
	void FlushScheduledInventoryAutosave();
	void SaveBeforeWorldTeardown(UWorld* World);
	void MaintainBrokenFlowerPots();
	bool FindBrokenFlowerPotSpawnTransform(
		FTransform& OutTransform) const;

	UPROPERTY(Transient)
	TObjectPtr<UBotanicusWorldSaveGame> CurrentSaveGame;

	TMap<TWeakObjectPtr<AController>, int32> PIERemotePlayerSlots;
	int32 NextPIERemotePlayerSlot = 0;
	bool bAutosaveReady = false;
	bool bInventoryAutosaveScheduled = false;
	bool bSavedBeforeWorldTeardown = false;
	FDelegateHandle WorldTeardownHandle;

	UPROPERTY(EditDefaultsOnly, Category="Botanicus|Ambient Props",
		meta=(ClampMin="1", ClampMax="30"))
	int32 MinimumBrokenFlowerPots = 6;

	UPROPERTY(EditDefaultsOnly, Category="Botanicus|Ambient Props",
		meta=(ClampMin="10.0", Units="s"))
	float BrokenFlowerPotRespawnInterval = 75.0f;

	UPROPERTY(EditDefaultsOnly, Category="Botanicus|Ambient Props",
		meta=(ClampMin="500.0", Units="cm"))
	float BrokenFlowerPotSpawnRadius = 3000.0f;

	FTimerHandle BrokenFlowerPotSpawnTimer;
};



