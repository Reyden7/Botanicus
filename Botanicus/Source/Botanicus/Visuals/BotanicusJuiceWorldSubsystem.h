#pragma once
#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Visuals/BotanicusPlacementJuiceTypes.h"
#include "Visuals/BotanicusPickupJuiceTypes.h"
#include "Visuals/BotanicusCheckoutVisualTypes.h"
#include "BotanicusJuiceWorldSubsystem.generated.h"
class UBotanicusPlantMotionCatalog;
class UStaticMeshComponent;
class UStaticMesh;
class UPointLightComponent;
class UDecalComponent;
class UMeshComponent;
class ABotanicusPotSoilVisualActor;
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
	UPROPERTY() TObjectPtr<UNiagaraComponent> Bubbles;
	UPROPERTY() TObjectPtr<ABotanicusWateringCanActor> RemoteCan;
	bool bDesired=false;
	double NextSplash=0;
	double BucketReleaseAt = -1.;
	FVector BucketLaunch = FVector::ZeroVector;
	bool bBucketImpactPlayed = false;
};
struct FBotanicusPotRunoffSite
{
	FVector Entry = FVector::ZeroVector;
	FVector InnerLip = FVector::ZeroVector;
	FVector OuterLip = FVector::ZeroVector;
	FVector Outward = FVector::ZeroVector;
	FVector Across = FVector::ZeroVector;
	FVector Foot = FVector::ZeroVector;
	FVector Normal = FVector::ZeroVector;
	float HalfWidth = 0.f;
	float EdgeShape = 1.f;
};

struct FBotanicusPotDrip
{
	int32 Site = 0;
	double StartedAt = 0.;
	float Flight = 0.f;
	float StartAlong = 0.f;
	float Radius = 0.f;
};

USTRUCT()
struct FBotanicusPotRunoffVisual
{
	GENERATED_BODY()
	UPROPERTY() TObjectPtr<UProceduralMeshComponent> Cascade;
	UPROPERTY() TObjectPtr<UProceduralMeshComponent> Drips;
	UPROPERTY() TObjectPtr<UProceduralMeshComponent> Puddle;
	UPROPERTY() TObjectPtr<UDecalComponent> WetMark;
	TWeakObjectPtr<AActor> Pot;
	TArray<FBotanicusPotRunoffSite> Sites;
	TArray<FBotanicusPotDrip> Drops;
	FVector Anchor = FVector::ZeroVector;
	float RimRadius = 0.f;
	float Volume = 0.f;
	float Flow = 0.f;
	double LastPour = -1000.;
	double NextMeshUpdate = 0.;
	double NextDrip = 0.;
	int32 DripSite = 0;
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
USTRUCT()
struct FBotanicusShadowPlantVisual
{
	GENERATED_BODY()

	UPROPERTY() TObjectPtr<UStaticMeshComponent> Penumbra;
	UPROPERTY() TObjectPtr<UNiagaraComponent> Motes[2];
	FVector Radii = FVector::ZeroVector;
	double NextRelease = 0.0;
	int32 NextColour = 0;
	bool bUpperLayer = false;
};

USTRUCT()
struct FBotanicusFirePlantVisual
{
	GENERATED_BODY()

	UPROPERTY() TObjectPtr<UStaticMeshComponent> Plume;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> PlumeMaterial;
	UPROPERTY() TObjectPtr<UPointLightComponent> Glow;
	FVector Radii = FVector::ZeroVector;
	float Strength = 1.f;
	float Speed = 1.f;
	float Phase = 0.f;
};

USTRUCT()
struct FBotanicusWaterPlantVisual
{
	GENERATED_BODY()

	UPROPERTY() TObjectPtr<UStaticMeshComponent> Mist;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> MistMaterial;
	FVector Radii = FVector::ZeroVector;
	FName PlantKey;
};

struct FBotanicusIcePlantSurface
{
	TWeakObjectPtr<UStaticMeshComponent> Pot;
	TWeakObjectPtr<UProceduralMeshComponent> SoilMesh;
	FVector LocalSoilCentre = FVector::ZeroVector;
	FVector2D SoilRadii = FVector2D::ZeroVector;
};

USTRUCT()
struct FBotanicusIcePlantVisual
{
	GENERATED_BODY()

	UPROPERTY() TObjectPtr<UProceduralMeshComponent> Snow;
	FBox SoilBounds = FBox(ForceInit);
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Mist;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> MistMaterial;
	UPROPERTY() TObjectPtr<UNiagaraComponent> Flakes[3];
	FVector MistRadii = FVector::ZeroVector;
	double NextRelease = 0.0;
	int32 NextLayer = 0;
};

USTRUCT()
struct FBotanicusIceGroundVisual
{
	GENERATED_BODY()

	UPROPERTY() TObjectPtr<UDecalComponent> Decal;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> Material;
	FVector LastBase = FVector::ZeroVector;
	FVector2D Footprint = FVector2D::ZeroVector;
	double NextTrace = 0.0;
	float Yaw = 0.f;
};

struct FBotanicusNormalPlantSource
{
	FName PlantKey;
	float Growth = 0.f;
};

USTRUCT()
struct FBotanicusNormalPlantVisual
{
	GENERATED_BODY()

	UPROPERTY() TObjectPtr<UNiagaraComponent> Pollen[2];
	FName PlantKey;
	FRandomStream Random;
	double NextRelease = 0.0;
	int32 NextLayer = 0;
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
	UBotanicusJuiceWorldSubsystem();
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
    UFUNCTION(BlueprintPure,Category="Botanicus|Placement|Diagnostics") int32 GetGroundPlacementDustCount() const { return GroundPlacementDustCount; }
    UFUNCTION(BlueprintPure,Category="Botanicus|Placement|Diagnostics") int32 GetPlacementStartedCount() const {return PlacementsStarted;}
    UFUNCTION(BlueprintPure,Category="Botanicus|Placement|Diagnostics") int32 GetPlacementFinishedCount() const {return PlacementsFinished;}
    UFUNCTION(BlueprintPure,Category="Botanicus|Placement|Diagnostics") int32 GetPlacementCreatedComponents() const {return PlacementComponentsCreated;}
    UFUNCTION(BlueprintPure,Category="Botanicus|Placement|Diagnostics") int32 GetPlacementDestroyedComponents() const {return PlacementComponentsDestroyed;}
    UFUNCTION(BlueprintPure,Category="Botanicus|Placement|Diagnostics") FVector GetPlacementPhaseSample() const;
    /** Called only by the authoritative simulation / successful inventory branch. */
	static void Growth(AActor* Pot,float Before,float After,UStaticMeshComponent* Foliage);
	static void HarvestSucceeded(AActor* Pot,UStaticMeshComponent* Foliage);
	static void DeadPlantDiscarded(AActor* Pot, const FVector& Position);
	static void PlantUprooted(AActor* Pot, const FVector& Position);
	static bool SetPlantCharred(UStaticMeshComponent* Foliage, bool bCharred, bool bWilt = false);
	static void ApplyFallbackWilt(UStaticMeshComponent* Stem, UStaticMeshComponent* Foliage,
		const FVector& Base, float VisualSize, bool bDead);
	static void BindFoliage(UStaticMeshComponent* Foliage,bool bAlive=true,bool bNoctiflore=false,float Growth=0.f);
	static void SetShadowPlant(UStaticMeshComponent* Foliage, bool bActive);
	static void SetFirePlant(UStaticMeshComponent* Foliage, bool bActive);
	static void SetMaturePlantEffect(UStaticMeshComponent* Foliage, const TSoftObjectPtr<UNiagaraSystem>& Effect);
	static void SetWaterPlant(UStaticMeshComponent* Foliage, FName PlantKey);
	static void SetNormalPlant(UStaticMeshComponent* Foliage, FName PlantKey, float Growth);
	static void SetIcePlant(UStaticMeshComponent* Foliage, UStaticMeshComponent* Pot, bool bActive,
		const FVector& SoilCentre, const FVector2D& SoilRadii, const ABotanicusPotSoilVisualActor* SoilShape = nullptr);
	void ReceiveLifecycle(uint32 Sequence,AActor* Pot,uint8 Event,const FVector& Position);
	UFUNCTION(BlueprintPure,Category="Botanicus|Juice|Diagnostics") int32 GetLifecycleBurstCount() const {return LifecycleBursts;}
	UFUNCTION(BlueprintPure,Category="Botanicus|Juice|Diagnostics") int32 GetLastLifecycleEvent() const {return LastLifecycleEvent;}
	static void PlantSucceeded(AActor* Pot,const FVector& Position);
	static void SetSoilWetness(UObject* Owner,UMaterialInstanceDynamic* Material,float Wetness,float Exponent=.5f);
	static FVector SoilSurface(AActor* Pot,const FVector& Hint);
	void ReceivePlant(uint32 Sequence,AActor* Pot,const FVector& Position);
	void ReceiveWateringSuccess(AActor* Pot, const FVector& Position);
	void ReceivePotOverflow(AActor* Pot, const FBox& LocalBounds, const FVector2D& WaterCentre,
		const FVector2D& WaterRadii, bool bSquare, float Excess);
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
    void FinishPlacementAnimation(int32 Index);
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
    int32 GroundPlacementDustCount = 0;
    void PlayGroundPlacementDust(AActor* Item);
    void UpdateNoctiflores();
    void ClearNoctifloreSpores();
    UPROPERTY(Transient) TObjectPtr<UBotanicusPlantMotionCatalog> NoctifloreCatalog;
    UPROPERTY(Transient) TObjectPtr<UNiagaraSystem> SporeSystem;
    UPROPERTY(Transient) TArray<FBotanicusNoctifloreSpore> NoctifloreSpores;
    TMap<TWeakObjectPtr<UStaticMeshComponent>,double> NoctifloreCandidates;
    double NextSporeAt=0;
	void UpdateShadowPlants();
	void ClearShadowPlants();
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> ShadowPlantMaterial;
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> PlantEffectSphere;
	UPROPERTY(Transient) TMap<TWeakObjectPtr<UStaticMeshComponent>, FBotanicusShadowPlantVisual> ShadowPlantVisuals;
	TSet<TWeakObjectPtr<UStaticMeshComponent>> ShadowPlantCandidates;
	void UpdateNormalPlants();
	void ClearNormalPlants();
	UPROPERTY(Transient) TObjectPtr<UBotanicusPlantMotionCatalog> NormalPlantCatalog;
	UPROPERTY(Transient) TObjectPtr<UNiagaraSystem> NormalPollenSystem;
	UPROPERTY(Transient) TMap<TWeakObjectPtr<UStaticMeshComponent>, FBotanicusNormalPlantVisual> NormalPlantVisuals;
	TMap<TWeakObjectPtr<UStaticMeshComponent>, FBotanicusNormalPlantSource> NormalPlantCandidates;
	void UpdateWaterPlants();
	void ClearWaterPlants();
	UPROPERTY(Transient) TObjectPtr<UBotanicusPlantMotionCatalog> WaterPlantCatalog;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> WaterPlantMist;
	UPROPERTY(Transient) TMap<TWeakObjectPtr<UStaticMeshComponent>, FBotanicusWaterPlantVisual> WaterPlantVisuals;
	TMap<TWeakObjectPtr<UStaticMeshComponent>, FName> WaterPlantCandidates;
	void UpdateIcePlants();
	void ClearIcePlants();
	void UpdateIceGround(UStaticMeshComponent& Pot, double Now);
	void UpdateIceSnow(FBotanicusIcePlantVisual& Visual, const FBotanicusIcePlantSurface& Surface,
		UStaticMeshComponent& Pot, const FTransform& OwnerTransform);
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> IceGroundMaterial;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> IceSnowMaterial;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> IceMistMaterial;
	UPROPERTY(Transient) TObjectPtr<UBotanicusPlantMotionCatalog> IceFoliageCatalog;
	UPROPERTY(Transient) TObjectPtr<UNiagaraSystem> IceFlakeSystem;
	UPROPERTY(Transient) TMap<TWeakObjectPtr<UStaticMeshComponent>, FBotanicusIcePlantVisual> IcePlantVisuals;
	UPROPERTY(Transient) TMap<TWeakObjectPtr<UStaticMeshComponent>, FBotanicusIceGroundVisual> IceGroundVisuals;
	TMap<TWeakObjectPtr<UStaticMeshComponent>, FBotanicusIcePlantSurface> IcePlantCandidates;
	struct FMaturePlantReplay
	{
		double NextActionAt = 0.0;
		bool bWaiting = false;
	};
	TMap<TWeakObjectPtr<UNiagaraComponent>, FMaturePlantReplay> MaturePlantReplays;
	void UpdateMaturePlantReplays(double Now);
	void UpdateFirePlants();
	void ClearFirePlants();
	void ApplyMagmoraLava(UStaticMeshComponent& Foliage);
	UPROPERTY(Transient) TObjectPtr<UBotanicusPlantMotionCatalog> MagmoraLavaCatalog;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> CharredPlantMaterial;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> FirePlantMaterial;
	UPROPERTY(Transient) TMap<TWeakObjectPtr<UStaticMeshComponent>, FBotanicusFirePlantVisual> FirePlantVisuals;
	TSet<TWeakObjectPtr<UStaticMeshComponent>> FirePlantCandidates;
    void UpdateMotionParameters();
	void ReconcileWater();
	UProceduralMeshComponent* CreateBucketWaterMesh();
	void UpdateBucketWater(FBotanicusWaterJuice& Visual, ABotanicusCharacter& Character, ABotanicusWateringCanActor* Can);
	UPROPERTY(Transient) TObjectPtr<UBotanicusPlantMotionCatalog> MotionCatalog;
	FVector CachedMotionParameters=FVector(-1,-1,-1);
	uint32 LastLifecycleSequence=0;
	int32 LifecycleBursts=0;
	uint8 LastLifecycleEvent=0;
	void UpdateWater(float DeltaTime);
	void UpdatePotRunoff(double Now);
	void SpawnBurst(AActor* Surface,const FVector& Position,const FLinearColor& Tint,int32 Count,float Size,float Lifetime,float Speed,AActor* Source=nullptr);
	UNiagaraComponent* CreateEffect(UNiagaraSystem* System);
	ABotanicusJuiceRelay* GetRelay();
	FVector ListenerPosition() const;
	UPROPERTY(Transient) TObjectPtr<UNiagaraSystem> WaterSystem;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> WaterStreamMaterial;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> WateringCanFlowMaterial;
	UPROPERTY(Transient) TObjectPtr<UNiagaraSystem> BurstSystem;
	UPROPERTY() TObjectPtr<UMaterialInterface> WetFloorMaterial;
	UPROPERTY() TObjectPtr<UMaterialInterface> PotRunoffMaterial;
	UPROPERTY(Transient) TArray<FBotanicusPotRunoffVisual> PotRunoff;
	UPROPERTY(Transient) TObjectPtr<UNiagaraSystem> GroundPlacementDustSystem;
	UPROPERTY(Transient) TObjectPtr<UNiagaraSystem> DeadPlantAshSystem;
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
