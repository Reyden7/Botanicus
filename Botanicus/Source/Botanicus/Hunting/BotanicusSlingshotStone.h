#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Hunting/BotanicusPigeonHitFeedback.h"
#include "BotanicusSlingshotStone.generated.h"

class ABotanicusCharacter;
class USphereComponent;
class UStaticMeshComponent;

UCLASS(Blueprintable)
class BOTANICUS_API ABotanicusSlingshotStone : public AActor
{
	GENERATED_BODY()

public:
	ABotanicusSlingshotStone();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	void Launch(const FVector& InitialVelocity);
	FVector GetAcceleration(const UWorld& World) const;
	float GetFlightLifetime() const { return FlightLifetime; }
	bool Sweep(UWorld& World, const FVector& Start, const FVector& End,
		const AActor* Shooter, FHitResult& Impact) const;
	static FVector Travel(const FVector& Velocity, const FVector& Acceleration, double Seconds);
	static constexpr double BallisticStep = 1. / 60.;

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Stone")
	TObjectPtr<USphereComponent> Collision;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Stone")
	TObjectPtr<UStaticMeshComponent> StoneMesh;

	UPROPERTY(EditDefaultsOnly, Category="Stone", meta=(ClampMin="0"))
	float GravityScale = 1.f;

	UPROPERTY(EditDefaultsOnly, Category="Stone", meta=(ClampMin="0.1", Units="s"))
	float FlightLifetime = 5.f;

private:
	void Impact(const FHitResult& Hit);

	UFUNCTION(NetMulticast, Reliable)
	void MulticastCourierHit(FVector_NetQuantize Location, int32 CryIndex,
		const TArray<FBotanicusPigeonHitPart>& Parts);

	FVector Velocity = FVector::ZeroVector;
	double PendingTime = 0.;
};
