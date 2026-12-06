#pragma once

#include "Growing/BotanicusPlantPotActor.h"
#include "BotanicusCommercialCarnivore.generated.h"

/** A planted carnivore anchored in a sale container. The container owns all persistent stock. */
UCLASS(NotBlueprintable, NotPlaceable)
class ABotanicusCommercialCarnivore : public ABotanicusPlantPotActor
{
	GENERATED_BODY()

public:
	ABotanicusCommercialCarnivore();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
	virtual FVector GetSoilSurfaceForSlot(int32 Slot) const override { return GetActorLocation(); }
	virtual void BeginPrimaryUse(AActor* Interactor) override;
	virtual void EndPrimaryUse(AActor* Interactor) override {}
	virtual bool ResolveHarvestTool(const AActor*, FName&, int32&) const override { return false; }
	virtual bool CanInteract_Implementation(AActor*) const override { return false; }

	static ABotanicusCommercialCarnivore* ForContainer(const AActor* Container);
	static void Sync(AActor& Container, TObjectPtr<ABotanicusCommercialCarnivore>& Plant,
		const FBotanicusPlantDefinition* Species, const FBotanicusCarnivoreState& SeedState,
		const FVector& Soil, bool bCheckedOut);
	static void Remove(TObjectPtr<ABotanicusCommercialCarnivore>& Plant);
	void SetInPlayerTransport(bool bCarried, bool bFreezeSatietyOnResume = false);

private:
	virtual void RefreshVisuals() override;
	void SetCheckedOut(bool bTaken);

	UPROPERTY(ReplicatedUsing=OnRep_CheckedOut)
	bool bCheckedOut = false;
	UFUNCTION()
	void OnRep_CheckedOut();

	bool bPlayerTransport = false;
};
