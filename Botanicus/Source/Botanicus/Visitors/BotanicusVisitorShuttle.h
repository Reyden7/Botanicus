// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BotanicusVisitorShuttle.generated.h"

class UAudioComponent;
class UBoxComponent;
class USoundBase;
class UStaticMesh;
class UStaticMeshComponent;

UENUM()
enum class EBotanicusShuttlePhase : uint8
{
	Inactive, Approach, Landing, Parked, Takeoff, Departure, ClosingDoors
};

USTRUCT()
struct FBotanicusShuttleFlight
{
	GENERATED_BODY()

	UPROPERTY() EBotanicusShuttlePhase Phase = EBotanicusShuttlePhase::Inactive;
	UPROPERTY() FTransform From;
	UPROPERTY() FTransform To;
	UPROPERTY() double StartedAt = 0.0;
	UPROPERTY() float Duration = 0.f;
	UPROPERTY() float HeldElapsed = -1.f;
};

/** A visitor shuttle. The server owns flight transitions; every viewer samples the same flight. */
UCLASS()
class BOTANICUS_API ABotanicusVisitorShuttle : public AActor
{
	GENERATED_BODY()

public:
	ABotanicusVisitorShuttle();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	static const TCHAR* GetDefaultMeshPath();
	static bool HasMovingShuttle(UWorld& World);
	static bool FindFlightPath(UWorld& World, const FTransform& Landing, const FVector& HullExtent,
		const AActor* Ignore, FVector& OutHover, FVector& OutFarPoint);
	void StartArrival(UStaticMesh* Mesh, float Scale, const FTransform& Landing, const FVector& Hover, const FVector& FarPoint);
	bool TryDepart();
	bool CanDisembark() const;
	bool IsParked() const { return Flight.Phase == EBotanicusShuttlePhase::Parked; }
private:
	// Reserve the airspace from the start of the closing cue through takeoff.
	bool HoldsAirspace() const { return Flight.Phase != EBotanicusShuttlePhase::Inactive && !IsParked(); }

	UPROPERTY(VisibleAnywhere) TObjectPtr<UBoxComponent> Hull;
	UPROPERTY(VisibleAnywhere, Category="Botanicus|Shuttle|Audio") TObjectPtr<UAudioComponent> ThrusterAudio;
	UPROPERTY(VisibleAnywhere, Category="Botanicus|Shuttle|Audio") TObjectPtr<UAudioComponent> TransitionAudio;
	UPROPERTY(VisibleAnywhere, Category="Botanicus|Shuttle|Audio") TObjectPtr<UAudioComponent> DoorAudio;
	UPROPERTY(Transient) TObjectPtr<USoundBase> DoorOpenSound;
	UPROPERTY(Transient) TObjectPtr<USoundBase> DoorCloseSound;
	UPROPERTY(Transient) TObjectPtr<USoundBase> LandingSound;
	UPROPERTY(Transient) TObjectPtr<USoundBase> TakeoffSound;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> ShipMesh;
	UPROPERTY(ReplicatedUsing=OnRep_Appearance) TObjectPtr<UStaticMesh> Appearance;
	UPROPERTY(ReplicatedUsing=OnRep_Appearance) float AppearanceScale = 1.f;
	UPROPERTY(ReplicatedUsing=OnRep_Flight, VisibleInstanceOnly, Category="Botanicus|Shuttle") FBotanicusShuttleFlight Flight;

	FTransform LandingTransform;
	FVector HoverPoint;
	FVector FarPoint;
	float LastElapsed = 0.f;
	double BlockedSince = 0.0;
	EBotanicusShuttlePhase AudioPhase = EBotanicusShuttlePhase::Inactive;
	FTimerHandle ThrusterFadeTimer;

	double ServerNow() const;
	void SetPhase(EBotanicusShuttlePhase Phase, const FTransform& From, const FTransform& To, float Duration);
	FTransform SampleFlight(float Elapsed) const;
	void CompletePhase();
	void UpdateFlightAudio(float Elapsed);
	void SetThrusterLevel(float FadeSeconds, float Level);
	void PlayDoorSound(USoundBase* Sound, float Elapsed);
	bool PlayTransition(USoundBase* Sound, float FadeSeconds, float Elapsed);
	void CrossfadeToThrusters(float FadeSeconds);

	UFUNCTION() void OnRep_Appearance();
	UFUNCTION() void OnRep_Flight();
};
