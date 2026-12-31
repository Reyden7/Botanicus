// Copyright Epic Games, Inc. All Rights Reserved.

#include "Sales/BotanicusSalesDisplayActor.h"
#include "Sales/BotanicusCommercialCarnivore.h"
#include "Visuals/BotanicusJuiceWorldSubsystem.h"
#include "Sales/Checkout/BotanicusCheckoutTypes.h"
#include "Sales/BotanicusSalesShelfActor.h"
#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "NavigationSystem.h"
#include "Sales/Checkout/BotanicusCheckoutSettings.h"
#include "Audio/BotanicusAudioWorldSubsystem.h"
#include "Components/AudioComponent.h"

#include "BotanicusCharacter.h"
#include "BotanicusGameState.h"
#include "BotanicusPlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "Catalog/BotanicusItemCatalogSubsystem.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/TextRenderComponent.h"
#include "Components/WidgetComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/GameStateBase.h"
#include "Growing/BotanicusPlantSubsystem.h"
#include "Deliveroohrooh/BotanicusDeliveryOrderManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "QuickBar/BotanicusQuickBarComponent.h"
#include "Sales/BotanicusSalePotActor.h"
#include "Visitors/BotanicusVisitorCharacter.h"
#include "UObject/ConstructorHelpers.h"
#include "UI/BotanicusSalesDisplayEmptyWidget.h"
#include "UI/BotanicusSalesDisplayOccupiedWidget.h"

namespace
{
FLinearColor SalesDisplayPlantVisualColor(FName ColorTag)
{
	if (ColorTag == TEXT("Pink"))
	{
		return FLinearColor(0.95f, 0.20f, 0.55f);
	}
	if (ColorTag == TEXT("Purple"))
	{
		return FLinearColor(0.48f, 0.20f, 0.78f);
	}
	return FLinearColor(0.08f, 0.48f, 0.12f);
}

FString SalesDisplayPlantQualityLabel(FName QualityTag)
{
	if (QualityTag == TEXT("Exceptional"))
	{
		return TEXT("EXCEPTIONNELLE");
	}
	if (QualityTag == TEXT("Beautiful"))
	{
		return TEXT("BELLE");
	}
	return TEXT("STANDARD");
}

void GetMatureDisplayedPlantShape(
	FName PlantItemKey,
	float& OutStemHeight,
	FVector& OutFoliageShape)
{
	(void)PlantItemKey;
	OutFoliageShape = FVector(1.0f, 1.0f, 0.7f);
	OutStemHeight = 80.0f;
}
}

ABotanicusSalesDisplayActor::ABotanicusSalesDisplayActor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.1f;
	InteractionName =
		NSLOCTEXT("BotanicusSales", "SalesDisplay", "Presentoir de vente");
	InteractionAction =
		NSLOCTEXT("BotanicusSales", "MoveDisplay", "Deplacer");

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeFinder(
		TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereFinder(
		TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderFinder(
		TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (CubeFinder.Succeeded())
	{
		Mesh->SetStaticMesh(CubeFinder.Object);
		Mesh->SetRelativeScale3D(FVector(1.15f, 0.45f, 0.65f));
	}

    ShelfSlotHit=CreateDefaultSubobject<UBoxComponent>(TEXT("Shelf Slot Target"));ShelfSlotHit->SetupAttachment(SceneRoot);
    ShelfSlotHit->SetBoxExtent(FVector(20,20,3));ShelfSlotHit->SetRelativeLocation(FVector(0,0,2));ShelfSlotHit->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    ShelfSlotHit->SetCollisionResponseToAllChannels(ECR_Ignore);ShelfSlotHit->SetCollisionResponseToChannel(ECC_Visibility,ECR_Block);ShelfSlotHit->SetGenerateOverlapEvents(false);ShelfSlotHit->SetCanEverAffectNavigation(false);
	SalePotSlot = CreateDefaultSubobject<USceneComponent>(
		TEXT("SalePotSlot"));
	SalePotSlot->SetupAttachment(SceneRoot);

	DisplayedContentRoot = CreateDefaultSubobject<USceneComponent>(
		TEXT("DisplayedPotAndPlantRoot"));
	DisplayedContentRoot->SetupAttachment(SalePotSlot);

	PlantVisual = CreateDefaultSubobject<UStaticMeshComponent>(
		TEXT("DisplayedPlant"));
	PlantVisual->SetupAttachment(DisplayedContentRoot);
	PlantVisual->SetStaticMesh(
		SphereFinder.Succeeded() ? SphereFinder.Object : nullptr);
	PlantVisual->SetRelativeLocation(FVector(0.0f, 0.0f, 95.0f));
	PlantVisual->SetRelativeScale3D(FVector(0.32f, 0.32f, 0.45f));
	PlantVisual->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	StemVisual = CreateDefaultSubobject<UStaticMeshComponent>(
		TEXT("DisplayedPlantStem"));
	StemVisual->SetupAttachment(DisplayedContentRoot);
	StemVisual->SetStaticMesh(
		CylinderFinder.Succeeded() ? CylinderFinder.Object : nullptr);
	StemVisual->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	PotVisual = CreateDefaultSubobject<UStaticMeshComponent>(
		TEXT("DisplayedSalePot"));
	PotVisual->SetupAttachment(DisplayedContentRoot);
	PotVisual->SetStaticMesh(
		CylinderFinder.Succeeded() ? CylinderFinder.Object : nullptr);
	PotVisual->SetRelativeLocation(FVector(0.0f, 0.0f, 76.0f));
	PotVisual->SetRelativeScale3D(FVector(0.25f, 0.25f, 0.2f));
	PotVisual->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	PotVisual->SetCollisionResponseToAllChannels(ECR_Ignore);
	PotVisual->SetCollisionResponseToChannel(
		ECC_Visibility,
		ECR_Block);

	StatusText = CreateDefaultSubobject<UTextRenderComponent>(
		TEXT("SalesStatus"));
	StatusText->SetupAttachment(SceneRoot);
	StatusText->SetRelativeLocation(FVector(0.0f, 0.0f, 145.0f));
	StatusText->SetHorizontalAlignment(EHTA_Center);
	StatusText->SetVerticalAlignment(EVRTA_TextCenter);
	StatusText->SetWorldSize(16.0f);
	StatusText->SetTextRenderColor(FColor(245, 225, 160));
	StatusText->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	ContextActionText = CreateDefaultSubobject<UTextRenderComponent>(
		TEXT("SalesContextAction"));
	ContextActionText->SetupAttachment(SceneRoot);
	ContextActionText->SetRelativeLocation(FVector(0.0f, 0.0f, 205.0f));
	ContextActionText->SetHorizontalAlignment(EHTA_Center);
	ContextActionText->SetVerticalAlignment(EVRTA_TextCenter);
	ContextActionText->SetWorldSize(18.0f);
	ContextActionText->SetTextRenderColor(FColor(80, 255, 110));
	ContextActionText->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ContextActionText->SetVisibility(false);

	EmptyDisplayWidget = CreateDefaultSubobject<UWidgetComponent>(
		TEXT("EmptySalesDisplayWidget"));
	EmptyDisplayWidget->SetupAttachment(SceneRoot);
	EmptyDisplayWidget->SetWidgetSpace(EWidgetSpace::World);
	EmptyDisplayWidget->SetDrawSize(FVector2D(720.0f, 420.0f));
	EmptyDisplayWidget->SetPivot(FVector2D(0.5f, 0.5f));
	EmptyDisplayWidget->SetRelativeLocation(
		FVector(0.0f, 0.0f, EmptyDisplayWidgetHeight));
	EmptyDisplayWidget->SetRelativeScale3D(FVector(0.18f));
	EmptyDisplayWidget->SetTintColorAndOpacity(
		FLinearColor(
			EmptyDisplayWidgetBrightness,
			EmptyDisplayWidgetBrightness,
			EmptyDisplayWidgetBrightness,
			1.0f));
	EmptyDisplayWidget->SetTwoSided(true);
	EmptyDisplayWidget->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	EmptyDisplayWidget->SetWidgetClass(
		UBotanicusSalesDisplayEmptyWidget::StaticClass());
	EmptyDisplayWidget->SetVisibility(false);

	OccupiedDisplayWidget = CreateDefaultSubobject<UWidgetComponent>(
		TEXT("OccupiedSalesDisplayWidget"));
	OccupiedDisplayWidget->SetupAttachment(SceneRoot);
	OccupiedDisplayWidget->SetWidgetSpace(EWidgetSpace::World);
	OccupiedDisplayWidget->SetDrawSize(FVector2D(620.0f, 220.0f));
	OccupiedDisplayWidget->SetPivot(FVector2D(0.5f, 0.5f));
	OccupiedDisplayWidget->SetRelativeLocation(
		FVector(0.0f, 0.0f, OccupiedDisplayWidgetHeight));
	OccupiedDisplayWidget->SetRelativeScale3D(
		FVector(OccupiedDisplayWidgetScale));
	OccupiedDisplayWidget->SetTintColorAndOpacity(FLinearColor(
		OccupiedDisplayWidgetBrightness, OccupiedDisplayWidgetBrightness,
		OccupiedDisplayWidgetBrightness, 1.0f));
	OccupiedDisplayWidget->SetTwoSided(true);
	OccupiedDisplayWidget->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	OccupiedDisplayWidget->SetWidgetClass(
		UBotanicusSalesDisplayOccupiedWidget::StaticClass());
	OccupiedDisplayWidget->SetVisibility(false);

	RefreshVisuals();
}

void ABotanicusSalesDisplayActor::OnConstruction(
	const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	RefreshSalePotSlotTransform();
	if (EmptyDisplayWidget)
	{
		EmptyDisplayWidget->SetRelativeLocation(
			FVector(0.0f, 0.0f, EmptyDisplayWidgetHeight));
		EmptyDisplayWidget->SetTintColorAndOpacity(
			FLinearColor(
				EmptyDisplayWidgetBrightness,
				EmptyDisplayWidgetBrightness,
				EmptyDisplayWidgetBrightness,
				1.0f));
	}
	if (OccupiedDisplayWidget)
	{
		OccupiedDisplayWidget->SetRelativeLocation(
			FVector(0.0f, 0.0f, OccupiedDisplayWidgetHeight));
		OccupiedDisplayWidget->SetRelativeScale3D(
			FVector(OccupiedDisplayWidgetScale));
		OccupiedDisplayWidget->SetTintColorAndOpacity(FLinearColor(
			OccupiedDisplayWidgetBrightness, OccupiedDisplayWidgetBrightness,
			OccupiedDisplayWidgetBrightness, 1.0f));
	}
	RefreshVisuals();
}

#if WITH_EDITOR
void ABotanicusSalesDisplayActor::PostEditChangeProperty(
	FPropertyChangedEvent& PropertyChangedEvent)
{
	Super::PostEditChangeProperty(PropertyChangedEvent);
	RefreshSalePotSlotTransform();
	RefreshVisuals();
}
#endif

void ABotanicusSalesDisplayActor::BeginPlay()
{
	Super::BeginPlay();
	if (EmptyDisplayWidget)
	{
		if (UClass* WidgetClass = LoadClass<UUserWidget>(nullptr,
			TEXT("/Game/Botanicus/UI/Sales/WBP_SalesDisplayEmpty.WBP_SalesDisplayEmpty_C")))
		{
			EmptyDisplayWidget->SetWidgetClass(WidgetClass);
		}
		EmptyDisplayWidget->InitWidget();
	}
	if (OccupiedDisplayWidget)
	{
		if (UClass* WidgetClass = LoadClass<UUserWidget>(nullptr,
			TEXT("/Game/Botanicus/UI/Sales/WBP_SalesDisplayOccupied.WBP_SalesDisplayOccupied_C")))
		{
			OccupiedDisplayWidget->SetWidgetClass(WidgetClass);
		}
		OccupiedDisplayWidget->InitWidget();
	}
	RefreshVisuals();
}

void ABotanicusSalesDisplayActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const UWorld* World = GetWorld();
	const APlayerController* Controller =
		World ? World->GetFirstPlayerController() : nullptr;
	const APlayerCameraManager* CameraManager =
		Controller ? Controller->PlayerCameraManager : nullptr;
	if (CameraManager)
	{
		const FVector CameraLocation =
			CameraManager->GetCameraLocation();
		if (StatusText)
		{
			StatusText->SetWorldRotation(
				(CameraLocation -
				 StatusText->GetComponentLocation()).Rotation());
		}
		if (ContextActionText)
		{
			ContextActionText->SetWorldRotation(
				(CameraLocation -
				 ContextActionText->GetComponentLocation()).Rotation());
		}
		if (EmptyDisplayWidget)
		{
			EmptyDisplayWidget->SetWorldRotation(
				(CameraLocation -
				 EmptyDisplayWidget->GetComponentLocation()).Rotation());
		}
		if (OccupiedDisplayWidget)
		{
			OccupiedDisplayWidget->SetWorldRotation(
				(CameraLocation - OccupiedDisplayWidget->GetComponentLocation()).Rotation());
		}
	}
	RefreshLocalAction();
    RefreshDepositIndicator();
	if (EmptyDisplayWidget)
	{
		APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
		EmptyDisplayWidget->SetVisibility(
			!IsShelfSlot() && IsEmpty() && Pawn &&
			!ActorHasTag(TEXT("BotanicusPlacementPreview")) &&
			IsLocalPlayerTargetingDisplay(Pawn));
	}
	if (!DisplayedPlantItemKey.IsNone())
	{
		RefreshVisuals();
	}

	if (HasAuthority() &&
		!DisplayedPlantItemKey.IsNone() &&
		!IsValid(SellerController) &&
		World)
	{
		// A pending sale restored from disk resumes with the first active
		// nursery player instead of leaving the display permanently blocked.
		for (TActorIterator<ABotanicusPlayerController> ControllerIt(
				 World);
			 ControllerIt;
			 ++ControllerIt)
		{
			SellerController = *ControllerIt;
			SaleEndServerTime = 0.0f;
			ForceNetUpdate();
			break;
		}
	}

}

void ABotanicusSalesDisplayActor::GetLifetimeReplicatedProps(
	TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    DOREPLIFETIME(ABotanicusSalesDisplayActor,ShelfSlotIndex);
	DOREPLIFETIME(ABotanicusSalesDisplayActor, CommercialCarnivore);
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(
		ABotanicusSalesDisplayActor,
		DisplayedPlantItemKey);
	DOREPLIFETIME(
		ABotanicusSalesDisplayActor,
		DisplayedSoilItemKey);
	DOREPLIFETIME(
		ABotanicusSalesDisplayActor,
		DisplayedPotItemKey);
	DOREPLIFETIME(
		ABotanicusSalesDisplayActor,
		SaleEndServerTime);
	DOREPLIFETIME(
		ABotanicusSalesDisplayActor,
		bVisitorEnRoute);
	DOREPLIFETIME(
		ABotanicusSalesDisplayActor,
		bPlantTakenByVisitor);
}

FBotanicusInteractionPrompt
ABotanicusSalesDisplayActor::GetInteractionPrompt_Implementation(
	AActor* Interactor) const
{
	FBotanicusInteractionPrompt Prompt;
	Prompt.TargetName = InteractionName;
	Prompt.ActionText = DisplayedPlantItemKey.IsNone()
		? NSLOCTEXT(
			"BotanicusSales",
			"NeedsPreparedSalePot",
			"Clic gauche : placer le pot de vente prepare")
		: NSLOCTEXT(
			"BotanicusSales",
			"DisplayOccupied",
			"Presentoir occupe");
	Prompt.bCanInteract = false;
	return Prompt;
}

bool ABotanicusSalesDisplayActor::CanInteract_Implementation(
	AActor* Interactor) const
{
	return false;
}

void ABotanicusSalesDisplayActor::Interact_Implementation(
	AActor* Interactor)
{
	if (HasAuthority())
	{
		SendInteractorMessage(
			Interactor,
			TEXT(
				"E deplace le presentoir. Le clic gauche expose la plante."));
	}
}

void ABotanicusSalesDisplayActor::ConfigureAsLocalPreview(bool bIsValid)
{
	Super::ConfigureAsLocalPreview(bIsValid);
	if (PlantVisual)
	{
		PlantVisual->SetVisibility(false);
	}
	if (PotVisual)
	{
		PotVisual->SetVisibility(false);
	}
	if (StatusText)
	{
		StatusText->SetVisibility(false);
	}
	if (ContextActionText)
	{
		ContextActionText->SetVisibility(false);
	}
	if (EmptyDisplayWidget)
	{
		EmptyDisplayWidget->SetVisibility(false);
	}
}

void ABotanicusSalesDisplayActor::TryPlaceSelectedPlant(
	AActor* Interactor)
{
	if (!HasAuthority())
	{
		return;
	}
	SendInteractorMessage(
		Interactor,
		TEXT(
			"Preparez la plante dans un pot de vente, puis maintenez E pour poser ce pot sur le presentoir."));
}

namespace
{
TAutoConsoleVariable<int32> CVarSalesDepositDebug(TEXT("botanicus.SalesDeposit.Debug"), 0,
    TEXT("Log sale-pot transfer attempts and final associations (0=off, 1=on)."));
}

bool ABotanicusSalesDisplayActor::IsDurableSaleDestination() const
{
    if (IsActorBeingDestroyed() || !GetIsReplicated() ||
        ActorHasTag(TEXT("BotanicusPlacementPreview")) ||
        ActorHasTag(TEXT("BotanicusEquippedPreview"))) return false;
    if (ShelfSlotIndex != INDEX_NONE)
    {
        const auto* Shelf = GetSalesShelf();
        return IsValid(Shelf) && !Shelf->IsActorBeingDestroyed() && Shelf->GetIsReplicated() &&
            !Shelf->ActorHasTag(TEXT("BotanicusPlacementPreview")) &&
            !Shelf->ActorHasTag(TEXT("BotanicusEquippedPreview")) && Shelf->GetSlot(ShelfSlotIndex) == this;
    }
    return !IsShelfSlot();
}

void ABotanicusSalesDisplayActor::TraceDeposit(const ABotanicusPlayerController* Seller,
    const ABotanicusSalesDisplayActor* Destination, FGuid PotId, FName PlantKey,
    const TCHAR* Phase, const TCHAR* Result)
{
    if (!CVarSalesDepositDebug.GetValueOnGameThread()) return;
    int32 InventoryCopies = 0;
    if (Seller) if (auto* Character = Cast<ABotanicusCharacter>(Seller->GetPawn()))
        for (const auto& Slot : Character->GetQuickBarComponent()->GetSlots())
            if (!Slot.IsEmpty() && Slot.InstanceId == PotId) InventoryCopies += Slot.Quantity;
    UE_LOG(LogTemp, Display, TEXT("SaleDeposit player=%s pot=%s plant=%s destination=%s slot=%d phase=%s result=%s inventoryCopies=%d destinationPot=%s destinationPlant=%s lot=%s"),
        *GetNameSafe(Seller), *PotId.ToString(), *PlantKey.ToString(), *GetNameSafe(Destination),
        Destination ? Destination->ShelfSlotIndex : INDEX_NONE, Phase, Result, InventoryCopies,
        Destination ? *Destination->DisplayedPotInstanceId.ToString() : TEXT("None"),
        Destination ? *Destination->DisplayedPlantItemKey.ToString() : TEXT("None"),
        Destination ? *Destination->SaleLotId.ToString() : TEXT("None"));
}

bool ABotanicusSalesDisplayActor::AssignSalePotState(FName SoilKey, FName PlantKey,
    ABotanicusPlayerController* Seller, FName PotKey, FGuid InstanceId, const FBotanicusCarnivoreState& InCarnivore)
{
    if (!HasAuthority() || !IsDurableSaleDestination() || !IsEmpty() || !IsValid(Seller) ||
        Seller->GetWorld() != GetWorld() || (PotKey != TEXT("SalePot") && PotKey != TEXT("SalePotSquare"))) return false;
    const auto* Catalog = GetGameInstance()->GetSubsystem<UBotanicusItemCatalogSubsystem>();
    const auto* Plant = Catalog ? Catalog->FindItem(PlantKey) : nullptr;
    const auto* Soil = Catalog ? Catalog->FindItem(SoilKey) : nullptr;
    if (!Plant || !Plant->bWholePlant || !Soil || !Soil->bSaleSoil || !Catalog->FindItem(PotKey)) return false;
    const auto* Plants = GetGameInstance()->GetSubsystem<UBotanicusPlantSubsystem>();
    const auto* Species = Plants ? Plants->FindPlantByHarvestItem(PlantKey) : nullptr;
    if (Species && Species->CompatibleSaleSoilItemKey != SoilKey) return false;
	if (Species && Species->bIsCarnivorous && (!InCarnivore.IsSet() || InCarnivore.bOutside || !InCarnivore.PlantId.IsValid()))
		return false;
    // A stable inventory instance must never be registered in two commercial slots.
    if (InstanceId.IsValid()) for (TActorIterator<ABotanicusSalesDisplayActor> It(GetWorld()); It; ++It)
        if (*It != this && !It->IsEmpty() && It->DisplayedPotInstanceId == InstanceId) return false;
    SaleLotId = FGuid::NewGuid();
    DisplayedPotInstanceId = InstanceId.IsValid() ? InstanceId : FGuid::NewGuid();
    DisplayedPlantItemKey = PlantKey; DisplayedSoilItemKey = SoilKey; DisplayedPotItemKey = PotKey;
	StoredCarnivore = InCarnivore;
    SellerController = Seller; SaleEndServerTime = 0.f; bVisitorEnRoute = false; bPlantTakenByVisitor = false;
    return true;
}

void ABotanicusSalesDisplayActor::RollbackSalePotDeposit()
{
    DisplayedPlantItemKey = NAME_None; DisplayedSoilItemKey = NAME_None; DisplayedPotItemKey = TEXT("SalePot");
    DisplayedPotInstanceId.Invalidate(); SaleLotId.Invalidate(); SellerController = nullptr;
	StoredCarnivore = {};
}

void ABotanicusSalesDisplayActor::FinishSalePotDeposit(ABotanicusPlayerController* Seller, bool bSuppressListed)
{
    RefreshVisuals(); ForceNetUpdate();
    if (!bSuppressListed) UBotanicusAudioWorldSubsystem::Emit(this, TEXT("Listed"), GetActorLocation());
    Seller->ClientMessage(TEXT("Pot installé : un visiteur va venir voir cette plante."));
}

bool ABotanicusSalesDisplayActor::TryDepositQuickBarSalePot(UBotanicusQuickBarComponent* QuickBar,
    int32 SlotIndex, FGuid ExpectedInstanceId, ABotanicusPlayerController* Seller, bool bSuppressListed)
{
    const auto Slot = QuickBar ? QuickBar->GetSlot(SlotIndex) : FBotanicusQuickBarSlot();
    const FName Plant = Slot.CarriedState.SalePlantItemKey;
    TraceDeposit(Seller, this, ExpectedInstanceId, Plant, TEXT("validate"), TEXT("attempt"));
    if (bSalePotTransferInProgress || !IsValid(Seller) || !QuickBar ||
        QuickBar->GetOwner() != Seller->GetPawn() || !ExpectedInstanceId.IsValid() ||
        Slot.IsEmpty() || Slot.Quantity != 1 || Slot.InstanceId != ExpectedInstanceId ||
        QuickBar->GetSelectedSlotIndex() != SlotIndex || !Slot.CarriedState.bHasSalePotState)
    { TraceDeposit(Seller, this, ExpectedInstanceId, Plant, TEXT("reject"), TEXT("source_changed_or_busy")); return false; }
    TGuardValue<bool> Reservation(bSalePotTransferInProgress, true);
    if (!AssignSalePotState(Slot.CarriedState.SaleSoilItemKey, Plant, Seller, Slot.ItemKey, Slot.InstanceId, Slot.CarriedState.SaleCarnivore))
    { TraceDeposit(Seller, this, ExpectedInstanceId, Plant, TEXT("reject"), TEXT("invalid_or_occupied_destination")); return false; }
    // No callbacks, sound or cosmetic event before the association and exact source are verified.
    TraceDeposit(Seller, this, ExpectedInstanceId, Plant, TEXT("transfer"), TEXT("destination_registered"));
    if (!(QuickBar->GetSlot(SlotIndex) == Slot) || !QuickBar->RemoveQuantity(SlotIndex, 1))
    {
        RollbackSalePotDeposit();
        TraceDeposit(Seller, this, ExpectedInstanceId, Plant, TEXT("rollback"), TEXT("source_not_consumed")); return false;
    }
    FinishSalePotDeposit(Seller, bSuppressListed);
    TraceDeposit(Seller, this, ExpectedInstanceId, Plant, TEXT("commit"), TEXT("inventory_to_slot")); return true;
}

bool ABotanicusSalesDisplayActor::TryMountSalePot(ABotanicusSalePotActor* SalePot,
    ABotanicusPlayerController* Seller, bool bSuppressListed)
{
    if (bSalePotTransferInProgress || !IsValid(SalePot) || SalePot->IsActorBeingDestroyed() ||
        !SalePot->GetIsReplicated() || SalePot->GetWorld() != GetWorld() || SalePot->GetQuantity() != 1 ||
        SalePot->ActorHasTag(TEXT("BotanicusPlacementPreview")) || SalePot->ActorHasTag(TEXT("BotanicusEquippedPreview")) ||
        SalePot->ActorHasTag(ABotanicusDeliveryOrderManager::ShipmentLockedTag)) return false;
    TGuardValue<bool> Reservation(bSalePotTransferInProgress, true);
    if (!AssignSalePotState(SalePot->GetSoilItemKey(), SalePot->GetPlantItemKey(), Seller, SalePot->GetItemKey(), FGuid(), SalePot->GetSaleCarnivoreState())) return false;
    const FGuid Id = DisplayedPotInstanceId; const FName Plant = DisplayedPlantItemKey;
    TraceDeposit(Seller, this, Id, Plant, TEXT("transfer"), TEXT("world_pot_registered"));
    if (!SalePot->Destroy())
    { RollbackSalePotDeposit(); TraceDeposit(Seller, this, Id, Plant, TEXT("rollback"), TEXT("source_destroy_refused")); return false; }
    FinishSalePotDeposit(Seller, bSuppressListed);
    TraceDeposit(Seller, this, Id, Plant, TEXT("commit"), TEXT("world_to_slot")); return true;
}

bool ABotanicusSalesDisplayActor::TryMountSalePotState(FName SoilItemKey, FName PlantItemKey,
    ABotanicusPlayerController* Seller, FName SalePotItemKey, FGuid InstanceId, bool bSuppressListed)
{
    if (bSalePotTransferInProgress) return false;
    TGuardValue<bool> Reservation(bSalePotTransferInProgress, true);
    if (!AssignSalePotState(SoilItemKey, PlantItemKey, Seller, SalePotItemKey, InstanceId)) return false;
    FinishSalePotDeposit(Seller, bSuppressListed); return true;
}

bool ABotanicusSalesDisplayActor::TransferVisitorPayment(ABotanicusVisitorCharacter* Visitor,FBotanicusCheckoutReceipt& Out)
{
    if(!HasAuthority() || !IsValid(Visitor) || Visitor!=ActiveVisitor || !bPlantTakenByVisitor || DisplayedPlantItemKey.IsNone() || DisplayedPlantItemKey!=Visitor->GetCarriedCheckoutPlantKey()) return false;
    const auto* D=GetDisplayedPlantDefinition();const auto* GS=GetWorld()->GetGameState<ABotanicusGameState>();
    const int32 Amount=D ? (GS ? GS->GetTrendAdjustedSalePrice(*D) : FMath::Max(0,D->SalePrice)) : 0;
    if(Amount<=0) return false;if(!SaleLotId.IsValid()) SaleLotId=FGuid::NewGuid();
    Out.Amount=Amount;Out.PlantItemKey=DisplayedPlantItemKey;Out.PlantInstanceId=SaleLotId;Out.CustomerId=Visitor->GetCheckoutCustomerId();
    DisplayedPlantItemKey=NAME_None;DisplayedSoilItemKey=NAME_None;DisplayedPotItemKey=TEXT("SalePot");SaleEndServerTime=0;
    bVisitorEnRoute=false;bPlantTakenByVisitor=false;SellerController=nullptr;ActiveVisitor=nullptr;RefreshVisuals();ForceNetUpdate();return true;
}

bool ABotanicusSalesDisplayActor::CompleteVisitorPurchase(
	ABotanicusVisitorCharacter* Visitor)
{
	if (!HasAuthority() ||
		Visitor != ActiveVisitor ||
		DisplayedPlantItemKey.IsNone() ||
		!bPlantTakenByVisitor ||
		!IsValid(SellerController))
	{
		return false;
	}

	const FBotanicusItemDefinition* Definition =
		GetDisplayedPlantDefinition();
	const FName SoldPlant = DisplayedPlantItemKey;
	const ABotanicusGameState* BotanicusGameState =
		GetWorld()
			? GetWorld()->GetGameState<ABotanicusGameState>()
			: nullptr;
	const int32 SalePrice =
		Definition
			? BotanicusGameState
				? BotanicusGameState->GetTrendAdjustedSalePrice(
					*Definition)
				: FMath::Max(0, Definition->SalePrice)
			: 0;
	SellerController->CreditPlantSale(SoldPlant, SalePrice);
	DisplayedPlantItemKey = NAME_None;
	DisplayedSoilItemKey = NAME_None;
	DisplayedPotItemKey = TEXT("SalePot");
	SaleEndServerTime = 0.0f;
	bVisitorEnRoute = false;
	bPlantTakenByVisitor = false;
	SellerController = nullptr;
	RefreshVisuals();
	ForceNetUpdate();
	Visitor->BeginDeparture(true);
	return true;
}

FBotanicusCarnivoreState ABotanicusSalesDisplayActor::GetSaleCarnivoreState() const
{
	return IsValid(CommercialCarnivore) ? CommercialCarnivore->GetSavedCarnivoreState() : StoredCarnivore;
}

bool ABotanicusSalesDisplayActor::IsPlantAvailableToBuy() const
{
	if (DisplayedPlantItemKey.IsNone())
		return false;
	const auto* Item = GetDisplayedPlantDefinition();
	return Item && (Item->PlantTypeTag != TEXT("Carnivore") ||
		(IsValid(CommercialCarnivore) && GetSaleCarnivoreState().IsCalmAndRooted(GetWorld()->GetTimeSeconds())));
}

void ABotanicusSalesDisplayActor::EndPlay(EEndPlayReason::Type Reason)
{
	ABotanicusCommercialCarnivore::Remove(CommercialCarnivore);
	Super::EndPlay(Reason);
}

bool ABotanicusSalesDisplayActor::TryReserveForVisitor(
	ABotanicusVisitorCharacter* Visitor)
{
	if (HasAuthority() && !IsValid(SellerController) && (IsShelfSlot() || GetSaleCarnivoreState().IsSet()))
		SellerController = Cast<ABotanicusPlayerController>(GetWorld()->GetFirstPlayerController());

	if (!HasAuthority() ||
		!IsValid(Visitor) ||
		!IsPlantAvailableToBuy() ||
		bPlantTakenByVisitor ||
		!IsValid(SellerController) ||
		IsValid(ActiveVisitor))
	{
		return false;
	}

	ActiveVisitor = Visitor;
	bVisitorEnRoute = true;
	RefreshVisuals();
	ForceNetUpdate();
	return true;
}

bool ABotanicusSalesDisplayActor::IsAvailableForVisitorBrowsing(
	const ABotanicusVisitorCharacter* Visitor) const
{
	return IsPlantAvailableToBuy() && !bPlantTakenByVisitor &&
		(!IsValid(ActiveVisitor.Get()) ||
			ActiveVisitor.Get() == Visitor);
}

bool ABotanicusSalesDisplayActor::TakeReservedPlantForVisitor(
	ABotanicusVisitorCharacter* Visitor)
{
	if (!HasAuthority() ||
		Visitor != ActiveVisitor ||
		!IsPlantAvailableToBuy() ||
		bPlantTakenByVisitor)
	{
		return false;
	}
	bPlantTakenByVisitor = true;
	RefreshVisuals();
	ForceNetUpdate();
	return true;
}

void ABotanicusSalesDisplayActor::NotifyVisitorEnded(
	ABotanicusVisitorCharacter* Visitor)
{
	if (!HasAuthority() || Visitor != ActiveVisitor)
	{
		return;
	}
	ActiveVisitor = nullptr;
	bVisitorEnRoute = false;
	bPlantTakenByVisitor = false;
	RefreshVisuals();
	ForceNetUpdate();
}

FTransform ABotanicusSalesDisplayActor::
	GetSalePotPlacementTransform() const
{
	if (SalePotSlot)
	{
		return SalePotSlot->GetComponentTransform();
	}
	const FVector SlotOffset = GetConfiguredDisplayedContentOffset();
	return FTransform(
		GetActorRotation(),
		GetActorTransform().TransformPosition(
			FVector(
				SlotOffset.X,
				SlotOffset.Y,
				GetDisplaySurfaceHeight() +
					SlotOffset.Z)));
}

FVector ABotanicusSalesDisplayActor::
	GetConfiguredDisplayedContentOffset() const
{
	return FVector(
		SalePotSlotPosition.X,
		SalePotSlotPosition.Y,
		SalePotSlotHeight);
}

float ABotanicusSalesDisplayActor::GetDisplaySurfaceHeight() const
{
    if(IsShelfSlot())return 0.f;
	if (Mesh && Mesh->GetStaticMesh())
	{
		const FBoxSphereBounds FurnitureBounds =
			Mesh->CalcBounds(Mesh->GetRelativeTransform());
		return FurnitureBounds.Origin.Z +
			FurnitureBounds.BoxExtent.Z + DisplayedPotSurfaceOffset;
	}
	return 32.5f + DisplayedPotSurfaceOffset;
}

void ABotanicusSalesDisplayActor::RefreshSalePotSlotTransform()
{
	const FVector SlotOffset = GetConfiguredDisplayedContentOffset();
	if (SalePotSlot)
	{
		SalePotSlot->SetRelativeLocation(FVector(
			SlotOffset.X,
			SlotOffset.Y,
			GetDisplaySurfaceHeight() + SlotOffset.Z));
	}
	if (DisplayedContentRoot)
	{
		if (SalePotSlot &&
			DisplayedContentRoot->GetAttachParent() != SalePotSlot)
		{
			DisplayedContentRoot->AttachToComponent(
				SalePotSlot,
				FAttachmentTransformRules::SnapToTargetNotIncludingScale);
		}
		DisplayedContentRoot->SetRelativeLocation(FVector::ZeroVector);
	}
}

bool ABotanicusSalesDisplayActor::
	CanRetrieveDisplayedSalePot() const
{
	return !DisplayedPlantItemKey.IsNone() &&
		!bPlantTakenByVisitor && !GetSaleCarnivoreState().bOutside;
}

bool ABotanicusSalesDisplayActor::
	IsDisplayedSalePotTargeted(const AActor* Interactor) const
{
	const APawn* Pawn = Cast<APawn>(Interactor);
	const APlayerController* Controller =
		Pawn ? Cast<APlayerController>(Pawn->GetController()) : nullptr;
	UWorld* World = GetWorld();
	if (!Pawn || !Controller || !World || !PotVisual ||
		!CanRetrieveDisplayedSalePot() ||
		FVector::DistSquared2D(
			Pawn->GetActorLocation(),
			PotVisual->GetComponentLocation()) > FMath::Square(230.0f))
	{
		return false;
	}

	FVector ViewLocation;
	FRotator ViewRotation;
	Controller->GetPlayerViewPoint(ViewLocation, ViewRotation);
	const FVector ToPot =
		PotVisual->Bounds.Origin - ViewLocation;
	const float Distance = ToPot.Size();
	if (Distance <= KINDA_SMALL_NUMBER ||
		FVector::DotProduct(
			ViewRotation.Vector(),
			ToPot / Distance) <
			FMath::Cos(FMath::DegreesToRadians(22.0f)))
	{
		return false;
	}

	FCollisionQueryParams QueryParams(
		SCENE_QUERY_STAT(BotanicusDisplayedSalePotTarget),
		false,
		Pawn);
	FHitResult Hit;
	return World->LineTraceSingleByChannel(
			Hit,
			ViewLocation,
			ViewLocation + ViewRotation.Vector() * 430.0f,
			ECC_Visibility,
			QueryParams) &&
		Hit.GetActor() == this &&
		Hit.GetComponent() == PotVisual;
}

bool ABotanicusSalesDisplayActor::TryRetrieveDisplayedSalePot(
	AActor* Interactor)
{
	if (!HasAuthority() || bSalePotTransferInProgress || !IsDurableSaleDestination() ||
		!CanRetrieveDisplayedSalePot() ||
		!IsDisplayedSalePotTargeted(Interactor))
	{
		return false;
	}

	ABotanicusCharacter* Character =
		Cast<ABotanicusCharacter>(Interactor);
	UBotanicusQuickBarComponent* QuickBar =
		Character ? Character->GetQuickBarComponent() : nullptr;
	if (!QuickBar)
	{
		return false;
	}

	TGuardValue<bool> Reservation(bSalePotTransferInProgress, true);
	FBotanicusCarriedItemState State;
	State.bHasSalePotState = true;
	State.SaleSoilItemKey = DisplayedSoilItemKey.IsNone()
		? FName(TEXT("PottingSoil"))
		: DisplayedSoilItemKey;
	State.SalePlantItemKey = DisplayedPlantItemKey;
	State.SaleCarnivore = GetSaleCarnivoreState().ForTransport(FBotanicusCarnivoreState::ReadTransportMinute(GetWorld()));
    const auto PickupVisual=UBotanicusJuiceWorldSubsystem::CapturePickupVisual(this,true);
    const FName PickupKey=DisplayedPotItemKey;
	int32 AddedSlotIndex = INDEX_NONE;
	if (!QuickBar->AddUniqueItem(
			DisplayedPotItemKey.IsNone()
				? FName(TEXT("SalePot"))
				: DisplayedPotItemKey,
			State,
			AddedSlotIndex,DisplayedPotInstanceId))
	{
		SendInteractorMessage(
			Interactor,
			TEXT("Hotbar pleine : liberez un emplacement pour reprendre le pot."));
		return false;
	}
	if (ABotanicusVisitorCharacter* ReservedVisitor =
			ActiveVisitor.Get())
	{
		// The pot is still physically on the display, so the owner may take
		// it back.  Release the visitor cleanly before clearing the display.
		ReservedVisitor->BeginDeparture(false);
	}

	UBotanicusAudioWorldSubsystem::ConfirmPickup(Character, this);
    UBotanicusJuiceWorldSubsystem::PickupSucceeded(GetWorld(),Character,PickupKey,PickupVisual);
	DisplayedPlantItemKey = NAME_None;
	DisplayedSoilItemKey = NAME_None;
	DisplayedPotItemKey = TEXT("SalePot");
	SellerController = nullptr;
	SaleEndServerTime = 0.0f;
	bVisitorEnRoute = false;
	bPlantTakenByVisitor = false;
	QuickBar->SelectSlotAuthoritative(AddedSlotIndex);
	RefreshVisuals();
	ForceNetUpdate();
	SendInteractorMessage(
		Interactor,
		TEXT("Pot de vente repris et place dans la hotbar."));
	return true;
}

void ABotanicusSalesDisplayActor::RestoreDisplayedPlant(
	FName InDisplayedPlantItemKey,
	FName InDisplayedSoilItemKey,
	FName InDisplayedPotItemKey, const FBotanicusCarnivoreState& InCarnivore)
{
	if (!HasAuthority())
	{
		return;
	}
	ABotanicusCommercialCarnivore::Remove(CommercialCarnivore);
	DisplayedPlantItemKey = InDisplayedPlantItemKey;
	StoredCarnivore = InCarnivore;
	DisplayedSoilItemKey = DisplayedPlantItemKey.IsNone()
		? NAME_None
		: InDisplayedSoilItemKey.IsNone()
			? FName(TEXT("PottingSoil"))
			: InDisplayedSoilItemKey;
	DisplayedPotItemKey = InDisplayedPotItemKey.IsNone()
		? FName(TEXT("SalePot"))
		: InDisplayedPotItemKey;
	SaleEndServerTime = 0.0f;
	bVisitorEnRoute = false;
	bPlantTakenByVisitor = false;
	SellerController = nullptr;
	RefreshVisuals();
	ForceNetUpdate();
}

FName ABotanicusSalesDisplayActor::GetSelectedItemKey(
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

const FBotanicusItemDefinition*
ABotanicusSalesDisplayActor::GetSelectedPlantDefinition(
	AActor* Interactor) const
{
	const FName SelectedItemKey = GetSelectedItemKey(Interactor);
	const UGameInstance* GameInstance = GetGameInstance();
	const UBotanicusItemCatalogSubsystem* Catalog =
		GameInstance
			? GameInstance->GetSubsystem<
				UBotanicusItemCatalogSubsystem>()
			: nullptr;
	const FBotanicusItemDefinition* Definition =
		Catalog ? Catalog->FindItem(SelectedItemKey) : nullptr;
	return Definition && Definition->bWholePlant
		? Definition
		: nullptr;
}

const FBotanicusItemDefinition*
ABotanicusSalesDisplayActor::GetDisplayedPlantDefinition() const
{
	const UGameInstance* GameInstance = GetGameInstance();
	const UBotanicusItemCatalogSubsystem* Catalog =
		GameInstance
			? GameInstance->GetSubsystem<
				UBotanicusItemCatalogSubsystem>()
			: nullptr;
	return Catalog
		? Catalog->FindItem(DisplayedPlantItemKey)
		: nullptr;
}

bool ABotanicusSalesDisplayActor::IsLocalPlayerTargetingDisplay(
	AActor* Interactor) const
{
	const APawn* Pawn = Cast<APawn>(Interactor);
	const APlayerController* Controller =
		Pawn ? Cast<APlayerController>(Pawn->GetController()) : nullptr;
	UWorld* World = GetWorld();
	if (!Pawn || !Controller || !World)
	{
		return false;
	}

	FVector ViewLocation;
	FRotator ViewRotation;
	Controller->GetPlayerViewPoint(ViewLocation, ViewRotation);
	FVector TargetOrigin;
	FVector TargetExtent;
	GetActorBounds(true, TargetOrigin, TargetExtent);
	const FVector ToTarget = TargetOrigin - ViewLocation;
	const float Distance = ToTarget.Size();
	if (Distance <= KINDA_SMALL_NUMBER ||
		Distance > 450.0f ||
		FVector::DotProduct(
			ViewRotation.Vector(),
			ToTarget / Distance) <
			FMath::Cos(FMath::DegreesToRadians(22.0f)))
	{
		return false;
	}

	FCollisionQueryParams QueryParams(
		SCENE_QUERY_STAT(BotanicusSalesDisplayLook),
		false);
	QueryParams.AddIgnoredActor(Pawn);
	FHitResult Hit;
	return World->LineTraceSingleByChannel(
			Hit,
			ViewLocation,
			TargetOrigin,
			ECC_Visibility,
			QueryParams) &&
		Hit.GetActor() == this;
}

void ABotanicusSalesDisplayActor::RefreshVisuals()
{
	RefreshSalePotSlotTransform();
	const FBotanicusItemDefinition* Definition =
		GetDisplayedPlantDefinition();
	const bool bHasPlant =
		!DisplayedPlantItemKey.IsNone() && Definition;
	const UGameInstance* PlantGameInstance = GetGameInstance();
	const UBotanicusPlantSubsystem* Plants =
		PlantGameInstance
			? PlantGameInstance->GetSubsystem<UBotanicusPlantSubsystem>()
			: nullptr;
	const FBotanicusPlantDefinition* PlantDefinition =
		Plants
			? Plants->FindPlantByHarvestItem(DisplayedPlantItemKey)
			: nullptr;
	const bool bCarnivore = PlantDefinition && PlantDefinition->bIsCarnivorous;
	UStaticMesh* MaturePlantMesh =
		PlantDefinition && !PlantDefinition->MatureGrowthMesh.IsNull()
			? PlantDefinition->MatureGrowthMesh.LoadSynchronous()
			: nullptr;
	float MaturePlantUniformScale = 1.0f;
	FVector MaturePlantHorizontalOffset = FVector::ZeroVector;
	float MaturePlantHeight = 0.0f;
	if (PlantVisual)
	{
		PlantVisual->SetVisibility(
			bHasPlant && !bPlantTakenByVisitor && !bCarnivore);
		float StemHeight = 80.0f;
		FVector FoliageShape;
		GetMatureDisplayedPlantShape(
			DisplayedPlantItemKey, StemHeight, FoliageShape);
		if (MaturePlantMesh)
		{
			if (PlantVisual->GetStaticMesh() != MaturePlantMesh)
			{
				PlantVisual->SetStaticMesh(MaturePlantMesh);
				PlantVisual->EmptyOverrideMaterials();
				PlantMaterial = nullptr;
			}
			const FBox MeshBounds = MaturePlantMesh->GetBoundingBox();
			MaturePlantHeight = FMath::Max(
				0.1f, PlantDefinition->MatureGrowthVisualHeight) *
				DisplayedPlantHeightMultiplier;
			MaturePlantUniformScale = MaturePlantHeight /
				FMath::Max(0.01f, MeshBounds.GetSize().Z);
			MaturePlantHorizontalOffset = UBotanicusPlantSubsystem::GetGrowthMeshOriginOffset(
				*this, *MaturePlantMesh, FVector(MaturePlantUniformScale));
			PlantVisual->SetRelativeScale3D(
				FVector(MaturePlantUniformScale));
		}
		else
		{
			if (UStaticMesh* FallbackMesh = LoadObject<UStaticMesh>(
				nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")))
			{
				if (PlantVisual->GetStaticMesh() != FallbackMesh)
				{
					PlantVisual->SetStaticMesh(FallbackMesh);
					PlantVisual->EmptyOverrideMaterials();
					PlantMaterial = nullptr;
				}
			}
			const FVector PlantScale = FoliageShape * 0.32f;
			PlantVisual->SetRelativeScale3D(PlantScale);
			if (Definition)
			{
				if (!PlantMaterial)
				{
					PlantMaterial =
						PlantVisual->CreateAndSetMaterialInstanceDynamic(0);
				}
				if (PlantMaterial)
				{
					PlantMaterial->SetVectorParameterValue(
						TEXT("Color"),
						SalesDisplayPlantVisualColor(
							Definition->PlantColorTag));
				}
			}
		}
	}
	float DisplayedPlantBaseHeight = 86.0f;
	FVector2D DisplayedPotCentre = FVector2D::ZeroVector;
	if (PotVisual)
	{
		const UGameInstance* GameInstance = GetGameInstance();
		const UBotanicusItemCatalogSubsystem* Catalog =
			GameInstance
				? GameInstance->GetSubsystem<
					UBotanicusItemCatalogSubsystem>()
				: nullptr;
		const FBotanicusItemDefinition* PotDefinition =
			Catalog ? Catalog->FindItem(DisplayedPotItemKey) : nullptr;
		UStaticMesh* DisplayedPotMesh = nullptr;
		FVector DisplayedPotScale = FVector::OneVector;
		FRotator DisplayedPotRotation = FRotator::ZeroRotator;
		const UStaticMeshComponent* AuthoredPotComponent = nullptr;
		if (PotDefinition)
		{
			if (UClass* PotActorClass =
					PotDefinition->WorldActorClass.LoadSynchronous())
			{
				if (const ABotanicusInteractableActor* PotDefaults =
						Cast<ABotanicusInteractableActor>(
							PotActorClass->GetDefaultObject()))
				{
					AuthoredPotComponent = PotDefaults->Mesh;
				}
			}
			if (AuthoredPotComponent &&
				AuthoredPotComponent->GetStaticMesh())
			{
				DisplayedPotMesh = AuthoredPotComponent->GetStaticMesh();
				DisplayedPotScale =
					AuthoredPotComponent->GetRelativeScale3D();
				DisplayedPotRotation =
					AuthoredPotComponent->GetRelativeRotation();
			}
			else
			{
				DisplayedPotMesh =
					PotDefinition->WorldMesh.LoadSynchronous();
				DisplayedPotScale = PotDefinition->WorldScale;
			}
		}
		if (DisplayedPotMesh)
		{
			PotVisual->SetStaticMesh(DisplayedPotMesh);
			PotVisual->SetRelativeRotation(DisplayedPotRotation);
			PotVisual->SetRelativeScale3D(DisplayedPotScale);
			PotVisual->EmptyOverrideMaterials();
			if (AuthoredPotComponent)
			{
				for (int32 MaterialIndex = 0;
					 MaterialIndex < AuthoredPotComponent->GetNumMaterials();
					 ++MaterialIndex)
				{
					PotVisual->SetMaterial(
						MaterialIndex,
						AuthoredPotComponent->GetMaterial(MaterialIndex));
				}
			}

			const FBox AuthoredBounds =
				DisplayedPotMesh->GetBoundingBox().TransformBy(FTransform(
					DisplayedPotRotation,
					FVector::ZeroVector,
					DisplayedPotScale));
			PotVisual->SetRelativeLocation(FVector(
				0.0f,
				0.0f,
				-AuthoredBounds.Min.Z));
			DisplayedPotCentre = FVector2D(AuthoredBounds.GetCenter());
			DisplayedPlantBaseHeight =
				AuthoredBounds.GetSize().Z * 0.82f;
		}
		else if (UStaticMesh* DefaultPotMesh = LoadObject<UStaticMesh>(
			nullptr,
			TEXT("/Engine/BasicShapes/Cylinder.Cylinder")))
		{
			PotVisual->SetStaticMesh(DefaultPotMesh);
			PotVisual->SetRelativeLocation(FVector(
				0.0f,
				0.0f,
				10.0f));
			PotVisual->SetRelativeScale3D(FVector(0.25f, 0.25f, 0.2f));
			DisplayedPlantBaseHeight = 17.0f;
		}
		PotVisual->SetVisibility(
			bHasPlant && !bPlantTakenByVisitor);
	}
	float StemHeight = 80.0f;
	FVector FoliageShape;
	GetMatureDisplayedPlantShape(
		DisplayedPlantItemKey, StemHeight, FoliageShape);
	StemHeight *= DisplayedPlantHeightMultiplier;
	if (StemVisual)
	{
		StemVisual->SetVisibility(
			bHasPlant && !bPlantTakenByVisitor && !bCarnivore &&
			MaturePlantMesh == nullptr);
		StemVisual->SetRelativeLocation(FVector(
			DisplayedPotCentre.X,
			DisplayedPotCentre.Y,
			DisplayedPlantBaseHeight + StemHeight * 0.5f));
		StemVisual->SetRelativeScale3D(FVector(
			0.035f, 0.035f, StemHeight / 100.0f));
	}
	if (PlantVisual)
	{
		PlantVisual->SetRelativeLocation(
			FVector(DisplayedPotCentre.X, DisplayedPotCentre.Y, DisplayedPlantBaseHeight) +
			(MaturePlantMesh ? MaturePlantHorizontalOffset : FVector(0.0f, 0.0f, StemHeight)));
	}
	ABotanicusCommercialCarnivore::Sync(*this, CommercialCarnivore, PlantDefinition, StoredCarnivore,
		GetSalePotPlacementTransform().TransformPosition(FVector(DisplayedPotCentre.X, DisplayedPotCentre.Y, DisplayedPlantBaseHeight)), bPlantTakenByVisitor);
	PlantAmbienceVoice = UBotanicusAudioWorldSubsystem::RefreshPlantAmbience(*this, PlantVisual,
		bHasPlant && !bPlantTakenByVisitor && !bCarnivore ? PlantDefinition : nullptr, PlantAmbienceVoice);
	UBotanicusJuiceWorldSubsystem::SetShadowPlant(PlantVisual,
		bHasPlant && !bPlantTakenByVisitor && PlantDefinition && PlantDefinition->Element == EBotanicusPlantElement::Shadow);
	UBotanicusJuiceWorldSubsystem::SetFirePlant(PlantVisual,
		bHasPlant && !bPlantTakenByVisitor && PlantDefinition && PlantDefinition->Element == EBotanicusPlantElement::Fire);
	UBotanicusJuiceWorldSubsystem::SetWaterPlant(PlantVisual,
		bHasPlant && !bPlantTakenByVisitor && PlantDefinition && PlantDefinition->Element == EBotanicusPlantElement::Water
			? PlantDefinition->PlantKey : NAME_None);
	UBotanicusJuiceWorldSubsystem::SetNormalPlant(PlantVisual,
		bHasPlant && !bPlantTakenByVisitor && PlantDefinition && !bCarnivore &&
			PlantDefinition->Element == EBotanicusPlantElement::Normal ? PlantDefinition->PlantKey : NAME_None,
		1.0f);
	const bool bIcePlant = PotVisual && bHasPlant && !bPlantTakenByVisitor && PlantDefinition &&
		PlantDefinition->Element == EBotanicusPlantElement::Ice;
	UBotanicusJuiceWorldSubsystem::SetIcePlant(PlantVisual, PotVisual, bIcePlant,
		bIcePlant ? DisplayedContentRoot->GetComponentTransform().TransformPosition(
			FVector(DisplayedPotCentre.X, DisplayedPotCentre.Y, DisplayedPlantBaseHeight)) : FVector::ZeroVector,
		bIcePlant ? FVector2D(PotVisual->Bounds.BoxExtent / GetActorScale3D().GetAbs().ComponentMax(FVector(0.01))) * 0.68
			: FVector2D::ZeroVector);
	if (!bHasPlant)
		StoredCarnivore = {};
	if (OccupiedDisplayWidget && bHasPlant)
	{
		const float SlotHeight = SalePotSlot
			? SalePotSlot->GetRelativeLocation().Z
			: GetDisplaySurfaceHeight();
		const float FoliageTop = MaturePlantMesh
			? SlotHeight + DisplayedPlantBaseHeight + MaturePlantHeight
			: SlotHeight + DisplayedPlantBaseHeight + StemHeight +
				50.0f * FoliageShape.Z * 0.32f;
		OccupiedDisplayWidget->SetRelativeLocation(FVector(
			0.0f,
			0.0f,
			FMath::Max(
				OccupiedDisplayWidgetHeight,
				FoliageTop + 28.0f)));
	}
	if (!StatusText)
	{
		return;
	}

	// The illustrated widget replaces the old multiline 3D text entirely.
	StatusText->SetVisibility(false);
	if (OccupiedDisplayWidget)
	{
		OccupiedDisplayWidget->SetVisibility(
			bHasPlant && !bPlantTakenByVisitor &&
			!ActorHasTag(TEXT("BotanicusPlacementPreview")) &&
            (!IsShelfSlot() || (GetWorld()->GetFirstPlayerController() && IsLocalPlayerTargetingDisplay(GetWorld()->GetFirstPlayerController()->GetPawn()))));
	}
	if (!bHasPlant)
	{
		return;
	}

	const ABotanicusGameState* GameState =
		GetWorld()
			? GetWorld()->GetGameState<ABotanicusGameState>()
			: nullptr;
	const int32 DisplayedPrice =
		GameState
			? GameState->GetTrendAdjustedSalePrice(*Definition)
			: FMath::Max(0, Definition->SalePrice);
	if (OccupiedDisplayWidget)
	{
		if (UBotanicusSalesDisplayOccupiedWidget* Widget =
			Cast<UBotanicusSalesDisplayOccupiedWidget>(
				OccupiedDisplayWidget->GetUserWidgetObject()))
		{
			FText PlantDisplayName = Definition->DisplayName;
			FString BasePlantKey = DisplayedPlantItemKey.ToString();
			if (BasePlantKey.RemoveFromEnd(TEXT("_Beautiful")) ||
				BasePlantKey.RemoveFromEnd(TEXT("_Exceptional")))
			{
				const UGameInstance* GameInstance = GetGameInstance();
				const UBotanicusItemCatalogSubsystem* ItemCatalog =
					GameInstance
						? GameInstance->GetSubsystem<
							UBotanicusItemCatalogSubsystem>()
						: nullptr;
				if (const FBotanicusItemDefinition* BaseDefinition =
					ItemCatalog
						? ItemCatalog->FindItem(FName(*BasePlantKey))
						: nullptr)
				{
					PlantDisplayName = BaseDefinition->DisplayName;
				}
			}
			Widget->SetSaleData(
				PlantDisplayName,
				FText::FromString(SalesDisplayPlantQualityLabel(
					Definition->PlantQualityTag)),
				DisplayedPrice);
		}
	}
}

void ABotanicusSalesDisplayActor::RefreshLocalAction()
{
	if (!ContextActionText ||
		ActorHasTag(TEXT("BotanicusPlacementPreview")))
	{
		return;
	}
	const UWorld* World = GetWorld();
	const APlayerController* Controller =
		World ? World->GetFirstPlayerController() : nullptr;
	APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
	ContextActionText->SetVisibility(false);
}

void ABotanicusSalesDisplayActor::SendInteractorMessage(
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

void ABotanicusSalesDisplayActor::OnRep_DisplayedPlant()
{
	RefreshVisuals();
}

ABotanicusSalesShelfActor* ABotanicusSalesDisplayActor::GetSalesShelf() const {return Cast<ABotanicusSalesShelfActor>(GetOwner());}
bool ABotanicusSalesDisplayActor::IsShelfSlot() const {return IsValid(GetSalesShelf());}
void ABotanicusSalesDisplayActor::InitializeShelfSlot(ABotanicusSalesShelfActor* Shelf,int32 Index)
{if(!HasAuthority())return;SetOwner(Shelf);ShelfSlotIndex=Index;OnRep_ShelfSlot();}
void ABotanicusSalesDisplayActor::OnRep_Owner(){Super::OnRep_Owner();OnRep_ShelfSlot();}
void ABotanicusSalesDisplayActor::OnRep_ShelfSlot()
{
    if(!IsShelfSlot())return;
    Mesh->SetStaticMesh(nullptr);Mesh->SetVisibility(false);Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);Mesh->SetCanEverAffectNavigation(false);
    ShelfSlotHit->SetCollisionEnabled(ECollisionEnabled::QueryOnly);EmptyDisplayWidget->SetVisibility(false);
    OccupiedDisplayWidgetHeight=75;RefreshVisuals();
}
FVector ABotanicusSalesDisplayActor::GetVisitorApproachLocation() const
{
    auto* Shelf=GetSalesShelf();if(!Shelf)return GetActorLocation();
    FVector Point=GetActorLocation()+Shelf->GetActorForwardVector()*75;
    FNavLocation Floor;if(auto* Nav=FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());Nav && Nav->ProjectPointToNavigation(Point,Floor,FVector(40,40,250)))return Floor.Location;
    return Point-FVector(0,0,100);
}
void ABotanicusSalesDisplayActor::GetSalePresentationMeshes(TArray<UMeshComponent*>& Out) const
{Out.Add(PotVisual);Out.Add(StemVisual);Out.Add(PlantVisual);}
void ABotanicusSalesDisplayActor::RefreshDepositIndicator()
{
    if(GetNetMode()==NM_DedicatedServer || ActorHasTag(TEXT("BotanicusPlacementPreview")) || ActorHasTag(TEXT("BotanicusEquippedPreview")))return;
    auto* PC=Cast<ABotanicusPlayerController>(GetWorld()->GetFirstPlayerController());
    const bool bShow=IsEmpty() && !IsHidden() && PC && PC->HasSalePotForDeposit() &&
        FVector::DistSquared(PC->GetPawn()->GetActorLocation(),GetSalePotPlacementTransform().GetLocation())<=FMath::Square(450.f);
    if(bShow && !DepositIndicator)
    {
        auto* Base=GetDefault<UBotanicusCheckoutSettings>()->ScanHologramMaterial.LoadSynchronous();if(!Base)return;
        DepositIndicator=NewObject<UInstancedStaticMeshComponent>(this,TEXT("Free Sale Slot"));DepositIndicator->SetupAttachment(SalePotSlot);DepositIndicator->SetRelativeLocation(FVector(0,0,.6f));
        DepositIndicator->ComponentTags.Add(TEXT("BotanicusSalesDepositIndicator"));
        DepositIndicator->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube")));
        DepositIndicator->SetCollisionEnabled(ECollisionEnabled::NoCollision);DepositIndicator->SetCanEverAffectNavigation(false);DepositIndicator->SetCastShadow(false);
        auto* Tint=UMaterialInstanceDynamic::Create(Base,this);Tint->SetVectorParameterValue(TEXT("BodyTint"),FLinearColor(.06f,.8f,.16f));Tint->SetVectorParameterValue(TEXT("RimTint"),FLinearColor(.12f,.95f,.2f));Tint->SetScalarParameterValue(TEXT("Opacity"),.45f);Tint->SetScalarParameterValue(TEXT("Emission"),.7f);DepositIndicator->SetMaterial(0,Tint);
        for(float Sign:{-1.f,1.f}){DepositIndicator->AddInstance(FTransform(FQuat::Identity,FVector(0,Sign*16.7f,0),FVector(.34f,.006f,.003f)));DepositIndicator->AddInstance(FTransform(FQuat::Identity,FVector(Sign*16.7f,0,0),FVector(.006f,.328f,.003f)));}
        DepositIndicator->RegisterComponent();
    }
    if(DepositIndicator && DepositIndicator->IsVisible()!=bShow)DepositIndicator->SetVisibility(bShow);
}
