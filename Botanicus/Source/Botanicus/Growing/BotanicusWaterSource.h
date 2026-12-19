#pragma once

#include "Delivery/BotanicusPlaceableItemActor.h"
#include "BotanicusWaterSource.generated.h"

class ABotanicusPlayerController;
class APlayerState;
class UAudioComponent;
class UMaterialInterface;
class UProceduralMeshComponent;
class USphereComponent;
class UBotanicusQuickBarComponent;

USTRUCT()
struct FBotanicusWellWinchState
{
	GENERATED_BODY()

	UPROPERTY() FGuid BucketId;
	UPROPERTY() float WaterLevel = 0.f;
	UPROPERTY() float Depth = 0.f;
	UPROPERTY() double StartedAt = 0.0;
	UPROPERTY() int8 Direction = 0;
	UPROPERTY() TObjectPtr<APlayerState> CrankPlayer;
	UPROPERTY() bool bReturning = false;
};

UCLASS()
class BOTANICUS_API ABotanicusWaterSource : public ABotanicusPlaceableItemActor
{
	GENERATED_BODY()

public:
	ABotanicusWaterSource();
	inline static const FVector WellMeshScale = FVector(.5f);
	inline static const FVector WellMeshOffset = FVector(-14.86f, 0.f, -42.63f);
	bool IsLake() const { return bLake; }
	bool IsMechanicalWell() const;
	bool IsHook(const UPrimitiveComponent* Component) const;
	bool IsCrank(const UPrimitiveComponent* Component) const;
	bool HasBucket() const { return Winch.BucketId.IsValid(); }
	bool IsHookAvailable() const { return Winch.Direction == 0 && Winch.Depth <= 0.f; }
	const FGuid& GetBucketId() const { return Winch.BucketId; }
	float GetBucketWaterLevel() const { return Winch.WaterLevel; }
	void RestoreBucket(FGuid BucketId, float WaterLevel);
	bool UseHook(UBotanicusQuickBarComponent& Inventory);
	void SetCranking(ABotanicusPlayerController& Controller, bool bCranking);
	void StopLocalCrankAudio();

	static bool CanPlaceWell(UWorld& World, const FVector& Position, const AActor* Ignore);
	virtual bool CanInteract_Implementation(AActor* Interactor) const override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:
	virtual void ApplyItemDefinition() override;

private:
	UFUNCTION() void OnRep_Winch();
	UFUNCTION(NetMulticast, Unreliable) void MulticastWaterSplash(FVector_NetQuantize Location);
	float GetRopeDepth(double Now) const;
	double GetServerTime() const;
	void UpdateWinchPose(float Depth);
	void UpdateCrankAudio();
	void PublishWinch();

	UPROPERTY(EditInstanceOnly, Category="Water Source")
	bool bLake = false;

	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Crank;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Rope;
	UPROPERTY(VisibleAnywhere) TObjectPtr<USphereComponent> HookTarget;
	UPROPERTY(VisibleAnywhere) TObjectPtr<USphereComponent> CrankTarget;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> SuspendedBucket;
	UPROPERTY() TObjectPtr<UMaterialInterface> BucketWaterMaterial;
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> BucketWaterSurface;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UAudioComponent> SplashAudio;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UAudioComponent> CrankAudio;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> HookParts;
	UPROPERTY(ReplicatedUsing=OnRep_Winch) FBotanicusWellWinchState Winch;
	double NextCrankValidationTime = 0.0;
};

/** A complete well placed in the level, revealed by the vendor upgrade. */
UCLASS(meta=(DisplayName="Puits à débloquer"))
class BOTANICUS_API ABotanicusShopWell : public ABotanicusWaterSource
{
	GENERATED_BODY()

public:
	ABotanicusShopWell();
	static void AdoptLevelMesh(UWorld& World);
	bool IsUnlocked() const { return bUnlocked; }
	void Unlock();
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:
	virtual void BeginPlay() override;

private:
	UFUNCTION() void OnRep_Unlocked();
	UFUNCTION() void OnRep_ImportedPlacement();
	UPROPERTY(ReplicatedUsing=OnRep_Unlocked) bool bUnlocked = false;
	UPROPERTY(ReplicatedUsing=OnRep_ImportedPlacement) FTransform ImportedPlacement;
};
