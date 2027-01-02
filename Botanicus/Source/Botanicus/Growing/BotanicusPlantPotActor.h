// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Delivery/BotanicusPlaceableItemActor.h"
#include "Growing/BotanicusPlantCatalog.h"
#include "BotanicusPlantPotActor.generated.h"

class UAudioComponent;
class UBotanicusSoilPourComponent;
class UStaticMeshComponent;
class UMeshComponent;
class UTextRenderComponent;
class UWidgetComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UProceduralMeshComponent;
class USoundBase;
struct FBotanicusAutomaticWateringNeed;
class UChildActorComponent;
class UBotanicusPlantEnvironmentAlertWidget;
class UBotanicusPlantEnvironmentDebugWidget;
class ABotanicusCarnivoreBlockout;
class ABotanicusCarnivoreMobile;
class UBoxComponent;
class UBotanicusQuickBarComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FBotanicusCarnivoreVisualEvent, int32, Slot, EBotanicusCarnivoreVisualEvent, Event);

UCLASS()
class BOTANICUS_API ABotanicusPlantPotActor
	: public ABotanicusPlaceableItemActor
{
	GENERATED_BODY()

public:
    virtual int32 GetAutomaticWateringSlotCount() const {return 1;}
    virtual bool IsAutomaticWateringMature(int32 Slot) const {return Slot==0 && IsMature();}
    virtual bool GetAutomaticWateringNeed(int32 Slot,float Ratio,FBotanicusAutomaticWateringNeed& Out) const;
    virtual float ApplyAutomaticWater(int32 Slot,float Ratio,float AvailableUnits,bool bFirstPulse);
	ABotanicusPlantPotActor();
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(
		TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual FBotanicusInteractionPrompt
		GetInteractionPrompt_Implementation(
			AActor* Interactor) const override;
	virtual bool CanInteract_Implementation(
		AActor* Interactor) const override;
	virtual void Interact_Implementation(AActor* Interactor) override;
	virtual void ConfigureAsLocalPreview(bool bIsValid) override;
	virtual void ApplyItemDefinition() override;

	/** Starts the left-mouse action selected by the player's quickbar item. */
	virtual void BeginPrimaryUse(AActor* Interactor);

	/** Stops a held soil-filling or watering action. */
	virtual void EndPrimaryUse(AActor* Interactor);

	void RestoreGrowingState(
		bool bInHasSoil,
		FName InPlantKey,
		float InWaterLevel,
		float InGrowthProgress,
		float InCareScore,
		bool bInElementalDead = false,
		const FBotanicusPlantDiseaseState& InDiseaseState =
			FBotanicusPlantDiseaseState(),
		const FBotanicusCarnivoreState& InCarnivoreState = FBotanicusCarnivoreState(),
		float InPlantVisualSize = 0.0f);

	/** True only when there is enough soil to plant or repot. */
	bool HasSoil() const { return IsSoilFull(); }
	void GetPlantInteractionMeshes(TArray<UMeshComponent*>& Out) const;
	FName GetPlantKey() const { return PlantKey; }

	UFUNCTION(BlueprintPure, Category="Botanicus|Growing|Carnivorous")
	virtual FBotanicusCarnivoreState GetCarnivoreState(int32 Slot = 0) const;
	/** Returns a negative value for a slot without a living carnivorous plant. */
	UFUNCTION(BlueprintPure, Category="Botanicus|Growing|Carnivorous")
	virtual float GetSatietyRatio(int32 Slot = 0) const;
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Botanicus|Growing|Carnivorous")
	bool TryFeedPlant(FName FoodItemId, float Amount, int32 Slot = 0);

	/** An empty prompt keeps the normal planting, watering and harvest prompts. */
	FText GetCarnivoreFeedingPrompt(AActor* Interactor) const;
	FText GetAimedCarnivoreHarvestBlockReason(AActor* Interactor) const;
	FText GetCarnivoreFoodPromptForSlot(AActor* Interactor, int32 Slot, bool bMobile) const;
	bool HasReservedCarnivore() const;
	bool IsCarnivoreReserved(int32 Slot) const;
	FText GetCarnivoreReservationPrompt(AActor* Interactor) const;
	bool IsShowingCarnivoreWarning(AActor* Interactor) const;
	FBotanicusCarnivoreState GetSavedCarnivoreState(int32 Slot = 0) const;
	const FBotanicusPlantDefinition* GetMobileCarnivoreDefinition(int32 Slot) const { return GetCarnivoreDefinition(Slot); }
	virtual float GetMobileCarnivoreGrowth(int32 Slot) const { return Slot == 0 ? GrowthProgress : 0.f; }
	bool FeedMobileCarnivore(ABotanicusCarnivoreMobile& Mobile, ABotanicusCharacter& Feeder, int32 Slot, FVector& FoodOrigin);
	void FinishCarnivoreReturn(ABotanicusCarnivoreMobile& Mobile, int32 Slot, bool bCompletedReturn);
	bool IsFeedingItemSelected(const AActor* Interactor) const;

	const ABotanicusCarnivoreBlockout* GetCarnivoreVisual(int32 Slot) const;

	UPROPERTY(BlueprintAssignable, Category="Botanicus|Growing|Carnivorous")
	FBotanicusCarnivoreVisualEvent OnCarnivoreVisualEvent;
	float GetWaterLevel() const { return WaterLevel; }
	float GetGrowthProgress() const { return GrowthProgress; }
	float GetPlantVisualSize() const { return PlantVisualSize; }
	float GetCareScore() const { return CareScore; }
	UFUNCTION(BlueprintPure, Category="Botanicus|Growing|Diseases")
	FBotanicusPlantDiseaseState GetDiseaseState() const
	{
		return DiseaseState;
	}
	UFUNCTION(BlueprintPure, Category="Botanicus|Growing|Diseases")
	bool HasActiveDisease() const
	{
		return !DiseaseState.ActiveDiseaseKeys.IsEmpty();
	}
	/** Removes the disease matching this treatment item. */
	UFUNCTION(BlueprintCallable, Category="Botanicus|Growing|Diseases")
	bool TryApplyDiseaseTreatment(FName TreatmentItemKey);
	UFUNCTION(BlueprintPure, Category="Botanicus|Growing|Environment")
	FBotanicusPlantEnvironmentState GetEnvironmentState() const
	{
		return EnvironmentState;
	}
	UFUNCTION(BlueprintPure, Category="Botanicus|Growing|Environment")
	float GetEnvironmentalComfort() const
	{
		return EnvironmentState.OverallComfort;
	}
	UFUNCTION(BlueprintPure, Category="Botanicus|Growing|Environment")
	FText GetEnvironmentDiagnostic() const;
	float GetSoilMaximumHeight() const;
    virtual TArray<float> GetSoilLevels() const;
    virtual void RestoreSoilLevels(const TArray<float>& Levels);
    virtual FVector GetSoilSurfaceForSlot(int32 Slot) const;
    virtual int32 FindWaterImpactSlot(const FVector& SoilImpact) const { return 0; }
    virtual void ApplyWaterImpact(int32 Slot, float WaterUnits, bool bCountWatering = true);
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Botanicus|Soil")
    TObjectPtr<UBotanicusSoilPourComponent> SoilPour;
    float GetSoilFillDuration() const { return FMath::Max(.1f, SoilFillDuration); }
	int32 GetWateringCount() const { return WateringCount; }
	bool IsElementalDead() const { return bElementalDead; }
	virtual int32 ResolveDeadPlantSlot(AActor* Interactor) const;
	virtual int32 ResolveTransplantSlot(AActor* Interactor, FName IncomingPlant) const;
	virtual bool ExchangeTransplantPlant(AActor* Interactor, int32 Slot,
		struct FBotanicusMultiPlantSlotState& Plant, FName& HarvestItemKey);
	UFUNCTION(BlueprintPure, Category="Botanicus|Growing|Element")
	EBotanicusPlantElement GetPotElement() const;
	UFUNCTION(BlueprintPure, Category="Botanicus|Growing|Element")
	bool IsPlantElementCompatible() const;
	bool IsMature() const { return !PlantKey.IsNone() && GrowthProgress >= 0.999f; }
	/** Existing maturity/species rules, without requiring a tool to be selected yet. */
	virtual bool ResolveHarvestTool(const AActor* Interactor,FName& OutTool,int32& OutSlot) const;
	void SetInspectionVisible(bool bVisible);
	bool IsInspectionVisible() const { return bInspectionVisible; }
	/** Harvest item representing the current plant and its present quality. */
	FName GetCurrentHarvestItemKey() const;

	void RestoreWateringCount(int32 InWateringCount);
	void ApplyElementalInfluence(
		EBotanicusPlantElement SourceElement,
		const FVector& SourceLocation);

protected:
	void UpdatePotWaterSurface(int32 Slot, float Moisture, const FVector& Centre,
		const FVector2D& Extent, const FVector2D& RimExtent, float SoilRelief, float RimHeight, bool bSquare);
	virtual FBox GetPotWaterBounds() const;
	virtual FVector2D GetPotWaterRimRadii(const FBox& Bounds, float FillAlpha) const;
	void RecordPotWatering(int32 Slot, const FBotanicusPlantDefinition& Definition, float Before, float After, float Excess = 0.f);

	bool CanLiftTransplant(const FBotanicusCarnivoreState& State) const;
	bool CanReplantSpecies(FName IncomingPlant) const;
	void RestoreCarnivore(FBotanicusCarnivoreState& State, const FBotanicusPlantDefinition* Definition, float Growth);
	bool AdvanceCarnivore(FBotanicusCarnivoreState& State, const FBotanicusPlantDefinition& Definition, float Growth, int32 Slot);
	bool FeedCarnivore(FBotanicusCarnivoreState& State, const FBotanicusPlantDefinition* Definition,
		float Growth, int32 Slot, FName FoodItemId, float Amount, UBotanicusQuickBarComponent* Inventory, float& AppliedRatio);
	virtual bool ApplyCarnivoreFood(FName FoodItemId, float Amount, int32 Slot, UBotanicusQuickBarComponent* Inventory, float& AppliedRatio, bool bMobile = false);
	virtual FBotanicusCarnivoreState* FindMutableCarnivoreState(int32 Slot);
	virtual void RefreshCarnivorePresentation();
	bool CanHarvestCarnivore(int32 Slot) const;
	bool AddHarvestToInventory(UBotanicusQuickBarComponent& QuickBar, const FBotanicusPlantDefinition& Definition,
		FName ProductKey, int32 Slot, int32& AddedSlot);
	FText GetCarnivoreHarvestBlockReason(int32 Slot) const;
	bool TryMaintainCarnivoreMobile(FBotanicusCarnivoreState& State, const FBotanicusPlantDefinition& Definition, int32 Slot);
	bool FeedCarnivoreForPlayer(ABotanicusCharacter& Character, int32 Slot, bool bMobile, FVector& FoodOrigin);
	virtual const FBotanicusPlantDefinition* GetCarnivoreDefinition(int32 Slot) const;
	virtual int32 ResolveCarnivoreFeedingSlot(AActor* Interactor) const { return 0; }
	bool TryUseCarnivoreFood(AActor* Interactor, int32 Slot);

	bool UpdateCarnivoreVisual(int32 Slot, const FBotanicusPlantDefinition* Definition, float Growth, bool bLiving);
	void RefreshPlantAmbience(int32 Slot, UStaticMeshComponent* Flower,
		const FBotanicusPlantDefinition* LivingPlant);
	int32 FindCarnivoreAimSlot(const UPrimitiveComponent* Component) const;
	UFUNCTION(NetMulticast, Reliable)
	void MulticastCarnivoreMeal(int32 Slot, FVector_NetQuantize10 From);

	UPROPERTY(Transient)
	TMap<int32, TObjectPtr<ABotanicusCarnivoreBlockout>> CarnivoreVisuals;
	UPROPERTY(Transient)
	TMap<int32, TObjectPtr<UBoxComponent>> CarnivoreAimVolumes;
	UPROPERTY(Transient)
	TMap<int32, TObjectPtr<ABotanicusCarnivoreMobile>> MobileCarnivores;
	TMap<int32, double> NextEscapeAttempt;
	void NotifyCarnivoreChange(int32 Slot, const FBotanicusCarnivoreState& Previous, const FBotanicusCarnivoreState& Current);

	/** Whether this aimed location can currently receive the selected seed. */
	virtual bool CanPreviewSeedInteractionZone(AActor* Interactor) const;
	void RefreshSeedInteractionPreview();

private:
	UPROPERTY(Transient)
	TMap<int32, TObjectPtr<UProceduralMeshComponent>> PotWaterSurfaces;
	UPROPERTY()
	TObjectPtr<UMaterialInterface> PotWaterMaterial;
	UPROPERTY()
	TObjectPtr<USoundBase> PotWateringSuccessSound;
	UPROPERTY(ReplicatedUsing=OnRep_PotWaterImpactTimes)
	TArray<double> PotWaterImpactTimes;
	UFUNCTION()
	void OnRep_PotWaterImpactTimes();
	UFUNCTION(NetMulticast, Reliable)
	void MulticastPotWateringSucceeded(FVector_NetQuantize10 SoilPoint);
	void UpdatePotRipple(int32 Slot, UProceduralMeshComponent& Surface);
	void SpillPotWater(float Excess);
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastPotOverflow(float Excess);
	double NextPotOverflow = 0.;
	float PendingPotOverflow = 0.f;

    friend class UBotanicusPlantContextSubsystem;
	UPROPERTY(Transient)
	TMap<int32, TObjectPtr<UAudioComponent>> PlantAmbienceVoices;

	FName GetSelectedItemKey(AActor* Interactor) const;
	const FBotanicusPlantDefinition* GetPlantDefinition() const;
	float GetCareRating() const;
	FName GetPlantQualityTag() const;
	FString GetPlantQualityLabel() const;
	FName GetQualityHarvestItemKey(
		const FBotanicusPlantDefinition& Definition) const;
	bool CanHarvestWithInteractor(AActor* Interactor) const;
	float GetSoilLevel() const;
	bool IsSoilFull() const;
	bool IsInteractorStillTargeting(AActor* Interactor) const;
	bool UpdatePrimaryUse(float DeltaSeconds);
	void ResetPlantAfterRemoval();
	bool UpdateEnvironmentState(
		const FBotanicusPlantDefinition& Definition);
	bool ProcessElementalInteractions(
		const FBotanicusPlantDefinition& Definition);
	bool UpdateDiseases(
		const FBotanicusPlantDefinition& Definition,
		float DeltaSeconds);
	void RefreshLocalContextAction();
	FVector2D GetConfiguredSoilHorizontalOffset() const;
	float GetConfiguredSoilMaximumHeight() const;
	FVector2D GetConfiguredSoilBottomRadii() const;
	FVector2D GetConfiguredSoilTopRadii() const;
	float GetConfiguredSoilVolumeHeight() const;
	bool GetConfiguredSquareSoilProfile() const;
	float GetConfiguredPlantBaseHeight() const;
	void RefreshSoilVisual();
	void RefreshSeedInteractionZoneGeometry(
		float Radius,
		EBotanicusPlantElement Element,
		int32 CompatibleNeighbourCount,
		int32 IncompatibleNeighbourCount);
	virtual void RefreshVisuals();
	void RefreshInspectionWidget();
	void SendInteractorMessage(
		AActor* Interactor,
		const FString& Message) const;

	UFUNCTION()
	void OnRep_GrowingState();

	UFUNCTION()
	void OnRep_CarnivoreState(const FBotanicusCarnivoreState& Previous);

	UPROPERTY(ReplicatedUsing=OnRep_CarnivoreState)
	FBotanicusCarnivoreState CarnivoreState;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> SoilMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UChildActorComponent> SoilShapeVisual;

	UPROPERTY(EditDefaultsOnly, Category="Botanicus|Appearance|Soil")
	FVector2D SoilHorizontalOffset = FVector2D::ZeroVector;

	/** Final height of the soil surface relative to the pot actor, in centimetres. */
	UPROPERTY(
		EditAnywhere,
		BlueprintReadWrite,
		Category="Botanicus|Appearance|Soil",
		meta=(
			AllowPrivateAccess="true",
			DisplayName="Soil Maximum Height",
			Units="cm"))
	float SoilSurfaceHeight = 18.5f;

	UPROPERTY(EditDefaultsOnly, Category="Botanicus|Appearance|Soil")
	FVector2D SoilBottomRadii = FVector2D(23.0f, 23.0f);

	UPROPERTY(EditDefaultsOnly, Category="Botanicus|Appearance|Soil")
	FVector2D SoilTopRadii = FVector2D(34.0f, 34.0f);

	UPROPERTY(EditDefaultsOnly, Category="Botanicus|Appearance|Soil", meta=(Units="cm", ClampMin="1.0"))
	float SoilVolumeHeight = 34.0f;

	/** Use a square soil surface for square culture-pot meshes. */
	UPROPERTY(EditDefaultsOnly, Category="Botanicus|Appearance|Soil")
	bool bSquareSoilProfile = false;

	/** Height where the seed/stem emerges from the soil surface. */
	UPROPERTY(
		EditDefaultsOnly,
		Category="Botanicus|Appearance|Plant",
		meta=(DisplayName="Plant Base Height", Units="cm"))
	float PlantBaseHeight = 18.0f;

	/** Growth retained when a plant is planted in another elemental pot. */
	UPROPERTY(
		EditDefaultsOnly,
		BlueprintReadOnly,
		Category="Botanicus|Growing|Element",
		meta=(AllowPrivateAccess="true", ClampMin="0.0", ClampMax="1.0"))
	float IncompatiblePotElementGrowthMultiplier = 0.05f;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> StemMesh;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> FoliageMesh;

	/** Local-only ring shown before planting the selected seed. */
	UPROPERTY(VisibleAnywhere)
	TArray<TObjectPtr<UStaticMeshComponent>> SeedInteractionZoneParts;

	/** Explicit ring materials: blue neutral, green compatible, red incompatible. */
	UPROPERTY()
	TObjectPtr<UMaterialInterface> SeedInteractionNeutralMaterial;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> SeedInteractionCompatibleMaterial;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> SeedInteractionIncompatibleMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> FoliageMaterial;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UTextRenderComponent> StatusText;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UTextRenderComponent> ContextActionText;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UWidgetComponent> PlantGrowthWidget;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UWidgetComponent> PlantInspectionWidget;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UWidgetComponent> EnvironmentAlertWidget;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UWidgetComponent> EnvironmentDebugWidget;

	/** Empty space kept between the highest leaf and the bottom of the UI. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Botanicus|Plant UI",
		meta=(DisplayName="Marge au-dessus de la plante", Units="cm",
			ClampMin="0.0", ClampMax="100.0", AllowPrivateAccess="true"))
	float PlantGrowthWidgetClearance = 10.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Botanicus|Plant UI",
		meta=(DisplayName="Echelle UI croissance", ClampMin="0.05",
			ClampMax="1.0", AllowPrivateAccess="true"))
	float PlantGrowthWidgetScale = 0.22f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Botanicus|Plant UI",
		meta=(DisplayName="Luminosite UI croissance", ClampMin="0.1",
			ClampMax="5.0", AllowPrivateAccess="true"))
	float PlantGrowthWidgetBrightness = 1.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Botanicus|Plant UI",
		meta=(DisplayName="Echelle icones environnement", ClampMin="0.05",
			ClampMax="1.0", AllowPrivateAccess="true"))
	float EnvironmentAlertWidgetScale = 0.24f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Botanicus|Plant UI",
		meta=(DisplayName="Echelle debug environnement", ClampMin="0.05",
			ClampMax="1.0", AllowPrivateAccess="true"))
	float EnvironmentDebugWidgetScale = 0.18f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Botanicus|Plant UI",
		meta=(DisplayName="Distance debug a droite", Units="cm",
			ClampMin="0.0", ClampMax="250.0", AllowPrivateAccess="true"))
	float EnvironmentDebugWidgetSideOffset = 95.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Botanicus|Plant UI",
		meta=(DisplayName="Hauteur debug environnement", Units="cm",
			ClampMin="0.0", ClampMax="300.0", AllowPrivateAccess="true"))
	float EnvironmentDebugWidgetHeight = 95.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Botanicus|Plant UI",
		meta=(DisplayName="Distance panneau devant le pot", Units="cm",
			ClampMin="0.0", ClampMax="150.0", AllowPrivateAccess="true"))
	float PlantInspectionWidgetSideOffset = 55.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Botanicus|Plant UI",
		meta=(DisplayName="Decalage horizontal panneau inspection", Units="cm",
			ClampMin="-150.0", ClampMax="150.0", AllowPrivateAccess="true"))
	float PlantInspectionWidgetHorizontalOffset = 18.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Botanicus|Plant UI",
		meta=(DisplayName="Hauteur panneau inspection", Units="cm",
			ClampMin="0.0", ClampMax="150.0", AllowPrivateAccess="true"))
	float PlantInspectionWidgetHeight = 28.0f;

	UPROPERTY(ReplicatedUsing=OnRep_GrowingState)
	bool bHasSoil = false;

	UPROPERTY(ReplicatedUsing=OnRep_GrowingState)
	FName PlantKey = NAME_None;

	UPROPERTY(ReplicatedUsing=OnRep_GrowingState)
	float WaterLevel = 0.0f;

	UPROPERTY(ReplicatedUsing=OnRep_GrowingState)
	float GrowthProgress = 0.0f;

	UPROPERTY(ReplicatedUsing=OnRep_GrowingState)
	float CareScore = 0.0f;

	UPROPERTY(ReplicatedUsing=OnRep_GrowingState)
	float PlantVisualSize = 1.0f;

	UPROPERTY(ReplicatedUsing=OnRep_GrowingState)
	FBotanicusPlantDiseaseState DiseaseState;

	UPROPERTY(ReplicatedUsing=OnRep_GrowingState)
	FBotanicusPlantEnvironmentState EnvironmentState;

	UPROPERTY(ReplicatedUsing=OnRep_GrowingState)
	int32 WateringCount = 0;

	UPROPERTY(ReplicatedUsing=OnRep_GrowingState)
	float PlantingStartServerTime = 0.0f;

	UPROPERTY(ReplicatedUsing=OnRep_GrowingState)
	bool bElementalDead = false;

	UPROPERTY(ReplicatedUsing=OnRep_GrowingState)
	float SoilFillProgress = 0.0f;

	UPROPERTY(ReplicatedUsing=OnRep_GrowingState)
	bool bWateringActive = false;

	UPROPERTY(ReplicatedUsing=OnRep_GrowingState)
	float HarvestProgress = 0.0f;

	TWeakObjectPtr<class ABotanicusCharacter> ActivePrimaryUser;

	bool bInspectionVisible = false;

	enum class EPrimaryUseMode : uint8
	{
		None,
		FillSoil,
		RemoveSoil,
		Water,
		Harvest
	};

	EPrimaryUseMode PrimaryUseMode = EPrimaryUseMode::None;

	UPROPERTY(EditDefaultsOnly, Category="Botanicus|Growing")
	float SoilFillDuration = 1.5f;

	UPROPERTY(EditDefaultsOnly, Category="Botanicus|Growing")
	float SoilRemovalDuration = 2.0f;
};
