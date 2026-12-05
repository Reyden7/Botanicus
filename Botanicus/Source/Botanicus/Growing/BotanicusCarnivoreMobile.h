#pragma once

#include "GameFramework/Character.h"
#include "Growing/BotanicusCarnivore.h"
#include "Interaction/BotanicusInteractable.h"
#include "BotanicusCarnivoreMobile.generated.h"

class ABotanicusCharacter;
class ABotanicusPlantPotActor;
class ABotanicusCarnivoreBlockout;

USTRUCT()
struct FBotanicusCarnivoreActivityState
{
	GENERATED_BODY()

	UPROPERTY() EBotanicusCarnivoreActivity Activity = EBotanicusCarnivoreActivity::Escaping;
	UPROPERTY() double StartedAt = 0.;
};

UCLASS(Blueprintable)
class BOTANICUS_API ABotanicusCarnivoreMobile : public ACharacter, public IBotanicusInteractable
{
	GENERATED_BODY()

public:
	ABotanicusCarnivoreMobile();
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual FBotanicusInteractionPrompt GetInteractionPrompt_Implementation(AActor* Interactor) const override;
	virtual bool CanInteract_Implementation(AActor* Interactor) const override;
	virtual void Interact_Implementation(AActor* Interactor) override {}

	void Initialize(ABotanicusPlantPotActor& Pot, int32 Slot, const FVector& Exit, bool bRestored);
	bool TryFeed(ABotanicusCharacter& Feeder);
	static bool FindGroundSpot(const AActor& Context, FVector Near, FVector& Spot, float Projection = 45.f);
	static bool FindExit(const AActor& Context, FVector Soil, FVector& Spot, const FVector* Prefer = nullptr);

	UFUNCTION(BlueprintPure, Category="Carnivore")
	EBotanicusCarnivoreActivity GetActivity() const { return Action.Activity; }

	UFUNCTION(BlueprintPure, Category="Carnivore")
	int32 GetOriginSlot() const { return OriginSlot; }

	UFUNCTION(BlueprintPure, Category="Carnivore")
	ABotanicusPlantPotActor* GetOriginPot() const { return OriginPot; }

	/** A point that can be validated on the ground during the next load. */
	FVector GetResumeLocation() const;
	EBotanicusCarnivoreActivity GetResumeActivity() const;

private:
	void SetActivity(EBotanicusCarnivoreActivity Activity);
	void Think(double Now, const FBotanicusCarnivoreAISettings& Profile);
	void TickAction(double Now, const FBotanicusCarnivoreAISettings& Profile);
	void UpdateLookAndMovement(float Dt);
	void UpdatePresentation();
	bool IsReachable(FVector Destination) const;
	bool IsValidTarget(const ABotanicusCharacter* Player, float Radius) const;
	bool CanLandBite(const ABotanicusCharacter& Player, float Range) const;
	bool RequestMove(FVector Goal, float Speed, float Acceptance);
	void StopNavigation();
	static double ServerSeconds(const AActor& Actor);

	UFUNCTION(NetMulticast, Reliable)
	void MulticastMeal(FVector_NetQuantize10 From);

	UPROPERTY(Replicated) TObjectPtr<ABotanicusPlantPotActor> OriginPot;
	UPROPERTY(Replicated) int32 OriginSlot = INDEX_NONE;
	UPROPERTY(Replicated) FBotanicusCarnivoreActivityState Action;
	UPROPERTY(Transient) TObjectPtr<ABotanicusCarnivoreBlockout> Visual;

	TWeakObjectPtr<ABotanicusCharacter> Target;
	TWeakObjectPtr<ABotanicusCharacter> DeferredTarget;
	FVector LastGoal = FVector::ZeroVector;
	FVector ProgressLocation = FVector::ZeroVector;
	FVector TransitionStart = FVector::ZeroVector;
	FVector TransitionEnd = FVector::ZeroVector;
	FVector ReturnApproach = FVector::ZeroVector;
	double NextThink = 0.;
	double NextAttack = 0.;
	double NextProgressCheck = 0.;
	double LastProgress = 0.;
	double ReconsiderTargetAt = 0.;
	double HomeRetryAt = 0.;
	double MealEndsAt = 0.;
	bool bMoveRequested = false;
	bool bResolvedBite = false;
	bool bHasApproach = false;
	bool bReturningHome = false;
};
