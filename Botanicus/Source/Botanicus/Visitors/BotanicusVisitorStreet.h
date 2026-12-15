// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BotanicusVisitorStreet.generated.h"

class UBoxComponent;
class UStaticMeshComponent;

UCLASS()
class BOTANICUS_API ABotanicusVisitorCar : public AActor
{
	GENERATED_BODY()

public:
	ABotanicusVisitorCar();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void PostNetReceiveLocationAndRotation() override;

	static FVector GetHullExtent() { return FVector(220, 100, 98); }
	void StartArrival(const FVector& Stop, const FVector& Exit);
	void Depart();
	bool IsParked() const { return bParked; }

private:
	UPROPERTY(VisibleAnywhere, Category="Botanicus|Car")
	TObjectPtr<UBoxComponent> Hull;

	UPROPERTY(VisibleAnywhere, Category="Botanicus|Car")
	TObjectPtr<UStaticMeshComponent> Body;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> Wheels;

	UPROPERTY(Replicated, VisibleInstanceOnly, Category="Botanicus|Car")
	bool bParked = false;

	FVector Destination = FVector::ZeroVector;
	FVector RoadExit = FVector::ZeroVector;
	FVector ReplicatedLocation = FVector::ZeroVector;
	float Speed = 0.f;
	float WheelAngle = 0.f;
	bool bDriving = false;
	bool bDeparting = false;
	bool bHasReplicatedLocation = false;
};

/** A roadside stop and pedestrian access authored together so cars stay off the shop paths. */
UCLASS()
class BOTANICUS_API ABotanicusVisitorStreet : public AActor
{
	GENERATED_BODY()

public:
	ABotanicusVisitorStreet();
	virtual void OnConstruction(const FTransform& Transform) override;

	ABotanicusVisitorCar* SpawnCar(AActor& SpawningOwner) const;
	FVector GetFootEntry() const { return GetActorTransform().TransformPosition(FootEntry); }
	FVector GetDropOffPoint() const { return GetActorTransform().TransformPosition(DropOffPoint); }
	TArray<FVector> GetWalkway() const;

private:
	FVector GetLanePoint(double Distance) const;

	UPROPERTY(VisibleAnywhere, Category="Botanicus|Street")
	TObjectPtr<UStaticMeshComponent> RoadSurface;

	UPROPERTY(EditInstanceOnly, Category="Botanicus|Street", meta=(ClampMin="300"))
	float ApproachLength = 10000.f;

	UPROPERTY(EditInstanceOnly, Category="Botanicus|Street", meta=(ClampMin="300"))
	float ExitLength = 7000.f;

	UPROPERTY(EditInstanceOnly, Category="Botanicus|Street", meta=(ClampMin="260"))
	float RoadWidth = 760.f;

	UPROPERTY(EditInstanceOnly, Category="Botanicus|Street")
	float LaneOffset = -150.f;

	UPROPERTY(EditInstanceOnly, Category="Botanicus|Street", meta=(MakeEditWidget="true"))
	FVector DropOffPoint = FVector(0, -355, 0);

	UPROPERTY(EditInstanceOnly, Category="Botanicus|Street", meta=(MakeEditWidget="true"))
	FVector FootEntry = FVector(2700, -480, 0);

	/** Ground points between the roadside stop and the first pedestrian road waypoint. */
	UPROPERTY(EditInstanceOnly, Category="Botanicus|Street", meta=(MakeEditWidget="true"))
	TArray<FVector> Walkway;

	UPROPERTY(EditInstanceOnly, Category="Botanicus|Street")
	TSubclassOf<ABotanicusVisitorCar> CarClass;
};
