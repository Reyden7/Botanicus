// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Curves/CurveFloat.h"
#include "Delivery/BotanicusPlaceableItemActor.h"
#include "BotanicusWateringCanActor.generated.h"

class ABotanicusCharacter;
class ABotanicusWaterReserveActor;
class USceneComponent;
class UBotanicusHuntingArmsComponent;
class UProceduralMeshComponent;
class UMaterialInterface;
struct FBotanicusItemDefinition;

/** Replicated physical watering can that must stay in a player's hand to water. */
UCLASS()
class BOTANICUS_API ABotanicusWateringCanActor
	: public ABotanicusPlaceableItemActor
{
	GENERATED_BODY()

public:
	ABotanicusWateringCanActor();
    virtual void OnConstruction(const FTransform& Transform) override;
    /** Shared calibrated ground geometry, independent of a local preview or held pose. */
    static bool ResolveGroundGeometry(const UObject* Context,const FBotanicusItemDefinition& Definition,const FVector& ActorScale,FVector& Extent,float& BaseOffset);
    static constexpr float GroundClearance=.25f;
	virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    FVector GetFillTargetLocation() const;
    ABotanicusWaterReserveActor* GetRefillStation() const;
    void SetRefillStation(ABotanicusWaterReserveActor* Station);
    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Category="Botanicus|Water") TObjectPtr<USceneComponent> WateringCanFillTarget;
	FVector GetJuiceNozzleLocation() const;
	FTransform GetFlowNozzlePose() const;

	/** Maximum horizontal reach from the spout when angled for distance, in metres. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Arrosage|Jet",
		meta=(DisplayName="Portée maximale du jet incliné", ClampMin="0.1", Units="m"))
	float WateringCanMaxReachMeters = 1.5f;

	/** X en degrés de visée (positif vers le sol). Y de 0 à 1 règle le débit d'eau réel. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Arrosage|Inclinaison",
		meta=(DisplayName="Débit selon l’inclinaison"))
	FRuntimeFloatCurve WaterFlowByTilt;

	/** X en degrés de visée (positif vers le sol). Y de 0 (filet) à 1 (projection maximale). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Arrosage|Inclinaison",
		meta=(DisplayName="Projection selon l’inclinaison"))
	FRuntimeFloatCurve WaterProjectionByTilt;

	/** X en degrés de visée (positif vers le sol). Y multiplie le nombre de bulles. Vide, la densité suit le débit réel. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Arrosage|Inclinaison",
		meta=(DisplayName="Densité des bulles selon l’inclinaison"))
	FRuntimeFloatCurve BubbleDensityByTilt;

	bool IsBucket() const { return GetItemKey() == TEXT("WaterBucket"); }
	FBotanicusHeldItemPose PresentCarriedBucket(const ABotanicusCharacter& Character, USceneComponent& Mount);
	void PresentBucketInView(const ABotanicusCharacter& Character, const FVector& Camera, const FRotator& View);
	virtual void EquipForRobot(ABotanicusCharacter* Carrier, EBotanicusHeldItemSource Source,
		const FBotanicusHeldItemSettings& Catalogue = {}) override;

	virtual void GetLifetimeReplicatedProps(
		TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void ConfigureAsLocalPreview(bool bIsValid) override;

	bool TryPickUp(ABotanicusCharacter* Character);
	void Drop();
	bool ConsumeWater(float Amount);
	bool AddWater(float Amount);
	void Refill();
	void RestoreWaterLevel(float InWaterLevel);

	/**
	 * Compatibility entry point kept for existing callers.
	 * Water VFX are driven centrally from accepted watering state; this legacy hook stays inert.
	 */
	void SetWateringEffectActive(
		bool bActive,
		const FVector& TargetWorldLocation = FVector::ZeroVector);

	/** Authored nozzle; the mesh-local calibration is used when this is left at the actor origin. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Botanicus|Water")
	TObjectPtr<USceneComponent> WaterNozzle;
	UPROPERTY(VisibleAnywhere, Category="Botanicus|Held Item")
	TObjectPtr<USceneComponent> HeldVisualRoot;

	/** Idle third-person grip in the carrier's frame. HeldItemGrip still defines the watering mount. */
	UPROPERTY(EditDefaultsOnly, Category="Botanicus|Held Item|Transport")
	FVector TransportGripLocation = FVector(24, 26, -5);

	UPROPERTY(EditDefaultsOnly, Category="Botanicus|Held Item|Transport")
	FVector TransportElbowOffset = FVector(12, -5, -7);

	ABotanicusCharacter* GetCarrier() const { return Carrier; }
	float GetWaterLevel() const { return WaterLevel; }
	bool HasWater() const { return WaterLevel > KINDA_SMALL_NUMBER; }
	bool IsFull() const { return WaterLevel >= 1.0f - KINDA_SMALL_NUMBER; }

protected:
    virtual void ApplyItemDefinition() override;
private:
    FVector GetBucketMeshGrip() const;
    FVector GetBucketSideGrip(bool bLeft, float Tilt) const;
    FTransform GetBucketMountAtGrip(const USceneComponent& Mount, const FVector& Grip,
        const FVector& MeshGrip, const FQuat& Rotation) const;
    struct FBucketViewHand
    {
        int32 Upper = INDEX_NONE;
        int32 Forearm = INDEX_NONE;
        int32 Hand = INDEX_NONE;
        FVector PalmOffset = FVector::ZeroVector;
        FVector PalmNormal = FVector::ZeroVector;
        FQuat PalmBasis = FQuat::Identity;
    };
    void CreateBucketViewArms();
    FVector PoseBucketViewHand(const FBucketViewHand& Arm, bool bLeft, const FVector& PalmTarget, float Tilt);
    UPROPERTY(Transient) TObjectPtr<UBotanicusHuntingArmsComponent> BucketViewArm;
    TArray<FTransform> BucketViewReference;
    FBucketViewHand BucketViewLeft;
    FBucketViewHand BucketViewRight;
    void UpdatePresentationPose();
    void QueueGroundSettling();
    void SettleAfterSpawn();
    FTimerHandle GroundSettleTimer;
    TWeakObjectPtr<ABotanicusWaterReserveActor> RefillStation;
	bool bUseMeshNozzleFallback=false;
	UFUNCTION()
	void OnRep_Carrier();

	void ApplyCarrierState();

	UPROPERTY(ReplicatedUsing=OnRep_Carrier)
	TObjectPtr<ABotanicusCharacter> Carrier;

	UFUNCTION() void OnRep_WaterLevel();
	void UpdateBucketWaterSurface(float Fill);
	void UpdateHeldBucketWater(const ABotanicusCharacter& Character);
	UPROPERTY() TObjectPtr<UMaterialInterface> BucketWaterMaterial;
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> BucketWaterSurface;
	float DisplayedBucketWater = -1.f;

	UPROPERTY(ReplicatedUsing=OnRep_WaterLevel)
	float WaterLevel = 1.0f;

};
