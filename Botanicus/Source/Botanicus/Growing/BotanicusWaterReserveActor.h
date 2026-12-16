#pragma once
#include "CoreMinimal.h"
#include "Delivery/BotanicusPlaceableItemActor.h"
#include "BotanicusWaterReserveActor.generated.h"
class ABotanicusWateringCanActor;
class ABotanicusWaterSource;
class ABotanicusPlayerController;
class UBoxComponent;
class UTextRenderComponent;
class UNiagaraComponent;
class UAudioComponent;
class UAnimSequence;
class USkeletalMesh;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UBotanicusReservoirVisualComponent;
USTRUCT()
struct FBotanicusRefillStationState
{
    GENERATED_BODY()
    UPROPERTY() TObjectPtr<ABotanicusWateringCanActor> Can;
    UPROPERTY() bool bOpen=false;
    UPROPERTY() uint32 OpenCount=0;
    UPROPERTY() double FaucetStartedAt = 0.0;
    UPROPERTY() float FaucetStartPosition = 0.f;
};
/** Existing unlimited water supply, operated through a single placed-can slot. */
UCLASS()
class BOTANICUS_API ABotanicusWaterReserveActor : public ABotanicusPlaceableItemActor
{
    GENERATED_BODY()
public:
    friend class UBotanicusRefillValidation;
    ABotanicusWaterReserveActor();
    inline static const FVector LakeCollisionScale = FVector(.98, .98, 2.);
    inline static const FVector LakeCollisionOffset = FVector(0, 0, 60);
    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Category="Reservoir") TObjectPtr<UBotanicusReservoirVisualComponent> ReservoirVisual;
    virtual void OnConstruction(const FTransform& Transform) override;
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    virtual void ConfigureAsLocalPreview(bool bIsValid) override;
    static bool AcceptPlacement(ABotanicusWateringCanActor* Can);
    bool TryDock(ABotanicusWateringCanActor* Can,bool bSnap);
    void ReleaseCan(ABotanicusWateringCanActor* Can);
    bool RequestFaucet(ABotanicusWateringCanActor* ExpectedCan,bool bOpen);
    bool ContainsCan(const ABotanicusWateringCanActor* Can) const;
    bool IsOpen() const {return State.bOpen;}
    ABotanicusWateringCanActor* GetDockedCan() const;
    uint32 GetOpenCount() const {return State.OpenCount;}
    FVector GetDockGroundLocation() const;
    bool IsRealStation() const;
    bool UsesLakeWater() const { return GetItemKey() == TEXT("LakeWaterReserve"); }
    bool HasLakeHose() const { return bLakeHose; }
    float GetStoredWater() const { return StoredWater; }
    FVector GetLakeHoseEnd() const { return LakeHoseEnd; }
    void RestoreSupply(float Water, bool bConnected, const FVector& HoseEnd);
    bool ConnectToLake(const ABotanicusWaterSource& Lake);
    float WithdrawStoredWater(float Requested);
    UPROPERTY(EditAnywhere,Category="Refill|Zone") FVector ZoneOffset=FVector(95,0,0);
    /** cuve_d_eau calibration: XY in mesh space, Z clearance above its bottom. */
    UPROPERTY(EditAnywhere,Category="Refill|Zone") FVector FillZoneLocalOffset=FVector(0,105,0);
    UPROPERTY(EditAnywhere,Category="Refill|Zone",meta=(ClampMin="10")) FVector ZoneHalfSize=FVector(55,45,65);
    UPROPERTY(EditAnywhere,Category="Refill|Zone") FRotator CanDockRotation=FRotator::ZeroRotator;
    UPROPERTY(EditAnywhere,Category="Refill|Zone",meta=(ClampMin="100",ClampMax="1000")) float ZoneDisplayDistance=500;
    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Category="Refill") TObjectPtr<USceneComponent> FaucetOutlet;
    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Category="Refill") TObjectPtr<UBoxComponent> FillZone;
    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Category="Refill") TObjectPtr<UBoxComponent> FaucetInteraction;
private:
    UFUNCTION() void OnRep_Station();
    UFUNCTION() void UpdateSupplyVisual();
    UPROPERTY(ReplicatedUsing=UpdateSupplyVisual) float StoredWater = 4.f;
    UPROPERTY(ReplicatedUsing=UpdateSupplyVisual) bool bLakeHose = false;
    UPROPERTY(ReplicatedUsing=UpdateSupplyVisual) FVector LakeHoseEnd = FVector::ZeroVector;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> SupplyHose;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> SupplyHoseCollar;
    void UpdateSupplyHose();
    void SupplyTransformUpdated(USceneComponent* Component,EUpdateTransformFlags Flags,ETeleportType Teleport);
    UPROPERTY() TObjectPtr<USkeletalMesh> LakeTankMesh;
    UPROPERTY() TObjectPtr<UMaterialInterface> LakeShellMaterial;
    UPROPERTY() TObjectPtr<UAnimSequence> LakeFaucetAnimation;
    FVector GetSupplyConnectionLocation() const;
    double GetFaucetServerTime() const;
    float GetFaucetAnimationPosition(double Now) const;
    bool IsFaucetReadyToFlow() const;
    void UpdateFaucetAnimation();
    bool bSupplyInitialized = false;
    virtual void ApplyItemDefinition() override;
    void BuildZone();
    void UpdateStation();
    void SetOpen(bool bOpen);
    void UpdateCosmetics();
    void StopCosmetics();
    void CanTransformUpdated(USceneComponent* Component,EUpdateTransformFlags Flags,ETeleportType Teleport);
    UPROPERTY(VisibleAnywhere) TObjectPtr<UTextRenderComponent> ReserveText;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> ZoneFloor;
    UPROPERTY(VisibleAnywhere) TArray<TObjectPtr<UStaticMeshComponent>> ZoneBorder;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UNiagaraComponent> Stream;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UNiagaraComponent> Splash;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> ZoneMaterial;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> BorderMaterial;
    UPROPERTY(ReplicatedUsing=OnRep_Station) FBotanicusRefillStationState State;
    TWeakObjectPtr<UAudioComponent> FlowVoice;
    FTimerHandle StationTimer;
    FDelegateHandle CanTransformHandle;
    double LastTransferTime=0;
    double LastSplashTime=-1;
    bool bEnding=false;
    bool bWaterChanged=false;
};
