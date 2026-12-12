#pragma once

#include "CoreMinimal.h"
#include "BotanicusCarnivore.generated.h"

UENUM(BlueprintType)
enum class EBotanicusCarnivoreBehavior : uint8
{
	Satisfied, Calm, Hungry, Aggressive, Escaped
};

UENUM(BlueprintType)
enum class EBotanicusCarnivoreVisualEvent : uint8
{
	Calm, Hungry, Aggressive, Fed, Chew, Escaped, ReturnedToCalm
};

UENUM(BlueprintType)
enum class EBotanicusCarnivoreActivity : uint8
{
	Potted, Escaping, Searching, Chasing, Attacking, Feeding, Returning, EnteringPot
};

USTRUCT(BlueprintType)
struct BOTANICUS_API FBotanicusCarnivoreAISettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category="Escape", meta=(ClampMin="0.05", Units="s"))
	float EscapeAnimationDuration = .65f;
	UPROPERTY(EditAnywhere, Category="Escape", meta=(ClampMin="1", Units="cm"))
	float EscapeClearance = 4.f;
	UPROPERTY(EditAnywhere, Category="Escape", meta=(ClampMin="100", Units="cm"))
	float EscapeSearchRadius = 260.f;
	UPROPERTY(EditAnywhere, Category="Escape", meta=(ClampMin="20", Units="cm/s"))
	float EscapeDropSpeed = 300.f;
	UPROPERTY(EditAnywhere, Category="Escape", meta=(ClampMin="30", Units="cm"))
	float MaximumEscapeDropHeight = 340.f;
	UPROPERTY(EditAnywhere, Category="Escape", meta=(ClampMin="0.5", Units="s"))
	float EscapeRetryInterval = 1.5f;
	UPROPERTY(EditAnywhere, Category="Navigation", meta=(ClampMin="100", Units="cm"))
	float DetectionRadius = 1500.f;
	UPROPERTY(EditAnywhere, Category="Navigation", meta=(ClampMin="10", Units="cm/s"))
	float SearchMovementSpeed = 180.f;
	UPROPERTY(EditAnywhere, Category="Navigation", meta=(ClampMin="10", Units="cm/s"))
	float ChaseMovementSpeed = 300.f;
	UPROPERTY(EditAnywhere, Category="Navigation", meta=(ClampMin="150", Units="cm"))
	float MaxChaseDistance = 2500.f;
	UPROPERTY(EditAnywhere, Category="Navigation", meta=(ClampMin="0.2", Units="s"))
	float TargetRefreshInterval = .55f;
	UPROPERTY(EditAnywhere, Category="Navigation", meta=(ClampMin="1", Units="s"))
	float NavigationStuckTimeout = 5.f;
	UPROPERTY(EditAnywhere, Category="Attack", meta=(ClampMin="40", Units="cm"))
	float AttackRange = 100.f;
	UPROPERTY(EditAnywhere, Category="Attack", meta=(ClampMin="0.05", Units="s"))
	float AttackWindupDuration = .25f;
	UPROPERTY(EditAnywhere, Category="Attack", meta=(ClampMin="0.05", Units="s"))
	float AttackDuration = .15f;
	UPROPERTY(EditAnywhere, Category="Attack", meta=(ClampMin="0.4", Units="s"))
	float AttackCooldown = 2.5f;
	UPROPERTY(EditAnywhere, Category="Attack", meta=(ClampMin="0", ClampMax="100", Units="cm"))
	float AttackKnockbackDistance = 50.f;
	UPROPERTY(EditAnywhere, Category="Attack", meta=(ClampMin="0", ClampMax="0.35", Units="s"))
	float AttackInterruptionDuration = .35f;
	UPROPERTY(EditAnywhere, Category="Return", meta=(ClampMin="0", ClampMax="1"))
	float ReturnToPotSatietyThreshold = .60f;
	UPROPERTY(EditAnywhere, Category="Return", meta=(ClampMin="10", Units="cm/s"))
	float ReturnMovementSpeed = 200.f;
	UPROPERTY(EditAnywhere, Category="Return", meta=(ClampMin="0.05", Units="s"))
	float ReturnAnimationDuration = .65f;
	UPROPERTY(EditAnywhere, Category="Return", meta=(ClampMin="20", Units="cm/s"))
	float ReturnClimbSpeed = 230.f;
};

USTRUCT(BlueprintType)
struct BOTANICUS_API FBotanicusCarnivoreSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Satiety", meta=(ClampMin="0.01"))
	float MaxSatiety = 100.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Satiety", meta=(ClampMin="0"))
	float InitialSatiety = 100.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Satiety", meta=(ClampMin="0"))
	float SatietyDrainPerGameHour = 5.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Satiety", meta=(ClampMin="0"))
	float FoodValueMultiplier = 1.f;
	/** Satiety restored per unit of an accepted food, before FoodValueMultiplier. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Satiety")
	TMap<FName, float> AcceptedFoods;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Growth", meta=(ClampMin="0", ClampMax="1"))
	float FeedingStartsAtGrowth = .30f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Growth", meta=(ClampMin="0", ClampMax="1"))
	float MinimumSatietyForGrowth = .25f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Growth", meta=(ClampMin="0", ClampMax="1"))
	float HungryGrowthMultiplier = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Growth", meta=(ClampMin="0"))
	float JuvenileDrainMultiplier = .6f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Growth")
	bool bDrainAfterMaturity = true;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Growth", meta=(ClampMin="0"))
	float MatureDrainMultiplier = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Commerce", meta=(ClampMin="0", ClampMax="1"))
	float MinimumHarvestSatiety = .40f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Commerce")
	bool bPauseSatietyInInventory = true;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Behavior", meta=(ClampMin="0", ClampMax="1"))
	float SatisfiedThreshold = .75f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Behavior", meta=(ClampMin="0", ClampMax="1"))
	float HungryThreshold = .40f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Behavior", meta=(ClampMin="0", ClampMax="1"))
	float AggressiveThreshold = .15f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Behavior")
	bool bCanEscape = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Behavior", meta=(ClampMin="0", ClampMax="1"))
	float EscapeThreshold = 0.f;
	/** Continuous time at or below EscapeThreshold, measured in game hours. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Behavior", meta=(ClampMin="0"))
	float EscapeGracePeriod = 2.f;
};

USTRUCT(BlueprintType)
struct BOTANICUS_API FBotanicusCarnivoreState
{
	GENERATED_BODY()

	/** A negative sentinel marks a normal plant or a legacy save without nutrition data. */
	UPROPERTY(BlueprintReadOnly, Category="Satiety")
	float Satiety = -1.f;
	UPROPERTY(BlueprintReadOnly, Category="Satiety")
	float EscapeHours = 0.f;
	UPROPERTY(BlueprintReadOnly, Category="Satiety")
	bool bFeedingActive = false;
	UPROPERTY(BlueprintReadOnly, Category="Satiety")
	EBotanicusCarnivoreBehavior Behavior = EBotanicusCarnivoreBehavior::Calm;
	UPROPERTY(Transient)
	uint16 FeedRevision = 0;

	UPROPERTY(BlueprintReadOnly, Category="Carnivorous")
	FGuid PlantId;
	UPROPERTY(BlueprintReadOnly, Category="Carnivorous")
	bool bOutside = false;
	// Saved in the owning slot. The Character replicates its own movement.
	UPROPERTY(NotReplicated)
	FVector SavedMobileLocation = FVector::ZeroVector;
	UPROPERTY(NotReplicated)
	EBotanicusCarnivoreActivity SavedActivity = EBotanicusCarnivoreActivity::Potted;

	/** Persistent timestamp for the optional carried drain. Outside plants never enter inventory. */
	UPROPERTY()
	double TransportStartMinute = -1.;
	UPROPERTY(Transient)
	float MealEndTime = 0.f;

	bool IsSet() const { return Satiety >= 0.f; }
	bool IsCalmAndRooted(float WorldTime) const;
	bool CanHarvest(const FBotanicusCarnivoreSettings& Settings, float Growth, float WorldTime) const;
	FBotanicusCarnivoreState ForTransport(double GameMinutes) const;
	void ResumeTransport(const FBotanicusCarnivoreSettings& Settings, float Growth, const UWorld* World);
	static double ReadGameMinutes(const UWorld* World);
	static double ReadTransportMinute(const UWorld* World);
	float GetRatio(const FBotanicusCarnivoreSettings& Settings) const;
	float GrowthMultiplier(const FBotanicusCarnivoreSettings& Settings) const;
	void Restore(const FBotanicusCarnivoreSettings& Settings, float Growth, double GameMinutes);
	bool Advance(const FBotanicusCarnivoreSettings& Settings, float Growth, double GameMinutes, bool bFlush = false);
	bool TryFeed(const FBotanicusCarnivoreSettings& Settings, FName FoodItemId, float Amount, bool bCanCancelEscape = false);
	bool operator==(const FBotanicusCarnivoreState& Other) const
	{
		return Satiety == Other.Satiety && EscapeHours == Other.EscapeHours &&
			bFeedingActive == Other.bFeedingActive && Behavior == Other.Behavior &&
			PlantId == Other.PlantId && bOutside == Other.bOutside &&
			TransportStartMinute == Other.TransportStartMinute && MealEndTime == Other.MealEndTime;
	}

private:
	void UpdateBehavior(const FBotanicusCarnivoreSettings& Settings);
	double LastGameMinute = -1.;
};
