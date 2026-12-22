#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "Interaction/BotanicusInteractable.h"
#include "Gardening/BotanicusGardeningTypes.h"
#include "BotanicusGardeningRobot.generated.h"
class ABotanicusGardeningRobotBase;
class ABotanicusPlantPotActor;
class UNiagaraComponent;
class UStaticMeshComponent;
class USkeletalMesh;
class UAnimInstance;
class UAnimSequence;
struct FBotanicusAutomaticWateringNeed;
class UBotanicusReservoirVisualComponent;
class UBotanicusRobotAudioComponent;
class UBotanicusRobotFaceComponent;
UCLASS()
class BOTANICUS_API ABotanicusGardeningRobot : public ACharacter, public IBotanicusInteractable
{
    GENERATED_BODY()
public:
    ABotanicusGardeningRobot();
    /** The bone mount is calibrated for the active mesh. */
    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Category="Reservoir") TObjectPtr<USceneComponent> WaterTankMount;
    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Category="Reservoir") TObjectPtr<USceneComponent> WaterTankPivot;
    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Category="Robot|Audio") TObjectPtr<UBotanicusRobotAudioComponent> RobotAudio;
    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Category="Robot|Face") TObjectPtr<UBotanicusRobotFaceComponent> RobotFace;
    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Category="Reservoir") TObjectPtr<UBotanicusReservoirVisualComponent> ReservoirVisual;
    virtual void OnConstruction(const FTransform& Transform) override;
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;
    const FBotanicusRobotPresentation& GetPresentation() const{return Presentation;}
    double PresentationNow() const;
    UPROPERTY(EditAnywhere,Category="Robot|Appearance") TSoftObjectPtr<USkeletalMesh> RobotSkeletalMesh;
    UPROPERTY(EditAnywhere,Category="Robot|Animation") TSoftClassPtr<UAnimInstance> RobotAnimationBlueprint;
    UPROPERTY(EditAnywhere,Category="Robot|Animation") TSoftObjectPtr<UAnimSequence> StartRunAnimation;
    UPROPERTY(EditAnywhere,Category="Robot|Animation") TSoftObjectPtr<UAnimSequence> StopRunAnimation;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Replicated,Category="Robot|Animation",meta=(ClampMin="0.01")) float StopRunPlayRate=1.75f;
    UPROPERTY(EditAnywhere,Category="Robot|Animation") TSoftObjectPtr<UAnimSequence> ArmAnimation;
    UPROPERTY(EditAnywhere,Category="Robot|Animation") TSoftObjectPtr<UAnimSequence> WaterAnimation;
    UPROPERTY(EditAnywhere,Category="Robot|Animation") TSoftObjectPtr<UAnimSequence> RunAnimation;
    /** Multiplier for the V2 model, including its attached reservoir. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Robot|Appearance", meta=(ClampMin="0.1", UIMin="0.5", UIMax="2.0"))
    float RobotSizeMultiplier = 1.f;
    UPROPERTY() FVector VisualScale=FVector(.11f);
    UPROPERTY() FRotator VisualRotation=FRotator(0,-90,0);
    UPROPERTY() FVector VisualOffset=FVector(0,0,-41.4888f);
    /** Position and scale of the V2 reservoir in the skeletal mesh's reference pose. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Robot|Reservoir")
    FVector V2ReservoirCenter = FVector(0, -96, 120);
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Robot|Reservoir")
    FVector V2ReservoirScale = FVector(.70f, .70f, 1.02f);
    UPROPERTY(EditAnywhere,Category="Robot|Reservoir") FName ReservoirSocket=TEXT("corps");
    UPROPERTY(EditAnywhere,Category="Robot|Reservoir") FVector ReservoirMeshSpaceCenter=FVector(0,-290,470);
    UPROPERTY(EditAnywhere,Category="Robot|Appearance") FVector OutletMeshSpacePosition=FVector(-275,414,340);
    UPROPERTY(EditAnywhere,Category="Robot|Reservoir") FVector ReservoirScale=FVector(1.7f,1.7f,2.5f);
    UPROPERTY(EditAnywhere,Category="Robot|Appearance") FName OutletSocket=TEXT("poigné");
    UPROPERTY(EditAnywhere, Category="Robot|Watering", meta=(ClampMin="1", Units="s"))
    float WateringStartTimeout = 5.f;

    UPROPERTY(EditAnywhere, Category="Robot|Watering", meta=(ClampMin="0", ClampMax="5"))
    int32 WateringRecoveryMaxAttempts = 2;

    UPROPERTY(EditAnywhere, Category="Robot|Watering", meta=(ClampMin="8", Units="cm"))
    float WateringApproachTolerance = 35.f;

    UPROPERTY(EditAnywhere,Category="Robot|Dock",meta=(ClampMin="5",Units="cm/s")) float DockSpeed=35;
    UPROPERTY(EditAnywhere,Category="Robot|Dock",meta=(ClampMin="10",Units="deg/s")) float DockTurnSpeed=90;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
    virtual FBotanicusInteractionPrompt GetInteractionPrompt_Implementation(AActor* Interactor) const override;
    virtual bool CanInteract_Implementation(AActor* Interactor) const override;
    virtual void Interact_Implementation(AActor* Interactor) override;
    void InitializeRobot(ABotanicusGardeningRobotBase* Base,const FBotanicusGardeningSave& Saved);
    FBotanicusGardeningSave Capture() const;
    void SetEnabled(bool bValue);
    bool IsDocked() const;
    AActor* GetWateringTarget() const {return Target;}
    int32 GetWateringTargetSlot() const {return TargetSlot;}
    UPROPERTY(EditAnywhere,Category="Robot|Whip") TSoftObjectPtr<class UBotanicusRobotContactSurface> WhipContactSurface;
    UPROPERTY(EditAnywhere,Category="Robot|Whip",meta=(ClampMin="0.05",ClampMax="0.4")) float WhipSparkDuration=.3f;
    UPROPERTY(EditAnywhere,Category="Robot|Whip",meta=(ClampMin="1",ClampMax="32")) int32 WhipCyanSparks=10;
    UPROPERTY(EditAnywhere,Category="Robot|Whip",meta=(ClampMin="0",ClampMax="12")) int32 WhipYellowSparks=4;
    UPROPERTY(EditAnywhere,Category="Robot|Whip",meta=(ClampMin="0.1",ClampMax="4")) float WhipSparkSize=2.5f;
    bool CanReceiveWhip() const;
    bool ApplyElectricWhip(AActor* InstigatorActor);
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Robot|Whip",meta=(ClampMin="0",Units="cm")) float WhipBumpDistance=50;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Robot|Whip",meta=(ClampMin="0.01",Units="s")) float WhipBumpDuration=.25f;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Robot|Whip",meta=(ClampMin="0.1",Units="s")) float WhipCooldown=.75f;
    UPROPERTY(EditAnywhere,Category="Robot|Whip") TSoftObjectPtr<class USoundBase> WhipImpactSound;
    UPROPERTY(EditAnywhere,Category="Robot|Whip") TSoftObjectPtr<class UNiagaraSystem> WhipSparks;
    UPROPERTY(EditAnywhere,Category="Robot|Whip",meta=(ClampMin="0")) float WhipVolume=.6f;
    bool CanLaunchRound() const;
    bool LaunchRound();
    bool HasPowerForTask() const;
    FText Describe() const;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Replicated,Category="Robot") FBotanicusGardeningConfig Config;
    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Category="Robot") TObjectPtr<UStaticMeshComponent> Body;
    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Category="Robot") TObjectPtr<USceneComponent> WaterOutlet;
    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Replicated,Category="Robot") FGuid RobotId;
    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Replicated,Category="Robot") TObjectPtr<ABotanicusGardeningRobotBase> Base;
    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Replicated,Category="Robot") float Battery=1;
    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,ReplicatedUsing=OnRep_Water,Category="Robot") float CurrentWater=1;
    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Replicated,Category="Robot") bool bEnabled=true;
    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Replicated,Category="Robot") EBotanicusGardeningState State=EBotanicusGardeningState::Inactive;
private:
    void UpdateRobot();
    void UpdateWhipBump();
    void FinishWhipBump();
    UFUNCTION(NetMulticast,Unreliable) void MulticastWhipImpact(FVector_NetQuantize10 Position,FVector_NetQuantizeNormal Normal);
    FVector WhipDirection=FVector::ZeroVector;
    float WhipApplied=0,WhipDistance=0;
    double NextWhipAllowed=0;
    EBotanicusGardeningState WhipResumeState=EBotanicusGardeningState::SearchingPlant;
    void SetupAnimatedVisual();
    bool bUsingV2Visual = false;
    UPROPERTY() TSoftObjectPtr<UAnimSequence> V2WaterArmAnimation;
    UPROPERTY() TSoftObjectPtr<UBotanicusRobotContactSurface> V2WhipContactSurface;
    const TSoftObjectPtr<UAnimSequence>& GetWaterArmAnimation() const { return bUsingV2Visual ? V2WaterArmAnimation : ArmAnimation; }
    void SetActivity(EBotanicusRobotActivity Activity,float Duration=0,float AnimationStart=0);
    UFUNCTION() void OnRep_Activity();
    bool UpdateActivity(double Now);
    void BeginWaterPreparation();
    void FinishWatering(bool bReturn=false,bool bRetry=false);
    void RecoverWatering(const TCHAR* Reason);
    void RetryWateringApproach();
    void AbandonWateringTarget();
    bool IsWithinWateringReach(const FVector& Soil) const;
    bool GetDockApproach(FVector& Point) const;
    FVector GetDockCenterPoint(const FVector& Approach) const;
    static constexpr float DockPositionTolerance = 2.f;
    TOptional<bool> AvoidanceBeforeDockManeuver;
    bool IsAtDockPosition() const;
    bool DockLaneClear(const FVector& To) const;
    bool bWhipDockRecovery = false;
    void FailDocking();
    float AnimationDuration(const TSoftObjectPtr<UAnimSequence>& Animation) const;
    float StopRunDuration() const {return AnimationDuration(StopRunAnimation)/FMath::Max(.01f,StopRunPlayRate);}
    UPROPERTY(ReplicatedUsing=OnRep_Activity) FBotanicusRobotPresentation Presentation;
    FVector PendingDestination=FVector::ZeroVector,DockDestination=FVector::ZeroVector;
    EBotanicusGardeningState PendingState=EBotanicusGardeningState::SearchingPlant;
    bool bReturnAfterFinish=false;
    double DockLastProgress=0;
    FVector DockLastPosition=FVector::ZeroVector;
    void Search();
    void ReturnToBase();
    void ReleaseTarget();
    bool Navigate(const FVector& Point,EBotanicusGardeningState NextState);
    bool Path(const FVector& Start,const FVector& End,float& Length) const;
    bool Approach(AActor* Pot,int32 Slot,FVector& Point,float& Length, TConstArrayView<FVector> Rejected = {}) const;
    bool HasWaterLine(const FVector& Soil) const;
    bool HasWaterLineFrom(const FVector& Origin, const FVector& Soil, const AActor* Pot) const;
    bool CanWaterFrom(const FVector& Feet, const FVector& Soil, const AActor* Pot) const;
    bool CanWaterFromHere(const FVector& Soil, const AActor* Pot) const;
    bool GetReturnPathLength(const FVector& From, float& Length) const;
    float WateringApproachDistance() const;
    bool CanAfford(float Distance,float Water) const;
    bool HasDockDepartureCharge() const;
    EBotanicusGardeningState GetDockedState() const;
    void AccountResources(float Minutes,float Seconds);
    void FailMove();
    void UpdateCosmetics();
    UFUNCTION() void OnRep_Water();
    bool DropCarriedRobot();
    UFUNCTION() void OnRep_Carrier();
    UPROPERTY(Replicated) TObjectPtr<AActor> Target;
    UPROPERTY(Replicated) int32 TargetSlot=0;
    UPROPERTY(Replicated) FVector WaterTarget=FVector::ZeroVector;
    UPROPERTY(ReplicatedUsing=OnRep_Carrier) TObjectPtr<ACharacter> Carrier;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UNiagaraComponent> Stream;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UNiagaraComponent> Splash;
    TMap<TWeakObjectPtr<AActor>, TMap<int32,double>> RetryAfter;
    TArray<FVector, TInlineAllocator<10>> RejectedWateringPositions;
    int32 WateringRecoveryAttempts = 0;
    int32 LastWaterMoveRequest = INDEX_NONE;
    double WateringPhaseDeadline = 0;
    double LastWaterTransfer = 0;
    bool bRetryAfterFinish = false;
    FVector Destination=FVector::ZeroVector,LastProgressLocation=FVector::ZeroVector;
    double LastUpdate=-1,NextSearch=0,MoveStarted=0,LastProgress=0;
    float LastClock=-1,ReturnPathLength=0;
    UPROPERTY(Replicated) bool bTaskPowerLimited=false;
    bool bFirstWaterPulse=true,bDropping=false;
    int32 MoveFailures=0;
    FTimerHandle UpdateTimer;
};
