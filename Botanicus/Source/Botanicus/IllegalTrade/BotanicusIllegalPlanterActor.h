// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Delivery/BotanicusPlaceableItemActor.h"
#include "BotanicusIllegalPlanterActor.generated.h"

class UBotanicusSoilPourComponent;
class UChildActorComponent;
class UStaticMeshComponent;
class UTextRenderComponent;
class UWidgetComponent;
class ABotanicusCharacter;
class ABotanicusClandestineDoor;
struct FBotanicusAutomaticWateringNeed;

USTRUCT(BlueprintType)
struct BOTANICUS_API FBotanicusIllegalPlantSlotState
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	FName PlantId = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0.0", ClampMax="1.0"))
	float GrowthProgress = 0.0f;

	/** Water belongs to this plant, never to the whole planter. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0.0"))
	float WaterAmount = 0.0f;

    // Sampled once on the server and replicated with the slot. Zero for older saves.
    UPROPERTY() FVector PlantPlacementVariation = FVector::ZeroVector;
};

/** Four-slot MVP planter for the simplified clandestine crop loop. */
UCLASS(Blueprintable)
class BOTANICUS_API ABotanicusIllegalPlanterActor
	: public ABotanicusPlaceableItemActor
{
	GENERATED_BODY()

public:
    int32 GetAutomaticWateringSlotCount() const {return PlantSlots.Num();}
    bool IsAutomaticWateringMature(int32 Slot) const;
    bool IsAutomaticWateringAllowed() const;
    bool GetAutomaticWateringNeed(int32 Slot,float Ratio,FBotanicusAutomaticWateringNeed& Out) const;
    float ApplyAutomaticWater(int32 Slot,float Ratio,float AvailableUnits,bool bFirstPulse);
    int32 FindWaterImpactSlot(const FVector& SoilImpact) const;
    void ApplyWaterImpact(int32 Slot, float WaterUnits);
	ABotanicusIllegalPlanterActor();

	virtual void BeginPlay() override;
    virtual void OnConstruction(const FTransform& Transform) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual FBotanicusInteractionPrompt GetInteractionPrompt_Implementation(AActor* Interactor) const override;
	virtual bool CanInteract_Implementation(AActor* Interactor) const override;
	virtual void Interact_Implementation(AActor* Interactor) override;
	void BeginPrimaryUse(AActor* Interactor);
    bool ResolveHarvestTarget(const AActor* Interactor, int32& Slot) const;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Botanicus|Soil") TObjectPtr<UBotanicusSoilPourComponent> SoilPour;
	void EndPrimaryUse(AActor* Interactor);

	UFUNCTION(BlueprintPure, Category="Botanicus|Illegal Trade")
	int32 GetPlanterLevel() const { return PlanterLevel; }

	UFUNCTION(BlueprintPure, Category="Botanicus|Illegal Trade")
	int32 GetSoilUnits() const { return SoilUnits; }
    TArray<float> GetSoilLevels() const { return SlotSoilLevels; }
    void RestoreSoilLevels(const TArray<float>& Levels);
    UFUNCTION(BlueprintPure, Category="Botanicus|Soil") float GetSoilFillRatio() const;
    UFUNCTION(BlueprintPure, Category="Botanicus|Soil") float GetSoilVisualHeight() const;
    FVector GetSoilPourTarget(const APawn* Source) const;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Botanicus|Soil", meta=(Units="cm", ToolTip="Hauteur locale du fond visuel, sans changer les emplacements logiques."))
    float SoilVisualMinHeight = 15.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Botanicus|Soil", meta=(Units="cm", ToolTip="Hauteur locale maximale du terreau. Choisir une valeur à l'intérieur des parois; ne change ni leur taille ni la quantité stockée."))
    float SoilVisualMaxHeight = 80.f;

    // Multipliers relative to this Blueprint's original container dimensions.
    UPROPERTY(EditDefaultsOnly, Category="Botanicus|Dimensions", meta=(ClampMin="0.25", UIMin="0.25", UIMax="2.0"))
    float PlanterLengthScale = 1.f;

    UPROPERTY(EditDefaultsOnly, Category="Botanicus|Dimensions", meta=(ClampMin="0.25", UIMin="0.25", UIMax="2.0"))
    float PlanterWidthScale = 1.f;

    UPROPERTY(EditDefaultsOnly, Category="Botanicus|Dimensions", meta=(ClampMin="0.25", UIMin="0.25", UIMax="2.0"))
    float PlanterHeightScale = 1.f;

    UPROPERTY(EditDefaultsOnly, Category="Botanicus|Plant Placement", meta=(ClampMin="0", Units="cm"))
    float PlantEdgeMargin = 5.f;

    UPROPERTY(EditDefaultsOnly, Category="Botanicus|Plant Placement")
    bool bEnableRandomPlantPlacement = true;

    UPROPERTY(EditDefaultsOnly, Category="Botanicus|Plant Placement", meta=(ClampMin="0", Units="cm"))
    float PlantRandomOffsetX = 5.f;

    UPROPERTY(EditDefaultsOnly, Category="Botanicus|Plant Placement", meta=(ClampMin="0", Units="cm"))
    float PlantRandomOffsetY = 5.f;

    UPROPERTY(EditDefaultsOnly, Category="Botanicus|Plant Placement", meta=(ClampMin="0", ClampMax="0.5", Units="cm"))
    float PlantRandomOffsetZ = 0.5f;

    UPROPERTY(EditAnywhere, Category="Botanicus|Soil|Editor Preview", meta=(ClampMin="0",ClampMax="1",ToolTip="Prévisualisation dans l'éditeur uniquement. En jeu, la quantité réelle est utilisée."))
    float SoilVisualPreviewFillRatio = 1.f;
    FVector GetSoilSurfaceForSlot(int32 Slot) const;

	UFUNCTION(BlueprintPure, Category="Botanicus|Illegal Trade")
	/** Total water retained for legacy saves and aggregate status displays. */
	float GetWaterAmount() const;

	UFUNCTION(BlueprintPure, Category="Botanicus|Illegal Trade")
	TArray<FBotanicusIllegalPlantSlotState> GetPlantSlots() const { return PlantSlots; }

	void RestoreIllegalPlanterState(
		int32 InLevel,
		int32 InSoilUnits,
		float InWaterAmount,
		const TArray<FBotanicusIllegalPlantSlotState>& InSlots);

	void SetAllGrowthForDevelopment(float NormalizedGrowth);
	void FillWaterForDevelopment();

protected:
	virtual void ApplyItemDefinition() override;

private:
    friend class UBotanicusPlantContextSubsystem;
    mutable TWeakObjectPtr<ABotanicusClandestineDoor> AutomaticWateringDoor;
	enum class EPrimaryUseMode : uint8
	{
		None,
		FillSoil,
		Water
	};

	UFUNCTION()
	void OnRep_PlanterState();

	void EnsureSlotCount();
	FVector GetSlotLocalLocation(int32 SlotIndex) const;
	void RefreshVisuals();
	void RefreshGrowthWidgets();
	void ScheduleAutosave();
	int32 ResolveAimedSlot(AActor* Interactor) const;
	bool IsInteractorStillTargeting(AActor* Interactor) const;
	bool UpdatePrimaryUse(float DeltaSeconds);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UChildActorComponent> SoilShapeVisual;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UStaticMeshComponent> LeftWallVisual;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UStaticMeshComponent> RightWallVisual;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UStaticMeshComponent> FrontWallVisual;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UStaticMeshComponent> BackWallVisual;

	UPROPERTY(VisibleAnywhere, Category="Components")
	TArray<TObjectPtr<UStaticMeshComponent>> PlantVisuals;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta=(AllowPrivateAccess="true"))
	TArray<TObjectPtr<UWidgetComponent>> PlantGrowthWidgets;

	UPROPERTY(VisibleAnywhere, Category="Components")
	TObjectPtr<UTextRenderComponent> StatusText;

	/** Interior dimensions of the soil surface. Editable on BP_Item_IllegalPlanter. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Botanicus|Illegal Planter|Visuals", meta=(AllowPrivateAccess="true", ClampMin="1.0", Units="cm"))
	FVector2D SoilHalfExtent = FVector2D(84.0f, 44.0f);

	/** Height of a completely filled soil volume. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Botanicus|Illegal Planter|Visuals", meta=(AllowPrivateAccess="true", ClampMin="1.0", Units="cm"))
	float SoilVolumeHeight = 65.0f;

	/** Local Z at the bottom of the interior planter volume. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Botanicus|Illegal Planter|Visuals", meta=(AllowPrivateAccess="true", Units="cm"))
	float SoilBottomHeight = 15.0f;

	/** Clear space between the top of each plant and the bottom of its widget. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Botanicus|Illegal Planter|UI", meta=(AllowPrivateAccess="true", ClampMin="0.0", Units="cm"))
	float PlantGrowthWidgetClearance = 10.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Botanicus|Illegal Planter|UI", meta=(AllowPrivateAccess="true", ClampMin="0.01", ClampMax="1.0"))
	float PlantGrowthWidgetScale = 0.12f;

	UPROPERTY(ReplicatedUsing=OnRep_PlanterState)
	int32 PlanterLevel = 1;

	UPROPERTY(ReplicatedUsing=OnRep_PlanterState)
	int32 SoilUnits = 0;
    UPROPERTY(ReplicatedUsing=OnRep_PlanterState) TArray<float> SlotSoilLevels;
    // Internal component references. The Blueprint Details panel must not expand their child templates.
    UPROPERTY() TArray<TObjectPtr<UChildActorComponent>> SlotSoilVisuals;
    bool IsSlotSoilFull(int32 Slot) const { return SlotSoilLevels.IsValidIndex(Slot) && SlotSoilLevels[Slot]>=1.f; }
    float SoilReplicationElapsed=0;
    void RefreshSlotSoil();
    FVector GetPlanterDimensionScale() const;
    FVector2D GetPlanterSoilExtent() const;
    FVector2D GetPlanterSoilHeightRange() const;
    void RefreshPlanterDimensions();


	UPROPERTY(ReplicatedUsing=OnRep_PlanterState)
	TArray<FBotanicusIllegalPlantSlotState> PlantSlots;

	TWeakObjectPtr<ABotanicusCharacter> ActivePrimaryUser;
	EPrimaryUseMode ActivePrimaryUseMode = EPrimaryUseMode::None;
	int32 ActiveWaterSlotIndex = INDEX_NONE;

	int32 LastReplicatedGrowthBucket = INDEX_NONE;
	int32 LastAutosaveGrowthBucket = INDEX_NONE;
	int32 LastAutosaveWaterBucket = INDEX_NONE;
};
