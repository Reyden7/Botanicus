#pragma once
#include "CoreMinimal.h"
#include "Engine/NetSerialization.h"
#include "Delivery/BotanicusPlaceableItemActor.h"
#include "BotanicusWaterReserveActor.generated.h"
class APawn;
class ABotanicusCharacter;
class UInstancedStaticMeshComponent;
class UProceduralMeshComponent;
class UBotanicusHuntingArmsComponent;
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
USTRUCT()
struct FBotanicusLakeHose
{
    GENERATED_BODY()

    UPROPERTY() TArray<FVector_NetQuantize10> Points;
    UPROPERTY() TArray<FVector_NetQuantize10> Tail;
    UPROPERTY() TArray<uint8> ConnectedBends;
    UPROPERTY() TObjectPtr<APawn> Holder;
    UPROPERTY() bool bConnected = false;
    UPROPERTY() bool bBlocked = false;
    UPROPERTY() double FlowStartedAt = -1.0;
    UPROPERTY() double DroppedAt = -1.0;
    UPROPERTY() FVector_NetQuantize10 DropRear = FVector::ZeroVector;
    UPROPERTY() FVector_NetQuantizeNormal DropAxis = FVector::ForwardVector;
};

/** Existing water supply, operated through a single placed-can slot. */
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
    virtual void Tick(float DeltaSeconds) override;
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
    bool HasLakeHose() const { return Hose.bConnected; }
    bool IsLakeHoseHeld() const { return Hose.Holder != nullptr; }
    bool IsLakeHoseHeldBy(const APawn& Pawn) const { return Hose.Holder.Get() == &Pawn; }
    bool IsLakeHoseBlocked() const { return Hose.bBlocked; }
    float GetStoredWater() const { return StoredWater; }
    FVector GetSupplyConnectionLocation() const;
    bool HasLooseLakeHose() const { return !Hose.bConnected && !Hose.Holder && Hose.Points.Num() > 1; }
    FVector GetLakeHosePickupLocation() const;
    FTransform GetLakeHoseHandGrip(const APawn& Holder) const;
    TArray<FVector> GetSavedHoseRoute() const;
    void RestoreSupply(float Water, bool bConnected, const FVector& OldEnd, const TArray<FVector>& SavedRoute);
    bool TakeLakeHose(APawn& Holder);
    void ReleaseLakeHose(const APawn& Holder);
    bool ConnectToLake(const ABotanicusWaterSource& Lake, APawn& Holder, const FVector& LakeHit);
    float WithdrawStoredWater(float Requested);
    UPROPERTY(EditAnywhere, Category="Refill|Lake", meta=(ClampMin="100", ClampMax="25000", Units="cm"))
    float MaxLakeHoseLength = 20000.f;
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
    static constexpr float WaterCapacity = 4.f;
    UPROPERTY(ReplicatedUsing=UpdateSupplyVisual) float StoredWater = WaterCapacity;
    UPROPERTY(ReplicatedUsing=UpdateSupplyHose) FBotanicusLakeHose Hose;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> SupplyHose;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> SupplyHoseJoints;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> SupplyHoseCollar;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> LakeFlowMesh;
    UPROPERTY() TObjectPtr<UAudioComponent> LakePulseAudio;
    TArray<FVector> RoundedLakeRoute;
    TArray<FVector> LooseHoseGuides;
    TArray<uint8> LooseHoseBends;
    TArray<float> LakeFlowDistances;
    double LakeFlowEpoch = -1.0;
    int32 LastLakePulse = INDEX_NONE;
    int32 DeliveredLakePulses = 0;
    int32 VisibleLakePulses = 0;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> HoseNozzle;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> HoseNozzleLead;
    FVector HoseDropVisualRear = FVector::ZeroVector;
    FVector HoseDropVisualAxis = FVector::ForwardVector;
    TWeakObjectPtr<APawn> VisualHoseHolder;
    double PresentedHoseDropAt = -1.0;
    float HoseTension = 0.f;
    bool bAnimatingHoseDrop = false;
    UPROPERTY() TObjectPtr<USkeletalMesh> HoseArmsMesh;
    UPROPERTY(Transient) TObjectPtr<UBotanicusHuntingArmsComponent> LocalHoseArm;
    FVector LocalHosePalm = FVector::ZeroVector;
    TWeakObjectPtr<ABotanicusCharacter> PresentedHoseHolder;
    FTimerHandle HoseTimer;
    UFUNCTION() void UpdateSupplyHose();
    void BuildLooseHoseRoute(TArray<FVector>& Route);
    void RefreshLakeFlowRoute();
    void SetLakeFlowStart(double StartedAt);
    void UpdateLakeFlow();
    FVector SampleLakeFlowRoute(float Distance) const;
    void DrawLakeFlowPulse(int32 Section, float Center, float Length);
    void UpdateHoseDeployment(bool bTakingHose = false);
    void DropLakeHose();
    void ResetLakeHose();
    void UpdateHoseEndVisual(float DeltaSeconds = 0.f);
    void UpdateDroppedHoseVisual();
    FVector DrawHoseLead(const FVector& Anchor, const FVector& Tip, float Sag, const APawn* IgnoredHolder);
    void UpdateHoseHolderPresentation();
    void CreateLocalHoseArm(ABotanicusCharacter& Holder);
    void DestroyLocalHoseArm();
    FVector GetSupplyHoseJoint() const;
    void SupplyTransformUpdated(USceneComponent* Component,EUpdateTransformFlags Flags,ETeleportType Teleport);
    UPROPERTY() TObjectPtr<USkeletalMesh> LakeTankMesh;
    UPROPERTY() TObjectPtr<UMaterialInterface> LakeShellMaterial;
    UPROPERTY() TObjectPtr<UAnimSequence> LakeFaucetAnimation;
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
