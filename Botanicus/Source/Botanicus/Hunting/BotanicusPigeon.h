#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BotanicusPigeon.generated.h"

class USphereComponent;
class UStaticMeshComponent;
class ABotanicusPigeonManager;

UENUM(BlueprintType)
enum class EBotanicusPigeonState : uint8
{
	Flying, Gliding, Grounded, Hit, Despawning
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

	FVector PointAt(double FlightTime) const;
	bool IsComplete(double Elapsed) const;
};

UCLASS()
class BOTANICUS_API ABotanicusPigeon : public AActor
{
	GENERATED_BODY()

public:
	ABotanicusPigeon();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	void SetFlight(ABotanicusPigeonManager& Manager, const FBotanicusPigeonRoute& NewRoute);
	bool TryGenerateMeat();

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
	double Elapsed = 0.;
	double NextFlightState = 0.;
	float WingAngle = 0.f;
};

UCLASS()
class BOTANICUS_API ABotanicusPigeonManager : public AActor
{
	GENERATED_BODY()

public:
	ABotanicusPigeonManager();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	const FBotanicusHuntingDropSettings& GetDropSettings() const { return MeatDrop; }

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

	UPROPERTY(EditAnywhere, Category="Pigeons|Flight", meta=(ClampMin="60", Units="cm/s"))
	float MinimumSpeed = 310.f;

	UPROPERTY(EditAnywhere, Category="Pigeons|Flight", meta=(ClampMin="60", Units="cm/s"))
	float MaximumSpeed = 435.f;

	UPROPERTY(EditAnywhere, Category="Pigeons", meta=(ClampMin="0.2", Units="s"))
	float MinimumRenewalDelay = 8.f;

	UPROPERTY(EditAnywhere, Category="Pigeons", meta=(ClampMin="0.2", Units="s"))
	float MaximumRenewalDelay = 15.f;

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

