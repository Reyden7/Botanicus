#pragma once
#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Visuals/BotanicusPlacementJuiceTypes.h"
#include "Visuals/BotanicusPickupJuiceTypes.h"
#include "Visuals/BotanicusCheckoutVisualTypes.h"
#include "BotanicusJuiceWorldSubsystem.generated.h"
class UBotanicusPlantMotionCatalog;
class UStaticMeshComponent;
class APawn;
class UCurveFloat;
class UMaterialInterface;
class UNiagaraComponent;
class UNiagaraSystem;
class ABotanicusJuiceRelay;
class ABotanicusAudioRelay;
class ABotanicusWateringCanActor;
class ABotanicusCharacter;
class UProceduralMeshComponent;
class UMaterialInstanceDynamic;

USTRUCT()
struct FBotanicusWaterJuice
{
	GENERATED_BODY()

	UPROPERTY() TObjectPtr<UProceduralMeshComponent> Stream;
	UPROPERTY() TObjectPtr<ABotanicusWateringCanActor> RemoteCan;
	bool bDesired=false;
	double NextSplash=0;
	double BucketReleaseAt = -1.;
	FVector BucketLaunch = FVector::ZeroVector;
	bool bBucketImpactPlayed = false;
	bool bBucketMesh = false;
};
USTRUCT()
struct FBotanicusJuiceBurst
{
	GENERATED_BODY()
	UPROPERTY() TObjectPtr<UNiagaraComponent> Component;
	TWeakObjectPtr<AActor> Surface;
	TWeakObjectPtr<AActor> Source;
	double ExpireAt=0;
};
USTRUCT()
struct FBotanicusNoctifloreSpore
{
    GENERATED_BODY()
    UPROPERTY() TObjectPtr<UNiagaraComponent> Component;
    TWeakObjectPtr<UStaticMeshComponent> Foliage;
    TWeakObjectPtr<UObject> Mesh;
    double ExpireAt=0;
    int32 ReservedParticles=0;
};
struct FBotanicusWetnessJuice
{
	TWeakObjectPtr<UObject> Owner;
	TWeakObjectPtr<UMaterialInstanceDynamic> Material;
	float Current=0;
	float Target=0;
};

/** Local cosmetic rendering; cultivation and audio remain independent. */
UCLASS()
class BOTANICUS_API UBotanicusJuiceWorldSubsystem : public UTickableWorldSubsystem
{
    friend class UBotanicusPlacementValidation;
    friend class UBotanicusCashRegisterValidation;
	GENERATED_BODY()
public:
    void StartCheckoutScan(class ABotanicusCashRegisterActor* Register,const struct FBotanicusCheckoutScan& Scan);
    void StopCheckoutScan(const FGuid& Id);
    int32 GetCheckoutBeamCount() const {return CheckoutBeams.Num();}
    int32 GetCheckoutScanCount() const {return CheckoutScansStarted;}

	virtual bool DoesSupportWorldType(EWorldType::Type Type) const override;
	virtual void OnWorldBeginPlay(UWorld& World) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override {RETURN_QUICK_DECLARE_CYCLE_STAT(UBotanicusJuiceWorldSubsystem,STATGROUP_Tickables);}
	virtual bool IsTickable() const override;
    static FBotanicusPickupVisual CapturePickupVisual(AActor* Item,bool bContentsOnly=false);
    static void PickupSucceeded(UWorld* World,APawn* Pawn,FName ItemKey,const FBotanicusPickupVisual& Visual,AActor* CarriedSource=nullptr);
    void ReceivePickup(uint32 Sequence,APawn* Pawn,FName ItemKey,const FBotanicusPickupVisual& Visual,AActor* CarriedSource);
    void RequestPickupHand(APawn* Pawn,FName ItemKey);
    void CancelPickupHand(APawn* Pawn,FName ItemKey);
    void MaskPickupHand(APawn* Pawn,FName ItemKey,AActor* HandActor,bool bContentsOnly=false);
    void AbortPickupSource(AActor* Source);
    void ReceiveAbortPickup(AActor* Source);
    UFUNCTION(BlueprintPure) int32 GetPickupStartedCount() const {return PickupsStarted;}
    UFUNCTION(BlueprintPure) int32 GetPickupFinishedCount() const {return PickupsFinished;}
    UFUNCTION(BlueprintPure) int32 GetPickupCopyCount() const;
    UFUNCTION(BlueprintPure) FVector GetPickupPhaseSample() const;
    /** Reuses the existing successful placement branches and cosmetic relay. */
    static void PlacementSucceeded(AActor* Item, APawn* Placer, bool bContentsOnly = false, bool bPlaySound = true);
    static FVector PlacementHandPosition(APawn* Pawn,FName ExpectedItem);
    void ReceivePlacement(uint32 Sequence,AActor* Item,APawn* Placer,FName ItemKey,const FTransform& Final,const FVector& Start,FName AudioId,bool bContentsOnly=false);
    bool SetPlacementHologram(AActor* Preview,bool bValid);
    void ClearPlacementHologram(AActor* Preview);
    UFUNCTION(BlueprintPure,Category="Botanicus|Placement|Diagnostics") int32 GetPlacementAnimationCount() const {return PlacementAnimations.Num();}
    UFUNCTION(BlueprintPure,Category="Botanicus|Placement|Diagnostics") int32 GetPlacementHologramCount() const {return PlacementHolograms.Num();}
    UFUNCTION(BlueprintPure,Category="Botanicus|Placement|Diagnostics") int32 GetPlacementCopyCount() const;
    UFUNCTION(BlueprintPure,Category="Botanicus|Placement|Diagnostics") int32 GetPlacementStartedCount() const {return PlacementsStarted;}
    UFUNCTION(BlueprintPure,Category="Botanicus|Placement|Diagnostics") int32 GetPlacementFinishedCount() const {return PlacementsFinished;}
    UFUNCTION(BlueprintPure,Category="Botanicus|Placement|Diagnostics") int32 GetPlacementCreatedComponents() const {return PlacementComponentsCreated;}
    UFUNCTION(BlueprintPure,Category="Botanicus|Placement|Diagnostics") int32 GetPlacementDestroyedComponents() const {return PlacementComponentsDestroyed;}
    UFUNCTION(BlueprintPure,Category="Botanicus|Placement|Diagnostics") FVector GetPlacementPhaseSample() const;
    /** Called only by the authoritative simulation / successful inventory branch. */
	static void Growth(AActor* Pot,float Before,float After,UStaticMeshComponent* Foliage);
	static void HarvestSucceeded(AActor* Pot,UStaticMeshComponent* Foliage);
	static void BindFoliage(UStaticMeshComponent* Foliage,bool bAlive=true,bool bNoctiflore=false,float Growth=0.f);
	void ReceiveLifecycle(uint32 Sequence,AActor* Pot,uint8 Event,const FVector& Position);
	UFUNCTION(BlueprintPure,Category="Botanicus|Juice|Diagnostics") int32 GetLifecycleBurstCount() const {return LifecycleBursts;}
	UFUNCTION(BlueprintPure,Category="Botanicus|Juice|Diagnostics") int32 GetLastLifecycleEvent() const {return LastLifecycleEvent;}
	static void PlantSucceeded(AActor* Pot,const FVector& Position);
	static void SetSoilWetness(UObject* Owner,UMaterialInstanceDynamic* Material,float Wetness,float Exponent=.5f);
	static FVector SoilSurface(AActor* Pot,const FVector& Hint);
	void ReceivePlant(uint32 Sequence,AActor* Pot,const FVector& Position);
	UFUNCTION(BlueprintPure,Category="Botanicus|Juice|Diagnostics") int32 GetPlantBurstCount() const {return PlantBursts;}
	UFUNCTION(BlueprintPure,Category="Botanicus|Juice|Diagnostics") int32 GetWaterStartCount() const {return WaterStarts;}
	UFUNCTION(BlueprintPure,Category="Botanicus|Juice|Diagnostics") int32 GetWaterComponentCount() const {return Water.Num();}
	UFUNCTION(BlueprintPure,Category="Botanicus|Juice|Diagnostics") int32 GetActiveWaterCount() const;
	UFUNCTION(BlueprintPure,Category="Botanicus|Juice|Diagnostics") int32 GetActiveBurstCount() const {return Bursts.Num();}
	UFUNCTION(BlueprintPure,Category="Botanicus|Juice|Diagnostics") int32 GetParticleCount() const;
	UFUNCTION(BlueprintPure,Category="Botanicus|Juice|Diagnostics") int32 GetWetnessTransitionCount() const {return WetnessTransitions.Num();}
    UFUNCTION(BlueprintPure,Category="Botanicus|Noctiflore|Diagnostics") int32 GetSporeComponentCount() const {return NoctifloreSpores.Num();}
    UFUNCTION(BlueprintPure,Category="Botanicus|Noctiflore|Diagnostics") int32 GetSporeReservedParticles() const;
    UFUNCTION(BlueprintPure,Category="Botanicus|Noctiflore|Diagnostics") int32 GetSporeParticleCount() const;
    UFUNCTION(BlueprintPure,Category="Botanicus|Noctiflore|Diagnostics") int32 GetNoctifloreCandidateCount() const {return NoctifloreCandidates.Num();}
private:
    void UpdatePickupJuice();
    void ClearPickupJuice();
    UPROPERTY(Transient) TArray<FBotanicusPickupAnimation> PickupAnimations;
    UPROPERTY(Transient) TArray<FBotanicusPickupHandMask> PickupHandMasks;
    UPROPERTY(Transient) TObjectPtr<UCurveFloat> PickupCurve;
    TArray<FBotanicusPickupHandGate> PickupHandGates;
    uint32 LastPickupSequence=0;
    int32 PickupsStarted=0,PickupsFinished=0;

    void UpdateCheckoutBeams();
    void ClearCheckoutBeams();
    UPROPERTY(Transient) TArray<FBotanicusCheckoutBeam> CheckoutBeams;
    UPROPERTY(Transient) TObjectPtr<UMaterialInterface> CheckoutBeamMaterial;
    int32 CheckoutScansStarted=0;

    void UpdatePlacementJuice(float DeltaTime);
    bool BeginPlacementAnimation(const FBotanicusPendingPlacement& Pending);
    void FinishPlacementAnimation(int32 Index,bool bContact);
    void ClearPlacementJuice();
    void RefreshPlacementHologram(AActor* Preview,FBotanicusPlacementHologram& Hologram,float DeltaTime);
    UPROPERTY(Transient) TObjectPtr<UMaterialInterface> PlacementHologramMaterial;
    UPROPERTY(Transient) TMap<TWeakObjectPtr<AActor>,FBotanicusPlacementHologram> PlacementHolograms;
    UPROPERTY(Transient) TArray<FBotanicusPlacementAnimation> PlacementAnimations;
    UPROPERTY(Transient) TObjectPtr<UCurveFloat> PlacementFlightCurve;
    UPROPERTY(Transient) TObjectPtr<UCurveFloat> PlacementGrowthCurve;
    UPROPERTY(Transient) TObjectPtr<UCurveFloat> PlacementBounceCurve;
    TArray<FBotanicusPendingPlacement> PendingPlacements;
    uint32 LastPlacementSequence=0;
    int32 PlacementsStarted=0,PlacementsFinished=0,PlacementComponentsCreated=0,PlacementComponentsDestroyed=0;
    void UpdateNoctiflores();
    void ClearNoctifloreSpores();
    UPROPERTY(Transient) TObjectPtr<UBotanicusPlantMotionCatalog> NoctifloreCatalog;
    UPROPERTY(Transient) TObjectPtr<UNiagaraSystem> SporeSystem;
    UPROPERTY(Transient) TArray<FBotanicusNoctifloreSpore> NoctifloreSpores;
    TMap<TWeakObjectPtr<UStaticMeshComponent>,double> NoctifloreCandidates;
    double NextSporeAt=0;
    void UpdateMotionParameters();
	void ReconcileWater();
	UProceduralMeshComponent* CreateWaterMesh(bool bBucket);
	void UpdateBucketWater(FBotanicusWaterJuice& Visual, ABotanicusCharacter& Character, ABotanicusWateringCanActor* Can);
	UPROPERTY(Transient) TObjectPtr<UBotanicusPlantMotionCatalog> MotionCatalog;
	FVector CachedMotionParameters=FVector(-1,-1,-1);
	uint32 LastLifecycleSequence=0;
	int32 LifecycleBursts=0;
	uint8 LastLifecycleEvent=0;
	void UpdateWater(float DeltaTime);
	void SpawnBurst(AActor* Surface,const FVector& Position,const FLinearColor& Tint,int32 Count,float Size,float Lifetime,float Speed,AActor* Source=nullptr);
	UNiagaraComponent* CreateEffect(UNiagaraSystem* System);
	ABotanicusJuiceRelay* GetRelay();
	FVector ListenerPosition() const;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> WaterStreamMaterial;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> WateringCanFlowMaterial;
	UPROPERTY(Transient) TObjectPtr<UNiagaraSystem> BurstSystem;
	UPROPERTY(Transient) TMap<TWeakObjectPtr<AActor>,FBotanicusWaterJuice> Water;
	UPROPERTY(Transient) TArray<FBotanicusJuiceBurst> Bursts;
	TMap<TWeakObjectPtr<UMaterialInstanceDynamic>,FBotanicusWetnessJuice> WetnessTransitions;
	TWeakObjectPtr<ABotanicusJuiceRelay> Relay;
	TWeakObjectPtr<ABotanicusAudioRelay> AudioRelay;
	FTimerHandle ReconcileTimer;
	uint32 LastPlantSequence=0;
	int32 PlantBursts=0;
	int32 WaterStarts=0;
};
