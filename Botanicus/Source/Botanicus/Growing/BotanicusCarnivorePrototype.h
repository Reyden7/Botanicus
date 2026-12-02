#pragma once

#include "CoreMinimal.h"
#include "Delivery/BotanicusPlaceableItemActor.h"
#include "BotanicusCarnivorePrototype.generated.h"

class UTextRenderComponent;
class APlayerStart;
struct FBotanicusItemDefinition;
struct FBotanicusHuntingDropSettings;

namespace BotanicusCarnivorePrototype
{
	FName MeatKey();
	bool IsValidationWorld(const UWorld* World);
	APlayerStart* FindValidationStart(UWorld& World);
	const FBotanicusItemDefinition* FindItem(const UWorld* World, FName ItemKey);
	bool IsValidationContainer(const AActor& Actor);
	void InitializeValidationContainers(UWorld& World);
}

/** Physical inventory item. The ordinary hotbar owns its pickup, placement and persistence. */
UCLASS()
class BOTANICUS_API ABotanicusMeatBlockout : public ABotanicusPlaceableItemActor
{
	GENERATED_BODY()

public:
	ABotanicusMeatBlockout();
	virtual void Tick(float DeltaSeconds) override;
	void StartHuntingFall(FVector SafeGround, FVector InitialVelocity, const FBotanicusHuntingDropSettings& Settings);
	bool IsHuntingFallPending() const { return bHuntingFall; }
	FTransform GetHuntingSaveTransform() const;

private:
	bool bHuntingFall = false;
	FVector PickupRecoveryLocation = FVector::ZeroVector;
	FVector RecoveryNavOrigin = FVector::ZeroVector;
};

/** Supplies for the editor test map. Does not persist or participate in the shop. */
UCLASS()
class BOTANICUS_API ABotanicusCarnivoreSupply : public ABotanicusInteractableActor
{
	GENERATED_BODY()

public:
	ABotanicusCarnivoreSupply();
	virtual void BeginPlay() override;
	virtual bool CanInteract_Implementation(AActor* Interactor) const override;
	virtual FBotanicusInteractionPrompt GetInteractionPrompt_Implementation(AActor* Interactor) const override;
	virtual void Interact_Implementation(AActor* Interactor) override;

protected:
	UPROPERTY(EditDefaultsOnly, Category="Validation")
	bool bDispenseSeeds = false;

	UPROPERTY(VisibleAnywhere, Category="Validation")
	TObjectPtr<UTextRenderComponent> Label;
	UPROPERTY(VisibleAnywhere, Category="Validation")
	TObjectPtr<UTextRenderComponent> BackLabel;
};
