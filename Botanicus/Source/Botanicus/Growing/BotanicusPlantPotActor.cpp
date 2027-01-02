// Copyright Epic Games, Inc. All Rights Reserved.

#include "Growing/BotanicusPlantPotActor.h"
#include "Growing/BotanicusCarnivoreBlockout.h"
#include "Growing/BotanicusPotStack.h"
#include "Visuals/BotanicusSoilPourComponent.h"
#include "Tools/BotanicusMultiToolComponent.h"
#include "Growing/BotanicusAutomaticWatering.h"
#include "Growing/BotanicusBucketSurface.h"
#include "Sound/SoundWave.h"
#include "Gardening/BotanicusGardeningSubsystem.h"
#include "UI/BotanicusPlantContextSubsystem.h"
#include "Visuals/BotanicusJuiceWorldSubsystem.h"
#include "Audio/BotanicusAudioWorldSubsystem.h"

#include "Botanicus.h"
#include "BotanicusCharacter.h"
#include "BotanicusGameMode.h"
#include "BotanicusPlayerController.h"
#include "BotanicusGameState.h"
#include "Camera/PlayerCameraManager.h"
#include "Building/BotanicusElementalGreenhouseActor.h"
#include "Components/AudioComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/ChildActorComponent.h"
#include "Components/TextRenderComponent.h"
#include "Components/WidgetComponent.h"
#include "Catalog/BotanicusItemCatalogSubsystem.h"
#include "Catalog/BotanicusItemCatalog.h"
#include "Engine/GameInstance.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Environment/BotanicusEnvironmentSubsystem.h"
#include "GameFramework/PlayerController.h"
#include "Growing/BotanicusPlantSubsystem.h"
#include "Growing/BotanicusPlantCompatibility.h"
#include "Growing/BotanicusMultiPlantPotActor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "QuickBar/BotanicusQuickBarComponent.h"
#include "UObject/ConstructorHelpers.h"
#include "UObject/UnrealType.h"
#include "Visuals/BotanicusPotSoilVisualActor.h"
#include "UI/BotanicusPlantGrowthWidget.h"
#include "UI/BotanicusPlantInspectionWidget.h"
#include "UI/BotanicusPlantEnvironmentAlertWidget.h"
#include "UI/BotanicusPlantEnvironmentDebugWidget.h"
#include "Blueprint/UserWidget.h"

namespace
{
float ReadBlueprintFloatSetting(
	const UObject* Object,
	const FName PropertyName,
	const float Fallback)
{
	const FProperty* Property =
		FindFProperty<FProperty>(Object->GetClass(), PropertyName);
	if (const FFloatProperty* FloatProperty =
			CastField<FFloatProperty>(Property))
	{
		return FloatProperty->GetPropertyValue_InContainer(Object);
	}
	if (const FDoubleProperty* DoubleProperty =
			CastField<FDoubleProperty>(Property))
	{
		return static_cast<float>(
			DoubleProperty->GetPropertyValue_InContainer(Object));
	}
	return Fallback;
}

FVector2D ReadBlueprintVector2DSetting(
	const UObject* Object,
	const FName PropertyName,
	const FVector2D& Fallback)
{
	if (const FStructProperty* Property =
		FindFProperty<FStructProperty>(Object->GetClass(), PropertyName))
	{
		if (Property->Struct == TBaseStructure<FVector2D>::Get())
		{
			return *Property->ContainerPtrToValuePtr<FVector2D>(Object);
		}
	}
	return Fallback;
}

bool ReadBlueprintBoolSetting(
	const UObject* Object,
	const FName PropertyName,
	const bool bFallback)
{
	if (const FBoolProperty* Property =
		FindFProperty<FBoolProperty>(Object->GetClass(), PropertyName))
	{
		return Property->GetPropertyValue_InContainer(Object);
	}
	return bFallback;
}

void AddEnvironmentConditionDiagnostic(
	TArray<FString>& Diagnostics,
	const TCHAR* Label,
	EBotanicusPlantEnvironmentCondition Condition)
{
	if (Condition == EBotanicusPlantEnvironmentCondition::TooLow)
	{
		Diagnostics.Add(FString::Printf(TEXT("%s trop basse"), Label));
	}
	else if (Condition == EBotanicusPlantEnvironmentCondition::TooHigh)
	{
		Diagnostics.Add(FString::Printf(TEXT("%s trop haute"), Label));
	}
}
}

ABotanicusPlantPotActor::ABotanicusPlantPotActor()
{
	PotWaterMaterial = BotanicusBucketSurface::LoadMaterial();
	static ConstructorHelpers::FObjectFinderOptional<USoundWave> WateringSuccess(
		TEXT("/Game/Botanicus/Audio/Sounds/SW_Mature.SW_Mature"));
	PotWateringSuccessSound = WateringSuccess.Get();
	// Plant pots are authored through BP_Item_PlantPot (and its variants).
	// Preserve their Blueprint meshes and transforms instead of replacing the
	// appearance with the native catalogue cylinder fallback.
	bUseBlueprintAppearance = true;

	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.1f;
	InteractionName =
		NSLOCTEXT("BotanicusGrowing", "PlantPot", "Pot de culture");
	InteractionAction =
		NSLOCTEXT("BotanicusGrowing", "MovePot", "Deplacer");

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderFinder(
		TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereFinder(
		TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeFinder(
		TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface>
		NeutralRingMaterialFinder(
			TEXT("/Game/Botanicus/Materials/Silhouette/M_Silhouette_Hologram_Blue.M_Silhouette_Hologram_Blue"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface>
		CompatibleRingMaterialFinder(
			TEXT("/Game/EasyBuildingSystem/Materials/Instances/Dummy/MI_Can_Build.MI_Can_Build"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface>
		IncompatibleRingMaterialFinder(
			TEXT("/Game/EasyBuildingSystem/Materials/Instances/Dummy/MI_CanNot_Build.MI_CanNot_Build"));
	if (NeutralRingMaterialFinder.Succeeded())
	{
		SeedInteractionNeutralMaterial = NeutralRingMaterialFinder.Object;
	}
	if (CompatibleRingMaterialFinder.Succeeded())
	{
		SeedInteractionCompatibleMaterial = CompatibleRingMaterialFinder.Object;
	}
	if (IncompatibleRingMaterialFinder.Succeeded())
	{
		SeedInteractionIncompatibleMaterial =
			IncompatibleRingMaterialFinder.Object;
	}
	if (CylinderFinder.Succeeded())
	{
		Mesh->SetStaticMesh(CylinderFinder.Object);
		Mesh->SetRelativeScale3D(FVector(0.42f, 0.42f, 0.34f));
	}

	SoilPour = CreateDefaultSubobject<UBotanicusSoilPourComponent>(TEXT("SoilPour"));
	SoilMesh = CreateDefaultSubobject<UStaticMeshComponent>(
		TEXT("Soil"));
	SoilMesh->SetupAttachment(SceneRoot);
	SoilMesh->SetStaticMesh(nullptr);
	SoilMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SoilMesh->SetVisibility(false);

	SoilShapeVisual = CreateDefaultSubobject<UChildActorComponent>(
		TEXT("Adaptive Pot Soil"));
	SoilShapeVisual->SetupAttachment(SceneRoot);
	SoilShapeVisual->SetChildActorClass(
		ABotanicusPotSoilVisualActor::StaticClass());

	StemMesh = CreateDefaultSubobject<UStaticMeshComponent>(
		TEXT("Stem"));
	StemMesh->SetupAttachment(SceneRoot);
	StemMesh->SetStaticMesh(
		CylinderFinder.Succeeded() ? CylinderFinder.Object : nullptr);
	StemMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	FoliageMesh = CreateDefaultSubobject<UStaticMeshComponent>(
		TEXT("Foliage"));
	FoliageMesh->SetupAttachment(SceneRoot);
	FoliageMesh->SetStaticMesh(
		SphereFinder.Succeeded() ? SphereFinder.Object : nullptr);
	FoliageMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	for (int32 Index = 0; Index < 32; ++Index)
	{
		UStaticMeshComponent* ZonePart =
			CreateDefaultSubobject<UStaticMeshComponent>(
				FName(*FString::Printf(
					TEXT("SeedInteractionZonePart%02d"), Index)));
		ZonePart->SetupAttachment(SceneRoot);
		ZonePart->SetStaticMesh(
			CubeFinder.Succeeded() ? CubeFinder.Object : nullptr);
		ZonePart->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		ZonePart->SetCastShadow(false);
		ZonePart->SetCanEverAffectNavigation(false);
		ZonePart->SetVisibility(false);
		ZonePart->ComponentTags.Add(TEXT("BotanicusInteractionHighlightExclude"));
		SeedInteractionZoneParts.Add(ZonePart);
	}

	StatusText = CreateDefaultSubobject<UTextRenderComponent>(
		TEXT("GrowingStatus"));
	StatusText->SetupAttachment(SceneRoot);
	StatusText->SetRelativeLocation(FVector(0.0f, 0.0f, 130.0f));
	StatusText->SetHorizontalAlignment(EHTA_Center);
	StatusText->SetVerticalAlignment(EVRTA_TextCenter);
	StatusText->SetWorldSize(15.0f);
	StatusText->SetTextRenderColor(FColor(110, 220, 255));
	StatusText->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	StatusText->SetVisibility(false);

	ContextActionText = CreateDefaultSubobject<UTextRenderComponent>(
		TEXT("ContextAction"));
	ContextActionText->SetupAttachment(SceneRoot);
	ContextActionText->SetRelativeLocation(FVector(0.0f, 0.0f, 225.0f));
	ContextActionText->SetHorizontalAlignment(EHTA_Center);
	ContextActionText->SetVerticalAlignment(EVRTA_TextCenter);
	ContextActionText->SetWorldSize(18.0f);
	ContextActionText->SetTextRenderColor(FColor(80, 255, 110));
	ContextActionText->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ContextActionText->SetVisibility(false);

	PlantGrowthWidget = CreateDefaultSubobject<UWidgetComponent>(
		TEXT("PlantGrowthWidget"));
	PlantGrowthWidget->SetupAttachment(SceneRoot);
	PlantGrowthWidget->SetWidgetSpace(EWidgetSpace::World);
	PlantGrowthWidget->SetDrawSize(FVector2D(360.0f, 180.0f));
	PlantGrowthWidget->SetPivot(FVector2D(0.5f, 0.5f));
	PlantGrowthWidget->SetRelativeLocation(FVector::ZeroVector);
	PlantGrowthWidget->SetRelativeScale3D(FVector(PlantGrowthWidgetScale));
	PlantGrowthWidget->SetTintColorAndOpacity(FLinearColor(
		PlantGrowthWidgetBrightness, PlantGrowthWidgetBrightness,
		PlantGrowthWidgetBrightness, 1.0f));
	PlantGrowthWidget->SetTwoSided(true);
	PlantGrowthWidget->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PlantGrowthWidget->SetWidgetClass(
		UBotanicusPlantGrowthWidget::StaticClass());
	PlantGrowthWidget->SetVisibility(false);

	EnvironmentAlertWidget = CreateDefaultSubobject<UWidgetComponent>(
		TEXT("PlantEnvironmentAlerts"));
	EnvironmentAlertWidget->SetupAttachment(SceneRoot);
	EnvironmentAlertWidget->SetWidgetSpace(EWidgetSpace::World);
	EnvironmentAlertWidget->SetDrawSize(FVector2D(240.0f, 72.0f));
	EnvironmentAlertWidget->SetPivot(FVector2D(0.5f, 0.5f));
	EnvironmentAlertWidget->SetRelativeLocation(FVector(0.0f, 0.0f, 165.0f));
	EnvironmentAlertWidget->SetRelativeScale3D(
		FVector(EnvironmentAlertWidgetScale));
	EnvironmentAlertWidget->SetTwoSided(true);
	EnvironmentAlertWidget->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	EnvironmentAlertWidget->SetWidgetClass(
		UBotanicusPlantEnvironmentAlertWidget::StaticClass());
	EnvironmentAlertWidget->SetVisibility(false);

	EnvironmentDebugWidget = CreateDefaultSubobject<UWidgetComponent>(
		TEXT("PlantEnvironmentDebug"));
	EnvironmentDebugWidget->SetupAttachment(SceneRoot);
	EnvironmentDebugWidget->SetWidgetSpace(EWidgetSpace::World);
	EnvironmentDebugWidget->SetDrawSize(FVector2D(260.0f, 108.0f));
	EnvironmentDebugWidget->SetPivot(FVector2D(0.5f, 0.5f));
	EnvironmentDebugWidget->SetRelativeLocation(
		FVector(0.0f, EnvironmentDebugWidgetSideOffset,
			EnvironmentDebugWidgetHeight));
	EnvironmentDebugWidget->SetRelativeScale3D(
		FVector(EnvironmentDebugWidgetScale));
	EnvironmentDebugWidget->SetTwoSided(true);
	EnvironmentDebugWidget->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	EnvironmentDebugWidget->SetWidgetClass(
		UBotanicusPlantEnvironmentDebugWidget::StaticClass());
	EnvironmentDebugWidget->SetVisibility(false);

	PlantInspectionWidget = CreateDefaultSubobject<UWidgetComponent>(
		TEXT("PlantInspectionWidget"));
	PlantInspectionWidget->SetupAttachment(SceneRoot);
	PlantInspectionWidget->SetWidgetSpace(EWidgetSpace::World);
	PlantInspectionWidget->SetDrawSize(FVector2D(420.0f, 260.0f));
	PlantInspectionWidget->SetPivot(FVector2D(0.5f, 0.5f));
	PlantInspectionWidget->SetRelativeScale3D(FVector(0.20f));
	PlantInspectionWidget->SetTintColorAndOpacity(FLinearColor(1.5f, 1.5f, 1.5f, 1.0f));
	PlantInspectionWidget->SetTwoSided(true);
	PlantInspectionWidget->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PlantInspectionWidget->SetWidgetClass(
		UBotanicusPlantInspectionWidget::StaticClass());
	PlantInspectionWidget->SetVisibility(false);

	RefreshVisuals();
}

float ABotanicusPlantPotActor::GetSoilMaximumHeight() const
{
	return GetConfiguredSoilMaximumHeight();
}

FVector2D ABotanicusPlantPotActor::GetConfiguredSoilHorizontalOffset() const
{
	return ReadBlueprintVector2DSetting(
		this, TEXT("SoilHorizontalPosition"), SoilHorizontalOffset);
}

float ABotanicusPlantPotActor::GetConfiguredSoilMaximumHeight() const
{
	return ReadBlueprintFloatSetting(
		this, TEXT("SoilMaximumHeightSetting"), SoilSurfaceHeight);
}

FVector2D ABotanicusPlantPotActor::GetConfiguredSoilBottomRadii() const
{
	return ReadBlueprintVector2DSetting(
		this, TEXT("SoilBottomRadiiSetting"), SoilBottomRadii);
}

FVector2D ABotanicusPlantPotActor::GetConfiguredSoilTopRadii() const
{
	return ReadBlueprintVector2DSetting(
		this, TEXT("SoilTopRadiiSetting"), SoilTopRadii);
}

float ABotanicusPlantPotActor::GetConfiguredSoilVolumeHeight() const
{
	return FMath::Max(
		1.0f,
		ReadBlueprintFloatSetting(
			this, TEXT("SoilVolumeHeightSetting"), SoilVolumeHeight));
}

bool ABotanicusPlantPotActor::GetConfiguredSquareSoilProfile() const
{
	return ReadBlueprintBoolSetting(
		this, TEXT("UseSquareSoilProfile"), bSquareSoilProfile);
}

float ABotanicusPlantPotActor::GetConfiguredPlantBaseHeight() const
{
	return ReadBlueprintFloatSetting(
		this, TEXT("PlantingHeightSetting"), PlantBaseHeight);
}

void ABotanicusPlantPotActor::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	RefreshSoilVisual();
	if (PlantGrowthWidget)
	{
		PlantGrowthWidget->SetRelativeScale3D(
			FVector(PlantGrowthWidgetScale));
		PlantGrowthWidget->SetTintColorAndOpacity(FLinearColor(
			PlantGrowthWidgetBrightness, PlantGrowthWidgetBrightness,
			PlantGrowthWidgetBrightness, 1.0f));
	}
	if (EnvironmentAlertWidget)
	{
		EnvironmentAlertWidget->SetRelativeScale3D(
			FVector(EnvironmentAlertWidgetScale));
	}
	if (EnvironmentDebugWidget)
	{
		EnvironmentDebugWidget->SetRelativeScale3D(
			FVector(EnvironmentDebugWidgetScale));
	}
}

void ABotanicusPlantPotActor::ApplyItemDefinition()
{
	// The original preparation pots keep their Blueprint-authored appearance.
	// Elemental variants are native catalogue items and must load the mesh
	// assigned to their individual item definition.
	if (GetClass() == ABotanicusPlantPotActor::StaticClass() &&
		GetPotElement() != EBotanicusPlantElement::Normal)
	{
		bUseBlueprintAppearance = false;
	}
	Super::ApplyItemDefinition();
}

EBotanicusPlantElement ABotanicusPlantPotActor::GetPotElement() const
{
	const FName CurrentItemKey = GetItemKey();
	if (CurrentItemKey == TEXT("PlantPotFire"))
	{
		return EBotanicusPlantElement::Fire;
	}
	if (CurrentItemKey == TEXT("PlantPotWater"))
	{
		return EBotanicusPlantElement::Water;
	}
	if (CurrentItemKey == TEXT("PlantPotIce"))
	{
		return EBotanicusPlantElement::Ice;
	}
	if (CurrentItemKey == TEXT("PlantPotShadow"))
	{
		return EBotanicusPlantElement::Shadow;
	}
	return EBotanicusPlantElement::Normal;
}

bool ABotanicusPlantPotActor::IsPlantElementCompatible() const
{
	const EBotanicusPlantElement PotElement = GetPotElement();
	if (PotElement == EBotanicusPlantElement::Normal || PlantKey.IsNone())
	{
		return true;
	}
	const FBotanicusPlantDefinition* Definition = GetPlantDefinition();
	return Definition && Definition->Element == PotElement;
}

void ABotanicusPlantPotActor::BeginPlay()
{
	Super::BeginPlay();
	if (ActorHasTag(TEXT("BotanicusObservedHeldItem")))
		return;

    if(auto* Robots=GetWorld()->GetSubsystem<UBotanicusGardeningSubsystem>())Robots->Register(this);
	if (PlantGrowthWidget)
	{
		if (UClass* WidgetClass = LoadClass<UUserWidget>(nullptr,
			TEXT("/Game/Botanicus/UI/Plant/WBP_PlantGrowthInfo.WBP_PlantGrowthInfo_C")))
		{
			PlantGrowthWidget->SetWidgetClass(WidgetClass);
		}
		PlantGrowthWidget->InitWidget();
		RefreshVisuals();
	}
	if (PlantInspectionWidget)
	{
		if (UClass* WidgetClass = LoadClass<UUserWidget>(nullptr,
			TEXT("/Game/Botanicus/UI/Plant/Inspection/WBP_PlantInspection.WBP_PlantInspection_C")))
		{
			PlantInspectionWidget->SetWidgetClass(WidgetClass);
		}
		PlantInspectionWidget->InitWidget();
		RefreshInspectionWidget();
	}
	if (EnvironmentAlertWidget)
	{
		if (UClass* WidgetClass = LoadClass<UUserWidget>(
			nullptr,
			TEXT("/Game/Botanicus/UI/Plant/Environment/WBP_PlantEnvironmentAlerts.WBP_PlantEnvironmentAlerts_C")))
		{
			EnvironmentAlertWidget->SetWidgetClass(WidgetClass);
		}
		EnvironmentAlertWidget->InitWidget();
		RefreshVisuals();
	}
	if (EnvironmentDebugWidget)
	{
		if (UClass* WidgetClass = LoadClass<UUserWidget>(
			nullptr,
			TEXT("/Game/Botanicus/UI/Plant/Environment/WBP_PlantEnvironmentDebug.WBP_PlantEnvironmentDebug_C")))
		{
			EnvironmentDebugWidget->SetWidgetClass(WidgetClass);
		}
		EnvironmentDebugWidget->InitWidget();
		RefreshVisuals();
	}

    if(auto* Context=GetWorld()->GetSubsystem<UBotanicusPlantContextSubsystem>()) Context->RegisterPlant(this);
}

void ABotanicusPlantPotActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	RefreshSeedInteractionPreview();
	if (StatusText)
	{
		const UWorld* World = GetWorld();
		const APlayerController* LocalPlayerController =
			World ? World->GetFirstPlayerController() : nullptr;
		const APlayerCameraManager* CameraManager =
			LocalPlayerController
				? LocalPlayerController->PlayerCameraManager
				: nullptr;
		if (CameraManager)
		{
			const FVector CameraLocation =
				CameraManager->GetCameraLocation();
			StatusText->SetWorldRotation(
				(CameraLocation -
				 StatusText->GetComponentLocation()).Rotation());
			if (ContextActionText)
			{
				ContextActionText->SetWorldRotation(
					(CameraLocation -
					 ContextActionText->GetComponentLocation()).Rotation());
			}
			if (PlantGrowthWidget && PlantGrowthWidget->IsVisible() && PlantGrowthWidget->GetWidgetSpace()==EWidgetSpace::World && !PlantGrowthWidget->ComponentHasTag(TEXT("BotanicusPlantContextUI")))
			{
				PlantGrowthWidget->SetWorldRotation(
					(CameraLocation -
					 PlantGrowthWidget->GetComponentLocation()).Rotation());
			}
			if (EnvironmentAlertWidget && EnvironmentAlertWidget->IsVisible() && EnvironmentAlertWidget->GetWidgetSpace()==EWidgetSpace::World && !EnvironmentAlertWidget->ComponentHasTag(TEXT("BotanicusPlantContextUI")))
			{
				EnvironmentAlertWidget->SetWorldRotation(
					(CameraLocation -
					 EnvironmentAlertWidget->GetComponentLocation()).Rotation());
			}
			if (EnvironmentDebugWidget && EnvironmentDebugWidget->IsVisible() && EnvironmentDebugWidget->GetWidgetSpace()==EWidgetSpace::World && !EnvironmentDebugWidget->ComponentHasTag(TEXT("BotanicusPlantContextUI")))
			{
				FVector CameraRight = CameraManager->GetCameraRotation().
					RotateVector(FVector::RightVector);
				CameraRight.Z = 0.0f;
				CameraRight = CameraRight.GetSafeNormal();
				EnvironmentDebugWidget->SetWorldLocation(
					GetActorLocation() +
					FVector::UpVector * EnvironmentDebugWidgetHeight +
					CameraRight * EnvironmentDebugWidgetSideOffset);
				EnvironmentDebugWidget->SetWorldRotation(
					(CameraLocation -
					 EnvironmentDebugWidget->GetComponentLocation()).Rotation());
			}
			if (PlantInspectionWidget && PlantInspectionWidget->IsVisible() && PlantInspectionWidget->GetWidgetSpace()==EWidgetSpace::World && !PlantInspectionWidget->ComponentHasTag(TEXT("BotanicusPlantContextUI")))
			{
				FVector TowardCamera = CameraLocation - GetActorLocation();
				TowardCamera.Z = 0.0f;
				TowardCamera = TowardCamera.GetSafeNormal();
				if (TowardCamera.IsNearlyZero())
				{
					TowardCamera = GetActorForwardVector();
				}
				FVector CameraRight = CameraManager->GetCameraRotation().
					RotateVector(FVector::RightVector);
				CameraRight.Z = 0.0f;
				CameraRight = CameraRight.GetSafeNormal();
				PlantInspectionWidget->SetWorldLocation(
					GetActorLocation() +
					FVector::UpVector * PlantInspectionWidgetHeight +
					TowardCamera * PlantInspectionWidgetSideOffset +
					CameraRight * PlantInspectionWidgetHorizontalOffset);
				FRotator InspectionRotation =
					(CameraLocation -
					 PlantInspectionWidget->GetComponentLocation()).Rotation();
				InspectionRotation.Pitch = 0.0f;
				InspectionRotation.Roll = 0.0f;
				PlantInspectionWidget->SetWorldRotation(InspectionRotation);
			}
		}


	}
	RefreshLocalContextAction();
	if (!HasAuthority())
	{
		return;
	}
	const bool bPrimaryUseChanged = UpdatePrimaryUse(DeltaSeconds);
	if (PlantKey.IsNone())
	{
		const FBotanicusPlantEnvironmentState EmptyEnvironment;
		const bool bEnvironmentChanged =
			!EnvironmentState.IsNearlyEqual(EmptyEnvironment);
		if (bEnvironmentChanged)
		{
			EnvironmentState = EmptyEnvironment;
		}
		if (bPrimaryUseChanged || bEnvironmentChanged)
		{
			RefreshVisuals();
			ForceNetUpdate();
		}
		return;
	}

	const UGameInstance* GameInstance = GetGameInstance();
	const UBotanicusPlantSubsystem* Plants =
		GameInstance
			? GameInstance->GetSubsystem<UBotanicusPlantSubsystem>()
			: nullptr;
	const FBotanicusPlantDefinition* Definition =
		Plants ? Plants->FindPlant(PlantKey) : nullptr;
	if (!Definition)
	{
		return;
	}
	const bool bEnvironmentChanged = UpdateEnvironmentState(*Definition);

	const bool bElementalChanged =
		ProcessElementalInteractions(*Definition);
	if (bElementalDead)
	{
		if (bElementalChanged || bPrimaryUseChanged || bEnvironmentChanged)
		{
			RefreshVisuals();
			ForceNetUpdate();
		}
		return;
	}

	const bool bCarnivoreChanged = AdvanceCarnivore(CarnivoreState, *Definition, GrowthProgress, 0);
	if (CarnivoreState.bOutside)
	{
		if (bCarnivoreChanged || bEnvironmentChanged)
		{
			RefreshVisuals();
			ForceNetUpdate();
		}
		return;
	}
	const float PreviousWater = WaterLevel;
	const float PreviousGrowth = GrowthProgress;
	const float PreviousCareScore = CareScore;
	WaterLevel = FMath::Clamp(
		WaterLevel -
			FMath::Max(0.0f, Definition->WaterConsumptionPerSecond) *
				DeltaSeconds,
		0.0f,
		1.0f);
	const bool bDiseaseChanged = UpdateDiseases(*Definition, DeltaSeconds);
	if (!DiseaseState.ActiveDiseaseKeys.IsEmpty())
	{
		CareScore = FMath::Clamp(
			CareScore - DiseaseState.ActiveDiseaseKeys.Num() * 0.0005f *
				DeltaSeconds,
			0.0f, 1.0f);
	}
	if (Definition->Element == EBotanicusPlantElement::Fire &&
		WaterLevel > Definition->MaximumHealthyWater)
	{
		const float ExcessRange = FMath::Max(
			0.01f,
			1.0f - Definition->MaximumHealthyWater);
		const float ExcessSeverity = FMath::Clamp(
			(WaterLevel - Definition->MaximumHealthyWater) /
				ExcessRange,
			0.0f,
			1.0f);
		CareScore = FMath::Clamp(
			CareScore -
				FMath::Max(
					0.0f,
					Definition->FireOverwateringCareLossPerSecond) *
				DeltaSeconds *
				FMath::Lerp(0.25f, 1.0f, ExcessSeverity),
			0.0f,
			1.0f);
	}
	if (EnvironmentState.bEnvironmentAvailable &&
		WaterLevel >= Definition->MinimumHealthyWater &&
		WaterLevel <= Definition->MaximumHealthyWater &&
		GrowthProgress < 1.0f)
	{
		const float PreviousGrowthForCare = GrowthProgress;
		const float GrowthAdded =
			DeltaSeconds /
				FMath::Max(1.0f, Definition->GrowthDurationSeconds) *
			EnvironmentState.GrowthRateMultiplier *
			FMath::Pow(0.80f, DiseaseState.ActiveDiseaseKeys.Num()) *
			EvaluateBotanicusPlantCompatibility(
				GetWorld(),
				GetActorLocation(),
				this,
				INDEX_NONE,
				*Definition).GrowthMultiplier *
			(IsPlantElementCompatible()
				? 1.0f
				: IncompatiblePotElementGrowthMultiplier);
		const float SatietyGrowth = Definition->bIsCarnivorous ? CarnivoreState.GrowthMultiplier(Definition->Carnivorous) : 1.f;
		GrowthProgress = FMath::Clamp(
			GrowthProgress + GrowthAdded * SatietyGrowth,
			0.0f,
			1.0f);
		const float WaterMidpoint =
			(Definition->MinimumHealthyWater +
			 Definition->MaximumHealthyWater) *
			0.5f;
		const float WaterHalfRange =
			FMath::Max(
				0.01f,
				(Definition->MaximumHealthyWater -
				 Definition->MinimumHealthyWater) *
					0.5f);
		const float WaterCare =
			1.0f -
			FMath::Clamp(
				FMath::Abs(WaterLevel - WaterMidpoint) /
					WaterHalfRange,
				0.0f,
				1.0f);
		CareScore = FMath::Clamp(
			CareScore +
				(GrowthProgress - PreviousGrowthForCare) *
					WaterCare * EnvironmentState.OverallComfort,
			0.0f,
			1.0f);
	}

	UBotanicusAudioWorldSubsystem::Growth(this, PreviousGrowth, GrowthProgress, GetActorLocation());
	UBotanicusJuiceWorldSubsystem::Growth(this, PreviousGrowth, GrowthProgress, FoliageMesh);
	if (!FMath::IsNearlyEqual(PreviousWater, WaterLevel, 0.0001f) ||
		!FMath::IsNearlyEqual(PreviousGrowth, GrowthProgress, 0.0001f) ||
		!FMath::IsNearlyEqual(PreviousCareScore, CareScore, 0.0001f) ||
		bPrimaryUseChanged ||
		bElementalChanged ||
		bDiseaseChanged ||
		bEnvironmentChanged || bCarnivoreChanged)
	{
		RefreshVisuals();
		ForceNetUpdate();
	}
}

void ABotanicusPlantPotActor::GetLifetimeReplicatedProps(
	TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ABotanicusPlantPotActor, bHasSoil);
	DOREPLIFETIME(ABotanicusPlantPotActor, PlantKey);
	DOREPLIFETIME(ABotanicusPlantPotActor, PlantVisualSize);
	DOREPLIFETIME(ABotanicusPlantPotActor, WaterLevel);
	DOREPLIFETIME(ABotanicusPlantPotActor, PotWaterImpactTimes);
	DOREPLIFETIME(ABotanicusPlantPotActor, GrowthProgress);
	DOREPLIFETIME(ABotanicusPlantPotActor, CareScore);
	DOREPLIFETIME(ABotanicusPlantPotActor, DiseaseState);
	DOREPLIFETIME(ABotanicusPlantPotActor, CarnivoreState);
	DOREPLIFETIME(ABotanicusPlantPotActor, EnvironmentState);
	DOREPLIFETIME(ABotanicusPlantPotActor, WateringCount);
	DOREPLIFETIME(ABotanicusPlantPotActor, PlantingStartServerTime);
	DOREPLIFETIME(ABotanicusPlantPotActor, bElementalDead);
	DOREPLIFETIME(ABotanicusPlantPotActor, SoilFillProgress);
	DOREPLIFETIME(ABotanicusPlantPotActor, bWateringActive);
	DOREPLIFETIME(ABotanicusPlantPotActor, HarvestProgress);
}

FBotanicusInteractionPrompt
ABotanicusPlantPotActor::GetInteractionPrompt_Implementation(
	AActor* Interactor) const
{
	FBotanicusInteractionPrompt Prompt;
	Prompt.TargetName = InteractionName;
	Prompt.bCanInteract = CanInteract_Implementation(Interactor);
	const FName SelectedItemKey = GetSelectedItemKey(Interactor);

	if (SelectedItemKey == TEXT("GardenTrowel") &&
		PlantKey.IsNone() &&
		GetSoilLevel() > KINDA_SMALL_NUMBER)
	{
		Prompt.ActionText = NSLOCTEXT(
			"BotanicusGrowing",
			"RemovePotSoil",
			"Retirer le terreau");
	}
	else if (!IsSoilFull())
	{
		Prompt.ActionText =
			SelectedItemKey == TEXT("PottingSoil")
				? NSLOCTEXT(
					"BotanicusGrowing",
					"FillPot",
					"Remplir de terreau")
				: NSLOCTEXT(
					"BotanicusGrowing",
					"NeedsSoil",
					"Sélectionner du terreau");
	}
	else if (PlantKey.IsNone())
	{
		const UGameInstance* GameInstance = GetGameInstance();
		const UBotanicusPlantSubsystem* Plants =
			GameInstance
				? GameInstance->GetSubsystem<
					UBotanicusPlantSubsystem>()
				: nullptr;
		Prompt.ActionText =
			Plants && Plants->FindPlantBySeed(SelectedItemKey)
				? NSLOCTEXT(
					"BotanicusGrowing",
					"PlantSeed",
					"Planter la graine")
				: NSLOCTEXT(
					"BotanicusGrowing",
					"NeedsSeed",
					"Sélectionner des graines");
	}
	else
	{
		const ABotanicusCharacter* Character =
			Cast<ABotanicusCharacter>(Interactor);
		const UBotanicusQuickBarComponent* QuickBar =
			Character ? Character->GetQuickBarComponent() : nullptr;
		Prompt.ActionText =
			QuickBar && QuickBar->HasSelectedWateringCan()
				? NSLOCTEXT(
					"BotanicusGrowing",
					"WaterPlant",
					"Arroser")
				: NSLOCTEXT(
					"BotanicusGrowing",
					"InspectPlant",
					"Observer");
	}
	if (IsMature())
	{
		const FBotanicusPlantDefinition* Definition =
			GetPlantDefinition();
		const FText PlantName =
			Definition && !Definition->DisplayName.IsEmpty()
				? Definition->DisplayName
				: FText::FromName(PlantKey);
		Prompt.TargetName = PlantName;
		const auto HarvestBlock = GetCarnivoreHarvestBlockReason(0);
		if (!HarvestBlock.IsEmpty())
		{
			Prompt.ActionText = HarvestBlock;
			Prompt.bCanInteract = false;
		}
		else if (CanHarvestWithInteractor(Interactor))
		{
			Prompt.ActionText = FText::Format(
				NSLOCTEXT(
					"BotanicusGrowing",
					"HarvestReady",
					"Maintenir clic gauche 1 s : utiliser la petite pelle pour recolter {0}"),
				PlantName);
			Prompt.bCanInteract = true;
		}
		else
		{
			Prompt.ActionText = FText::Format(
				NSLOCTEXT(
					"BotanicusGrowing",
					"HarvestNeedsTrowel",
					"Petite pelle requise pour recolter {0}"),
				PlantName);
			Prompt.bCanInteract = false;
		}
	}
	else
	{
		Prompt.ActionText = InteractionAction;
		Prompt.bCanInteract = false;
	}
	return Prompt;
}

void ABotanicusPlantPotActor::GetPlantInteractionMeshes(TArray<UMeshComponent*>& Out) const
{
	Out.Add(StemMesh);
	Out.Add(FoliageMesh);
	for (const auto& Entry : CarnivoreVisuals)
	{
		if (IsValid(Entry.Value))
		{
			TInlineComponentArray<UMeshComponent*> VisualMeshes(Entry.Value.Get());
			Out.Append(VisualMeshes);
		}
	}
}

bool ABotanicusPlantPotActor::CanInteract_Implementation(
	AActor* Interactor) const
{
	return CanHarvestWithInteractor(Interactor);
}

void ABotanicusPlantPotActor::Interact_Implementation(AActor* Interactor)
{
	if (HasAuthority())
	{
		SendInteractorMessage(
			Interactor,
			TEXT(
				"E sert a deplacer le pot. Utilisez le clic gauche pour agir."));
	}
}

void ABotanicusPlantPotActor::ConfigureAsLocalPreview(bool bIsValid)
{
	Super::ConfigureAsLocalPreview(bIsValid);
	if (ActorHasTag(TEXT("BotanicusPlacementPreview")) &&
		!PlantKey.IsNone())
	{
		// The generic placement silhouette paints every mesh blue/red. The ring
		// has its own explicit neutral/compatible/incompatible materials and is
		// refreshed independently below.
		for (UStaticMeshComponent* ZonePart : SeedInteractionZoneParts)
		{
			if (!ZonePart)
			{
				continue;
			}
			ZonePart->SetRenderCustomDepth(false);
		}
		RefreshSeedInteractionPreview();
	}
	if (StatusText)
	{
		StatusText->SetVisibility(false);
	}
	if (ContextActionText)
	{
		ContextActionText->SetVisibility(false);
	}
	if (PlantGrowthWidget)
	{
		PlantGrowthWidget->SetVisibility(false);
	}
	if (PlantInspectionWidget)
	{
		PlantInspectionWidget->SetVisibility(false);
	}
}

void ABotanicusPlantPotActor::BeginPrimaryUse(AActor* Interactor)
{
	if (!HasAuthority() || BotanicusPotStack::IsStacked(this))
	{
		return;
	}

	ABotanicusCharacter* Character =
		Cast<ABotanicusCharacter>(Interactor);
	UBotanicusQuickBarComponent* QuickBar =
		Character ? Character->GetQuickBarComponent() : nullptr;
	if (!QuickBar)
	{
		return;
	}
	if (ActivePrimaryUser.IsValid())
	{
		if (ActivePrimaryUser.Get() != Character)
		{
			SendInteractorMessage(
				Interactor,
				TEXT("Ce pot est deja utilise par un autre joueur."));
		}
		return;
	}
	const FName SelectedItemKey =
		QuickBar->GetSelectedSlot().ItemKey;
	if (CarnivoreState.bOutside)
		return;
	if (TryUseCarnivoreFood(Interactor, 0))
		return;
	UE_LOG(
		LogBotanicus,
		Display,
		TEXT(
			"Plant pot interaction: selected=%s soil=%s plant=%s water=%.2f waterings=%d."),
		*SelectedItemKey.ToString(),
		bHasSoil ? TEXT("yes") : TEXT("no"),
		PlantKey.IsNone() ? TEXT("none") : *PlantKey.ToString(),
		WaterLevel,
		WateringCount);
	if (bElementalDead)
	{
		if (ResolveDeadPlantSlot(Interactor) == 0 &&
			UBotanicusMultiToolComponent::HasTool(Character, TEXT("GardenTrowel"), this, 0))
		{
			const FVector SoilSurface = GetSoilSurfaceForSlot(0);
			Character->PlayRobotAction(EBotanicusRobotAction::Harvest, SoilSurface, SelectedItemKey);
			UBotanicusJuiceWorldSubsystem::DeadPlantDiscarded(this, SoilSurface);
			ResetPlantAfterRemoval();
			RefreshVisuals();
			ForceNetUpdate();
		}
		else
		{
			SendInteractorMessage(Interactor, TEXT("Équipez le multi-outil pour dépoter la plante morte."));
		}
		return;
	}
	const FBotanicusPlantDiseaseDefinition* TreatableDisease =
		DiseaseState.ActiveDiseaseKeys.IsEmpty()
			? nullptr
			: GetBotanicusPlantDiseaseDefinitions().FindByPredicate(
				[this, SelectedItemKey](
					const FBotanicusPlantDiseaseDefinition& Disease)
				{
					return Disease.TreatmentItemKey == SelectedItemKey &&
						DiseaseState.ActiveDiseaseKeys.Contains(
							Disease.DiseaseKey);
				});
	if (TreatableDisease)
	{
		const FText DiseaseName = TreatableDisease->DisplayName;
		if (QuickBar->ConsumeSelectedItem(1) &&
			TryApplyDiseaseTreatment(SelectedItemKey))
		{
			SendInteractorMessage(
				Interactor,
				FString::Printf(
					TEXT("Traitement réussi : %s est soignée."),
					*DiseaseName.ToString()));
		}
		return;
	}

	if (SelectedItemKey == TEXT("GardenTrowel") &&
		PlantKey.IsNone() &&
		GetSoilLevel() > KINDA_SMALL_NUMBER)
	{
		SoilFillProgress = GetSoilLevel();
		ActivePrimaryUser = Character;
		PrimaryUseMode = EPrimaryUseMode::RemoveSoil;
		SendInteractorMessage(
			Interactor,
			FString::Printf(
				TEXT("Maintenez le clic gauche pour retirer le terreau (%d%% restant)."),
				FMath::RoundToInt(SoilFillProgress * 100.0f)));
	}
	else if (!IsSoilFull())
	{
		if (SelectedItemKey != TEXT("PottingSoil"))
		{
			SendInteractorMessage(
				Interactor,
				TEXT("Sélectionnez une dose de terreau dans la hotbar."));
			return;
		}
		// A partially emptied pot can be filled again from its current level.
		bHasSoil = false;
		ActivePrimaryUser = Character;
		PrimaryUseMode = EPrimaryUseMode::FillSoil;
		SendInteractorMessage(
			Interactor,
			FString::Printf(
				TEXT("Maintenez le clic gauche pour verser le terreau (%d%%)."),
				FMath::RoundToInt(SoilFillProgress * 100.0f)));
	}
	else if (PlantKey.IsNone())
	{
		const UGameInstance* GameInstance = GetGameInstance();
		const UBotanicusPlantSubsystem* Plants =
			GameInstance
				? GameInstance->GetSubsystem<
					UBotanicusPlantSubsystem>()
				: nullptr;
		const FBotanicusPlantDefinition* Definition =
			Plants ? Plants->FindPlantBySeed(SelectedItemKey) : nullptr;
		if (!Definition || !QuickBar->ConsumeSelectedItem(1))
		{
			SendInteractorMessage(
				Interactor,
				TEXT("Sélectionnez un sachet de graines compatible."));
			return;
		}
		PlantKey = Definition->PlantKey;
		PlantVisualSize = FBotanicusPlantDefinition::ResolveVisualSize();
		const FVector PlantingPoint = GetSoilSurfaceForSlot(0);
		Character->PlayRobotAction(EBotanicusRobotAction::Plant, PlantingPoint, SelectedItemKey);
		UBotanicusAudioWorldSubsystem::Emit(this, TEXT("Plant"), GetActorLocation());
		UBotanicusJuiceWorldSubsystem::PlantSucceeded(this, PlantingPoint);
		DiseaseState = FBotanicusPlantDiseaseState();
		PlantingStartServerTime = GetWorld()
			? GetWorld()->GetTimeSeconds()
			: 0.0f;
		bElementalDead = false;
		GrowthProgress = 0.02f;
		CarnivoreState = {};
		RestoreCarnivore(CarnivoreState, Definition, GrowthProgress);
		NotifyCarnivoreChange(0, {}, CarnivoreState);
		CareScore = 0.01f;
		SendInteractorMessage(
			Interactor,
			FString::Printf(
				TEXT("%s planté. Il faut maintenant arroser."),
				*Definition->DisplayName.ToString()));
	}
	else if (CanHarvestWithInteractor(Interactor))
	{
		ActivePrimaryUser = Character;
		PrimaryUseMode = EPrimaryUseMode::Harvest;
		// A mature plant is harvested with one click. Immature plants use the
		// separate held trowel workflow managed by the player controller.
		HarvestProgress = 1.0f;
		UpdatePrimaryUse(0.0f);
	}
	else if (QuickBar->GetSelectedSlot().ItemKey == TEXT("WateringCan"))
	{
		if (QuickBar->GetSelectedWateringCanWaterLevel() <=
			KINDA_SMALL_NUMBER)
		{
			SendInteractorMessage(
				Interactor,
				TEXT(
					"L'arrosoir est vide. Remplissez-le a une reserve d'eau."));
			return;
		}
		const UGameInstance* GameInstance = GetGameInstance();
		const UBotanicusPlantSubsystem* Plants =
			GameInstance
				? GameInstance->GetSubsystem<
					UBotanicusPlantSubsystem>()
				: nullptr;
		const FBotanicusPlantDefinition* Definition =
			Plants ? Plants->FindPlant(PlantKey) : nullptr;
		if (Definition)
		{
			ActivePrimaryUser = Character;
			PrimaryUseMode = EPrimaryUseMode::Water;
			bWateringActive = true;
			++WateringCount;
			SendInteractorMessage(
				Interactor,
				FString::Printf(
					TEXT("Pot arrosé : humidité %d%%."),
					FMath::RoundToInt(WaterLevel * 100.0f)));
		}
	}
	else
	{
		SendInteractorMessage(
			Interactor,
			FString::Printf(
				TEXT("Croissance %d%% — humidité %d%%."),
				FMath::RoundToInt(GrowthProgress * 100.0f),
				FMath::RoundToInt(WaterLevel * 100.0f)));
		return;
	}

	RefreshVisuals();
	ForceNetUpdate();
}

void ABotanicusPlantPotActor::EndPrimaryUse(AActor* Interactor)
{
	if (!HasAuthority())
	{
		return;
	}

	ABotanicusCharacter* Character =
		Cast<ABotanicusCharacter>(Interactor);
	if (ActivePrimaryUser.IsValid() &&
		ActivePrimaryUser.Get() != Character)
	{
		return;
	}

	if (PrimaryUseMode == EPrimaryUseMode::FillSoil &&
		!IsSoilFull())
	{
		SendInteractorMessage(
			Interactor,
			FString::Printf(
				TEXT("Remplissage interrompu : %d%% conserve."),
				FMath::RoundToInt(SoilFillProgress * 100.0f)));
	}
	else if (PrimaryUseMode == EPrimaryUseMode::RemoveSoil)
	{
		SendInteractorMessage(
			Interactor,
			FString::Printf(
				TEXT("Retrait interrompu : %d%% de terreau restant."),
				FMath::RoundToInt(GetSoilLevel() * 100.0f)));
	}
	else if (PrimaryUseMode == EPrimaryUseMode::Water)
	{
		SendInteractorMessage(
			Interactor,
			FString::Printf(
				TEXT("Arrosage arrete : eau %d%%."),
				FMath::RoundToInt(WaterLevel * 100.0f)));
	}
	else if (PrimaryUseMode == EPrimaryUseMode::Harvest &&
		HarvestProgress > 0.0f)
	{
		SendInteractorMessage(
			Interactor,
			TEXT("Recolte annulee."));
	}

    SoilPour->StopTransfer();
    if (PrimaryUseMode == EPrimaryUseMode::FillSoil || PrimaryUseMode == EPrimaryUseMode::RemoveSoil)
        if (auto* GM=GetWorld()->GetAuthGameMode<ABotanicusGameMode>()) GM->ScheduleInventoryAutosave();
	UBotanicusAudioWorldSubsystem::WaterEnd(ActivePrimaryUser.Get());
	ActivePrimaryUser.Reset();
	PrimaryUseMode = EPrimaryUseMode::None;
	HarvestProgress = 0.0f;
	bWateringActive = false;
	RefreshVisuals();
	ForceNetUpdate();
}

bool ABotanicusPlantPotActor::UpdatePrimaryUse(float DeltaSeconds)
{
	if (PrimaryUseMode == EPrimaryUseMode::None)
	{
		return false;
	}
	if (BotanicusPotStack::IsStacked(this))
	{
		EndPrimaryUse(ActivePrimaryUser.Get());
		return true;
	}

	ABotanicusCharacter* Character = ActivePrimaryUser.Get();
	const bool bCharacterValid =
		IsValid(Character) &&
		IsInteractorStillTargeting(Character);
	const FName SelectedItemKey =
		bCharacterValid
			? GetSelectedItemKey(Character)
			: NAME_None;

	if (PrimaryUseMode == EPrimaryUseMode::FillSoil)
	{
		if (!bCharacterValid ||
			SelectedItemKey != TEXT("PottingSoil") ||
			bHasSoil)
		{
			EndPrimaryUse(Character);
			return true;
		}

    if (DeltaSeconds > 0) SoilPour->Transferred(Character,0);
		SoilFillProgress = FMath::Clamp(
			SoilFillProgress +
				DeltaSeconds /
					FMath::Max(0.1f, SoilFillDuration),
			0.0f,
			1.0f);
		if (SoilFillProgress >= 1.0f)
		{
			UBotanicusQuickBarComponent* QuickBar =
				Character->GetQuickBarComponent();
			if (QuickBar &&
				QuickBar->ConsumeSelectedItem(1))
			{
				bHasSoil = true;
				SendInteractorMessage(
					Character,
					TEXT("Le pot est rempli de terreau."));
			}
			ActivePrimaryUser.Reset();
			PrimaryUseMode = EPrimaryUseMode::None;
			SoilFillProgress = 0.0f;
            SoilPour->StopTransfer();
            if (auto* GM=GetWorld()->GetAuthGameMode<ABotanicusGameMode>()) GM->ScheduleInventoryAutosave();
		}
		return true;
	}

	if (PrimaryUseMode == EPrimaryUseMode::RemoveSoil)
	{
		if (!bCharacterValid ||
			SelectedItemKey != TEXT("GardenTrowel") ||
			!PlantKey.IsNone() ||
			GetSoilLevel() <= KINDA_SMALL_NUMBER)
		{
			EndPrimaryUse(Character);
			return true;
		}

		SoilFillProgress = FMath::Clamp(
			GetSoilLevel() -
				DeltaSeconds / FMath::Max(0.1f, SoilRemovalDuration),
			0.0f,
			1.0f);
		if (SoilFillProgress <= KINDA_SMALL_NUMBER)
		{
			SoilFillProgress = 0.0f;
			bHasSoil = false;
			WaterLevel = 0.0f;
			WateringCount = 0;
			SendInteractorMessage(
				Character,
				TEXT("Le terreau a ete retire du pot."));
			ActivePrimaryUser.Reset();
			PrimaryUseMode = EPrimaryUseMode::None;
		}
		return true;
	}

	if (PrimaryUseMode == EPrimaryUseMode::Harvest)
	{
		const FBotanicusPlantDefinition* Definition =
			GetPlantDefinition();
		if (!bCharacterValid ||
			!Definition ||
			!CanHarvestWithInteractor(Character))
		{
			EndPrimaryUse(Character);
			return true;
		}

		HarvestProgress = FMath::Clamp(
			HarvestProgress +
				DeltaSeconds /
					FMath::Max(
						0.1f,
						Definition->HarvestDurationSeconds),
			0.0f,
			1.0f);
		if (HarvestProgress >= 1.0f)
		{
			UBotanicusQuickBarComponent* QuickBar =
				Character->GetQuickBarComponent();
			int32 AddedSlotIndex = INDEX_NONE;
			if (!QuickBar ||
				!AddHarvestToInventory(*QuickBar, *Definition,
					GetQualityHarvestItemKey(*Definition), 0, AddedSlotIndex))
			{
				SendInteractorMessage(
					Character,
					TEXT(
						"Recolte impossible : liberez de la place dans la hotbar."));
				EndPrimaryUse(Character);
				return true;
			}

			const FString HarvestedPlantName =
				Definition->DisplayName.ToString();
			const FString HarvestedQuality =
				GetPlantQualityLabel();
			const int32 HarvestedQuantity =
				FMath::Max(1, Definition->HarvestQuantity);
			Character->PlayRobotAction(EBotanicusRobotAction::Harvest, GetSoilSurfaceForSlot(0), SelectedItemKey);
			UBotanicusAudioWorldSubsystem::Emit(this, TEXT("Harvest"), GetActorLocation());
			UBotanicusJuiceWorldSubsystem::HarvestSucceeded(this, FoliageMesh);
			ResetPlantAfterRemoval();
			SendInteractorMessage(
				Character,
				FString::Printf(
					TEXT("%s recolte (%s) : x%d ajoute a la hotbar."),
					*HarvestedPlantName,
					*HarvestedQuality,
					HarvestedQuantity));
		}
		return true;
	}

	if (!bCharacterValid ||
		PlantKey.IsNone())
	{
		EndPrimaryUse(Character);
		return true;
	}

	const UGameInstance* GameInstance = GetGameInstance();
	const UBotanicusPlantSubsystem* Plants =
		GameInstance
			? GameInstance->GetSubsystem<UBotanicusPlantSubsystem>()
			: nullptr;
	const FBotanicusPlantDefinition* Definition =
		Plants ? Plants->FindPlant(PlantKey) : nullptr;
	if (!Definition)
	{
		EndPrimaryUse(Character);
		return true;
	}

	UBotanicusQuickBarComponent* QuickBar =
		Character ? Character->GetQuickBarComponent() : nullptr;
	if (!QuickBar || QuickBar->GetSelectedSlot().ItemKey != TEXT("WateringCan") ||
		QuickBar->GetSelectedWateringCanWaterLevel() <=
			KINDA_SMALL_NUMBER)
	{
		if (IsValid(Character))
		{
			SendInteractorMessage(
				Character,
				TEXT(
					"L'arrosoir est vide. L'arrosage s'arrete."));
		}
		EndPrimaryUse(Character);
		return true;
	}

	const float WaterUnits = FMath::Min(QuickBar->GetSelectedWateringCanWaterLevel(), .12f * DeltaSeconds);
	if (Definition->WaterAddedPerUse > KINDA_SMALL_NUMBER && QuickBar->ConsumeSelectedWateringCanWater(WaterUnits))
	{
		ApplyWaterImpact(0, WaterUnits, false);
		UBotanicusAudioWorldSubsystem::WaterPulse(Character);
	}
	return true;
}

void ABotanicusPlantPotActor::ApplyWaterImpact(int32 Slot, float WaterUnits, bool bCountWatering)
{
	const auto* Definition = GetPlantDefinition();
	if (!HasAuthority() || Slot != 0 || !HasSoil() || !Definition || bElementalDead
		|| !IsPlantElementCompatible() || WaterUnits <= 0.f)
		return;

	const float PreviousWater = WaterLevel;
	const float PouredWater = PreviousWater + WaterUnits * Definition->WaterAddedPerUse / .12f;
	WaterLevel = FMath::Min(1.f, PouredWater);
	RecordPotWatering(Slot, *Definition, PreviousWater, WaterLevel, FMath::Max(0.f, PouredWater - 1.f));
	if (WaterLevel <= PreviousWater)
		return;
	if (bCountWatering)
		++WateringCount;
	RefreshVisuals();
	ForceNetUpdate();
}

void ABotanicusPlantPotActor::RestoreWateringCount(
	int32 InWateringCount)
{
	if (!HasAuthority())
	{
		return;
	}
	WateringCount = FMath::Max(0, InWateringCount);
	RefreshVisuals();
	ForceNetUpdate();
}

void ABotanicusPlantPotActor::ResetPlantAfterRemoval()
{
	PlantKey = NAME_None;
	PlantVisualSize = 1.0f;
	CarnivoreState = {};
	PlantingStartServerTime = 0.0f;
	bInspectionVisible = false;
	WaterLevel = 0.0f;
	GrowthProgress = 0.0f;
	CareScore = 0.0f;
	DiseaseState = FBotanicusPlantDiseaseState();
	WateringCount = 0;
	bElementalDead = false;
	HarvestProgress = 0.0f;
	ActivePrimaryUser.Reset();
	PrimaryUseMode = EPrimaryUseMode::None;
}

void ABotanicusPlantPotActor::RestoreGrowingState(
	bool bInHasSoil,
	FName InPlantKey,
	float InWaterLevel,
	float InGrowthProgress,
	float InCareScore,
	bool bInElementalDead,
	const FBotanicusPlantDiseaseState& InDiseaseState,
	const FBotanicusCarnivoreState& InCarnivoreState,
	float InPlantVisualSize)
{
	if (!HasAuthority())
	{
		return;
	}
	bHasSoil = bInHasSoil;
	SoilFillProgress = 0.0f;
	const auto PreviousCarnivore = PlantKey == InPlantKey ? CarnivoreState : FBotanicusCarnivoreState();
	if (InCarnivoreState.IsSet() || PlantKey != InPlantKey)
		CarnivoreState = InCarnivoreState;
	if (InPlantKey.IsNone())
	{
		PlantVisualSize = 1.0f;
	}
	else if (InPlantVisualSize > 0.0f || PlantKey != InPlantKey)
	{
		PlantVisualSize = FBotanicusPlantDefinition::ResolveVisualSize(InPlantVisualSize);
	}
	PlantKey = InPlantKey;
	WaterLevel = FMath::Clamp(InWaterLevel, 0.0f, 1.0f);
	GrowthProgress = FMath::Clamp(InGrowthProgress, 0.0f, 1.0f);
	CareScore = FMath::Clamp(InCareScore, 0.0f, 1.0f);
	DiseaseState = PlantKey.IsNone()
		? FBotanicusPlantDiseaseState()
		: InDiseaseState;
	bElementalDead = bInElementalDead && !PlantKey.IsNone();
	RestoreCarnivore(CarnivoreState, GetPlantDefinition(), GrowthProgress);
	NotifyCarnivoreChange(0, PreviousCarnivore, CarnivoreState);
	if (PlantKey.IsNone())
	{
		PlantingStartServerTime = 0.0f;
		bInspectionVisible = false;
	}
	else if (GetWorld())
	{
		const FBotanicusPlantDefinition* Definition = GetPlantDefinition();
		const float EstimatedAge = Definition
			? GrowthProgress * Definition->GrowthDurationSeconds
			: 0.0f;
		PlantingStartServerTime =
			GetWorld()->GetTimeSeconds() - EstimatedAge;
	}
	RefreshVisuals();
	ForceNetUpdate();
}

FName ABotanicusPlantPotActor::GetCurrentHarvestItemKey() const
{
	const FBotanicusPlantDefinition* Definition = GetPlantDefinition();
	return Definition
		? GetQualityHarvestItemKey(*Definition)
		: NAME_None;
}

void ABotanicusPlantPotActor::SetInspectionVisible(const bool bVisible)
{
	bInspectionVisible = bVisible && !PlantKey.IsNone();
	if (PlantInspectionWidget)
	{
		PlantInspectionWidget->SetVisibility(bInspectionVisible);
	}
	RefreshInspectionWidget();
}

bool ABotanicusPlantPotActor::CanPreviewSeedInteractionZone(
	AActor* Interactor) const
{
	return PlantKey.IsNone() && IsSoilFull();
}

void ABotanicusPlantPotActor::RefreshSeedInteractionPreview()
{
	bool bShowZone = false;
	float InteractionRadius = 0.0f;
	EBotanicusPlantElement PreviewElement =
		EBotanicusPlantElement::Normal;
	int32 CompatibleNeighbourCount = 0;
	int32 IncompatibleNeighbourCount = 0;

	const UWorld* World = GetWorld();
	const ABotanicusPlayerController* Controller = World
		? Cast<ABotanicusPlayerController>(
			World->GetFirstPlayerController())
		: nullptr;
	ABotanicusCharacter* Character = Controller
		? Cast<ABotanicusCharacter>(Controller->GetPawn())
		: nullptr;
	const UBotanicusQuickBarComponent* QuickBar = Character
		? Character->GetQuickBarComponent()
		: nullptr;
	const UBotanicusPlantSubsystem* Plants = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UBotanicusPlantSubsystem>()
		: nullptr;

	const bool bMovedPlantPlacementPreview =
		ActorHasTag(TEXT("BotanicusPlacementPreview")) &&
		!PlantKey.IsNone() &&
		!bElementalDead;
	if (bMovedPlantPlacementPreview && Plants)
	{
		if (const FBotanicusPlantDefinition* Definition =
				Plants->FindPlant(PlantKey))
		{
			InteractionRadius = FMath::Max(
				0.0f,
				Definition->ElementalInteractionRadius);
			PreviewElement = Definition->Element;
			const FBotanicusPlantCompatibilityResult Compatibility =
				EvaluateBotanicusPlantCompatibility(
					GetWorld(),
					GetActorLocation(),
					Controller
						? Controller->GetLocallyMovedPlaceableItem()
						: nullptr,
					INDEX_NONE,
					*Definition);
			CompatibleNeighbourCount =
				Compatibility.CompatibleNeighbourCount;
			IncompatibleNeighbourCount =
				Compatibility.IncompatibleNeighbourCount;
			bShowZone = InteractionRadius > KINDA_SMALL_NUMBER;
		}
	}
	else if (Controller && Character && QuickBar && Plants &&
		Controller->GetLocalInteractionTarget() == this &&
		!ActorHasTag(TEXT("BotanicusPlacementPreview")) &&
		CanPreviewSeedInteractionZone(Character))
	{
		if (const FBotanicusPlantDefinition* Definition =
				Plants->FindPlantBySeed(
					QuickBar->GetSelectedSlot().ItemKey))
		{
			InteractionRadius = FMath::Max(
				0.0f, Definition->ElementalInteractionRadius);
			PreviewElement = Definition->Element;
			const FBotanicusPlantCompatibilityResult Compatibility =
				EvaluateBotanicusPlantCompatibility(
					GetWorld(),
					GetActorLocation(),
					this,
					INDEX_NONE,
					*Definition);
			CompatibleNeighbourCount =
				Compatibility.CompatibleNeighbourCount;
			IncompatibleNeighbourCount =
				Compatibility.IncompatibleNeighbourCount;
			bShowZone = InteractionRadius > KINDA_SMALL_NUMBER;
		}
	}

	if (bShowZone)
	{
		RefreshSeedInteractionZoneGeometry(
			InteractionRadius,
			PreviewElement,
			CompatibleNeighbourCount,
			IncompatibleNeighbourCount);
	}
	for (UStaticMeshComponent* ZonePart : SeedInteractionZoneParts)
	{
		if (ZonePart)
		{
			ZonePart->SetVisibility(bShowZone);
		}
	}
}

void ABotanicusPlantPotActor::RefreshSeedInteractionZoneGeometry(
	float Radius,
	EBotanicusPlantElement Element,
	int32 CompatibleNeighbourCount,
	int32 IncompatibleNeighbourCount)
{
	const int32 SegmentCount = SeedInteractionZoneParts.Num();
	if (SegmentCount <= 0)
	{
		return;
	}

	UMaterialInterface* ZoneMaterial = SeedInteractionNeutralMaterial;
	if (IncompatibleNeighbourCount > 0)
	{
		ZoneMaterial = SeedInteractionIncompatibleMaterial;
	}
	else if (CompatibleNeighbourCount > 0)
	{
		ZoneMaterial = SeedInteractionCompatibleMaterial;
	}

	const float SafeRadius = FMath::Max(10.0f, Radius);
	const float SegmentLength =
		2.0f * PI * SafeRadius / static_cast<float>(SegmentCount) * 0.84f;
	for (int32 Index = 0; Index < SegmentCount; ++Index)
	{
		UStaticMeshComponent* ZonePart = SeedInteractionZoneParts[Index];
		if (!ZonePart)
		{
			continue;
		}
		const float Angle =
			2.0f * PI * static_cast<float>(Index) /
			static_cast<float>(SegmentCount);
		ZonePart->SetRelativeLocation(FVector(
			FMath::Cos(Angle) * SafeRadius,
			FMath::Sin(Angle) * SafeRadius,
			GetSoilMaximumHeight() + 3.0f));
		ZonePart->SetRelativeRotation(FRotator(
			0.0f, FMath::RadiansToDegrees(Angle) + 90.0f, 0.0f));
		ZonePart->SetRelativeScale3D(FVector(
			SegmentLength / 100.0f, 0.065f, 0.025f));
		if (ZoneMaterial)
		{
			ZonePart->SetMaterial(0, ZoneMaterial);
		}
		ZonePart->SetRenderCustomDepth(false);
	}
}

void ABotanicusPlantPotActor::RefreshInspectionWidget()
{
	UBotanicusPlantInspectionWidget* Widget = PlantInspectionWidget
		? Cast<UBotanicusPlantInspectionWidget>(PlantInspectionWidget->GetWidget())
		: nullptr;
	const FBotanicusPlantDefinition* Definition = GetPlantDefinition();
	if (!Widget || !Definition || PlantKey.IsNone())
	{
		return;
	}

	const UBotanicusItemCatalogSubsystem* Items = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UBotanicusItemCatalogSubsystem>()
		: nullptr;
	const FBotanicusItemDefinition* HarvestItem = Items
		? Items->FindItem(GetCurrentHarvestItemKey())
		: nullptr;
	const int32 Price = HarvestItem ? HarvestItem->SalePrice : 0;

	FText ElementName;
	const TCHAR* ElementTexturePath = nullptr;
	switch (Definition->Element)
	{
	case EBotanicusPlantElement::Fire:
		ElementName = NSLOCTEXT("BotanicusPlantUI", "Fire", "FEU");
		ElementTexturePath = TEXT("/Game/Botanicus/UI/Plant/Inspection/Textures/T_PlantElement_Fire.T_PlantElement_Fire");
		break;
	case EBotanicusPlantElement::Water:
		ElementName = NSLOCTEXT("BotanicusPlantUI", "Water", "EAU");
		ElementTexturePath = TEXT("/Game/Botanicus/UI/Plant/Inspection/Textures/T_PlantElement_Water.T_PlantElement_Water");
		break;
	case EBotanicusPlantElement::Ice:
		ElementName = NSLOCTEXT("BotanicusPlantUI", "Ice", "GLACE");
		ElementTexturePath = TEXT("/Game/Botanicus/UI/Plant/Inspection/Textures/T_PlantElement_Ice.T_PlantElement_Ice");
		break;
	case EBotanicusPlantElement::Shadow:
		ElementName = NSLOCTEXT("BotanicusPlantUI", "Shadow", "TENEBRES");
		ElementTexturePath = TEXT("/Game/Botanicus/UI/Plant/Inspection/Textures/T_PlantElement_Shadow.T_PlantElement_Shadow");
		break;
	default:
		ElementName = NSLOCTEXT("BotanicusPlantUI", "Normal", "NORMAL");
		ElementTexturePath = TEXT("/Game/Botanicus/UI/Plant/Inspection/Textures/T_PlantElement_Normal.T_PlantElement_Normal");
		break;
	}
	const float AgeSeconds = GetWorld()
		? FMath::Max(0.0f, GetWorld()->GetTimeSeconds() - PlantingStartServerTime)
		: 0.0f;
    Widget->SetPlantName(Definition->DisplayName);
	Widget->SetInspectionData(
		FText::FromString(GetPlantQualityLabel()), Price, ElementName,
		LoadObject<UTexture2D>(nullptr, ElementTexturePath),
		WateringCount, AgeSeconds);
}

void ABotanicusPlantPotActor::ApplyElementalInfluence(
	EBotanicusPlantElement SourceElement,
	const FVector& SourceLocation)
{
	if (!HasAuthority() ||
		bElementalDead || CarnivoreState.bOutside ||
		PlantKey.IsNone())
	{
		return;
	}
	const FBotanicusPlantDefinition* Definition =
		GetPlantDefinition();
	if (!Definition ||
		FVector::DistSquared(
			GetActorLocation(),
			SourceLocation) >
			FMath::Square(500.0f))
	{
		return;
	}
	const bool bBurnedByFire =
		SourceElement == EBotanicusPlantElement::Fire &&
		Definition->Element == EBotanicusPlantElement::Normal;
	const bool bExtinguishedByWater =
		SourceElement == EBotanicusPlantElement::Water &&
		Definition->Element == EBotanicusPlantElement::Fire;
	if (bBurnedByFire || bExtinguishedByWater)
	{
		bElementalDead = true;
		EndPrimaryUse(ActivePrimaryUser.Get());
		RefreshVisuals();
		ForceNetUpdate();
	}
}

bool ABotanicusPlantPotActor::UpdateEnvironmentState(
	const FBotanicusPlantDefinition& Definition)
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
	const FBotanicusPlantEnvironmentState NewState =
		EvaluateBotanicusPlantEnvironment(
			Definition.Environment,
			bEnvironmentAvailable,
			bInsideGreenhouse,
			Temperature,
			Humidity,
			Luminosity);
	if (EnvironmentState.IsNearlyEqual(NewState))
	{
		return false;
	}
	EnvironmentState = NewState;
	return true;
}

bool ABotanicusPlantPotActor::UpdateDiseases(
	const FBotanicusPlantDefinition& Definition,
	float DeltaSeconds)
{
	TArray<FName> NewDiseaseKeys;
	const bool bChanged = UpdateBotanicusPlantDiseaseState(
		DiseaseState,
		Definition.DiseaseSusceptibility,
		Definition.Element,
		WaterLevel,
		Definition.MaximumHealthyWater,
		EnvironmentState,
		DeltaSeconds,
		NewDiseaseKeys);
	if (bChanged)
	{
		if (ABotanicusGameState* GameState =
			GetWorld()->GetGameState<ABotanicusGameState>())
		{
			for (const FName DiseaseKey : NewDiseaseKeys)
			{
				GameState->RegisterDiscoveredDisease(DiseaseKey);
			}
		}
	}
	return bChanged;
}

bool ABotanicusPlantPotActor::TryApplyDiseaseTreatment(
	FName TreatmentItemKey)
{
	if (!HasAuthority() || TreatmentItemKey.IsNone())
	{
		return false;
	}
	FName CuredDiseaseKey;
	if (ApplyBotanicusPlantDiseaseTreatment(
		DiseaseState,
		TreatmentItemKey,
		CuredDiseaseKey))
	{
		RefreshVisuals();
		ForceNetUpdate();
		return true;
	}
	return false;
}

FText ABotanicusPlantPotActor::GetEnvironmentDiagnostic() const
{
	if (!EnvironmentState.bEnvironmentAvailable)
	{
		return NSLOCTEXT(
			"BotanicusGrowing",
			"PlantEnvironmentUnavailable",
			"Mesure environnementale indisponible");
	}

	TArray<FString> Diagnostics;
	const FBotanicusPlantDefinition* Definition = GetPlantDefinition();
	if (!IsPlantElementCompatible())
	{
		Diagnostics.Add(TEXT("Element du pot incompatible"));
	}
	AddEnvironmentConditionDiagnostic(
		Diagnostics,
		TEXT("Temperature"),
		EnvironmentState.TemperatureCondition);
	AddEnvironmentConditionDiagnostic(
		Diagnostics,
		TEXT("Humidite"),
		EnvironmentState.AirHumidityCondition);
	AddEnvironmentConditionDiagnostic(
		Diagnostics,
		TEXT("Luminosite"),
		EnvironmentState.LuminosityCondition);
	if (Definition &&
		Definition->Element == EBotanicusPlantElement::Fire &&
		WaterLevel > Definition->MaximumHealthyWater)
	{
		Diagnostics.Add(TEXT("Plante Feu sur-arrosee"));
	}
	if (Definition &&
		Definition->Element == EBotanicusPlantElement::Shadow &&
		EnvironmentState.LuminosityCondition ==
			EBotanicusPlantEnvironmentCondition::TooHigh)
	{
		Diagnostics.Add(TEXT("Plante refermee : trop de lumiere"));
	}
	return Diagnostics.IsEmpty()
		? NSLOCTEXT(
			"BotanicusGrowing",
			"PlantIdealEnvironment",
			"Conditions ideales")
		: FText::FromString(FString::Join(Diagnostics, TEXT(" | ")));
}

bool ABotanicusPlantPotActor::ProcessElementalInteractions(
	const FBotanicusPlantDefinition& Definition)
{
	if (bElementalDead || CarnivoreState.bOutside ||
		(Definition.Element != EBotanicusPlantElement::Fire &&
		 Definition.Element != EBotanicusPlantElement::Water))
	{
		return false;
	}

	const FVector SourceLocation = GetActorLocation();
	const float Radius = FMath::Max(
		0.0f,
		Definition.ElementalInteractionRadius);
	for (TActorIterator<ABotanicusPlantPotActor> It(GetWorld());
		 It;
		 ++It)
	{
		if (*It == this ||
			FVector::DistSquared(
				It->GetActorLocation(),
				SourceLocation) > FMath::Square(Radius))
		{
			continue;
		}
		if (ABotanicusMultiPlantPotActor* MultiPlanter =
			Cast<ABotanicusMultiPlantPotActor>(*It))
		{
			MultiPlanter->ApplyElementalInfluence(
				Definition.Element,
				SourceLocation);
		}
		else
		{
			It->ApplyElementalInfluence(
				Definition.Element,
				SourceLocation);
		}
	}
	return false;
}

const FBotanicusPlantDefinition*
ABotanicusPlantPotActor::GetPlantDefinition() const
{
	const UGameInstance* GameInstance = GetGameInstance();
	const UBotanicusPlantSubsystem* Plants =
		GameInstance
			? GameInstance->GetSubsystem<UBotanicusPlantSubsystem>()
			: nullptr;
	return Plants ? Plants->FindPlant(PlantKey) : nullptr;
}

float ABotanicusPlantPotActor::GetCareRating() const
{
	return PlantKey.IsNone()
		? 0.0f
		: FMath::Clamp(
			CareScore / FMath::Max(0.02f, GrowthProgress),
			0.0f,
			1.0f);
}

FName ABotanicusPlantPotActor::GetPlantQualityTag() const
{
	const float Rating = GetCareRating();
	if (Rating >= 0.80f)
	{
		return TEXT("Exceptional");
	}
	if (Rating >= 0.50f)
	{
		return TEXT("Beautiful");
	}
	return TEXT("Standard");
}

FString ABotanicusPlantPotActor::GetPlantQualityLabel() const
{
	const FName Quality = GetPlantQualityTag();
	if (Quality == TEXT("Exceptional"))
	{
		return TEXT("EXCEPTIONNELLE");
	}
	if (Quality == TEXT("Beautiful"))
	{
		return TEXT("BELLE");
	}
	return TEXT("STANDARD");
}

FName ABotanicusPlantPotActor::GetQualityHarvestItemKey(
	const FBotanicusPlantDefinition& Definition) const
{
	if (Definition.bIsCarnivorous)
		return Definition.HarvestItemKey;
	FString Key = Definition.HarvestItemKey.ToString();
	const FName Quality = GetPlantQualityTag();
	if (Quality == TEXT("Beautiful"))
	{
		Key += TEXT("_Beautiful");
	}
	else if (Quality == TEXT("Exceptional"))
	{
		Key += TEXT("_Exceptional");
	}
	return FName(*Key);
}

bool ABotanicusPlantPotActor::CanHarvestWithInteractor(
	AActor* Interactor) const
{
	if (!IsMature() || CarnivoreState.bOutside || !CanHarvestCarnivore(0))
	{
		return false;
	}
	const FBotanicusPlantDefinition* Definition =
		GetPlantDefinition();
	return Definition &&
		!Definition->HarvestItemKey.IsNone() &&
		!Definition->HarvestToolItemKey.IsNone() &&
		UBotanicusMultiToolComponent::HasTool(Interactor,Definition->HarvestToolItemKey,this);
}

bool ABotanicusPlantPotActor::IsInteractorStillTargeting(
	AActor* Interactor) const
{
	const APawn* Pawn = Cast<APawn>(Interactor);
	if (!Pawn)
	{
		return false;
	}

	const AController* Controller = Pawn->GetController();
	const FVector ViewLocation = Pawn->GetPawnViewLocation();
	const FVector ViewDirection =
		Controller
			? Controller->GetControlRotation().Vector()
			: Pawn->GetActorForwardVector();
	FVector TargetOrigin;
	FVector TargetExtent;
	GetActorBounds(true, TargetOrigin, TargetExtent);
	const FVector ToTarget = TargetOrigin - ViewLocation;
	const float Distance = ToTarget.Size();
	if (Distance <= KINDA_SMALL_NUMBER ||
		Distance > 450.0f ||
		FVector::DotProduct(
			ViewDirection,
			ToTarget / Distance) <
			FMath::Cos(FMath::DegreesToRadians(45.0f)))
	{
		return false;
	}

	return true;
}

void ABotanicusPlantPotActor::RefreshLocalContextAction()
{
	// All contextual actions are now presented by WBP_HUD_Interaction.
	// Keeping this world-space text hidden also prevents duplicated guidance.
	if (ContextActionText)
	{
		ContextActionText->SetVisibility(false);
	}
}

FName ABotanicusPlantPotActor::GetSelectedItemKey(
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

float ABotanicusPlantPotActor::GetSoilLevel() const
{
	if (!bHasSoil)
	{
		return FMath::Clamp(SoilFillProgress, 0.0f, 1.0f);
	}
	return SoilFillProgress > KINDA_SMALL_NUMBER
		? FMath::Clamp(SoilFillProgress, 0.0f, 1.0f)
		: 1.0f;
}

bool ABotanicusPlantPotActor::IsSoilFull() const
{
	return bHasSoil && GetSoilLevel() >= 1.0f - KINDA_SMALL_NUMBER;
}

void ABotanicusPlantPotActor::RefreshPlantAmbience(int32 Slot, UStaticMeshComponent* Flower,
	const FBotanicusPlantDefinition* LivingPlant)
{
	UAudioComponent* Previous = PlantAmbienceVoices.FindRef(Slot);
	UAudioComponent* Voice = UBotanicusAudioWorldSubsystem::RefreshPlantAmbience(*this, Flower, LivingPlant, Previous);
	if (Voice != Previous)
	{
		if (Voice)
		{
			PlantAmbienceVoices.Add(Slot, Voice);
		}
		else
		{
			PlantAmbienceVoices.Remove(Slot);
		}
	}
}

void ABotanicusPlantPotActor::RefreshVisuals()
{
	RefreshSoilVisual();
	const bool bHasPlant = !PlantKey.IsNone() && !CarnivoreState.bOutside;
	const FBotanicusPlantDefinition* Definition =
		GetPlantDefinition();
	float HeightMultiplier = 1.0f;
	FVector FoliageShape(1.0f, 1.0f, 0.7f);
	const float VisualGrowth =
		FMath::Clamp(GrowthProgress, 0.02f, 1.0f);
	const bool bBlockout = UpdateCarnivoreVisual(0, Definition, VisualGrowth, bHasPlant && !bElementalDead);
	const float LegacyStemHeight =
		FMath::Lerp(8.0f, 80.0f, VisualGrowth) *
		HeightMultiplier;
	const float ConfiguredPlantBaseHeight =
		GetConfiguredPlantBaseHeight();
	const FVector2D PlantCentre = GetConfiguredSoilHorizontalOffset();
	const float LegacyFoliageScale =
		FMath::Lerp(0.06f, 0.32f, VisualGrowth);
	const bool bShadowClosed =
		Definition &&
		Definition->Element == EBotanicusPlantElement::Shadow &&
		EnvironmentState.bEnvironmentAvailable &&
		EnvironmentState.LuminosityCondition ==
			EBotanicusPlantEnvironmentCondition::TooHigh;
	const float BehaviourHorizontalScale = bShadowClosed
		? FMath::Clamp(
			Definition->ShadowClosedHorizontalScale, 0.1f, 1.0f)
		: 1.0f;
	const float BehaviourVerticalScale = bShadowClosed
		? FMath::Clamp(
			Definition->ShadowClosedVerticalScale, 0.1f, 1.0f)
		: 1.0f;

	const bool bMatureStage = GrowthProgress >= 1.0f - KINDA_SMALL_NUMBER;
	TSoftObjectPtr<UStaticMesh> GrowthStageMeshReference;
	if (Definition)
	{
		if (bMatureStage)
		{
			GrowthStageMeshReference = Definition->MatureGrowthMesh;
		}
		else if (GrowthProgress >= 0.70f)
		{
			GrowthStageMeshReference = Definition->LargeGrowthMesh;
		}
		else if (GrowthProgress >= 0.30f)
		{
			GrowthStageMeshReference = Definition->MediumGrowthMesh;
		}
		else
		{
			GrowthStageMeshReference = Definition->SmallGrowthMesh;
		}
	}
	UStaticMesh* GrowthStageMesh =
		GrowthStageMeshReference.IsNull()
			? nullptr
			: GrowthStageMeshReference.LoadSynchronous();
	const bool bUsesGrowthStageMesh = GrowthStageMesh != nullptr;
	float FoliageTop = 0.0f;

	if (StemMesh)
	{
		StemMesh->SetVisibility(bHasPlant && !bUsesGrowthStageMesh);
		if (!bUsesGrowthStageMesh)
		{
			StemMesh->SetRelativeLocation(FVector(
				PlantCentre.X,
				PlantCentre.Y,
				ConfiguredPlantBaseHeight +
					LegacyStemHeight * 0.5f));
			StemMesh->SetRelativeScale3D(FVector(
				0.035f,
				0.035f,
				LegacyStemHeight / 100.0f));
		}
	}
	if (FoliageMesh)
	{
		FoliageMesh->SetVisibility(bHasPlant);
		if (bUsesGrowthStageMesh)
		{
			if (FoliageMesh->GetStaticMesh() != GrowthStageMesh)
			{
				FoliageMesh->SetStaticMesh(GrowthStageMesh);
				FoliageMesh->EmptyOverrideMaterials();
				FoliageMaterial = nullptr;
			}

			const FBox MeshBounds = GrowthStageMesh->GetBoundingBox();
			const float MeshHeight =
				FMath::Max(0.01f, MeshBounds.GetSize().Z);
			const float MinimumHeight = FMath::Max(
				0.1f, Definition->MinimumGrowthVisualHeight);
			const float MatureHeight = FMath::Max(
				MinimumHeight, Definition->MatureGrowthVisualHeight);
			// The target height depends only on the global growth percentage,
			// not on the selected mesh. Therefore both meshes have exactly the
			// same height on either side of the 30% and 70% transitions.
			const float DesiredHeight = FMath::Lerp(
				MinimumHeight, MatureHeight, VisualGrowth);
			const float UniformScale = DesiredHeight * PlantVisualSize / MeshHeight;
			const FVector BehaviourScale(
				UniformScale * BehaviourHorizontalScale,
				UniformScale * BehaviourHorizontalScale,
				UniformScale * BehaviourVerticalScale);
			FRotator PlantRotation = FoliageMesh->GetRelativeRotation();
			PlantRotation.Yaw = UBotanicusPlantSubsystem::GetPlantVisualYaw(PlantVisualSize);
			const FVector OriginOffset = UBotanicusPlantSubsystem::GetGrowthMeshOriginOffset(
				*this, *GrowthStageMesh, BehaviourScale);
			FoliageMesh->SetRelativeScale3D(BehaviourScale);
			FoliageMesh->SetRelativeLocationAndRotation(
				FVector(PlantCentre.X, PlantCentre.Y, ConfiguredPlantBaseHeight) +
				PlantRotation.RotateVector(OriginOffset), PlantRotation);
			FoliageTop = ConfiguredPlantBaseHeight +
				DesiredHeight * BehaviourVerticalScale;
			UBotanicusJuiceWorldSubsystem::SetPlantCharred(FoliageMesh, bElementalDead, bElementalDead);
			if (!bElementalDead)
			{
				UBotanicusJuiceWorldSubsystem::BindFoliage(FoliageMesh);
			}
		}
		else
		{
			static UStaticMesh* FallbackFoliageMesh =
				LoadObject<UStaticMesh>(
					nullptr,
					TEXT("/Engine/BasicShapes/Sphere.Sphere"));
			if (FallbackFoliageMesh &&
				FoliageMesh->GetStaticMesh() != FallbackFoliageMesh)
			{
				FoliageMesh->SetStaticMesh(FallbackFoliageMesh);
				FoliageMesh->EmptyOverrideMaterials();
				FoliageMaterial = nullptr;
			}
			FoliageMesh->SetRelativeLocation(FVector(
				PlantCentre.X,
				PlantCentre.Y,
				ConfiguredPlantBaseHeight + LegacyStemHeight));
			FoliageMesh->SetRelativeScale3D(
				FoliageShape * LegacyFoliageScale *
				FVector(
					BehaviourHorizontalScale,
					BehaviourHorizontalScale,
					BehaviourVerticalScale));
			FoliageTop = bHasPlant
				? ConfiguredPlantBaseHeight + LegacyStemHeight +
					50.0f * FoliageShape.Z * LegacyFoliageScale *
						BehaviourVerticalScale
				: 0.0f;
			UBotanicusJuiceWorldSubsystem::ApplyFallbackWilt(StemMesh, FoliageMesh,
				FVector(PlantCentre.X, PlantCentre.Y, ConfiguredPlantBaseHeight), PlantVisualSize, bHasPlant && bElementalDead);
			if (UBotanicusJuiceWorldSubsystem::SetPlantCharred(FoliageMesh, bHasPlant && bElementalDead))
			{
				FoliageMaterial = nullptr;
			}
			if (Definition && !bElementalDead)
			{
				if (!FoliageMaterial)
				{
					FoliageMaterial = FoliageMesh->
						CreateAndSetMaterialInstanceDynamic(0);
				}
				if (FoliageMaterial)
				{
					FoliageMaterial->SetVectorParameterValue(
						TEXT("Color"),
						bElementalDead
							? FLinearColor(
								0.03f, 0.03f, 0.03f, 1.0f)
							: Definition->MatureColor);
				}
			}
		}
	}
	if (bBlockout)
	{
		StemMesh->SetVisibility(false);
		FoliageMesh->SetVisibility(false);
		const auto* Canopy = GetCarnivoreVisual(0)->GetCanopy();
		FoliageTop = GetActorTransform().InverseTransformPosition(Canopy->Bounds.GetBox().GetCenter()).Z + Canopy->Bounds.BoxExtent.Z;
	}
	RefreshPlantAmbience(0, bBlockout ? GetCarnivoreVisual(0)->GetCanopy() : FoliageMesh.Get(),
		bHasPlant && !bElementalDead ? Definition : nullptr);
	UBotanicusJuiceWorldSubsystem::SetShadowPlant(FoliageMesh,
		bHasPlant && !bElementalDead && Definition && Definition->Element == EBotanicusPlantElement::Shadow);
	UBotanicusJuiceWorldSubsystem::SetFirePlant(FoliageMesh,
		bHasPlant && !bElementalDead && Definition && Definition->Element == EBotanicusPlantElement::Fire);
	UBotanicusJuiceWorldSubsystem::SetMaturePlantEffect(FoliageMesh,
		bHasPlant && !bElementalDead && bMatureStage && bUsesGrowthStageMesh && Definition
			? Definition->MatureEffect : TSoftObjectPtr<UNiagaraSystem>());
	UBotanicusJuiceWorldSubsystem::SetWaterPlant(FoliageMesh,
		bHasPlant && !bElementalDead && Definition && Definition->Element == EBotanicusPlantElement::Water
			? Definition->PlantKey : NAME_None);
	UBotanicusJuiceWorldSubsystem::SetNormalPlant(FoliageMesh,
		bHasPlant && !bElementalDead && Definition && !Definition->bIsCarnivorous &&
			Definition->Element == EBotanicusPlantElement::Normal ? Definition->PlantKey : NAME_None,
		VisualGrowth);
	UBotanicusJuiceWorldSubsystem::SetPlantCharred(StemMesh, bHasPlant && bElementalDead);
	const bool bIcePlant = bHasPlant && !bElementalDead && Definition &&
		Definition->Element == EBotanicusPlantElement::Ice;
	UBotanicusJuiceWorldSubsystem::SetIcePlant(FoliageMesh, Mesh, bIcePlant,
		bIcePlant ? GetSoilSurfaceForSlot(0) : FVector::ZeroVector,
		bIcePlant ? FMath::Lerp(GetConfiguredSoilBottomRadii(), GetConfiguredSoilTopRadii(), GetSoilLevel()) * 0.87
			: FVector2D::ZeroVector,
		bIcePlant && SoilShapeVisual ? Cast<ABotanicusPotSoilVisualActor>(SoilShapeVisual->GetChildActor()) : nullptr);
	// Keep the panel close to a seedling without letting it sink into the pot.
	const float PotRimHeight = Mesh && Mesh->IsRegistered()
		? GetActorTransform().InverseTransformPosition(
			Mesh->Bounds.Origin +
			FVector::UpVector * Mesh->Bounds.BoxExtent.Z).Z
		: ConfiguredPlantBaseHeight;
	const float HighestVisiblePoint =
		FMath::Max(FoliageTop, PotRimHeight);
	if (PlantGrowthWidget)
	{
		const float WidgetBelowPivot =
			PlantGrowthWidget->GetDrawSize().Y *
			PlantGrowthWidgetScale * PlantGrowthWidget->GetPivot().Y;
		if(PlantGrowthWidget->GetWidgetSpace()==EWidgetSpace::World && !PlantGrowthWidget->ComponentHasTag(TEXT("BotanicusPlantContextUI"))) PlantGrowthWidget->SetRelativeLocation(FVector(
			0.0f, 0.0f,
			HighestVisiblePoint + PlantGrowthWidgetClearance +
			WidgetBelowPivot));
	}

	if (EnvironmentDebugWidget)
	{
		UBotanicusPlantEnvironmentDebugWidget* DebugWidget =
			Cast<UBotanicusPlantEnvironmentDebugWidget>(
				EnvironmentDebugWidget->GetWidget());
		if (DebugWidget)
		{
			DebugWidget->SetEnvironmentState(EnvironmentState);
		}
		if (!bHasPlant || ActorHasTag(TEXT("BotanicusPlacementPreview"))) EnvironmentDebugWidget->SetVisibility(false);
	}
	if (StatusText)
	{
		FString EnvironmentStatus = TEXT("-");
		if (Definition)
		{
			EnvironmentStatus = EnvironmentState.bEnvironmentAvailable
				? FString::Printf(
					TEXT("%s | CONFORT %d%% | %.1f C | H %.0f%% | L %.0f%%"),
					EnvironmentState.bInsideGreenhouse ? TEXT("SERRE") : TEXT("EXTERIEUR"),
					FMath::RoundToInt(EnvironmentState.OverallComfort * 100.0f),
					EnvironmentState.TemperatureCelsius,
					EnvironmentState.AirHumidityPercent,
					EnvironmentState.LuminosityPercent) +
					TEXT("\n") + GetEnvironmentDiagnostic().ToString()
				: TEXT("MESURE INDISPONIBLE");
		}
		if (bElementalDead)
		{
			EnvironmentStatus = TEXT("PLANTE MORTE");
		}
		FString ActionStatus = TEXT("AUCUNE");
		if (PrimaryUseMode == EPrimaryUseMode::FillSoil &&
			SoilFillProgress > 0.0f)
		{
			ActionStatus = FString::Printf(
				TEXT("TERREAU %d%%"),
				FMath::RoundToInt(SoilFillProgress * 100.0f));
		}
		else if (PrimaryUseMode == EPrimaryUseMode::RemoveSoil)
		{
			ActionStatus = FString::Printf(
				TEXT("RETRAIT TERREAU %d%% RESTANT"),
				FMath::RoundToInt(GetSoilLevel() * 100.0f));
		}
		else if (bWateringActive)
		{
			ActionStatus = TEXT("ARROSAGE EN COURS");
		}
		else if (HarvestProgress > 0.0f)
		{
			ActionStatus = FString::Printf(
				TEXT("RECOLTE %d%%"),
				FMath::RoundToInt(HarvestProgress * 100.0f));
		}
		StatusText->SetText(
			FText::FromString(
				FString::Printf(
					TEXT(
						"TERREAU : %s\nPLANTE : %s\nARROSAGES : %d\nEAU : %d%%\nCROISSANCE : %d%%\nENVIRONNEMENT : %s\nQUALITE ESTIMEE : %s\nACTION : %s"),
					bHasSoil ? TEXT("OUI") : TEXT("NON"),
					Definition
						? *Definition->DisplayName.ToString().ToUpper()
						: TEXT("NON"),
					WateringCount,
					FMath::RoundToInt(WaterLevel * 100.0f),
					FMath::RoundToInt(GrowthProgress * 100.0f),
					*EnvironmentStatus,
					PlantKey.IsNone()
						? TEXT("-")
						: *GetPlantQualityLabel(),
					*ActionStatus)));
		StatusText->SetTextRenderColor(
			bElementalDead
				? FColor(255, 70, 40)
				: bHasSoil
				? FColor(120, 255, 150)
				: FColor(255, 190, 80));
	}
	if (PlantGrowthWidget)
	{
		if (UBotanicusPlantGrowthWidget* Widget =
			Cast<UBotanicusPlantGrowthWidget>(PlantGrowthWidget->GetWidget()))
		{
			const FText PlantName = Definition && !Definition->DisplayName.IsEmpty()
				? Definition->DisplayName
				: FText::FromName(PlantKey);
			Widget->SetPlantStatus(PlantName, WaterLevel, GrowthProgress, GetSatietyRatio());
		}
	}
}

void ABotanicusPlantPotActor::RefreshSoilVisual()
{
	if (SoilMesh)
	{
		SoilMesh->SetVisibility(false);
	}
	if (!SoilShapeVisual)
	{
		return;
	}

	const float FillAlpha = GetSoilLevel();
	const bool bIsFilling =
		PrimaryUseMode == EPrimaryUseMode::FillSoil ||
		PrimaryUseMode == EPrimaryUseMode::RemoveSoil;
	const FVector2D ConfiguredHorizontalOffset =
		GetConfiguredSoilHorizontalOffset();
	const float ConfiguredMaximumHeight =
		GetConfiguredSoilMaximumHeight();
	const float ConfiguredVolumeHeight =
		GetConfiguredSoilVolumeHeight();
	SoilShapeVisual->SetRelativeLocation(FVector(
		ConfiguredHorizontalOffset.X,
		ConfiguredHorizontalOffset.Y,
		ConfiguredMaximumHeight - ConfiguredVolumeHeight));
	if (ABotanicusPotSoilVisualActor* SoilActor =
			Cast<ABotanicusPotSoilVisualActor>(
				SoilShapeVisual->GetChildActor()))
	{
		SoilActor->ConfigureSoilShape(
			GetConfiguredSoilBottomRadii(),
			GetConfiguredSoilTopRadii(),
			ConfiguredVolumeHeight,
			FillAlpha,
			FillAlpha > KINDA_SMALL_NUMBER || bIsFilling,
			GetConfiguredSquareSoilProfile(),
			WaterLevel);
		const FVector2D Extent = FMath::Lerp(
			GetConfiguredSoilBottomRadii(), GetConfiguredSoilTopRadii(), FillAlpha);
		const float Depth = ConfiguredVolumeHeight * FillAlpha;
		const float SoilHeight = ConfiguredMaximumHeight - ConfiguredVolumeHeight + Depth;
		const FBox Bounds = GetPotWaterBounds();
		const float RimHeight = Bounds.Max.Z;
		const FVector2D InsideRim = GetPotWaterRimRadii(Bounds, FillAlpha);
		UpdatePotWaterSurface(0, FillAlpha > KINDA_SMALL_NUMBER ? WaterLevel : 0.f,
			FVector(ConfiguredHorizontalOffset, SoilHeight), Extent, InsideRim,
			FMath::Min3(2.4, Depth * 0.22, Extent.GetMin() * 0.10), RimHeight, GetConfiguredSquareSoilProfile());
	}
}

void ABotanicusPlantPotActor::SendInteractorMessage(
	AActor* Interactor,
	const FString& Message) const
{
	const APawn* Pawn = Cast<APawn>(Interactor);
	APlayerController* Controller =
		Pawn ? Cast<APlayerController>(Pawn->GetController()) : nullptr;
	if (Controller)
	{
		Controller->ClientMessage(Message);
	}
}

void ABotanicusPlantPotActor::OnRep_GrowingState()
{
	RefreshVisuals();
}


bool ABotanicusPlantPotActor::GetAutomaticWateringNeed(int32 Slot,float Ratio,FBotanicusAutomaticWateringNeed& Out) const
{
    if(CarnivoreState.bOutside || IsAutomaticWateringMature(Slot) || Slot!=0 || !GetIsReplicated() || IsActorBeingDestroyed() || !HasSoil() || PlantKey.IsNone() || bElementalDead ||
        !IsPlantElementCompatible() || IsHidden() || ActorHasTag(TEXT("BotanicusPlacementPreview")) || ActorHasTag(TEXT("BotanicusEquippedPreview")) || ActorHasTag(TEXT("BotanicusInspectionPreview")))return false;
    for(const AActor* Parent=GetAttachParentActor();Parent;Parent=Parent->GetAttachParentActor())if(Parent->IsA<APawn>())return false;
    if(!FBotanicusAutomaticWateringNeed::Read(GetPlantDefinition(),WaterLevel,Ratio,Out))return false;
    Out.SoilPoint=UBotanicusJuiceWorldSubsystem::SoilSurface(const_cast<ThisClass*>(this),GetActorLocation());return true;
}
float ABotanicusPlantPotActor::ApplyAutomaticWater(int32 Slot,float Ratio,float AvailableUnits,bool bFirstPulse)
{
    FBotanicusAutomaticWateringNeed N;if(!HasAuthority() || AvailableUnits<=0 || !GetAutomaticWateringNeed(Slot,Ratio,N))return 0;
    const float Added=FMath::Min(FMath::Max(0.f,N.Target-WaterLevel),AvailableUnits/N.UnitsPerMoisture);
    if(Added<=0)return 0;
    const float PreviousWater = WaterLevel;
    WaterLevel = FMath::Min(N.Maximum, WaterLevel + Added);
    RecordPotWatering(Slot, *GetPlantDefinition(), PreviousWater, WaterLevel);
    if (bFirstPulse) ++WateringCount;
    RefreshVisuals();ForceNetUpdate();return Added*N.UnitsPerMoisture;
}

bool ABotanicusPlantPotActor::CanLiftTransplant(const FBotanicusCarnivoreState& State) const
{
	return !State.bOutside && (!State.bFeedingActive || State.IsCalmAndRooted(GetWorld()->GetTimeSeconds()));
}

bool ABotanicusPlantPotActor::CanReplantSpecies(FName IncomingPlant) const
{
	const auto* Plants = GetGameInstance() ? GetGameInstance()->GetSubsystem<UBotanicusPlantSubsystem>() : nullptr;
	const auto* Definition = Plants ? Plants->FindPlant(IncomingPlant) : nullptr;
	const auto Element = GetPotElement();
	return Definition && (Element == EBotanicusPlantElement::Normal || Definition->Element == Element);
}

int32 ABotanicusPlantPotActor::ResolveTransplantSlot(AActor* Interactor, FName IncomingPlant) const
{
	if (ActivePrimaryUser.IsValid() || IsCarnivoreReserved(0)) return INDEX_NONE;
	const bool bCanTransplant = IncomingPlant.IsNone()
		? !PlantKey.IsNone() && !bElementalDead && GetPlantDefinition() && CanLiftTransplant(CarnivoreState)
		: HasSoil() && PlantKey.IsNone() && CanReplantSpecies(IncomingPlant);
	return bCanTransplant ? 0 : INDEX_NONE;
}

bool ABotanicusPlantPotActor::ExchangeTransplantPlant(AActor* Interactor, int32 Slot,
	FBotanicusMultiPlantSlotState& Plant, FName& HarvestItemKey)
{
	if (!HasAuthority() || Slot != 0 || ResolveTransplantSlot(Interactor, Plant.PlantKey) != Slot) return false;

	if (!Plant.PlantKey.IsNone())
	{
		WateringCount = Plant.WateringCount;
		RestoreGrowingState(true, Plant.PlantKey, WaterLevel, Plant.GrowthProgress, Plant.CareScore,
			Plant.bElementalDead, Plant.DiseaseState, Plant.Carnivore, Plant.PlantVisualSize);
		return true;
	}

	Plant.PlantKey = PlantKey;
	Plant.GrowthProgress = GrowthProgress;
	Plant.PlantVisualSize = PlantVisualSize;
	Plant.CareScore = CareScore;
	Plant.WateringCount = WateringCount;
	Plant.DiseaseState = DiseaseState;
	Plant.Carnivore = CarnivoreState;
	HarvestItemKey = GetCurrentHarvestItemKey();
	if (HarvestItemKey.IsNone()) HarvestItemKey = GetPlantDefinition()->HarvestItemKey;

	const float SoilMoisture = WaterLevel;
	ResetPlantAfterRemoval();
	WaterLevel = SoilMoisture;
	RefreshVisuals();
	ForceNetUpdate();
	return true;
}

int32 ABotanicusPlantPotActor::ResolveDeadPlantSlot(AActor* Interactor) const
{
	return bElementalDead && !PlantKey.IsNone() && !CarnivoreState.bOutside ? 0 : INDEX_NONE;
}

// Read-only preparation: the server validates the equipped tool again in BeginPrimaryUse.
bool ABotanicusPlantPotActor::ResolveHarvestTool(const AActor* Interactor,FName& OutTool,int32& OutSlot) const
{
    OutTool=NAME_None;OutSlot=0;
	if (ResolveDeadPlantSlot(nullptr) == 0 && (!ActivePrimaryUser.IsValid() || ActivePrimaryUser.Get() == Interactor))
	{
		OutTool = TEXT("GardenTrowel");
		return true;
	}
	const auto* D=GetPlantDefinition();
    if(!IsMature() || !CanHarvestCarnivore(0) || bElementalDead || !IsSoilFull() || (ActivePrimaryUser.IsValid() && ActivePrimaryUser.Get()!=Interactor) || !D || D->HarvestItemKey.IsNone() || D->HarvestToolItemKey.IsNone())return false;
    OutTool=D->HarvestToolItemKey;return true;
}

TArray<float> ABotanicusPlantPotActor::GetSoilLevels() const { return {GetSoilLevel()}; }
void ABotanicusPlantPotActor::RestoreSoilLevels(const TArray<float>& Levels)
{
    if (!HasAuthority() || Levels.IsEmpty()) return;
    SoilFillProgress=FMath::Clamp(Levels[0],0.f,1.f); bHasSoil=SoilFillProgress>=1.f;
    RefreshVisuals(); ForceNetUpdate();
}
FVector ABotanicusPlantPotActor::GetSoilSurfaceForSlot(int32 Slot) const
{
    if (const auto* Soil=Cast<ABotanicusPotSoilVisualActor>(SoilShapeVisual->GetChildActor())) return Soil->GetSurfaceCentre();
    const auto Offset=GetConfiguredSoilHorizontalOffset();
    return GetActorTransform().TransformPosition(FVector(Offset.X,Offset.Y,GetConfiguredSoilMaximumHeight()-GetConfiguredSoilVolumeHeight()*(1-GetSoilLevel())));
}
