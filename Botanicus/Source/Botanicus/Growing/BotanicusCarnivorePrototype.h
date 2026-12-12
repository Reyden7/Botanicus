#pragma once

#include "CoreMinimal.h"
#include "Delivery/BotanicusPlaceableItemActor.h"
#include "BotanicusCarnivorePrototype.generated.h"

class UTextRenderComponent;
class APlayerStart;
class UStaticMesh;
class UMaterialInterface;
struct FBotanicusItemDefinition;
struct FBotanicusHuntingDropSettings;

namespace BotanicusCarnivorePrototype
{
	FName MeatKey();
	void ApplySeedPacketAppearance(FBotanicusItemDefinition& Seeds);
	bool IsValidationWorld(const UWorld* World);
	APlayerStart* FindValidationStart(UWorld& World);
	const FBotanicusItemDefinition* FindItem(const UWorld* World, FName ItemKey);
}

/** Physical inventory item. The ordinary hotbar owns its pickup, placement and persistence. */
UCLASS()
class BOTANICUS_API ABotanicusMeatBlockout : public ABotanicusPlaceableItemActor
{
	GENERATED_BODY()

public:
	ABotanicusMeatBlockout();
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void EquipForRobot(ABotanicusCharacter* Carrier, EBotanicusHeldItemSource Source,
		const FBotanicusHeldItemSettings& Catalogue = {}) override;
	void ApplyFeedingAppearance(UStaticMeshComponent& Visual) const;

protected:
	virtual void ApplyItemDefinition() override;
	UPROPERTY(EditDefaultsOnly, Category="Roasted Pigeon")
	TObjectPtr<UStaticMesh> RoastedMesh;
	UPROPERTY(EditDefaultsOnly, Category="Roasted Pigeon")
	TObjectPtr<UMaterialInterface> RoastedMaterial;
	UPROPERTY(EditDefaultsOnly, Category="Roasted Pigeon")
	FTransform WorldAppearance = FTransform(FQuat::Identity, FVector::ZeroVector, FVector(.045));
	UPROPERTY(EditDefaultsOnly, Category="Roasted Pigeon")
	FTransform HeldAppearance = FTransform(FRotator(0., 90., 5.), FVector::ZeroVector, FVector(.045));
	UPROPERTY(EditDefaultsOnly, Category="Roasted Pigeon")
	FTransform FeedingAppearance = FTransform(FRotator(0., 90., -15.), FVector::ZeroVector, FVector(.037));

public:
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
