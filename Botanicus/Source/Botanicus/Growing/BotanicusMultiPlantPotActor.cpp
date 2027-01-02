// Copyright Epic Games, Inc. All Rights Reserved.

#include "Growing/BotanicusMultiPlantPotActor.h"
#include "Growing/BotanicusCarnivoreBlockout.h"
#include "Visuals/BotanicusSoilPourComponent.h"
#include "Growing/BotanicusPlanterSoil.h"
#include "Components/ChildActorComponent.h"
#include "Visuals/BotanicusPotSoilVisualActor.h"
#include "Tools/BotanicusMultiToolComponent.h"
#include "Growing/BotanicusAutomaticWatering.h"
#include "UI/BotanicusPlantContextSubsystem.h"
#include "Visuals/BotanicusJuiceWorldSubsystem.h"
#include "Audio/BotanicusAudioWorldSubsystem.h"

#include "BotanicusCharacter.h"
#include "BotanicusGameState.h"
#include "BotanicusGameMode.h"
#include "Building/BotanicusElementalGreenhouseActor.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Components/WidgetComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Environment/BotanicusEnvironmentSubsystem.h"
#include "GameFramework/PlayerController.h"
#include "Growing/BotanicusPlantSubsystem.h"
#include "Growing/BotanicusPlantCompatibility.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Net/UnrealNetwork.h"
#include "QuickBar/BotanicusQuickBarComponent.h"
#include "UObject/ConstructorHelpers.h"
#include "UI/BotanicusPlantEnvironmentAlertWidget.h"
#include "UI/BotanicusPlantEnvironmentDebugWidget.h"
#include "UI/BotanicusPlantGrowthWidget.h"

ABotanicusMultiPlantPotActor::ABotanicusMultiPlantPotActor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.1f;
	InteractionName =
		NSLOCTEXT(
			"BotanicusGrowing",
			"MultiPlantPot",
			"Jardiniere de preparation");

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeFinder(
		TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderFinder(
		TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereFinder(
		TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface>
		SoilMaterialFinder(
			TEXT("/Game/Botanicus/Materials/Soil/M_BotanicusSoilWetPatchesV2.M_BotanicusSoilWetPatchesV2"));
	if (SoilMaterialFinder.Succeeded())
	{
		MultiSoilMaterial = SoilMaterialFinder.Object;
	}

	TArray<UTextRenderComponent*> InheritedTexts;
	GetComponents(InheritedTexts);
	for (UTextRenderComponent* Text : InheritedTexts)
	{
		if (Text)
		{
			Text->SetVisibility(false);
		}
	}
	TArray<UStaticMeshComponent*> InheritedMeshes;
	GetComponents(InheritedMeshes);
	for (UStaticMeshComponent* Component : InheritedMeshes)
	{
		if (Component && Component != Mesh)
		{
			Component->SetVisibility(false);
		}
	}

	if (CubeFinder.Succeeded())
	{
		Mesh->SetStaticMesh(CubeFinder.Object);
		Mesh->SetRelativeScale3D(FVector(0.75f, 0.42f, 0.3f));
	}

    // The original solid cube still supplies the exact original gameplay collision.
    // Reuse that same primitive for its cosmetic hollow shell so partial soil is visible.
    for (int32 I=0;I<5;++I)
    {
        auto* Wall=CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("SoilContainerWall%d"),I));
        Wall->SetupAttachment(SceneRoot);Wall->SetStaticMesh(CubeFinder.Object);
        Wall->SetCollisionEnabled(ECollisionEnabled::NoCollision);Wall->SetCanEverAffectNavigation(false);
        SoilContainerWalls.Add(Wall);
    }
    SlotSoilLevels.SetNumZeroed(4);
    for (int32 I=0; I<4; ++I)
    {
        auto* C=CreateDefaultSubobject<UChildActorComponent>(*FString::Printf(TEXT("SlotSoil%d"),I));
        C->SetupAttachment(SceneRoot); C->SetChildActorClass(ABotanicusPotSoilVisualActor::StaticClass());
        SlotSoilVisuals.Add(C);
    }
	MultiSoilMesh =
		CreateDefaultSubobject<UStaticMeshComponent>(
			TEXT("MultiSoil"));
	MultiSoilMesh->SetupAttachment(SceneRoot);
	MultiSoilMesh->SetStaticMesh(
		CubeFinder.Succeeded() ? CubeFinder.Object : nullptr);
	MultiSoilMesh->SetCollisionEnabled(
		ECollisionEnabled::NoCollision);
	if (MultiSoilMaterial)
	{
		MultiSoilMesh->SetMaterial(0, MultiSoilMaterial);
	}

	for (int32 Index = 0; Index < 4; ++Index)
	{
		UStaticMeshComponent* Stem =
			CreateDefaultSubobject<UStaticMeshComponent>(
				*FString::Printf(TEXT("MultiStem_%d"), Index));
		Stem->SetupAttachment(SceneRoot);
		Stem->SetStaticMesh(
			CylinderFinder.Succeeded()
				? CylinderFinder.Object
				: nullptr);
		Stem->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		MultiStemMeshes.Add(Stem);

		UStaticMeshComponent* Flower =
			CreateDefaultSubobject<UStaticMeshComponent>(
				*FString::Printf(TEXT("MultiFlower_%d"), Index));
		Flower->SetupAttachment(SceneRoot);
		Flower->SetStaticMesh(
			SphereFinder.Succeeded() ? SphereFinder.Object : nullptr);
		Flower->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		MultiFlowerMeshes.Add(Flower);

		UWidgetComponent* GrowthWidget =
			CreateDefaultSubobject<UWidgetComponent>(
				*FString::Printf(TEXT("SlotGrowthWidget_%d"), Index));
		GrowthWidget->SetupAttachment(SceneRoot);
		GrowthWidget->SetWidgetSpace(EWidgetSpace::World);
		GrowthWidget->SetDrawSize(FVector2D(360.0f, 180.0f));
		GrowthWidget->SetPivot(FVector2D(0.5f, 0.5f));
		GrowthWidget->SetRelativeScale3D(FVector(SlotGrowthWidgetScale));
		GrowthWidget->SetTintColorAndOpacity(
			FLinearColor(1.5f, 1.5f, 1.5f, 1.0f));
		GrowthWidget->SetTwoSided(true);
		GrowthWidget->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		GrowthWidget->SetWidgetClass(
			UBotanicusPlantGrowthWidget::StaticClass());
		GrowthWidget->SetVisibility(false);
		SlotGrowthWidgets.Add(GrowthWidget);

		UWidgetComponent* AlertWidget =
			CreateDefaultSubobject<UWidgetComponent>(
				*FString::Printf(TEXT("EnvironmentAlerts_%d"), Index));
		AlertWidget->SetupAttachment(SceneRoot);
		AlertWidget->SetWidgetSpace(EWidgetSpace::World);
		AlertWidget->SetDrawSize(FVector2D(240.0f, 72.0f));
		AlertWidget->SetPivot(FVector2D(0.5f, 0.5f));
		AlertWidget->SetRelativeScale3D(FVector(0.16f));
		AlertWidget->SetTwoSided(true);
		AlertWidget->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		AlertWidget->SetWidgetClass(
			UBotanicusPlantEnvironmentAlertWidget::StaticClass());
		AlertWidget->SetVisibility(false);
		EnvironmentAlertWidgets.Add(AlertWidget);

		UWidgetComponent* DebugWidget =
			CreateDefaultSubobject<UWidgetComponent>(
				*FString::Printf(TEXT("EnvironmentDebug_%d"), Index));
		DebugWidget->SetupAttachment(SceneRoot);
		DebugWidget->SetWidgetSpace(EWidgetSpace::World);
		DebugWidget->SetDrawSize(FVector2D(260.0f, 108.0f));
		DebugWidget->SetPivot(FVector2D(0.5f, 0.5f));
		DebugWidget->SetRelativeScale3D(FVector(0.12f));
		DebugWidget->SetTwoSided(true);
		DebugWidget->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		DebugWidget->SetWidgetClass(
			UBotanicusPlantEnvironmentDebugWidget::StaticClass());
		DebugWidget->SetVisibility(false);
		EnvironmentDebugWidgets.Add(DebugWidget);
	}

	MultiStatusText =
		CreateDefaultSubobject<UTextRenderComponent>(
			TEXT("MultiPlantStatus"));
	MultiStatusText->SetupAttachment(SceneRoot);
	MultiStatusText->SetRelativeLocation(FVector(0.0f, 0.0f, 125.0f));
	MultiStatusText->SetHorizontalAlignment(EHTA_Center);
	MultiStatusText->SetVerticalAlignment(EVRTA_TextCenter);
	MultiStatusText->SetWorldSize(13.0f);
	MultiStatusText->SetTextRenderColor(FColor(110, 220, 255));
	MultiStatusText->SetCollisionEnabled(
		ECollisionEnabled::NoCollision);

	PlantSlots.SetNum(4);
    RefreshPlanterDimensions();
	RefreshVisuals();
}

void ABotanicusMultiPlantPotActor::BeginPlay()
{
	Super::BeginPlay();
    RefreshPlanterDimensions();
	if (MultiSoilMesh && MultiSoilMaterial)
	{
		MultiSoilDynamicMaterial = UMaterialInstanceDynamic::Create(
			MultiSoilMaterial,
			this);
		if (MultiSoilDynamicMaterial)
		{
			MultiSoilMesh->SetMaterial(0, MultiSoilDynamicMaterial);
		}
	}
	UClass* WidgetClass = LoadClass<UUserWidget>(
		nullptr,
		TEXT("/Game/Botanicus/UI/Plant/Environment/WBP_PlantEnvironmentAlerts.WBP_PlantEnvironmentAlerts_C"));
	for (UWidgetComponent* AlertWidget : EnvironmentAlertWidgets)
	{
		if (!AlertWidget)
		{
			continue;
		}
		if (WidgetClass)
		{
			AlertWidget->SetWidgetClass(WidgetClass);
		}
		AlertWidget->InitWidget();
	}
	UClass* GrowthWidgetClass = LoadClass<UUserWidget>(
		nullptr,
		TEXT("/Game/Botanicus/UI/Plant/WBP_PlantGrowthInfo.WBP_PlantGrowthInfo_C"));
	for (UWidgetComponent* GrowthWidget : SlotGrowthWidgets)
	{
		if (!GrowthWidget)
		{
			continue;
		}
		if (GrowthWidgetClass)
		{
			GrowthWidget->SetWidgetClass(GrowthWidgetClass);
		}
		GrowthWidget->InitWidget();
	}
	UClass* DebugWidgetClass = LoadClass<UUserWidget>(
		nullptr,
		TEXT("/Game/Botanicus/UI/Plant/Environment/WBP_PlantEnvironmentDebug.WBP_PlantEnvironmentDebug_C"));
	for (UWidgetComponent* DebugWidget : EnvironmentDebugWidgets)
	{
		if (!DebugWidget)
		{
			continue;
		}
		if (DebugWidgetClass)
		{
			DebugWidget->SetWidgetClass(DebugWidgetClass);
		}
		DebugWidget->InitWidget();
	}
	RefreshVisuals();

    if(auto* Context=GetWorld()->GetSubsystem<UBotanicusPlantContextSubsystem>()) Context->RegisterPlant(this);
}

int32 ABotanicusMultiPlantPotActor::GetPlantCapacity() const
{
	if (GetItemKey() == TEXT("PreparationPlanter4"))
	{
		return 4;
	}
	if (GetItemKey() == TEXT("PreparationPlanter3"))
	{
		return 3;
	}
    if(GetItemKey()==TEXT("PreparationPlanter2"))return 2;
    return FMath::Clamp(PreviewPlantCapacity,2,4);
}

void ABotanicusMultiPlantPotActor::Tick(float DeltaSeconds)
{
	// Skip the one-plant simulation implemented by the parent class.
	ABotanicusPlaceableItemActor::Tick(DeltaSeconds);
	RefreshSeedInteractionPreview();

	if (MultiStatusText)
	{
		if (const UWorld* World = GetWorld())
		{
			if (const APlayerController* Controller =
				World->GetFirstPlayerController())
			{
				if (Controller->PlayerCameraManager)
				{
					const FVector CameraLocation =
						Controller->PlayerCameraManager->GetCameraLocation();
					MultiStatusText->SetWorldRotation(
						(CameraLocation -
						 MultiStatusText->GetComponentLocation()).
							Rotation());
					for (UWidgetComponent* AlertWidget : EnvironmentAlertWidgets)
					{
						if (AlertWidget && AlertWidget->IsVisible() && AlertWidget->GetWidgetSpace()==EWidgetSpace::World && !AlertWidget->ComponentHasTag(TEXT("BotanicusPlantContextUI")))
						{
							AlertWidget->SetWorldRotation(
								(CameraLocation -
								 AlertWidget->GetComponentLocation()).Rotation());
						}
					}
					for (UWidgetComponent* GrowthWidget : SlotGrowthWidgets)
					{
						if (GrowthWidget && GrowthWidget->IsVisible() && GrowthWidget->GetWidgetSpace()==EWidgetSpace::World && !GrowthWidget->ComponentHasTag(TEXT("BotanicusPlantContextUI")))
						{
							GrowthWidget->SetWorldRotation(
								(CameraLocation -
								 GrowthWidget->GetComponentLocation()).Rotation());
						}
					}
					FVector CameraRight =
						Controller->PlayerCameraManager->GetCameraRotation().
							RotateVector(FVector::RightVector);
					CameraRight.Z = 0.0f;
					CameraRight = CameraRight.GetSafeNormal();
					for (int32 Index = 0;
						 Index < EnvironmentDebugWidgets.Num();
						 ++Index)
					{
						UWidgetComponent* DebugWidget =
							EnvironmentDebugWidgets[Index];
						if (!DebugWidget || !DebugWidget->IsVisible() || DebugWidget->GetWidgetSpace()!=EWidgetSpace::World)
						{
							continue;
						}
						const FVector PlantWorldLocation =
							GetActorTransform().TransformPosition(
								GetSlotLocalLocation(Index));
						DebugWidget->SetWorldLocation(
							PlantWorldLocation + FVector::UpVector * 90.0f +
							CameraRight * 62.0f);
						DebugWidget->SetWorldRotation(
							(CameraLocation -
							 DebugWidget->GetComponentLocation()).Rotation());
					}
				}
			}
		}
	}

	if (!HasAuthority())
	{
		return;
	}

	bool bChanged = UpdateActiveUse(DeltaSeconds);
	bChanged |= ProcessElementalInteractions();
	const int32 Capacity = GetPlantCapacity();
	for (int32 Index = 0; Index < Capacity; ++Index)
	{
		FBotanicusMultiPlantSlotState& Slot = PlantSlots[Index];
		if (Slot.PlantKey.IsNone())
		{
			continue;
		}
		const FBotanicusPlantDefinition* Definition =
			FindPlant(Slot.PlantKey);
		if (!Definition)
		{
			continue;
		}
		const FBotanicusPlantEnvironmentState NewEnvironmentState =
			EvaluateEnvironmentState(*Definition);
		if (!Slot.EnvironmentState.IsNearlyEqual(NewEnvironmentState))
		{
			Slot.EnvironmentState = NewEnvironmentState;
			bChanged = true;
		}
		if (Slot.bElementalDead)
		{
			continue;
		}

		bChanged |= AdvanceCarnivore(Slot.Carnivore, *Definition, Slot.GrowthProgress, Index);
		if (Slot.Carnivore.bOutside)
			continue;
		const float PreviousWater = Slot.WaterLevel;
		const float PreviousGrowth = Slot.GrowthProgress;
		const float PreviousCareScore = Slot.CareScore;
		Slot.WaterLevel = FMath::Clamp(
			Slot.WaterLevel -
				FMath::Max(
					0.0f,
					Definition->WaterConsumptionPerSecond) *
					DeltaSeconds,
			0.0f,
			1.0f);
		TArray<FName> NewDiseaseKeys;
		const bool bDiseaseChanged = UpdateBotanicusPlantDiseaseState(
			Slot.DiseaseState,
			Definition->DiseaseSusceptibility,
			Definition->Element,
			Slot.WaterLevel,
			Definition->MaximumHealthyWater,
			Slot.EnvironmentState,
			DeltaSeconds,
			NewDiseaseKeys);
		if (bDiseaseChanged)
		{
			if (ABotanicusGameState* GameState =
				GetWorld()->GetGameState<ABotanicusGameState>())
			{
				for (const FName DiseaseKey : NewDiseaseKeys)
				{
					GameState->RegisterDiscoveredDisease(DiseaseKey);
				}
			}
			bChanged = true;
		}
		if (!Slot.DiseaseState.ActiveDiseaseKeys.IsEmpty())
		{
			Slot.CareScore = FMath::Clamp(
				Slot.CareScore -
					Slot.DiseaseState.ActiveDiseaseKeys.Num() * 0.0005f *
						DeltaSeconds,
				0.0f,
				1.0f);
		}
		if (Definition->Element == EBotanicusPlantElement::Fire &&
			Slot.WaterLevel > Definition->MaximumHealthyWater)
		{
			const float ExcessRange = FMath::Max(
				0.01f,
				1.0f - Definition->MaximumHealthyWater);
			const float ExcessSeverity = FMath::Clamp(
				(Slot.WaterLevel - Definition->MaximumHealthyWater) /
					ExcessRange,
				0.0f,
				1.0f);
			Slot.CareScore = FMath::Clamp(
				Slot.CareScore -
					FMath::Max(
						0.0f,
						Definition->FireOverwateringCareLossPerSecond) *
					DeltaSeconds *
					FMath::Lerp(0.25f, 1.0f, ExcessSeverity),
				0.0f,
				1.0f);
		}
		if (Slot.EnvironmentState.bEnvironmentAvailable &&
			Slot.WaterLevel >= Definition->MinimumHealthyWater &&
			Slot.WaterLevel <= Definition->MaximumHealthyWater &&
			Slot.GrowthProgress < 1.0f)
		{
			const float GrowthAdded =
				DeltaSeconds /
				FMath::Max(
					1.0f,
					Definition->GrowthDurationSeconds) *
				Slot.EnvironmentState.GrowthRateMultiplier *
				FMath::Pow(
					0.80f,
					Slot.DiseaseState.ActiveDiseaseKeys.Num()) *
				EvaluateBotanicusPlantCompatibility(
					GetWorld(),
					GetActorTransform().TransformPosition(
						GetSlotLocalLocation(Index)),
					this,
					Index,
					*Definition).GrowthMultiplier;
			const float SatietyGrowth = Definition->bIsCarnivorous ? Slot.Carnivore.GrowthMultiplier(Definition->Carnivorous) : 1.f;
			Slot.GrowthProgress = FMath::Clamp(
				Slot.GrowthProgress + GrowthAdded * SatietyGrowth,
				0.0f,
				1.0f);
			const float WaterMidpoint =
				(Definition->MinimumHealthyWater +
				 Definition->MaximumHealthyWater) * 0.5f;
			const float WaterHalfRange = FMath::Max(
				0.01f,
				(Definition->MaximumHealthyWater -
				 Definition->MinimumHealthyWater) * 0.5f);
			const float WaterCare = 1.0f - FMath::Clamp(
				FMath::Abs(Slot.WaterLevel - WaterMidpoint) /
					WaterHalfRange,
				0.0f,
				1.0f);
			Slot.CareScore = FMath::Clamp(
				Slot.CareScore +
					(Slot.GrowthProgress - PreviousGrowth) *
						WaterCare * Slot.EnvironmentState.OverallComfort,
				0.0f,
				1.0f);
		}
		UBotanicusAudioWorldSubsystem::Growth(this, PreviousGrowth, Slot.GrowthProgress, GetActorTransform().TransformPosition(GetSlotLocalLocation(Index)));
		UBotanicusJuiceWorldSubsystem::Growth(this, PreviousGrowth, Slot.GrowthProgress, MultiFlowerMeshes.IsValidIndex(Index) ? MultiFlowerMeshes[Index].Get() : nullptr);
		bChanged |=
			!FMath::IsNearlyEqual(
				PreviousWater,
				Slot.WaterLevel,
				0.0001f) ||
			!FMath::IsNearlyEqual(
				PreviousGrowth,
				Slot.GrowthProgress,
				0.0001f) ||
			!FMath::IsNearlyEqual(
				PreviousCareScore,
				Slot.CareScore,
				0.0001f);
	}

	if (bChanged)
	{
		RefreshVisuals();
		ForceNetUpdate();
	}
}

bool ABotanicusMultiPlantPotActor::CanPreviewSeedInteractionZone(
	AActor* Interactor) const
{
	const int32 SlotIndex = ResolveAimedSlot(Interactor);
	return GetSoilFillRatio()>=1.f &&
		PlantSlots.IsValidIndex(SlotIndex) &&
		PlantSlots[SlotIndex].PlantKey.IsNone();
}

void ABotanicusMultiPlantPotActor::GetLifetimeReplicatedProps(
	TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ABotanicusMultiPlantPotActor, SoilUnits);
    DOREPLIFETIME(ABotanicusMultiPlantPotActor, SlotSoilLevels);
	DOREPLIFETIME(ABotanicusMultiPlantPotActor, PlantSlots);
}

FBotanicusInteractionPrompt
ABotanicusMultiPlantPotActor::
	GetInteractionPrompt_Implementation(
		AActor* Interactor) const
{
	FBotanicusInteractionPrompt Prompt;
	Prompt.TargetName = InteractionName;
	const int32 SlotIndex = ResolveAimedSlot(Interactor);
	const int32 Capacity = GetPlantCapacity();
	if (GetSoilFillRatio()<1.f && (GetSelectedItemKey(Interactor)==TEXT("PottingSoil") || (PlantSlots.IsValidIndex(SlotIndex) && PlantSlots[SlotIndex].PlantKey.IsNone())))
	{
		Prompt.ActionText =
			GetSelectedItemKey(Interactor) == TEXT("PottingSoil")
				? FText::FromString(
					FString::Printf(
						TEXT("Maintenir clic gauche : terreau %d/%d"),
						SoilUnits,
						Capacity))
				: FText::FromString(TEXT("Selectionner du terreau"));
	}
	else if (PlantSlots.IsValidIndex(SlotIndex) &&
		PlantSlots[SlotIndex].PlantKey.IsNone())
	{
		Prompt.ActionText =
			FText::FromString(
				FString::Printf(
					TEXT("Planter dans l'emplacement %d"),
					SlotIndex + 1));
	}
	else if (IsMature(SlotIndex))
	{
		const auto HarvestBlock = GetCarnivoreHarvestBlockReason(SlotIndex);
		Prompt.ActionText = !HarvestBlock.IsEmpty() ? HarvestBlock :
			CanHarvest(SlotIndex, Interactor)
			? FText::FromString(
				FString::Printf(
					TEXT(
						"Clic gauche : recolter la plante %d"),
					SlotIndex + 1))
			: FText::FromString(
				TEXT("Petite pelle requise pour recolter"));
	}
	else
	{
		Prompt.ActionText =
			FText::FromString(
				FString::Printf(
					TEXT("Arroser / observer l'emplacement %d"),
					SlotIndex + 1));
	}
	Prompt.bCanInteract = false;
	return Prompt;
}

bool ABotanicusMultiPlantPotActor::CanInteract_Implementation(
	AActor* Interactor) const
{
	return CanHarvest(ResolveAimedSlot(Interactor), Interactor);
}

void ABotanicusMultiPlantPotActor::BeginPrimaryUse(
	AActor* Interactor)
{
	if (!HasAuthority() || ActiveUser.IsValid())
	{
		return;
	}
	ABotanicusCharacter* Character =
		Cast<ABotanicusCharacter>(Interactor);
	UBotanicusQuickBarComponent* QuickBar =
		Character ? Character->GetQuickBarComponent() : nullptr;
	if (!Character || !QuickBar)
	{
		return;
	}

    const FName SelectedKey=QuickBar->GetSelectedSlot().ItemKey;
    const int32 SlotIndex=ResolveAimedSlot(Interactor);
    if (TryUseCarnivoreFood(Interactor, SlotIndex))
		return;
    if (!PlantSlots.IsValidIndex(SlotIndex) || PlantSlots[SlotIndex].Carnivore.bOutside) return;
    if (SelectedKey==TEXT("PottingSoil"))
    {
        if(GetSoilFillRatio()>=1.f)return;
        ActiveUser=Character;ActiveUseMode=EUseMode::FillSoil;ActiveProgress=0;ActiveSlotIndex=INDEX_NONE;return;
    }
    if (PlantSlots[SlotIndex].PlantKey.IsNone() && GetSoilFillRatio()<1.f)
    {SendMessage(Interactor,TEXT("Remplissez entièrement la jardinière avant de planter."));return;}
	FBotanicusMultiPlantSlotState& Slot = PlantSlots[SlotIndex];
	if (Slot.bElementalDead)
	{
		if (!Slot.PlantKey.IsNone() &&
			UBotanicusMultiToolComponent::HasTool(Character, TEXT("GardenTrowel"), this, SlotIndex))
		{
			const FVector SoilSurface = GetSoilSurfaceForSlot(SlotIndex);
			Character->PlayRobotAction(EBotanicusRobotAction::Harvest, SoilSurface, SelectedKey);
			UBotanicusJuiceWorldSubsystem::DeadPlantDiscarded(this, SoilSurface);
			Slot = FBotanicusMultiPlantSlotState();
			RefreshVisuals();
			ForceNetUpdate();
		}
		else
		{
			SendMessage(Interactor, TEXT("Équipez le multi-outil pour dépoter la plante morte."));
		}
		return;
	}
	const FBotanicusPlantDiseaseDefinition* TreatableDisease =
		Slot.DiseaseState.ActiveDiseaseKeys.IsEmpty()
			? nullptr
			: GetBotanicusPlantDiseaseDefinitions().FindByPredicate(
				[&Slot, SelectedKey](
					const FBotanicusPlantDiseaseDefinition& Disease)
				{
					return Disease.TreatmentItemKey == SelectedKey &&
						Slot.DiseaseState.ActiveDiseaseKeys.Contains(
							Disease.DiseaseKey);
				});
	if (TreatableDisease)
	{
		FName CuredDiseaseKey;
		if (QuickBar->ConsumeSelectedItem(1) &&
			ApplyBotanicusPlantDiseaseTreatment(
				Slot.DiseaseState,
				SelectedKey,
				CuredDiseaseKey))
		{
			SendMessage(
				Interactor,
				FString::Printf(
					TEXT("Traitement réussi : %s est soignée."),
					*TreatableDisease->DisplayName.ToString()));
			RefreshVisuals();
			ForceNetUpdate();
		}
		return;
	}
	if (Slot.PlantKey.IsNone())
	{
		const UGameInstance* GameInstance = GetGameInstance();
		const UBotanicusPlantSubsystem* Plants =
			GameInstance
				? GameInstance->GetSubsystem<
					UBotanicusPlantSubsystem>()
				: nullptr;
		const FBotanicusPlantDefinition* Definition =
			Plants ? Plants->FindPlantBySeed(SelectedKey) : nullptr;
		if (!Definition || !QuickBar->ConsumeSelectedItem(1))
		{
			SendMessage(
				Interactor,
				TEXT("Selectionnez des graines compatibles."));
			return;
		}
		Slot.PlantKey = Definition->PlantKey;
		Slot.PlantVisualSize = FBotanicusPlantDefinition::ResolveVisualSize();
        Slot.PlantPlacementVariation = bEnableRandomPlantPlacement ? BotanicusPlanterSoil::MakePlantVariation() : FVector::ZeroVector;
		Character->PlayRobotAction(EBotanicusRobotAction::Plant, GetSoilSurfaceForSlot(SlotIndex), SelectedKey);
		UBotanicusAudioWorldSubsystem::Emit(this, TEXT("Plant"), GetActorTransform().TransformPosition(GetSlotLocalLocation(SlotIndex)));
		UBotanicusJuiceWorldSubsystem::PlantSucceeded(this, GetSoilSurfaceForSlot(SlotIndex));
		Slot.DiseaseState = FBotanicusPlantDiseaseState();
		Slot.bElementalDead = false;
		Slot.GrowthProgress = 0.02f;
		Slot.Carnivore = {};
		RestoreCarnivore(Slot.Carnivore, Definition, Slot.GrowthProgress);
		NotifyCarnivoreChange(SlotIndex, {}, Slot.Carnivore);
		Slot.CareScore = 0.01f;
		SendMessage(
			Interactor,
			FString::Printf(
				TEXT("%s plante dans l'emplacement %d."),
				*Definition->DisplayName.ToString(),
				SlotIndex + 1));
		RefreshVisuals();
		ForceNetUpdate();
		return;
	}

	if (CanHarvest(SlotIndex, Interactor))
	{
		ActiveUser = Character;
		ActiveUseMode = EUseMode::Harvest;
		ActiveSlotIndex = SlotIndex;
		ActiveProgress = 1.0f;
        UpdateActiveUse(0);
		return;
	}
	if (QuickBar->GetSelectedSlot().ItemKey == TEXT("WateringCan"))
	{
		if (QuickBar->GetSelectedWateringCanWaterLevel() <=
			KINDA_SMALL_NUMBER)
		{
			SendMessage(Interactor, TEXT("L'arrosoir est vide."));
			return;
		}
		ActiveUser = Character;
		ActiveUseMode = EUseMode::Water;
		ActiveSlotIndex = SlotIndex;
		++Slot.WateringCount;
		return;
	}
	SendMessage(
		Interactor,
		FString::Printf(
			TEXT("Plante %d : croissance %d%%, eau %d%%."),
			SlotIndex + 1,
			FMath::RoundToInt(Slot.GrowthProgress * 100.0f),
			FMath::RoundToInt(Slot.WaterLevel * 100.0f)));
}

void ABotanicusMultiPlantPotActor::EndPrimaryUse(
	AActor* Interactor)
{
	if (!HasAuthority() || (ActiveUser.IsValid() && ActiveUser.Get()!=Interactor))
	{
		return;
	}
    SoilPour->StopTransfer();
    if (ActiveUseMode==EUseMode::FillSoil || ActiveUseMode==EUseMode::Harvest)
        if(auto* GM=GetWorld()->GetAuthGameMode<ABotanicusGameMode>()) GM->ScheduleInventoryAutosave();
	UBotanicusAudioWorldSubsystem::WaterEnd(ActiveUser.Get());
	ActiveUser.Reset();
	ActiveUseMode = EUseMode::None;
	ActiveSlotIndex = INDEX_NONE;
	ActiveProgress = 0.0f;
	RefreshVisuals();
	ForceNetUpdate();
}

bool ABotanicusMultiPlantPotActor::UpdateActiveUse(
	float DeltaSeconds)
{
	if (ActiveUseMode == EUseMode::None)
	{
		return false;
	}
	ABotanicusCharacter* Character = ActiveUser.Get();
	if (!IsValid(Character))
	{
		EndPrimaryUse(Character);
		return true;
	}

    if (ActiveUseMode == EUseMode::FillSoil)
    {
        const int32 Aimed=ResolveAimedSlot(Character);
        if (GetSelectedItemKey(Character)!=TEXT("PottingSoil") || GetSoilFillRatio()>=1.f || !IsInteractorStillTargeting(Character,Aimed))
        {EndPrimaryUse(Character);return true;}
        const auto Transfer=BotanicusPlanterSoil::Transfer(SlotSoilLevels,GetPlantCapacity(),SoilUnits,Character->GetQuickBarComponent(),FMath::Max(0.f,DeltaSeconds)/GetSoilFillDuration());
        if(Transfer.bChanged)SoilPour->Transferred(Character,0);
        if(Transfer.bPaidBag)if(auto* GM=GetWorld()->GetAuthGameMode<ABotanicusGameMode>())GM->ScheduleInventoryAutosave();
        if(Transfer.bStopped || GetSoilFillRatio()>=1.f || GetSelectedItemKey(Character)!=TEXT("PottingSoil"))EndPrimaryUse(Character);
        return Transfer.bChanged || Transfer.bStopped;
    }

	if (!PlantSlots.IsValidIndex(ActiveSlotIndex) ||
		!IsInteractorStillTargeting(
			Character,
			ActiveSlotIndex))
	{
		EndPrimaryUse(Character);
		return true;
	}
	FBotanicusMultiPlantSlotState& Slot =
		PlantSlots[ActiveSlotIndex];
	const FBotanicusPlantDefinition* Definition =
		FindPlant(Slot.PlantKey);
	if (!Definition)
	{
		EndPrimaryUse(Character);
		return true;
	}

	if (ActiveUseMode == EUseMode::Water)
	{
		UBotanicusQuickBarComponent* QuickBar =
			Character ? Character->GetQuickBarComponent() : nullptr;
		if (!QuickBar || QuickBar->GetSelectedSlot().ItemKey != TEXT("WateringCan") ||
			QuickBar->GetSelectedWateringCanWaterLevel() <=
				KINDA_SMALL_NUMBER)
		{
			EndPrimaryUse(Character);
			return true;
		}
		const float WaterUnits = FMath::Min(QuickBar->GetSelectedWateringCanWaterLevel(), .12f * DeltaSeconds);
		if (Definition->WaterAddedPerUse > KINDA_SMALL_NUMBER && QuickBar->ConsumeSelectedWateringCanWater(WaterUnits))
		{
			ApplyWaterImpact(ActiveSlotIndex, WaterUnits, false);
			UBotanicusAudioWorldSubsystem::WaterPulse(Character);
		}
		return true;
	}

	if (!CanHarvest(ActiveSlotIndex, Character))
	{
		EndPrimaryUse(Character);
		return true;
	}
	ActiveProgress +=
		DeltaSeconds /
			FMath::Max(0.1f, Definition->HarvestDurationSeconds);
	if (ActiveProgress >= 1.0f)
	{
		int32 AddedSlotIndex = INDEX_NONE;
		if (!AddHarvestToInventory(*Character->GetQuickBarComponent(), *Definition,
			GetHarvestItemKey(ActiveSlotIndex, *Definition), ActiveSlotIndex, AddedSlotIndex))
		{
			SendMessage(
				Character,
				TEXT("Liberez une place dans la hotbar."));
			EndPrimaryUse(Character);
			return true;
		}
		Character->PlayRobotAction(EBotanicusRobotAction::Harvest, GetSoilSurfaceForSlot(ActiveSlotIndex), Character->GetRobotActionItemKey());
		UBotanicusAudioWorldSubsystem::Emit(this, TEXT("Harvest"), GetActorTransform().TransformPosition(GetSlotLocalLocation(ActiveSlotIndex)));
		UBotanicusJuiceWorldSubsystem::HarvestSucceeded(this, MultiFlowerMeshes.IsValidIndex(ActiveSlotIndex) ? MultiFlowerMeshes[ActiveSlotIndex].Get() : nullptr);
		Slot = FBotanicusMultiPlantSlotState();
		EndPrimaryUse(Character);
	}
	return true;
}

int32 ABotanicusMultiPlantPotActor::ResolveAimedSlot(
	AActor* Interactor) const
{
	const APawn* Pawn = Cast<APawn>(Interactor);
	const APlayerController* Controller =
		Pawn
			? Cast<APlayerController>(Pawn->GetController())
			: nullptr;
	if (!Controller)
	{
		return INDEX_NONE;
	}
    FVector ViewLocation; FRotator ViewRotation; Controller->GetPlayerViewPoint(ViewLocation,ViewRotation);
	FHitResult Hit;
	FCollisionQueryParams Params(
		SCENE_QUERY_STAT(BotanicusMultiPlanterAim),
		false,
		Pawn);
	FVector TargetLocation = GetActorLocation();
	if (GetWorld()->LineTraceSingleByChannel(
			Hit,
			ViewLocation,
			ViewLocation + ViewRotation.Vector() * 500.0f,
			ECC_Visibility,
			Params) &&
		Hit.GetActor() == this)
	{
		const int32 CarnivoreSlot = FindCarnivoreAimSlot(Hit.GetComponent());
		if (CarnivoreSlot != INDEX_NONE)
			return CarnivoreSlot;
		TargetLocation = Hit.ImpactPoint;
	}
    else if(!BotanicusPlanterSoil::TrySurfaceAim(this,Pawn,GetPlanterSoilExtent(),GetSoilVisualHeight(),TargetLocation)) return INDEX_NONE;
    const BotanicusPlanterSoil::FPlantLayout Layout(GetPlanterSoilExtent(), GetPlantCapacity(), PlantEdgeMargin);
    return Layout.ResolveSlot(GetActorTransform().InverseTransformPosition(TargetLocation));
}

FVector ABotanicusMultiPlantPotActor::GetSlotLocalLocation(int32 SlotIndex) const
{
    const BotanicusPlanterSoil::FPlantLayout Layout(GetPlanterSoilExtent(), GetPlantCapacity(), PlantEdgeMargin);
    const FVector Variation = PlantSlots.IsValidIndex(SlotIndex)
        ? PlantSlots[SlotIndex].PlantPlacementVariation : FVector::ZeroVector;
    const FVector Amplitude = BotanicusPlanterSoil::PlantVariationAmplitude(
        bEnableRandomPlantPlacement, PlantRandomOffsetX, PlantRandomOffsetY, PlantRandomOffsetZ);
    return Layout.Position(SlotIndex, GetSoilVisualHeight(), Variation, Amplitude);
}

const FBotanicusPlantDefinition*
ABotanicusMultiPlantPotActor::FindPlant(FName InPlantKey) const
{
	const UGameInstance* GameInstance = GetGameInstance();
	const UBotanicusPlantSubsystem* Plants =
		GameInstance
			? GameInstance->GetSubsystem<UBotanicusPlantSubsystem>()
			: nullptr;
	return Plants ? Plants->FindPlant(InPlantKey) : nullptr;
}

bool ABotanicusMultiPlantPotActor::IsMature(
	int32 SlotIndex) const
{
	return PlantSlots.IsValidIndex(SlotIndex) &&
		!PlantSlots[SlotIndex].PlantKey.IsNone() &&
		PlantSlots[SlotIndex].GrowthProgress >= 0.999f;
}

bool ABotanicusMultiPlantPotActor::GetActionablePlantMeshes(
	int32 SlotIndex, AActor* Interactor, TArray<UMeshComponent*>& Out) const
{
	const auto* Character = Cast<ABotanicusCharacter>(Interactor);
	const auto* QuickBar = Character ? Character->GetQuickBarComponent() : nullptr;
	if (!QuickBar || !PlantSlots.IsValidIndex(SlotIndex) || PlantSlots[SlotIndex].PlantKey.IsNone() ||
		PlantSlots[SlotIndex].bElementalDead || PlantSlots[SlotIndex].Carnivore.bOutside ||
		!IsSlotSoilFull(SlotIndex) || (ActiveUser.IsValid() && ActiveUser.Get() != Interactor) ||
		QuickBar->GetSelectedSlot().ItemKey == TEXT("PottingSoil"))
	{
		return false;
	}

	const bool bCanWater = QuickBar->HasSelectedWateringCan() &&
		QuickBar->GetSelectedWateringCanWaterLevel() > KINDA_SMALL_NUMBER;
	if (!bCanWater && !CanHarvest(SlotIndex, Interactor))
	{
		return false;
	}

	if (MultiStemMeshes.IsValidIndex(SlotIndex))
	{
		Out.Add(MultiStemMeshes[SlotIndex]);
	}
	if (MultiFlowerMeshes.IsValidIndex(SlotIndex))
	{
		Out.Add(MultiFlowerMeshes[SlotIndex]);
	}
	if (const auto* Carnivore = GetCarnivoreVisual(SlotIndex))
	{
		TInlineComponentArray<UMeshComponent*> Parts;
		Carnivore->GetComponents(Parts);
		Out.Append(Parts);
	}
	return true;
}

bool ABotanicusMultiPlantPotActor::CanHarvest(
	int32 SlotIndex,
	AActor* Interactor) const
{
	if (!IsMature(SlotIndex) || IsCarnivoreReserved(SlotIndex))
	{
		return false;
	}
	const FBotanicusPlantDefinition* Definition =
		FindPlant(PlantSlots[SlotIndex].PlantKey);
	return Definition &&
		(!Definition->bIsCarnivorous || !Definition->HarvestItemKey.IsNone()) &&
		CanHarvestCarnivore(SlotIndex) &&
		UBotanicusMultiToolComponent::HasTool(Interactor,Definition->HarvestToolItemKey,this,SlotIndex);
}

FName ABotanicusMultiPlantPotActor::GetSelectedItemKey(
	AActor* Interactor) const
{
	const ABotanicusCharacter* Character =
		Cast<ABotanicusCharacter>(Interactor);
	const UBotanicusQuickBarComponent* QuickBar =
		Character ? Character->GetQuickBarComponent() : nullptr;
	return QuickBar
		? QuickBar->GetSelectedSlot().ItemKey
		: NAME_None;
}

FName ABotanicusMultiPlantPotActor::GetHarvestItemKey(
	int32 SlotIndex,
	const FBotanicusPlantDefinition& Definition) const
{
	if (Definition.bIsCarnivorous)
		return Definition.HarvestItemKey;
	FString Key = Definition.HarvestItemKey.ToString();
	const FBotanicusMultiPlantSlotState& Slot =
		PlantSlots[SlotIndex];
	const float Rating =
		Slot.CareScore /
			FMath::Max(0.02f, Slot.GrowthProgress);
	if (Rating >= 0.8f)
	{
		Key += TEXT("_Exceptional");
	}
	else if (Rating >= 0.5f)
	{
		Key += TEXT("_Beautiful");
	}
	return FName(*Key);
}

bool ABotanicusMultiPlantPotActor::IsInteractorStillTargeting(
	AActor* Interactor,
	int32 SlotIndex) const
{
	return IsValid(Interactor) && SlotIndex!=INDEX_NONE && ResolveAimedSlot(Interactor) == SlotIndex &&
		FVector::DistSquared(
			Interactor->GetActorLocation(),
			GetActorLocation()) <= FMath::Square(450.0f);
}

void ABotanicusMultiPlantPotActor::RefreshVisuals()
{
	const int32 Capacity = GetPlantCapacity();
    const FBoxSphereBounds PotBounds = Mesh->CalcBounds(Mesh->GetRelativeTransform());
    const float PotRimHeight = PotBounds.Origin.Z + PotBounds.BoxExtent.Z;
    RefreshSlotSoil();

	int32 PlantedCount = 0;
	int32 DeadCount = 0;
	float TotalSoilWetness = 0.0f;
	bool bOutsideGreenhouse = false;
	float TotalEnvironmentalComfort = 0.0f;
	int32 EnvironmentPlantCount = 0;
	for (int32 Index = 0; Index < 4; ++Index)
	{
		const bool bActive = Index < Capacity;
		const FBotanicusMultiPlantSlotState& Slot =
			PlantSlots.IsValidIndex(Index)
				? PlantSlots[Index]
				: FBotanicusMultiPlantSlotState();
		const bool bPlanted =
			bActive && !Slot.PlantKey.IsNone() && !Slot.Carnivore.bOutside;
		const FBotanicusPlantDefinition* Definition =
			bPlanted ? FindPlant(Slot.PlantKey) : nullptr;
		PlantedCount += bPlanted ? 1 : 0;
		TotalSoilWetness += bPlanted
			? FMath::Clamp(Slot.WaterLevel, 0.0f, 1.0f)
			: 0.0f;
		DeadCount += Slot.bElementalDead ? 1 : 0;
		if (bPlanted && !Slot.bElementalDead)
		{
			bOutsideGreenhouse |=
				!Slot.EnvironmentState.bInsideGreenhouse;
			TotalEnvironmentalComfort +=
				Slot.EnvironmentState.OverallComfort;
			++EnvironmentPlantCount;
		}
		const float Growth =
			FMath::Clamp(Slot.GrowthProgress, 0.02f, 1.0f);
		const FVector BaseLocation = GetSlotLocalLocation(Index);
		const bool bMatureStage = Slot.GrowthProgress >= 1.0f - KINDA_SMALL_NUMBER;
		TSoftObjectPtr<UStaticMesh> StageMeshReference;
		if (Definition)
		{
			if (bMatureStage)
			{
				StageMeshReference = Definition->MatureGrowthMesh;
			}
			else if (Slot.GrowthProgress >= 0.70f)
			{
				StageMeshReference = Definition->LargeGrowthMesh;
			}
			else if (Slot.GrowthProgress >= 0.30f)
			{
				StageMeshReference = Definition->MediumGrowthMesh;
			}
			else
			{
				StageMeshReference = Definition->SmallGrowthMesh;
			}
		}
		UStaticMesh* StageMesh = StageMeshReference.IsNull()
			? nullptr
			: StageMeshReference.LoadSynchronous();
		const bool bUsesStageMesh = StageMesh != nullptr;
		const bool bShadowClosed =
			Definition &&
			Definition->Element == EBotanicusPlantElement::Shadow &&
			Slot.EnvironmentState.bEnvironmentAvailable &&
			Slot.EnvironmentState.LuminosityCondition ==
				EBotanicusPlantEnvironmentCondition::TooHigh;
		const float BehaviourHorizontalScale = bShadowClosed
			? FMath::Clamp(
				Definition->ShadowClosedHorizontalScale, 0.1f, 1.0f)
			: 1.0f;
		const float BehaviourVerticalScale = bShadowClosed
			? FMath::Clamp(
				Definition->ShadowClosedVerticalScale, 0.1f, 1.0f)
			: 1.0f;
		MultiStemMeshes[Index]->SetVisibility(
			bPlanted && !bUsesStageMesh);
		MultiFlowerMeshes[Index]->SetVisibility(bPlanted);
		if (bUsesStageMesh)
		{
			if (MultiFlowerMeshes[Index]->GetStaticMesh() != StageMesh)
			{
				MultiFlowerMeshes[Index]->SetStaticMesh(StageMesh);
				MultiFlowerMeshes[Index]->EmptyOverrideMaterials();
			}
			const FBox Bounds = StageMesh->GetBoundingBox();
			const float MeshHeight =
				FMath::Max(0.01f, Bounds.GetSize().Z);
			const float MinimumHeight = FMath::Max(
				0.1f, Definition->MinimumGrowthVisualHeight);
			const float MatureHeight = FMath::Max(
				MinimumHeight, Definition->MatureGrowthVisualHeight);
			const float DesiredHeight = FMath::Lerp(
				MinimumHeight, MatureHeight, Growth);
			const float UniformScale = DesiredHeight * Slot.PlantVisualSize / MeshHeight;
			const FVector BehaviourScale(
				UniformScale * BehaviourHorizontalScale,
				UniformScale * BehaviourHorizontalScale,
				UniformScale * BehaviourVerticalScale);
			FRotator PlantRotation = MultiFlowerMeshes[Index]->GetRelativeRotation();
			PlantRotation.Yaw = UBotanicusPlantSubsystem::GetPlantVisualYaw(Slot.PlantVisualSize);
			const FVector OriginOffset = UBotanicusPlantSubsystem::GetGrowthMeshOriginOffset(
				*this, *StageMesh, BehaviourScale);
			MultiFlowerMeshes[Index]->SetRelativeScale3D(BehaviourScale);
			MultiFlowerMeshes[Index]->SetRelativeLocationAndRotation(
				BaseLocation + PlantRotation.RotateVector(OriginOffset), PlantRotation);
		}
		else
		{
			static UStaticMesh* FallbackFlowerMesh =
				LoadObject<UStaticMesh>(
					nullptr,
					TEXT("/Engine/BasicShapes/Sphere.Sphere"));
			if (FallbackFlowerMesh &&
				MultiFlowerMeshes[Index]->GetStaticMesh() !=
					FallbackFlowerMesh)
			{
				MultiFlowerMeshes[Index]->SetStaticMesh(
					FallbackFlowerMesh);
				MultiFlowerMeshes[Index]->EmptyOverrideMaterials();
			}
			MultiStemMeshes[Index]->SetRelativeLocation(
				BaseLocation + FVector(0.0f, 0.0f, 9.0f * Growth));
			MultiStemMeshes[Index]->SetRelativeScale3D(
				FVector(0.045f, 0.045f, 0.18f * Growth));
			MultiFlowerMeshes[Index]->SetRelativeLocation(
				BaseLocation +
					FVector(0.0f, 0.0f, 18.0f * Growth + 8.0f));
			MultiFlowerMeshes[Index]->SetRelativeScale3D(
				FVector(
					0.16f * Growth * BehaviourHorizontalScale,
					0.16f * Growth * BehaviourHorizontalScale,
					0.16f * Growth * BehaviourVerticalScale));
			UBotanicusJuiceWorldSubsystem::ApplyFallbackWilt(MultiStemMeshes[Index], MultiFlowerMeshes[Index],
				BaseLocation, Slot.PlantVisualSize, bPlanted && Slot.bElementalDead);
		}
		UBotanicusJuiceWorldSubsystem::SetPlantCharred(MultiFlowerMeshes[Index], bPlanted && Slot.bElementalDead, bUsesStageMesh);
		UBotanicusJuiceWorldSubsystem::SetPlantCharred(MultiStemMeshes[Index], bPlanted && Slot.bElementalDead);
		if (bUsesStageMesh && !Slot.bElementalDead)
		{
			UBotanicusJuiceWorldSubsystem::BindFoliage(MultiFlowerMeshes[Index]);
		}
		const bool bBlockout = UpdateCarnivoreVisual(Index, Definition, Growth, bPlanted && !Slot.bElementalDead);
		if (bBlockout)
		{
			MultiStemMeshes[Index]->SetVisibility(false);
			MultiFlowerMeshes[Index]->SetVisibility(false);
		}
		RefreshPlantAmbience(Index, bBlockout ? GetCarnivoreVisual(Index)->GetCanopy() : MultiFlowerMeshes[Index].Get(),
			bPlanted && !Slot.bElementalDead ? Definition : nullptr);
		UBotanicusJuiceWorldSubsystem::SetShadowPlant(MultiFlowerMeshes[Index],
			bPlanted && !Slot.bElementalDead && Definition && Definition->Element == EBotanicusPlantElement::Shadow);
		UBotanicusJuiceWorldSubsystem::SetFirePlant(MultiFlowerMeshes[Index],
			bPlanted && !Slot.bElementalDead && Definition && Definition->Element == EBotanicusPlantElement::Fire);
		UBotanicusJuiceWorldSubsystem::SetMaturePlantEffect(MultiFlowerMeshes[Index],
			bPlanted && !Slot.bElementalDead && bMatureStage && bUsesStageMesh && Definition
				? Definition->MatureEffect : TSoftObjectPtr<UNiagaraSystem>());
		UBotanicusJuiceWorldSubsystem::SetWaterPlant(MultiFlowerMeshes[Index],
			bPlanted && !Slot.bElementalDead && Definition && Definition->Element == EBotanicusPlantElement::Water
				? Definition->PlantKey : NAME_None);
		UBotanicusJuiceWorldSubsystem::SetNormalPlant(MultiFlowerMeshes[Index],
			bPlanted && !Slot.bElementalDead && Definition && !Definition->bIsCarnivorous &&
				Definition->Element == EBotanicusPlantElement::Normal ? Definition->PlantKey : NAME_None,
			Growth);
		const bool bIcePlant = bPlanted && !Slot.bElementalDead && Definition &&
			Definition->Element == EBotanicusPlantElement::Ice;
		UBotanicusJuiceWorldSubsystem::SetIcePlant(MultiFlowerMeshes[Index], Mesh, bIcePlant,
			bIcePlant ? GetSoilSurfaceForSlot(Index) : FVector::ZeroVector,
			FVector2D(FMath::Clamp(PlantEdgeMargin, 3.0f, 10.0f)));
		if (SlotGrowthWidgets.IsValidIndex(Index) &&
			SlotGrowthWidgets[Index])
		{
			UWidgetComponent* GrowthComponent = SlotGrowthWidgets[Index];
			if(!GrowthComponent->ComponentHasTag(TEXT("BotanicusPlantContextUI"))) GrowthComponent->SetRelativeScale3D(
				FVector(SlotGrowthWidgetScale));
			const UStaticMesh* PlantMesh =
				MultiFlowerMeshes[Index]->GetStaticMesh();
			const auto* Canopy = bBlockout ? GetCarnivoreVisual(Index)->GetCanopy() : nullptr;
			const float PlantTopHeight = Canopy
				? GetActorTransform().InverseTransformPosition(Canopy->Bounds.Origin).Z + Canopy->Bounds.BoxExtent.Z
				: PlantMesh
				? MultiFlowerMeshes[Index]->GetRelativeLocation().Z +
					PlantMesh->GetBoundingBox().Max.Z *
					MultiFlowerMeshes[Index]->GetRelativeScale3D().Z
				: BaseLocation.Z;
			const float WidgetBelowPivot =
				GrowthComponent->GetDrawSize().Y * SlotGrowthWidgetScale *
				GrowthComponent->GetPivot().Y;
			if(GrowthComponent->GetWidgetSpace()==EWidgetSpace::World && !GrowthComponent->ComponentHasTag(TEXT("BotanicusPlantContextUI"))) GrowthComponent->SetRelativeLocation(FVector(
				BaseLocation.X,
				BaseLocation.Y,
				FMath::Max(PlantTopHeight, PotRimHeight) +
				SlotGrowthWidgetClearance + WidgetBelowPivot));
			if (UBotanicusPlantGrowthWidget* GrowthWidget =
				Cast<UBotanicusPlantGrowthWidget>(GrowthComponent->GetWidget()))
			{
				const FText PlantName = Definition &&
					!Definition->DisplayName.IsEmpty()
						? Definition->DisplayName
						: FText::FromName(Slot.PlantKey);
				GrowthWidget->SetPlantStatus(
					PlantName, Slot.WaterLevel, Slot.GrowthProgress, GetSatietyRatio(Index));
			}
			if (!bPlanted || ActorHasTag(TEXT("BotanicusPlacementPreview"))) GrowthComponent->SetVisibility(false);
		}

		if (EnvironmentDebugWidgets.IsValidIndex(Index) &&
			EnvironmentDebugWidgets[Index])
		{
			UWidgetComponent* DebugComponent =
				EnvironmentDebugWidgets[Index];
			if (!DebugComponent->GetWidget())
			{
				DebugComponent->InitWidget();
			}
			UBotanicusPlantEnvironmentDebugWidget* DebugWidget =
				Cast<UBotanicusPlantEnvironmentDebugWidget>(
					DebugComponent->GetWidget());
			if (DebugWidget)
			{
				DebugWidget->SetEnvironmentState(Slot.EnvironmentState);
			}
			if (!bPlanted || ActorHasTag(TEXT("BotanicusPlacementPreview"))) DebugComponent->SetVisibility(false);
		}
	}
	if (MultiSoilDynamicMaterial)
	{
		const float AverageWetness = PlantedCount > 0
			? TotalSoilWetness / static_cast<float>(PlantedCount)
			: 0.0f;
		UBotanicusJuiceWorldSubsystem::SetSoilWetness(this, MultiSoilDynamicMaterial, AverageWetness);
	}
	if (MultiStatusText)
	{
		const FString EnvironmentStatus = EnvironmentPlantCount > 0
				? FString::Printf(
					TEXT("%s | CONFORT MOYEN %d%%"),
					bOutsideGreenhouse ? TEXT("EXTERIEUR") : TEXT("SERRE"),
					FMath::RoundToInt(
						TotalEnvironmentalComfort /
							static_cast<float>(EnvironmentPlantCount) * 100.0f))
				: TEXT("-");
		MultiStatusText->SetText(
			FText::FromString(
				FString::Printf(
					TEXT(
						"JARDINIERE %d PLACES\nTERREAU : %d/%d\nPLANTES : %d/%d\nMORTES : %d\nENVIRONNEMENT : %s"),
					Capacity,
					SoilUnits,
					Capacity,
					PlantedCount,
					Capacity,
					DeadCount,
					*EnvironmentStatus)));
	}
}

void ABotanicusMultiPlantPotActor::ApplyElementalInfluence(
	EBotanicusPlantElement SourceElement,
	const FVector& SourceLocation)
{
	if (!HasAuthority() ||
		FVector::DistSquared(
			GetActorLocation(),
			SourceLocation) > FMath::Square(500.0f))
	{
		return;
	}
	bool bChanged = false;
	for (FBotanicusMultiPlantSlotState& Slot : PlantSlots)
	{
		if (Slot.bElementalDead || Slot.Carnivore.bOutside || Slot.PlantKey.IsNone())
		{
			continue;
		}
		const FBotanicusPlantDefinition* Definition =
			FindPlant(Slot.PlantKey);
		if (!Definition)
		{
			continue;
		}
		const bool bBurnedByFire =
			SourceElement == EBotanicusPlantElement::Fire &&
			Definition->Element == EBotanicusPlantElement::Normal;
		const bool bExtinguishedByWater =
			SourceElement == EBotanicusPlantElement::Water &&
			Definition->Element == EBotanicusPlantElement::Fire;
		if (bBurnedByFire || bExtinguishedByWater)
		{
			Slot.bElementalDead = true;
			bChanged = true;
		}
	}
	if (bChanged)
	{
		EndPrimaryUse(ActiveUser.Get());
		RefreshVisuals();
		ForceNetUpdate();
	}
}

bool ABotanicusMultiPlantPotActor::ProcessElementalInteractions()
{
	TArray<EBotanicusPlantElement> Sources;
	for (const FBotanicusMultiPlantSlotState& Slot : PlantSlots)
	{
		if (Slot.bElementalDead || Slot.Carnivore.bOutside || Slot.PlantKey.IsNone())
		{
			continue;
		}
		const FBotanicusPlantDefinition* Definition =
			FindPlant(Slot.PlantKey);
		if (Definition &&
			(Definition->Element == EBotanicusPlantElement::Fire ||
			 Definition->Element == EBotanicusPlantElement::Water))
		{
			Sources.AddUnique(Definition->Element);
		}
	}
	if (Sources.Num() == 0)
	{
		return false;
	}

	int32 DeadBefore = 0;
	for (const FBotanicusMultiPlantSlotState& Slot : PlantSlots)
	{
		DeadBefore += Slot.bElementalDead ? 1 : 0;
	}
	const FVector SourceLocation = GetActorLocation();
	for (EBotanicusPlantElement Source : Sources)
	{
		ApplyElementalInfluence(Source, SourceLocation);
		for (TActorIterator<ABotanicusPlantPotActor> It(GetWorld());
			 It;
			 ++It)
		{
			if (*It == this ||
				FVector::DistSquared(
					It->GetActorLocation(),
					SourceLocation) > FMath::Square(500.0f))
			{
				continue;
			}
			if (ABotanicusMultiPlantPotActor* OtherMulti =
				Cast<ABotanicusMultiPlantPotActor>(*It))
			{
				OtherMulti->ApplyElementalInfluence(
					Source,
					SourceLocation);
			}
			else
			{
				It->ApplyElementalInfluence(
					Source,
					SourceLocation);
			}
		}
	}
	int32 DeadAfter = 0;
	for (const FBotanicusMultiPlantSlotState& Slot : PlantSlots)
	{
		DeadAfter += Slot.bElementalDead ? 1 : 0;
	}
	return DeadAfter != DeadBefore;
}

FBotanicusPlantEnvironmentState
ABotanicusMultiPlantPotActor::EvaluateEnvironmentState(
	const FBotanicusPlantDefinition& Definition) const
{
	const UBotanicusEnvironmentSubsystem* EnvironmentSubsystem =
		GetWorld()
			? GetWorld()->GetSubsystem<UBotanicusEnvironmentSubsystem>()
			: nullptr;
	float Temperature = 0.0f;
	float Humidity = 0.0f;
	float Luminosity = 0.0f;
	bool bInsideGreenhouse = false;
	const bool bEnvironmentAvailable = EnvironmentSubsystem &&
		EnvironmentSubsystem->GetEnvironmentAtLocation(
			GetActorLocation(),
			Temperature,
			Humidity,
			Luminosity,
			bInsideGreenhouse);
	return EvaluateBotanicusPlantEnvironment(
		Definition.Environment,
		bEnvironmentAvailable,
		bInsideGreenhouse,
		Temperature,
		Humidity,
		Luminosity);
}

FBotanicusPlantEnvironmentState
ABotanicusMultiPlantPotActor::GetSlotEnvironmentState(
	int32 SlotIndex) const
{
	return PlantSlots.IsValidIndex(SlotIndex)
		? PlantSlots[SlotIndex].EnvironmentState
		: FBotanicusPlantEnvironmentState();
}

void ABotanicusMultiPlantPotActor::SendMessage(
	AActor* Interactor,
	const FString& Message) const
{
	const APawn* Pawn = Cast<APawn>(Interactor);
	if (APlayerController* Controller =
		Pawn
			? Cast<APlayerController>(Pawn->GetController())
			: nullptr)
	{
		Controller->ClientMessage(Message);
	}
}

void ABotanicusMultiPlantPotActor::RestoreMultiPlantState(
	int32 InSoilUnits,
	const TArray<FBotanicusMultiPlantSlotState>& InSlots)
{
	if (!HasAuthority())
	{
		return;
	}
	SoilUnits = FMath::Clamp(
		InSoilUnits,
		0,
		GetPlantCapacity());
	PlantSlots.SetNum(4);
	for (int32 Index = 0;
		 Index < FMath::Min(4, InSlots.Num());
		 ++Index)
	{
		auto& Slot = PlantSlots[Index];
		const auto PreviousCarnivore = Slot.PlantKey == InSlots[Index].PlantKey ? Slot.Carnivore : FBotanicusCarnivoreState();
		const float PreviousSize = Slot.PlantKey == InSlots[Index].PlantKey ? Slot.PlantVisualSize : 0.0f;
		Slot = InSlots[Index];
		if (!Slot.PlantKey.IsNone())
		{
			Slot.PlantVisualSize = FBotanicusPlantDefinition::ResolveVisualSize(
				Slot.PlantVisualSize > 0.0f ? Slot.PlantVisualSize : PreviousSize);
		}
		RestoreCarnivore(Slot.Carnivore, FindPlant(Slot.PlantKey), Slot.GrowthProgress);
		NotifyCarnivoreChange(Index, PreviousCarnivore, Slot.Carnivore);
	}
    SlotSoilLevels.SetNumZeroed(4);
    for (int32 I=0; I<4; ++I) SlotSoilLevels[I]=I<SoilUnits?1.f:0.f;
	RefreshVisuals();
	ForceNetUpdate();
}

FBotanicusCarnivoreState ABotanicusMultiPlantPotActor::GetCarnivoreState(int32 Slot) const
{
	return PlantSlots.IsValidIndex(Slot) ? PlantSlots[Slot].Carnivore : FBotanicusCarnivoreState();
}

float ABotanicusMultiPlantPotActor::GetSatietyRatio(int32 Slot) const
{
	if (!PlantSlots.IsValidIndex(Slot) || PlantSlots[Slot].bElementalDead || !PlantSlots[Slot].Carnivore.IsSet())
		return -1.f;
	const auto* Definition = FindPlant(PlantSlots[Slot].PlantKey);
	return Definition && Definition->bIsCarnivorous ? PlantSlots[Slot].Carnivore.GetRatio(Definition->Carnivorous) : -1.f;
}

float ABotanicusMultiPlantPotActor::GetMobileCarnivoreGrowth(int32 Slot) const
{
	return PlantSlots.IsValidIndex(Slot) ? PlantSlots[Slot].GrowthProgress : 0.f;
}

FBotanicusCarnivoreState* ABotanicusMultiPlantPotActor::FindMutableCarnivoreState(int32 Slot)
{
	return PlantSlots.IsValidIndex(Slot) ? &PlantSlots[Slot].Carnivore : nullptr;
}

void ABotanicusMultiPlantPotActor::RefreshCarnivorePresentation()
{
	RefreshVisuals();
}

const FBotanicusPlantDefinition* ABotanicusMultiPlantPotActor::GetCarnivoreDefinition(int32 Slot) const
{
	return PlantSlots.IsValidIndex(Slot) ? FindPlant(PlantSlots[Slot].PlantKey) : nullptr;
}

bool ABotanicusMultiPlantPotActor::ApplyCarnivoreFood(FName FoodItemId, float Amount, int32 SlotIndex,
	UBotanicusQuickBarComponent* Inventory, float& AppliedRatio, bool bMobile)
{
	if (!HasAuthority() || GetNetMode() == NM_Client || !PlantSlots.IsValidIndex(SlotIndex) ||
		SlotIndex >= GetPlantCapacity() || !IsSlotSoilFull(SlotIndex))
		return false;
	auto& Slot = PlantSlots[SlotIndex];
	if (bMobile != Slot.Carnivore.bOutside || Slot.bElementalDead || !FeedCarnivore(Slot.Carnivore, FindPlant(Slot.PlantKey), Slot.GrowthProgress, SlotIndex, FoodItemId, Amount, Inventory, AppliedRatio))
		return false;
	RefreshVisuals();
	ForceNetUpdate();
	return true;
}

void ABotanicusMultiPlantPotActor::OnRep_PlantSlots(const TArray<FBotanicusMultiPlantSlotState>& Previous)
{
	for (int32 Index = 0; Index < PlantSlots.Num(); ++Index)
	{
		const auto& Slot = PlantSlots[Index];
		const bool bSamePlant = Previous.IsValidIndex(Index) && Previous[Index].PlantKey == Slot.PlantKey;
		NotifyCarnivoreChange(Index, bSamePlant ? Previous[Index].Carnivore : FBotanicusCarnivoreState(), Slot.Carnivore);
	}
	OnRep_MultiPlantState();
}

void ABotanicusMultiPlantPotActor::OnRep_MultiPlantState()
{
	if (PlantSlots.Num() < 4)
	{
		PlantSlots.SetNum(4);
	}
	RefreshVisuals();
}

void ABotanicusMultiPlantPotActor::ConfigureAsLocalPreview(
	bool bIsValid)
{
	ABotanicusPlaceableItemActor::ConfigureAsLocalPreview(bIsValid);
    RefreshSoilContainer();
	for (UWidgetComponent* GrowthWidget : SlotGrowthWidgets)
	{
		if (GrowthWidget)
		{
			GrowthWidget->SetVisibility(false);
		}
	}
	if (MultiStatusText)
	{
		MultiStatusText->SetVisibility(false);
	}
}


bool ABotanicusMultiPlantPotActor::GetAutomaticWateringNeed(int32 Index,float Ratio,FBotanicusAutomaticWateringNeed& Out) const
{
    if(IsCarnivoreReserved(Index) || IsAutomaticWateringMature(Index) || !GetIsReplicated() || IsActorBeingDestroyed() || SoilUnits<=0 || IsHidden() || !PlantSlots.IsValidIndex(Index) || ActorHasTag(TEXT("BotanicusPlacementPreview")) || ActorHasTag(TEXT("BotanicusEquippedPreview")) || ActorHasTag(TEXT("BotanicusInspectionPreview")))return false;
    for(const AActor* P=GetAttachParentActor();P;P=P->GetAttachParentActor())if(P->IsA<APawn>())return false;
    const auto& S=PlantSlots[Index];if(S.bElementalDead || S.PlantKey.IsNone())return false;
    const auto* D=FindPlant(S.PlantKey);if(D && GetPotElement()!=EBotanicusPlantElement::Normal && D->Element!=GetPotElement())return false;
    if(!FBotanicusAutomaticWateringNeed::Read(D,S.WaterLevel,Ratio,Out))return false;
    Out.SoilPoint=GetSoilSurfaceForSlot(Index);return true;
}
float ABotanicusMultiPlantPotActor::ApplyAutomaticWater(int32 Index,float Ratio,float AvailableUnits,bool bFirstPulse)
{
    FBotanicusAutomaticWateringNeed N;if(!HasAuthority() || AvailableUnits<=0 || !GetAutomaticWateringNeed(Index,Ratio,N))return 0;
    auto& S=PlantSlots[Index];const float Added=FMath::Min(FMath::Max(0.f,N.Target-S.WaterLevel),AvailableUnits/N.UnitsPerMoisture);
    if (Added <= 0.f) return 0.f;
    const float PreviousWater = S.WaterLevel;
    S.WaterLevel = FMath::Min(N.Maximum, S.WaterLevel + Added);
    RecordPotWatering(Index, *FindPlant(S.PlantKey), PreviousWater, S.WaterLevel);
    if (bFirstPulse) ++S.WateringCount;
    RefreshVisuals();ForceNetUpdate();return Added*N.UnitsPerMoisture;
}

int32 ABotanicusMultiPlantPotActor::FindWaterImpactSlot(const FVector& SoilImpact) const
{
    const BotanicusPlanterSoil::FPlantLayout Layout(GetPlanterSoilExtent(), GetPlantCapacity(), PlantEdgeMargin);
    return Layout.ResolveSlot(GetActorTransform().InverseTransformPosition(SoilImpact));
}

void ABotanicusMultiPlantPotActor::ApplyWaterImpact(int32 Slot, float WaterUnits, bool bCountWatering)
{
	if (!HasAuthority() || !PlantSlots.IsValidIndex(Slot) || !IsSlotSoilFull(Slot)
		|| IsCarnivoreReserved(Slot) || WaterUnits <= 0.f)
		return;

	auto& Plant = PlantSlots[Slot];
	const auto* Definition = FindPlant(Plant.PlantKey);
	if (!Definition || Plant.bElementalDead
		|| (GetPotElement() != EBotanicusPlantElement::Normal && Definition->Element != GetPotElement()))
		return;
	const float PreviousWater = Plant.WaterLevel;
	const float PouredWater = PreviousWater + WaterUnits * Definition->WaterAddedPerUse / .12f;
	Plant.WaterLevel = FMath::Min(1.f, PouredWater);
	RecordPotWatering(Slot, *Definition, PreviousWater, Plant.WaterLevel, FMath::Max(0.f, PouredWater - 1.f));
	if (Plant.WaterLevel <= PreviousWater)
		return;
	if (bCountWatering)
		++Plant.WateringCount;
	RefreshVisuals();
	ForceNetUpdate();
}

int32 ABotanicusMultiPlantPotActor::ResolveTransplantSlot(AActor* Interactor, FName IncomingPlant) const
{
	const int32 Index = ResolveAimedSlot(Interactor);
	if (!PlantSlots.IsValidIndex(Index) || ActiveUser.IsValid() || IsCarnivoreReserved(Index)) return INDEX_NONE;

	const auto& Slot = PlantSlots[Index];
	const bool bCanTransplant = IncomingPlant.IsNone()
		? !Slot.PlantKey.IsNone() && !Slot.bElementalDead && FindPlant(Slot.PlantKey) && CanLiftTransplant(Slot.Carnivore)
		: IsSlotSoilFull(Index) && Slot.PlantKey.IsNone() && CanReplantSpecies(IncomingPlant);
	return bCanTransplant ? Index : INDEX_NONE;
}

bool ABotanicusMultiPlantPotActor::ExchangeTransplantPlant(AActor* Interactor, int32 Index,
	FBotanicusMultiPlantSlotState& Plant, FName& HarvestItemKey)
{
	if (!HasAuthority() || Index == INDEX_NONE || ResolveTransplantSlot(Interactor, Plant.PlantKey) != Index) return false;

	auto& Slot = PlantSlots[Index];
	const float SoilMoisture = Slot.WaterLevel;
	if (Plant.PlantKey.IsNone())
	{
		Plant = Slot;
		const auto& Definition = *FindPlant(Slot.PlantKey);
		HarvestItemKey = GetHarvestItemKey(Index, Definition);
		if (HarvestItemKey.IsNone()) HarvestItemKey = Definition.HarvestItemKey;
		Slot = FBotanicusMultiPlantSlotState();
	}
	else
	{
		Slot = Plant;
		Slot.PlantPlacementVariation = bEnableRandomPlantPlacement ? BotanicusPlanterSoil::MakePlantVariation() : FVector::ZeroVector;
		RestoreCarnivore(Slot.Carnivore, FindPlant(Slot.PlantKey), Slot.GrowthProgress);
		NotifyCarnivoreChange(Index, {}, Slot.Carnivore);
	}
	Slot.WaterLevel = SoilMoisture;
	RefreshVisuals();
	ForceNetUpdate();
	return true;
}

int32 ABotanicusMultiPlantPotActor::ResolveDeadPlantSlot(AActor* Interactor) const
{
	const int32 Slot = ResolveAimedSlot(Interactor);
	return PlantSlots.IsValidIndex(Slot) && PlantSlots[Slot].bElementalDead &&
		!PlantSlots[Slot].PlantKey.IsNone() && !PlantSlots[Slot].Carnivore.bOutside ? Slot : INDEX_NONE;
}

bool ABotanicusMultiPlantPotActor::ResolveHarvestTool(const AActor* Interactor,FName& OutTool,int32& OutSlot) const
{
    OutTool=NAME_None;OutSlot=ResolveAimedSlot(const_cast<AActor*>(Interactor));
	if (PlantSlots.IsValidIndex(OutSlot) && PlantSlots[OutSlot].bElementalDead &&
		!PlantSlots[OutSlot].PlantKey.IsNone() && !PlantSlots[OutSlot].Carnivore.bOutside &&
		(!ActiveUser.IsValid() || ActiveUser.Get() == Interactor))
	{
		OutTool = TEXT("GardenTrowel");
		return true;
	}
    if(GetSoilFillRatio()<1.f && GetSelectedItemKey(const_cast<AActor*>(Interactor))==TEXT("PottingSoil"))return false;
    if(!IsMature(OutSlot) || !IsSlotSoilFull(OutSlot) || PlantSlots[OutSlot].bElementalDead || (ActiveUser.IsValid() && ActiveUser.Get()!=Interactor))return false;const auto* D=FindPlant(PlantSlots[OutSlot].PlantKey);
    if(!D || D->HarvestToolItemKey.IsNone() || !CanHarvestCarnivore(OutSlot))return false;OutTool=D->HarvestToolItemKey;return true;
}

void ABotanicusMultiPlantPotActor::RestoreSoilLevels(const TArray<float>& Levels)
{
    if (!HasAuthority() || Levels.IsEmpty()) return;
    SlotSoilLevels.SetNumZeroed(4); SoilUnits=0;
    for (int32 I=0; I<4; ++I)
    {
        SlotSoilLevels[I]=Levels.IsValidIndex(I)?FMath::Clamp(Levels[I],0.f,1.f):0.f;
        if (I<GetPlantCapacity() && IsSlotSoilFull(I)) ++SoilUnits;
    }
    RefreshVisuals(); ForceNetUpdate();
}
FVector ABotanicusMultiPlantPotActor::GetSoilSurfaceForSlot(int32 Slot) const
{
    FVector Local=GetSlotLocalLocation(Slot);
    Local.Z=GetSoilVisualHeight();return GetActorTransform().TransformPosition(Local);
}

void ABotanicusMultiPlantPotActor::RefreshSlotSoil()
{
    if (SlotSoilVisuals.IsEmpty()) return;
    float Ratio=GetSoilFillRatio(),Wetness=0;int32 Occupied=0;
    if(GetWorld() && !GetWorld()->IsGameWorld()) Ratio=FMath::Clamp(SoilVisualPreviewFillRatio,0.f,1.f);
    for(const auto& Slot:PlantSlots)if(!Slot.PlantKey.IsNone()){Wetness+=Slot.WaterLevel;++Occupied;}
    const FVector2D Extent=GetPlanterSoilExtent();
    const FVector2D Heights = GetPlanterSoilHeightRange();
    BotanicusPlanterSoil::Surface(SlotSoilVisuals[0],Extent,Heights.X,Heights.Y,Ratio,Wetness/FMath::Max(1,Occupied));
    const int32 Capacity = GetPlantCapacity();
    const BotanicusPlanterSoil::FPlantLayout Layout(Extent, Capacity, PlantEdgeMargin);
    const float Height = GetSoilVisualHeight();
    const double Relief = FMath::Min3(2.4, FMath::Max(0.5, Height - Heights.X) * 0.22, Extent.GetMin() * 0.10);
    const double AlongExtent = Layout.bAlongX ? Extent.X : Extent.Y;
    const float RimHeight = GetPotWaterBounds().Max.Z;
    for (int32 Index = 0; Index < SlotSoilVisuals.Num(); ++Index)
    {
        const double Start = Index == 0 ? -AlongExtent : -Layout.HalfLength + Index * Layout.CellLength;
        const double End = Index == Capacity - 1 ? AlongExtent : -Layout.HalfLength + (Index + 1) * Layout.CellLength;
        const double Mid = (Start + End) * 0.5;
        const double HalfWidth = (End - Start) * 0.5;
        const float Moisture = Ratio > 0.f && Index < Capacity && PlantSlots.IsValidIndex(Index)
            ? PlantSlots[Index].WaterLevel : 0.f;
        const FVector2D CellExtent = Layout.bAlongX ? FVector2D(HalfWidth, Extent.Y) : FVector2D(Extent.X, HalfWidth);
        UpdatePotWaterSurface(Index, Moisture,
            FVector(Layout.bAlongX ? Mid : 0., Layout.bAlongX ? 0. : Mid, Height),
            CellExtent, CellExtent, Relief, RimHeight, true);
    }

    // Keep old native component names valid for existing Blueprint references; only one renders.
    for(int32 I=1;I<SlotSoilVisuals.Num();++I)BotanicusPlanterSoil::Hide(SlotSoilVisuals[I]);
}

void ABotanicusMultiPlantPotActor::RefreshSoilContainer()
{
    const bool bSolidBlockout=Mesh && Mesh->GetStaticMesh() && Mesh->GetStaticMesh()->GetPathName()==TEXT("/Engine/BasicShapes/Cube.Cube");
    if (bSolidBlockout) Mesh->SetVisibility(false);
    for (auto& W:SoilContainerWalls) W->SetVisibility(bSolidBlockout);
    if (!bSolidBlockout || SoilContainerWalls.Num()!=5) return;
    const auto B=Mesh->CalcBounds(Mesh->GetRelativeTransform());
    const float X=B.BoxExtent.X,Y=B.BoxExtent.Y,Bottom=B.Origin.Z-B.BoxExtent.Z;
    const float Top = Bottom + FMath::Max(30.f, GetSoilMaximumHeight() + 15.5f) * GetPlanterDimensionScale().Z;
    const FVector Scale = GetPlanterDimensionScale();
    const double Z = (Bottom + Top) * 0.5, Height = Top - Bottom;
    const FVector Positions[] = {
        FVector(-X + Scale.X, 0, Z), FVector(X - Scale.X, 0, Z),
        FVector(0, -Y + Scale.Y, Z), FVector(0, Y - Scale.Y, Z),
        FVector(0, 0, Bottom + Scale.Z)};
    const FVector Sizes[] = {
        FVector(2 * Scale.X, Y * 2, Height), FVector(2 * Scale.X, Y * 2, Height),
        FVector(X * 2, 2 * Scale.Y, Height), FVector(X * 2, 2 * Scale.Y, Height),
        FVector(X * 2, Y * 2, 2 * Scale.Z)};
    for (int32 I=0;I<5;++I)
    {
        auto* W=SoilContainerWalls[I].Get();W->SetRelativeLocation(Positions[I]);W->SetRelativeScale3D(Sizes[I]/100.f);
        for (int32 M=0;M<Mesh->GetNumMaterials();++M) W->SetMaterial(M,Mesh->GetMaterial(M));
    }
}

void ABotanicusMultiPlantPotActor::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    RefreshPlanterDimensions();
    RefreshVisuals();
}
float ABotanicusMultiPlantPotActor::GetSoilFillRatio() const
{
    return FMath::Clamp(BotanicusPlanterSoil::Total(SlotSoilLevels,GetPlantCapacity())/float(GetPlantCapacity()),0.f,1.f);
}
float ABotanicusMultiPlantPotActor::GetSoilVisualHeight() const
{
    const FVector2D Heights = GetPlanterSoilHeightRange();
    return FMath::Lerp(Heights.X, Heights.Y, GetSoilFillRatio());
}
FVector ABotanicusMultiPlantPotActor::GetSoilPourTarget(const APawn* Source) const
{
    return BotanicusPlanterSoil::AimedSurface(this,Source,GetPlanterSoilExtent(),GetSoilVisualHeight());
}


FVector ABotanicusMultiPlantPotActor::GetPlanterDimensionScale() const
{
    return FVector(FMath::Max(0.25f, PlanterLengthScale),
        FMath::Max(0.25f, PlanterWidthScale), FMath::Max(0.25f, PlanterHeightScale));
}

FVector2D ABotanicusMultiPlantPotActor::GetPlanterSoilExtent() const
{
    const FVector Scale = GetPlanterDimensionScale();
    if (Mesh->GetStaticMesh() && Mesh->GetStaticMesh()->GetPathName() != TEXT("/Engine/BasicShapes/Cube.Cube"))
    {
        // The imported preparation planter's inner faces are at 92.7% and 86.6%
        // of its outer extents, measured on the straight walls below the rim.
        const FVector Extent = Mesh->CalcBounds(Mesh->GetRelativeTransform()).BoxExtent;
        return FVector2D(Extent.X * 0.927 - 0.25 * Scale.X, Extent.Y * 0.866 - 0.25 * Scale.Y);
    }

    const FVector2D Extent = BotanicusPlanterSoil::ClassicExtent(GetPlantCapacity());
    return Extent * FVector2D(Scale.X, Scale.Y);
}

FBox ABotanicusMultiPlantPotActor::GetPotWaterBounds() const
{
    FBox Bounds = Super::GetPotWaterBounds();
    if (Mesh->GetStaticMesh() && Mesh->GetStaticMesh()->GetPathName() == TEXT("/Engine/BasicShapes/Cube.Cube"))
        Bounds.Max.Z = Bounds.Min.Z + FMath::Max(30.f, GetSoilMaximumHeight() + 15.5f) * GetPlanterDimensionScale().Z;
    return Bounds;
}

FVector2D ABotanicusMultiPlantPotActor::GetPotWaterRimRadii(const FBox&, float) const
{
    return GetPlanterSoilExtent();
}

FVector2D ABotanicusMultiPlantPotActor::GetPlanterSoilHeightRange() const
{
    const FBox Bounds = GetPotWaterBounds();
    const float Bottom = Bounds.Min.Z;
    const float HeightScale = GetPlanterDimensionScale().Z;
    const bool bBlockout = Mesh->GetStaticMesh() &&
        Mesh->GetStaticMesh()->GetPathName() == TEXT("/Engine/BasicShapes/Cube.Cube");
    // The imported mesh's cavity floor is 3.81 cm above its base at reference size.
    const float Floor = Bottom + (bBlockout ? 0.5f : 4.f) * HeightScale;
    return BotanicusPlanterSoil::FitHeightRange(SoilVisualMinHeight, SoilVisualMaxHeight, Floor, Bounds.Max.Z);
}

void ABotanicusMultiPlantPotActor::RefreshPlanterDimensions()
{
    const FVector Scale = GetPlanterDimensionScale();
    const FVector ReferenceScale(0.45f + GetPlantCapacity() * 0.3f, 0.42f, 0.3f);
    const auto* ReferenceMesh = IsTemplate() ? nullptr : Cast<UStaticMeshComponent>(Mesh->GetArchetype());
    FTransform Reference = ReferenceMesh ? ReferenceMesh->GetRelativeTransform() : Mesh->GetRelativeTransform();
    Reference.SetScale3D(ReferenceScale);
    FTransform Sized = Reference;
    FVector SizedScale = ReferenceScale * Scale;
    if (!FMath::IsNearlyEqual(Scale.Z, 1.0) && Mesh->GetStaticMesh() &&
        Mesh->GetStaticMesh()->GetPathName() == TEXT("/Engine/BasicShapes/Cube.Cube"))
    {
        // Match the resized shell's lip while leaving existing placed blockouts unchanged at 1.
        SizedScale.Z = FMath::Max(30.f, GetSoilMaximumHeight() + 15.5f) * Scale.Z / 100.f;
    }
    Sized.SetScale3D(SizedScale);
    const FBoxSphereBounds Before = Mesh->CalcBounds(Reference);
    const FBoxSphereBounds After = Mesh->CalcBounds(Sized);
    Sized.AddToTranslation(FVector(0, 0, (Before.Origin.Z - Before.BoxExtent.Z) - (After.Origin.Z - After.BoxExtent.Z)));
    if (!Mesh->GetRelativeTransform().Equals(Sized))
    {
        Mesh->SetRelativeTransform(Sized);
    }
    MultiSoilMesh->SetVisibility(false);
    RefreshSoilContainer();
}

void ABotanicusMultiPlantPotActor::ApplyItemDefinition()
{
    Super::ApplyItemDefinition();
    RefreshPlanterDimensions();
    RefreshSlotSoil();
}
