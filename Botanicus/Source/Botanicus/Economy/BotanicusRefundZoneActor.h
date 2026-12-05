// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BotanicusRefundZoneActor.generated.h"

class ABotanicusGardeningRobot;
class ABotanicusGardeningRobotBase;
class ABotanicusGameState;
class UBotanicusQuickBarComponent;
struct FBotanicusItemDefinition;
class UBoxComponent;
class UMaterialInstanceDynamic;
class UStaticMeshComponent;
class UTextRenderComponent;

/**
 * Player-only planning surface that automatically removes eligible placed
 * objects and refunds 80% of their catalogue price to the shared wallet.
 */
UCLASS()
class BOTANICUS_API ABotanicusRefundZoneActor : public AActor
{
	GENERATED_BODY()

public:
	ABotanicusRefundZoneActor();
	virtual void BeginPlay() override;
	virtual void OnConstruction(const FTransform& Transform) override;

	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(
		TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	void InitializeZone(const FVector& InBoxExtent);
	FVector GetZoneExtent() const { return BoxExtent; }
	static ABotanicusRefundZoneActor* FindDepositZone(const AActor& Placer, const FVector& Location,
		float Yaw, const FVector& Extent, const FVector& Scale, FTransform& OutTransform);
	static bool IsHarvestProduct(const FBotanicusItemDefinition& Item);
	void TryRefundHarvest(UBotanicusQuickBarComponent& Inventory, int32 SlotIndex, FName Key, FGuid InstanceId);
	static void RefundDroppedRobot(ABotanicusGardeningRobot& Robot, ABotanicusGardeningRobotBase& Station);

private:
	UFUNCTION()
	void OnRep_ZoneConfiguration();

	void RefreshVisuals();
	void SnapToUnderlyingGround();
	void ProcessRefundableObjects();
	bool IsObjectFullyInside(
		const AActor* Actor,
		const FVector& ObjectExtent) const;
	bool IsFootprintInside(const FTransform& Pose, const FVector& Extent, float Padding = 0.f) const;
	bool TryRefundObject(AActor& Actor, FName ItemKey, int32 Quantity, const FText& BlockReason = FText());
	void CompleteRefund(ABotanicusGameState& GameState, const FBotanicusItemDefinition& Item, int32 Amount);
	void NotifyPlayers(const FText& Message, bool bRefunded = false) const;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UBoxComponent> ZoneBounds;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> ZoneVisual;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UTextRenderComponent> ZoneLabel;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, ReplicatedUsing=OnRep_ZoneConfiguration,
		Category="Botanicus|Zone", meta=(AllowPrivateAccess="true", ClampMin="2.0"))
	FVector BoxExtent = FVector(220.0f, 150.0f, 6.0f);

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> DynamicMaterial;

	TSet<TWeakObjectPtr<AActor>> RejectedActors;
	float RefundScanAccumulator = 0.0f;
};
