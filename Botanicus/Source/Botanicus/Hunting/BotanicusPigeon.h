#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BotanicusPigeon.generated.h"

struct FBotanicusPigeonHitPart;
class USphereComponent;
class UAudioComponent;
class UStaticMeshComponent;
class ABotanicusPigeonManager;
class ABotanicusMeatBlockout;
class UNiagaraSystem;
class USoundBase;
class USoundAttenuation;

UENUM(BlueprintType)
enum class EBotanicusPigeonState : uint8
{
	Flying, Gliding, Grounded, Hit, Despawning, Falling, Landed, Transforming,
	Landing, TakingOff, Stunned
};

USTRUCT()
struct FBotanicusSavedHuntedPigeon
{
	GENERATED_BODY()

	UPROPERTY() FSoftClassPath ActorClass;
	UPROPERTY() FTransform Transform = FTransform::Identity;
	UPROPERTY() EBotanicusPigeonState State = EBotanicusPigeonState::Falling;
	UPROPERTY() FVector FallVelocity = FVector::ZeroVector;
	UPROPERTY() FVector GroundPoint = FVector::ZeroVector;
	UPROPERTY() double FallLimitZ = 0.;
	UPROPERTY() float FallElapsed = 0.f;
	UPROPERTY() float SecondsRemaining = 0.f;
	UPROPERTY() int32 MeatUnits = 1;
};

USTRUCT(BlueprintType)
struct FBotanicusHuntingDropSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category="Meat", meta=(ClampMin="1", ClampMax="20"))
	int32 MeatUnitsPerPigeon = 1;

	UPROPERTY(EditAnywhere, Category="Meat", meta=(ClampMin="0", ClampMax="1"))
	float Restitution = .24f;

	UPROPERTY(EditAnywhere, Category="Meat", meta=(ClampMin="0"))
	float LinearDamping = .28f;
};

struct FBotanicusPigeonRoute
{
	FVector Center = FVector::ZeroVector;
	FVector Direction = FVector::ForwardVector;
	float Radius = 0.f;
	float Speed = 0.f;
	float Phase = 0.f;
	float AltitudeVariation = 0.f;
	bool bCrossing = false;

	bool PlaceOutsideShop(const FTransform& Frame, const FVector2D& HalfExtent, float Range, int32 Side);
	FVector PointAt(double FlightTime) const;
};

UCLASS()
class BOTANICUS_API ABotanicusPigeon : public AActor
{
	GENERATED_BODY()

public:
	ABotanicusPigeon();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	void SetFlight(ABotanicusPigeonManager& Manager, const FBotanicusPigeonRoute& NewRoute);
	bool IsHuntingTarget() const;
	bool TryLandInTrap(const FVector& TrapGround);
	bool TryStartHuntingFall(const FVector& StoneVelocity);
	bool CaptureHuntingState(FBotanicusSavedHuntedPigeon& Saved) const;
	void RestoreHuntingState(const FBotanicusSavedHuntedPigeon& Saved);
	static int32 SelectCourierHitCry(UWorld& World);
	static void PlayCourierHitEffects(UWorld& World, const FVector& Position, int32 CryIndex,
		const TArray<FBotanicusPigeonHitPart>& Parts);

	UFUNCTION(BlueprintPure, Category="Pigeon")
	EBotanicusPigeonState GetPigeonState() const { return State; }

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Pigeon|Visual")
	TObjectPtr<USceneComponent> FlightVisual;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Pigeon|Visual")
	TObjectPtr<USceneComponent> LeftWing;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Pigeon|Visual")
	TObjectPtr<USceneComponent> RightWing;

	UPROPERTY(EditDefaultsOnly, Category="Pigeon|Visual", meta=(ClampMin="0.1", Units="Hz"))
	float WingbeatFrequency = 4.1f;

	UPROPERTY(EditDefaultsOnly, Category="Pigeon|Visual", meta=(ClampMin="0.1", Units="s"))
	float GlideDuration = 1.6f;

private:
	void SetState(EBotanicusPigeonState NewState);
	void AnimateFlight(float DeltaSeconds);
	void TickFlight(float DeltaSeconds);
	bool TryStartStopover();
	void TickStopover(float DeltaSeconds);
	void TickHuntingFall(float DeltaSeconds);
	void QueueHuntingTransition(float Delay);
	void AdvanceHuntingTransition();
	bool ResolvePickupGround(FVector& OutGround) const;

	UFUNCTION(NetMulticast, Reliable)
	void MulticastHuntingEffect(EBotanicusPigeonState Effect, FVector_NetQuantize Position, int32 CryIndex);

	UPROPERTY(EditDefaultsOnly, Category="Pigeon|Hunting|Fall", meta=(ClampMin="0.1"))
	float FallGravityScale = 1.f;
	UPROPERTY(EditDefaultsOnly, Category="Pigeon|Hunting|Fall")
	FRotator FallRotationPerSecond = FRotator(42., 28., 134.);
	UPROPERTY(EditDefaultsOnly, Category="Pigeon|Hunting|Fall", meta=(ClampMin="1", Units="cm"))
	float FallCollisionRadius = 23.f;
	UPROPERTY(EditDefaultsOnly, Category="Pigeon|Hunting|Fall", meta=(ClampMin="0", Units="cm"))
	float LandedBodyHeight = 16.f;

	UPROPERTY(EditDefaultsOnly, Category="Pigeon|Hunting|Effects", meta=(ClampMin="1"))
	int32 HitScoreDisplay = 100;
	UPROPERTY(EditDefaultsOnly, Category="Pigeon|Hunting|Fall")
	FRotator LandedPose = FRotator(1., 0., 71.);
	UPROPERTY(EditDefaultsOnly, Category="Pigeon|Hunting|Transform", meta=(ClampMin="0.05", Units="s"))
	float LandedDelay = 3.f;
	UPROPERTY(EditDefaultsOnly, Category="Pigeon|Hunting|Transform", meta=(ClampMin="0.01", Units="s"))
	float SmokeSwapDelay = .22f;
	UPROPERTY(EditDefaultsOnly, Category="Pigeon|Hunting|Transform")
	TSubclassOf<ABotanicusMeatBlockout> RoastedPigeonClass;
	UPROPERTY(EditDefaultsOnly, Category="Pigeon|Hunting|Effects")
	TObjectPtr<UNiagaraSystem> FeatherEffect;
	UPROPERTY(EditDefaultsOnly, Category="Pigeon|Hunting|Effects")
	TObjectPtr<UNiagaraSystem> SmokeEffect;
	UPROPERTY(EditDefaultsOnly, Category="Pigeon|Hunting|Audio")
	TObjectPtr<USoundBase> ImpactSound;
	UPROPERTY(EditDefaultsOnly, Category="Pigeon|Hunting|Audio", meta=(ClampMin="0"))
	float ImpactVolume = .9f;
	UPROPERTY(EditDefaultsOnly, Category="Pigeon|Hunting|Audio", meta=(ClampMin="0.125", ClampMax="4"))
	float ImpactPitch = 1.f;
	UPROPERTY(EditDefaultsOnly, Category="Pigeon|Hunting|Audio")
	TObjectPtr<USoundAttenuation> ImpactAttenuation;
	UPROPERTY(EditDefaultsOnly, Category="Pigeon|Hunting|Audio|Cry")
	TArray<TObjectPtr<USoundBase>> ImpactCries;
	UPROPERTY(EditDefaultsOnly, Category="Pigeon|Hunting|Audio|Cry", meta=(ClampMin="0"))
	float CryVolume = .65f;
	UPROPERTY(EditDefaultsOnly, Category="Pigeon|Hunting|Audio|Cry", meta=(ClampMin="0.125", ClampMax="4"))
	float CryPitch = 1.f;
	UPROPERTY(EditDefaultsOnly, Category="Pigeon|Hunting|Audio|Cry")
	TObjectPtr<USoundAttenuation> CryAttenuation;
	UPROPERTY(EditDefaultsOnly, Category="Pigeon|Hunting|Audio|Cry")
	bool bRandomizeImpactCry = true;
	UPROPERTY(EditDefaultsOnly, Category="Pigeon|Hunting|Audio|Cry", meta=(EditCondition="bRandomizeImpactCry"))
	bool bAvoidRepeatedImpactCry = true;

	UPROPERTY(EditDefaultsOnly, Category="Pigeon|Hunting|Audio|Fall")
	TObjectPtr<USoundBase> FallingSound;
	UPROPERTY(EditDefaultsOnly, Category="Pigeon|Hunting|Audio|Fall", meta=(ClampMin="0"))
	float FallingVolume = .65f;
	UPROPERTY(EditDefaultsOnly, Category="Pigeon|Hunting|Audio|Fall", meta=(ClampMin="0.125", ClampMax="4"))
	float FallingPitch = 1.f;
	UPROPERTY(EditDefaultsOnly, Category="Pigeon|Hunting|Audio|Fall")
	TObjectPtr<USoundAttenuation> FallingAttenuation;
	UPROPERTY(EditDefaultsOnly, Category="Pigeon|Hunting|Audio|Fall", meta=(ClampMin="0", Units="s"))
	float FallingFadeOut = .075f;

	int32 SelectHitCry(UWorld& World) const;
	void PlayHitSound(UWorld& World, const FVector& Position, int32 CryIndex) const;
	void PlayCry(UWorld& World, const FVector& Position, int32 CryIndex) const;
	void StartFallingSound(float ElapsedSeconds);
	void StopFallingSound(bool bFade);
	UFUNCTION()
	void SyncFallingSound();

	UPROPERTY(ReplicatedUsing=SyncFallingSound)
	double FallAudioStartedAt = TNumericLimits<double>::Lowest();
	TWeakObjectPtr<UAudioComponent> FallingVoice;
	bool bHandledFallingSound = false;

	UPROPERTY(EditDefaultsOnly, Category="Pigeon|Hunting|Audio")
	TObjectPtr<USoundBase> FeathersSound;
	UPROPERTY(EditDefaultsOnly, Category="Pigeon|Hunting|Audio|Landing")
	TObjectPtr<USoundBase> LandingSound;
	UPROPERTY(EditDefaultsOnly, Category="Pigeon|Hunting|Audio|Landing", meta=(ClampMin="0"))
	float LandingVolume = .85f;
	UPROPERTY(EditDefaultsOnly, Category="Pigeon|Hunting|Audio|Landing", meta=(ClampMin="0.125", ClampMax="4"))
	float LandingPitch = 1.f;
	UPROPERTY(EditDefaultsOnly, Category="Pigeon|Hunting|Audio|Landing")
	TObjectPtr<USoundAttenuation> LandingAttenuation;
	UPROPERTY(EditDefaultsOnly, Category="Pigeon|Hunting|Audio")
	TObjectPtr<USoundBase> TransformSound;

	FTimerHandle TransitionTimer;
	FVector FallVelocity = FVector::ZeroVector;
	FVector GroundPoint = FVector::ZeroVector;
	double FallLimitZ = 0.;
	double TransitionAt = 0.;
	float FallElapsed = 0.f;
	int32 MeatUnits = 1;

	UFUNCTION()
	void OnRep_State();

	UPROPERTY(VisibleAnywhere, Category="Pigeon")
	TObjectPtr<USphereComponent> BodyCollision;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> BlockoutParts;

	UPROPERTY(ReplicatedUsing=OnRep_State)
	EBotanicusPigeonState State = EBotanicusPigeonState::Flying;

	TWeakObjectPtr<ABotanicusPigeonManager> FlightManager;
	FBotanicusPigeonRoute Route;
	FTransform VisualRelativeTransform;
	double FlightTime = 0.;
	double Elapsed = 0.;
	double NextFlightState = 0.;
	FVector StopoverAir = FVector::ZeroVector;
	FVector StopoverGround = FVector::ZeroVector;
	double NextStopoverAt = 0.;
	double TakeoffAt = 0.;
	double TrapImmuneUntil = 0.;
	bool bTrapLanding = false;
	double StopoverProgress = 0.;
	double StopoverDuration = 1.;
	float WingAngle = 0.f;
	float WingFold = 0.f;
	bool bFlyingBackwards = false;
};

UCLASS()
class BOTANICUS_API ABotanicusPigeonManager : public AActor
{
	GENERATED_BODY()

public:
	ABotanicusPigeonManager();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	void NotifyPigeonKilled(ABotanicusPigeon& Bird);
	const FBotanicusHuntingDropSettings& GetDropSettings() const { return MeatDrop; }
	bool IsInShopFootprint(const FVector& Position, double Margin = 0.) const;
	FTransform GetShopFlightFrame() const;

protected:
	UPROPERTY(EditAnywhere, Category="Pigeons")
	TSubclassOf<ABotanicusPigeon> PigeonClass;

	UPROPERTY(EditAnywhere, Category="Pigeons", meta=(ClampMin="0", ClampMax="24"))
	int32 MinimumPigeons = 3;

	UPROPERTY(EditAnywhere, Category="Pigeons", meta=(ClampMin="0", ClampMax="24"))
	int32 MaximumPigeons = 6;

	UPROPERTY(EditAnywhere, Category="Pigeons|Flight", meta=(ClampMin="100", Units="cm"))
	float MinimumAltitude = 800.f;

	UPROPERTY(EditAnywhere, Category="Pigeons|Flight", meta=(ClampMin="100", Units="cm"))
	float MaximumAltitude = 1800.f;

	UPROPERTY(EditAnywhere, Category="Pigeons|Flight", meta=(ClampMin="600", Units="cm"))
	float FlightRadius = 3500.f;

	/** Store footprint measured in the manager's local horizontal axes. */
	UPROPERTY(EditAnywhere, Category="Pigeons|Flight")
	FVector2D ShopCenterOffset = FVector2D::ZeroVector;

	UPROPERTY(EditAnywhere, Category="Pigeons|Flight", meta=(ClampMin="0", Units="cm"))
	FVector2D ShopHalfExtent = FVector2D::ZeroVector;

	UPROPERTY(EditAnywhere, Category="Pigeons|Flight", meta=(ClampMin="600", Units="cm"))
	float ExteriorFlightRange = 2000.f;

	UPROPERTY(EditAnywhere, Category="Pigeons|Flight", meta=(ClampMin="60", Units="cm/s"))
	float MinimumSpeed = 310.f;

	UPROPERTY(EditAnywhere, Category="Pigeons|Flight", meta=(ClampMin="60", Units="cm/s"))
	float MaximumSpeed = 435.f;

	UPROPERTY(EditAnywhere, Category="Pigeons", meta=(ClampMin="0.2", Units="s"))
	float RespawnDelay = 30.f;

	UPROPERTY(EditAnywhere, Category="Pigeons|Meat")
	FBotanicusHuntingDropSettings MeatDrop;

private:
	void RefreshPopulation();
	bool SpawnPigeon();

	TArray<TWeakObjectPtr<ABotanicusPigeon>> Population;
	TArray<double> PendingSpawns;
	int32 TargetPopulation = 0;
	uint32 BirthCount = 0;
	FTimerHandle PopulationTimer;
};

