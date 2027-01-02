#pragma once
#include "CoreMinimal.h"
#include "Delivery/BotanicusPlaceableItemActor.h"
#include "BotanicusMultiToolActor.generated.h"

class UAnimSequence;
class UAudioComponent;
class USoundBase;
class USkeletalMesh;
class UNiagaraSystem;
struct FMinimalViewInfo;

UENUM(BlueprintType)
enum class EBotanicusMultiToolMode : uint8 {Neutral, Cutter, Shovel, ElectricWhip, Scissors, Vacuum};

/** One inventory item. Mode changes only affect this reusable presentation. */
UCLASS()
class BOTANICUS_API ABotanicusMultiToolActor : public ABotanicusPlaceableItemActor
{
    GENERATED_BODY()
public:
    ABotanicusMultiToolActor();
    virtual void OnConstruction(const FTransform& Transform) override;
    virtual void ApplyItemDefinition() override;
    virtual void BeginPlay() override;
    float GetHeldVisualRadius() const;

    UPROPERTY(EditDefaultsOnly, Category="MultiTool|Transformation")
    TObjectPtr<USkeletalMesh> TransformationMesh;

    UPROPERTY(EditDefaultsOnly, Category="MultiTool|Transformation")
    TMap<EBotanicusMultiToolMode, TObjectPtr<UAnimSequence>> DeploymentAnimations;
    UPROPERTY(EditDefaultsOnly, Category="MultiTool|Transformation")
    FTransform TransformationOffset = FTransform(FRotator(0.f, 90.f, 0.f));
    void EnableHeldVisualTransforms();
    bool PresentInView(const FMinimalViewInfo& View, const TOptional<FTransform>& TapeContact = {},
        float DeltaSeconds = 0.f);
    void PlayPlantUse(EBotanicusMultiToolMode PlantMode);

    UPROPERTY(EditDefaultsOnly, Category="MultiTool|Vue FPS", meta=(DisplayName="Echelle de l'ensemble", ClampMin="0.20", UIMin="0.35", UIMax="1.0"))
    float HeldScale = .60f;

    UPROPERTY(EditDefaultsOnly, Category="MultiTool|Vue FPS", meta=(DisplayName="Position de l'ensemble", ToolTip="X avance l'ensemble, Y le deplace vers la droite et Z vers le haut."))
    FVector FirstPersonGripOffset = FVector(78, 48, -34);

    UPROPERTY(EditDefaultsOnly, Category="MultiTool|Vue FPS", meta=(DisplayName="Orientation de l'ensemble", ToolTip="Rotation appliquee a la main et a l'outil autour de la prise, dans la vue FPS."))
    FRotator FirstPersonOrientationOffset = FRotator::ZeroRotator;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="MultiTool|Vue FPS", meta=(DisplayName="Prise main FPS"))
    TObjectPtr<USceneComponent> FirstPersonHandMount;

    UPROPERTY(EditDefaultsOnly, Category="MultiTool|Grip")
    TSoftObjectPtr<USkeletalMesh> FirstPersonArmMesh;

    UPROPERTY(EditDefaultsOnly, Category="MultiTool|Grip")
    TSoftObjectPtr<UAnimSequence> FirstPersonThumbPress;

    UPROPERTY(EditDefaultsOnly, Category="MultiTool|Vue FPS")
    TSoftObjectPtr<UAnimSequence> ScissorsCutAnimation;

    UPROPERTY(EditDefaultsOnly, Category="MultiTool|Transformation")
    TSoftObjectPtr<UNiagaraSystem> TransformationEffect;

    UPROPERTY(EditDefaultsOnly, Category="MultiTool|Transformation")
    TObjectPtr<USoundBase> DeploymentSound;

    UPROPERTY(EditDefaultsOnly, Category="MultiTool|Transformation")
    TObjectPtr<USoundBase> RetractionSound;

    UPROPERTY(EditDefaultsOnly, Category="MultiTool|Grip")
    FTransform CutterHeldTransform;

    UPROPERTY(EditDefaultsOnly, Category="MultiTool|Grip")
    FTransform ShovelHeldTransform;

    UPROPERTY(EditDefaultsOnly, Category="MultiTool|Grip")
    FTransform WhipHeldTransform;
    virtual bool UsesDedicatedHeldPresentation() const override { return true; }
    virtual void EquipForRobot(ABotanicusCharacter* Carrier, EBotanicusHeldItemSource Source,
        const FBotanicusHeldItemSettings& Catalogue = {}) override;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="MultiTool|Grip")
    TObjectPtr<USceneComponent> ShovelRightHandGrip;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="MultiTool|Grip")
    TObjectPtr<USceneComponent> WhipRightHandGrip;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="MultiTool|Grip")
    TObjectPtr<USceneComponent> AnimatedRightHandGrip;
    void PlayWhipSwing();
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Category="MultiTool") TObjectPtr<USceneComponent> WhipVisualRoot;
    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Category="MultiTool") TArray<TObjectPtr<UStaticMeshComponent>> WhipSegments;
    UFUNCTION(BlueprintCallable,Category="MultiTool") void SetMultiToolMode(EBotanicusMultiToolMode NewMode);
    UFUNCTION(BlueprintPure,Category="MultiTool") EBotanicusMultiToolMode GetMultiToolMode() const {return Mode;}
    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Category="MultiTool") TObjectPtr<USceneComponent> ToolVisualRoot;
    /** Reuses the animated component provided by the existing item base class. */
    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Category="MultiTool") TObjectPtr<USkeletalMeshComponent> MultiToolSkeletalMesh;
    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Category="MultiTool") TObjectPtr<UStaticMeshComponent> CutterMesh_Temporary;
    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Category="MultiTool") TObjectPtr<UStaticMeshComponent> ShovelMesh_Temporary;
    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Category="MultiTool") TObjectPtr<USceneComponent> InteractionPoint;
    UFUNCTION(BlueprintImplementableEvent,Category="MultiTool") void OnMultiToolModeChanged(EBotanicusMultiToolMode PreviousMode,EBotanicusMultiToolMode NewMode);
private:
    void RefreshVisuals();
    void UpdateWhipSwing();
    void RefreshTransformation();
    void FinishRetraction();
    void InitializeViewArm(bool bEditorPreview = false);
    void PlayThumbPress();
    bool IsDeployedInMode(EBotanicusMultiToolMode ToolMode) const;
    float UpdatePlantUse();
    void PositionAtTape(const FMinimalViewInfo& View, const TOptional<FTransform>& TapeContact,
        float DeltaSeconds, FVector& Location, FQuat& Rotation);
    EBotanicusMultiToolMode PlantUseMode = EBotanicusMultiToolMode::Neutral;
    double PlantUseStartedAt = -1.;
    float PlantUseDuration = 0.f;
    FTransform CutterCutPose;
    float CutterCutBlend = 0.f;
    float CutterDirectionSign = 1.f;
    void ScheduleTransformationEffect(bool bRetracting, float Duration);
    void PlayTransformationEffect(bool bRetracting);
    FTimerHandle TransformationEffectTimer;
    void PlayTransformationSound(bool bRetracting, float AnimationLength, float Remaining);
    void StopTransformationSound();
    TWeakObjectPtr<UAudioComponent> ActiveTransformationSound;

    UPROPERTY(VisibleAnywhere, Category="MultiTool|Vue FPS")
    TObjectPtr<USkeletalMeshComponent> ViewArm;
    EBotanicusMultiToolMode DisplayedMode = EBotanicusMultiToolMode::Neutral;
    FTimerHandle RetractionTimer;
    double SwingStarted=-1;
    FTimerHandle SwingTimer;
    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Category="MultiTool",meta=(AllowPrivateAccess="true")) EBotanicusMultiToolMode Mode=EBotanicusMultiToolMode::Neutral;
};
