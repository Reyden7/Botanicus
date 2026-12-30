// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BotanicusVisitorManager.generated.h"

class ABotanicusVisitorCharacter;
class ABotanicusVisitorShuttle;
class ABotanicusVisitorCar;
class ABotanicusVisitorStreet;
class UStaticMesh;

UENUM(BlueprintType)
enum class EBotanicusVisitorAppearance : uint8
{
	Lavande,
	Alien1,
	Rose
};

/** Server-only tycoon-style crowd generator for the nursery. */
UCLASS()
class BOTANICUS_API ABotanicusVisitorManager : public AActor
{
	GENERATED_BODY()

public:
	ABotanicusVisitorManager();

	virtual void Tick(float DeltaSeconds) override;

private:
    friend class UBotanicusCashRegisterValidation;
	struct FVisitorOutsideAccess
	{
		FVector Spawn;
		FVector Queue;
		TArray<FVector> Arrival;
		TArray<FVector> Boarding;
		FVector ParkingFront;
		int32 FirstRoadPoint = 0;
		bool bGroundAccess = false;
	};

	struct FShuttleGroup
	{
		TWeakObjectPtr<ABotanicusVisitorShuttle> Shuttle;
		TArray<TWeakObjectPtr<ABotanicusVisitorCharacter>> Visitors;
		FVector BoardingPoint;
		FVector LaneAtBay;
		FVector LaneAtEntrance;
		int32 FirstRoadPoint = 0;
		int32 PassengerCount = 0;
		int32 PassengersRemaining = 0;
		float DisembarkRemaining = 0.f;
		float BlockedExitTime = 0.f;
	};

	struct FStreetCarGroup
	{
		TWeakObjectPtr<ABotanicusVisitorCar> Car;
		TArray<TWeakObjectPtr<ABotanicusVisitorCharacter>> Visitors;
		FVisitorOutsideAccess Access;
		int32 PassengersRemaining = 0;
		float DisembarkRemaining = 0.f;
		float BlockedExitTime = 0.f;
	};

	bool TryStartVisitorArrival(const TArray<FVector>& Circuit, int32 CheckoutIndex,
		const TArray<FVector>& ArrivalRoute, const TArray<FVector>& DirectReturnRoute, int32 AvailableCapacity);
	FVisitorOutsideAccess BuildGroundAccess(const ABotanicusVisitorStreet& Street,
		const TArray<FVector>& ArrivalRoute, bool bByCar) const;
	ABotanicusVisitorCharacter* SpawnGroundVisitor(const FVisitorOutsideAccess& Access, const AActor* Vehicle,
		const TArray<FVector>& Circuit, int32 CheckoutIndex, const TArray<FVector>& ArrivalRoute,
		const TArray<FVector>& DirectReturnRoute);
	int32 UpdateStreetCar(float DeltaSeconds, bool bCanDisembark, const TArray<FVector>& Circuit,
		int32 CheckoutIndex, const TArray<FVector>& ArrivalRoute, const TArray<FVector>& DirectReturnRoute);
	bool TryStartShuttle(const TArray<FVector>& ArrivalRoute, int32 AvailableCapacity);
	int32 UpdateShuttles(float DeltaSeconds, bool bCanDisembark,
		const TArray<FVector>& Circuit, int32 CheckoutIndex, const TArray<FVector>& ArrivalRoute,
		const TArray<FVector>& DirectReturnRoute);
	bool DisembarkVisitor(FShuttleGroup& Group, const TArray<FVector>& Circuit,
		int32 CheckoutIndex, const TArray<FVector>& ArrivalRoute, const TArray<FVector>& DirectReturnRoute);
	bool BuildVisitorCircuit(
		TArray<FVector>& OutCircuit,
		int32& OutCheckoutWaypointIndex,
		TArray<FVector>& OutArrivalRoute,
		TArray<FVector>& OutDirectReturnRoute) const;
	ABotanicusVisitorCharacter* SpawnQueuedVisitor(
		const TArray<FVector>& VisitorCircuit,
		int32 CheckoutWaypointIndex,
		const TArray<FVector>& ArrivalRoute,
		const TArray<FVector>& DirectReturnRoute,
		const FVisitorOutsideAccess* OutsideAccess = nullptr);
	void RefreshQueuePositions(
		const TArray<FVector>& VisitorCircuit);
	void RefreshCheckoutQueue(
		const TArray<FVector>& VisitorCircuit,
		int32 CheckoutWaypointIndex);
	int32 GetShopVisitorCapacity() const;
	int32 GetTargetVisitorPopulation() const;
	float GetReputationSpawnMultiplier() const;
	bool IsShopOpen() const;
	void SendAllVisitorsHome();

	/** Base interval between passengers leaving the same vehicle. */
	UPROPERTY(EditAnywhere, Category="Botanicus|Visitors", meta=(ClampMin="0.5", Units="s"))
	float VisitorSpawnInterval = 1.5f;

	UPROPERTY(EditAnywhere, Category="Botanicus|Visitors|Shuttles")
	TSoftObjectPtr<UStaticMesh> ShuttleMesh;

	UPROPERTY(EditAnywhere, Category="Botanicus|Visitors|Shuttles", meta=(ClampMin="0.1"))
	float ShuttleMeshScale = .60f;

	UPROPERTY(EditAnywhere, Category="Botanicus|Visitors|Arrivals", meta=(DisplayName="Arrival Interval", ClampMin="10", Units="s"))
	float ShuttleArrivalInterval = 32.f;

	UPROPERTY(EditAnywhere, Category="Botanicus|Visitors|Arrivals", meta=(ClampMin="0"))
	float ShuttleArrivalWeight = 35.f;

	UPROPERTY(EditAnywhere, Category="Botanicus|Visitors|Arrivals", meta=(ClampMin="0"))
	float FootArrivalWeight = 40.f;

	UPROPERTY(EditAnywhere, Category="Botanicus|Visitors|Arrivals", meta=(ClampMin="0"))
	float CarArrivalWeight = 25.f;

	FStreetCarGroup StreetCar;

	TArray<FShuttleGroup> Shuttles;
	double NextShuttleFlightAt = 0.0;

	UPROPERTY(EditAnywhere, Category="Botanicus|Visitors", meta=(ClampMin="0.1"))
	float VisitorAdmissionInterval = 0.75f;

	UPROPERTY(Transient)
	TArray<TWeakObjectPtr<class ABotanicusVisitorCharacter>>
		WaitingVisitors;

	/** Visit appearances in spawn order. The first entry opens each shop day. */
	UPROPERTY(EditAnywhere, Category="Botanicus|Visitors")
	TArray<EBotanicusVisitorAppearance> VisitorAppearances = {
		EBotanicusVisitorAppearance::Lavande,
		EBotanicusVisitorAppearance::Alien1,
		EBotanicusVisitorAppearance::Rose
	};

	int32 NextVisitorAppearance = 0;
	float SpawnRemaining = 7.f;
	float AdmissionRemaining = 0.0f;
};
