// Copyright Epic Games, Inc. All Rights Reserved.

#include "Economy/BotanicusRefundZoneActor.h"
#include "Deliveroohrooh/BotanicusDeliveryOrderManager.h"

#include "BotanicusGameMode.h"
#include "BotanicusGameState.h"
#include "BotanicusPlayerController.h"
#include "Building/BotanicusPlacementSurfaceComponent.h"
#include "Components/CapsuleComponent.h"
#include "Gardening/BotanicusGardeningRobot.h"
#include "Gardening/BotanicusGardeningRobotBase.h"
#include "Growing/BotanicusMultiPlantPotActor.h"
#include "Growing/BotanicusWaterReserveActor.h"
#include "Growing/BotanicusWateringCanActor.h"
#include "IllegalTrade/BotanicusIllegalPlanterActor.h"
#include "Preparation/BotanicusPreparationWorkbenchActor.h"
#include "QuickBar/BotanicusQuickBarComponent.h"
#include "Sales/BotanicusCommercialCarnivore.h"
#include "Sales/BotanicusSalePotActor.h"
#include "Sales/BotanicusSalesDisplayActor.h"
#include "Sales/BotanicusSalesShelfActor.h"
#include "Sales/BotanicusSelfCheckoutActor.h"
#include "Storage/BotanicusStorageShelfActor.h"
#include "Catalog/BotanicusItemCatalogSubsystem.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Delivery/BotanicusLargeEquipmentActor.h"
#include "Delivery/BotanicusPlaceableItemActor.h"
#include "Engine/GameInstance.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	constexpr int32 RefundPercent = 80;
	constexpr float RefundContainmentTolerance = 12.0f;

	const FText EmptyContainer = NSLOCTEXT("BotanicusRefund", "EmptyContainer",
		"Videz ce contenant avant de le rembourser.");
	const FText ReservedCarnivore = NSLOCTEXT("BotanicusRefund", "ReservedCarnivore",
		"Attendez le retour de la plante carnivore avant de rembourser son contenant.");

	int64 RefundAmount(int32 Price, int32 Quantity, int32 UnitsPerLot)
	{
		const int64 Total = static_cast<int64>(Price) * Quantity;
		const int64 Divisor = 100LL * FMath::Max(1, UnitsPerLot);
		return Total / Divisor * RefundPercent + Total % Divisor * RefundPercent / Divisor;
	}

	void GatherContents(AActor& Actor, TArray<AActor*>& Contents)
	{
		UBotanicusPlacementSurfaceComponent::GetSupportedItems(&Actor, Contents);
		if (const auto* Shelf = Cast<ABotanicusStorageShelfActor>(&Actor))
		{
			TArray<ABotanicusPlaceableItemActor*> Stored;
			Shelf->GetStoredItems(Stored);
			for (auto* Item : Stored)
				Contents.AddUnique(Item);
		}
		if (const auto* Workbench = Cast<ABotanicusPreparationWorkbenchActor>(&Actor))
		{
			TArray<ABotanicusSalePotActor*> Pots;
			Workbench->GetPreparedPots(Pots);
			for (auto* Pot : Pots)
				Contents.AddUnique(Pot);
		}
		if (const auto* Station = Cast<ABotanicusWaterReserveActor>(&Actor))
			if (auto* Can = Station->GetDockedCan())
				Contents.AddUnique(Can);
	}

	FText ContainerBlockReason(const AActor& Actor)
	{
		if (Actor.ActorHasTag(ABotanicusDeliveryOrderManager::ShipmentLockedTag))
			return NSLOCTEXT("Deliveroohrooh", "ShipmentLocked", "Cette plante est réservée à l’expédition.");
		if (const auto* Plant = Cast<ABotanicusPlantPotActor>(&Actor))
		{
			if (Plant->HasReservedCarnivore() || Plant->GetCarnivoreState().bOutside)
				return ReservedCarnivore;
			if (!Plant->GetPlantKey().IsNone())
				return EmptyContainer;
		}
		if (const auto* Planter = Cast<ABotanicusMultiPlantPotActor>(&Actor))
			if (Planter->GetPlantSlots().ContainsByPredicate([](const auto& Slot)
				{ return !Slot.PlantKey.IsNone() || Slot.Carnivore.IsSet(); }))
				return EmptyContainer;
		if (const auto* Planter = Cast<ABotanicusIllegalPlanterActor>(&Actor))
			if (Planter->GetPlantSlots().ContainsByPredicate([](const auto& Slot)
				{ return !Slot.PlantId.IsNone(); }))
				return EmptyContainer;
		if (const auto* Pot = Cast<ABotanicusSalePotActor>(&Actor))
		{
			const auto* Plant = Pot->GetCommercialCarnivore();
			if (Pot->HasEscapedSaleCarnivore() || (Plant && Plant->HasReservedCarnivore()))
				return ReservedCarnivore;
		}
		if (const auto* Display = Cast<ABotanicusSalesDisplayActor>(&Actor); Display && !Display->IsEmpty())
			return EmptyContainer;
		if (const auto* Shelf = Cast<ABotanicusSalesShelfActor>(&Actor); Shelf && Shelf->HasContents())
			return EmptyContainer;
		if (const auto* Checkout = Cast<ABotanicusSelfCheckoutActor>(&Actor); Checkout && Checkout->GetAssignedVisitor())
			return NSLOCTEXT("BotanicusRefund", "CheckoutBusy", "Attendez que la caisse automatique soit libre.");
		if (const auto* Station = Cast<ABotanicusGardeningRobotBase>(&Actor);
			Station && IsValid(Station->Robot) && Station->Robot->GetAttachParentActor() &&
			Station->Robot->GetAttachParentActor() != Station)
			return NSLOCTEXT("BotanicusRefund", "RobotHeld", "Reposez le robot avant de rembourser son kit.");
		return FText();
	}

	int64 EvaluateRefund(const UBotanicusItemCatalogSubsystem& Catalog, const ABotanicusGameState& GameState,
		const AActor& Actor, FName Key, int32 Quantity, FText& Reason)
	{
		const auto* Item = Catalog.FindItem(Key);
		if (!Item || Quantity <= 0)
			return 0;

		if (Key == TEXT("BrokenFlowerPot"))
			return 5LL * Quantity;

		if (ABotanicusRefundZoneActor::IsHarvestProduct(*Item) && Quantity == 1)
			return RefundAmount(GameState.GetTrendAdjustedSalePrice(*Item), 1, 1);

		if (!Item->bPurchasable || Item->Price <= 0)
			return 0;

		int64 Amount = RefundAmount(Item->Price, Quantity, Item->DeliveryQuantity);
		if (const auto* Pot = Cast<ABotanicusSalePotActor>(&Actor); Pot && Pot->IsReadyForSale())
		{
			const auto* Plant = Catalog.FindItem(Pot->GetPlantItemKey());
			if (!Plant || !Plant->bWholePlant || Plant->SalePrice <= 0 || Quantity != 1)
			{
				Reason = NSLOCTEXT("BotanicusRefund", "UnknownSalePlant", "Retirez la plante du pot avant de le rembourser.");
				return 0;
			}
			Amount += RefundAmount(GameState.GetTrendAdjustedSalePrice(*Plant), 1, 1);
		}
		return Amount;
	}
}

ABotanicusRefundZoneActor::ABotanicusRefundZoneActor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.1f;
	bReplicates = true;
	SetReplicateMovement(true);
	bAlwaysRelevant = true;

	ZoneBounds = CreateDefaultSubobject<UBoxComponent>(
		TEXT("RefundZoneBounds"));
	SetRootComponent(ZoneBounds);
	ZoneBounds->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	ZoneVisual = CreateDefaultSubobject<UStaticMeshComponent>(
		TEXT("RefundZoneVisual"));
	ZoneVisual->SetupAttachment(ZoneBounds);
	ZoneVisual->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> PlaneFinder(
		TEXT("/Engine/BasicShapes/Plane.Plane"));
	if (PlaneFinder.Succeeded())
	{
		ZoneVisual->SetStaticMesh(PlaneFinder.Object);
	}

	ZoneLabel = CreateDefaultSubobject<UTextRenderComponent>(
		TEXT("RefundZoneLabel"));
	ZoneLabel->SetupAttachment(ZoneBounds);
	ZoneLabel->SetRelativeLocation(FVector(0.0f, 0.0f, 35.0f));
	ZoneLabel->SetHorizontalAlignment(EHTA_Center);
	ZoneLabel->SetVerticalAlignment(EVRTA_TextCenter);
	ZoneLabel->SetWorldSize(22.0f);
	ZoneLabel->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	RefreshVisuals();
}

void ABotanicusRefundZoneActor::BeginPlay()
{
	Super::BeginPlay();
	DynamicMaterial = nullptr;
	RefreshVisuals();
	if (HasAuthority())
	{
		SnapToUnderlyingGround();
	}
}

void ABotanicusRefundZoneActor::OnConstruction(
	const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	DynamicMaterial = nullptr;
	RefreshVisuals();
}

void ABotanicusRefundZoneActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!HasAuthority())
	{
		return;
	}

	RefundScanAccumulator += DeltaSeconds;
	if (RefundScanAccumulator >= 0.25f)
	{
		RefundScanAccumulator = 0.0f;
		ProcessRefundableObjects();
	}
}

void ABotanicusRefundZoneActor::GetLifetimeReplicatedProps(
	TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ABotanicusRefundZoneActor, BoxExtent);
}

void ABotanicusRefundZoneActor::InitializeZone(
	const FVector& InBoxExtent)
{
	if (!HasAuthority())
	{
		return;
	}

	BoxExtent = FVector(
		FMath::Max(100.0f, InBoxExtent.X),
		FMath::Max(100.0f, InBoxExtent.Y),
		FMath::Max(2.0f, InBoxExtent.Z));
	DynamicMaterial = nullptr;
	RefreshVisuals();
	ForceNetUpdate();
}

void ABotanicusRefundZoneActor::OnRep_ZoneConfiguration()
{
	DynamicMaterial = nullptr;
	RefreshVisuals();
}

void ABotanicusRefundZoneActor::RefreshVisuals()
{
	if (ZoneBounds)
	{
		ZoneBounds->SetBoxExtent(BoxExtent);
	}
	if (ZoneVisual)
	{
		ZoneVisual->SetRelativeLocation(FVector(0.0f, 0.0f, 0.25f));
		ZoneVisual->SetRelativeScale3D(
			FVector(
				BoxExtent.X / 50.0f,
				BoxExtent.Y / 50.0f,
				1.0f));
		ZoneVisual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		if (!DynamicMaterial &&
			!HasAnyFlags(RF_ClassDefaultObject) &&
			GetWorld() && GetWorld()->IsGameWorld())
		{
			DynamicMaterial = UMaterialInstanceDynamic::Create(
				ZoneVisual->GetMaterial(0),
				this);
			if (DynamicMaterial)
			{
				DynamicMaterial->SetVectorParameterValue(
					TEXT("Color"),
					FLinearColor(0.95f, 0.25f, 0.03f, 1.0f));
				ZoneVisual->SetMaterial(0, DynamicMaterial);
			}
		}
	}
	if (ZoneLabel)
	{
		ZoneLabel->SetText(
			FText::FromString(
				TEXT("REMBOURSEMENT OBJET\n80 % DU PRIX")));
		ZoneLabel->SetTextRenderColor(
			FLinearColor(1.0f, 0.32f, 0.04f, 1.0f).ToFColor(true));
	}
}

void ABotanicusRefundZoneActor::SnapToUnderlyingGround()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	FCollisionQueryParams QueryParams(
		SCENE_QUERY_STAT(BotanicusRefundZoneGround),
		false,
		this);
	FHitResult GroundHit;
	const FVector Location = GetActorLocation();
	if (World->LineTraceSingleByChannel(
			GroundHit,
			Location + FVector(0.0f, 0.0f, 1.0f),
			Location - FVector(0.0f, 0.0f, 1000.0f),
			ECC_Visibility,
			QueryParams))
	{
		SetActorLocation(
			FVector(Location.X, Location.Y, GroundHit.ImpactPoint.Z),
			false,
			nullptr,
			ETeleportType::TeleportPhysics);
		ForceNetUpdate();
	}
}

bool ABotanicusRefundZoneActor::IsFootprintInside(
	const FTransform& Pose, const FVector& Extent, float Padding) const
{
	if (FMath::Abs(Pose.GetLocation().Z - GetActorLocation().Z) >
		FMath::Max(80.0f, Extent.Z + BoxExtent.Z + 35.0f))
		return false;

	const double AvailableX = BoxExtent.X + RefundContainmentTolerance;
	const double AvailableY = BoxExtent.Y + RefundContainmentTolerance;
	const FVector Forward = GetActorTransform().InverseTransformVector(Pose.GetUnitAxis(EAxis::X));
	const FVector Right = GetActorTransform().InverseTransformVector(Pose.GetUnitAxis(EAxis::Y));
	const FVector LocalExtent = Forward.GetAbs() * Extent.X + Right.GetAbs() * Extent.Y;
	if (Padding == 0.f && (LocalExtent.X > AvailableX || LocalExtent.Y > AvailableY))
	{
		// Furniture and harvested meshes larger than the markings must be
		// centred on the zone. Smaller objects still have to fit completely.
		const FVector Center = GetActorTransform().InverseTransformPosition(Pose.GetLocation());
		return FMath::Abs(Center.X) <= BoxExtent.X * .5f && FMath::Abs(Center.Y) <= BoxExtent.Y * .5f;
	}

	for (const double X : {-Extent.X, Extent.X})
	{
		for (const double Y : {-Extent.Y, Extent.Y})
		{
			const FVector Corner = GetActorTransform().InverseTransformPosition(
				Pose.TransformPositionNoScale(FVector(X, Y, 0.)));
			if (FMath::Abs(Corner.X) > BoxExtent.X + RefundContainmentTolerance + Padding ||
				FMath::Abs(Corner.Y) > BoxExtent.Y + RefundContainmentTolerance + Padding)
				return false;
		}
	}
	return true;
}

bool ABotanicusRefundZoneActor::IsObjectFullyInside(const AActor* Actor, const FVector& Extent) const
{
	return IsValid(Actor) && IsFootprintInside(Actor->GetActorTransform(), Extent);
}

ABotanicusRefundZoneActor* ABotanicusRefundZoneActor::FindDepositZone(const AActor& Placer, const FVector& Location,
	float Yaw, const FVector& Extent, const FVector& Scale, FTransform& OutTransform)
{
	if (Location.ContainsNaN() || !FMath::IsFinite(Yaw))
		return nullptr;

	for (TActorIterator<ABotanicusRefundZoneActor> Zone(Placer.GetWorld()); Zone; ++Zone)
	{
		const FVector Point(Location.X, Location.Y, Zone->GetActorLocation().Z);
		if (FVector::DistSquared(Placer.GetActorLocation(), Point) > FMath::Square(300.f) ||
			FMath::Abs(Location.Z - Point.Z) > 80.)
			continue;

		const FTransform Pose(FRotator(0., Yaw, 0.), Point, Scale);
		if (!Zone->IsFootprintInside(Pose, Extent))
			continue;

		FCollisionQueryParams Query(SCENE_QUERY_STAT(BotanicusRefundPlacement), false, &Placer);
		FHitResult Hit;
		if (Placer.GetWorld()->LineTraceSingleByObjectType(Hit, Placer.GetActorLocation(),
			Point + FVector(0., 0., 20.), FCollisionObjectQueryParams(ECC_WorldStatic), Query))
			continue;

		OutTransform = Pose;
		return *Zone;
	}
	return nullptr;
}

bool ABotanicusRefundZoneActor::IsHarvestProduct(const FBotanicusItemDefinition& Item)
{
	return Item.bWholePlant && !Item.bPurchasable && Item.SalePrice > 0;
}

void ABotanicusRefundZoneActor::TryRefundHarvest(UBotanicusQuickBarComponent& Inventory,
	int32 SlotIndex, FName Key, FGuid InstanceId)
{
	if (!HasAuthority() || Inventory.GetWorld() != GetWorld())
		return;

	const auto Slot = Inventory.GetSlot(SlotIndex);
	const auto* Catalog = GetGameInstance()->GetSubsystem<UBotanicusItemCatalogSubsystem>();
	const auto* Item = Catalog ? Catalog->FindItem(Key) : nullptr;
	auto* GameState = GetWorld()->GetGameState<ABotanicusGameState>();
	if (!GameState || !Item || !IsHarvestProduct(*Item) || Slot.IsEmpty() ||
		Slot.ItemKey != Key || Slot.InstanceId != InstanceId || Slot.CarriedState.SaleCarnivore.bOutside)
		return;

	const int64 Amount = RefundAmount(GameState->GetTrendAdjustedSalePrice(*Item), 1, 1);
	if (Amount <= 0 || Amount > MAX_int32 - GameState->GetSharedFunds())
	{
		NotifyPlayers(NSLOCTEXT("BotanicusRefund", "WalletFull", "Solde maximum atteint. Réessayez après un achat."));
		return;
	}
	if (Inventory.RemoveQuantity(SlotIndex, 1))
		CompleteRefund(*GameState, *Item, static_cast<int32>(Amount));
}

void ABotanicusRefundZoneActor::RefundDroppedRobot(
	ABotanicusGardeningRobot& Robot, ABotanicusGardeningRobotBase& Station)
{
	if (!Station.HasAuthority() || Station.Robot != &Robot || !Station.IsStationAvailable())
		return;

	const auto* Capsule = Robot.GetCapsuleComponent();
	const FVector Extent(Capsule->GetScaledCapsuleRadius(), Capsule->GetScaledCapsuleRadius(),
		Capsule->GetScaledCapsuleHalfHeight());
	for (TActorIterator<ABotanicusRefundZoneActor> Zone(Robot.GetWorld()); Zone; ++Zone)
	{
		if (!Zone->IsObjectFullyInside(&Robot, Extent))
			continue;

		TArray<AActor*> Contents;
		GatherContents(Station, Contents);
		Zone->TryRefundObject(Station, Station.GetItemKey(), 1, Contents.IsEmpty() ? FText() : EmptyContainer);
		return;
	}
}

void ABotanicusRefundZoneActor::ProcessRefundableObjects()
{
	UWorld* World = GetWorld();
	if (!World)
		return;

	struct FCandidate
	{
		AActor* Actor;
		FName Key;
		int32 Quantity;
		FText BlockReason;
	};
	TArray<FCandidate> Candidates;
	TSet<AActor*> ProtectedContents;
	TSet<TWeakObjectPtr<AActor>> ObjectsCurrentlyInside;

	const auto AddCandidate = [&](AActor& Actor, FName Key, int32 Quantity, const FVector& Extent)
	{
		// Check nearby supports too, so a table straddling the boundary cannot
		// refund the items overhanging the marked area.
		if (!IsFootprintInside(Actor.GetActorTransform(), FVector(0., 0., Extent.Z), Extent.Size2D()))
			return;

		TArray<AActor*> Contents;
		GatherContents(Actor, Contents);
		for (auto* Item : Contents)
			ProtectedContents.Add(Item);

		if (IsObjectFullyInside(&Actor, Extent))
		{
			ObjectsCurrentlyInside.Add(&Actor);
			FText Reason = Contents.IsEmpty() ? ContainerBlockReason(Actor) : EmptyContainer;
			Candidates.Add({&Actor, Key, Quantity, MoveTemp(Reason)});
		}
	};

	TSet<const ABotanicusPlaceableItemActor*> HeldItems;
	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
		if (const auto* Player = Cast<ABotanicusPlayerController>(It->Get()))
			if (const auto* Held = Player->GetServerMovedPlaceableItem())
				HeldItems.Add(Held);

	for (TActorIterator<ABotanicusPlaceableItemActor> It(World); It; ++It)
	{
		auto* Item = *It;
		if (ABotanicusStorageShelfActor::IsStoredWorldItem(Item) && !HeldItems.Contains(Item) &&
			!Item->GetAttachParentActor() && !Item->IsA<ABotanicusCommercialCarnivore>() &&
			!Item->ActorHasTag(TEXT("BotanicusObservedHeldItem")))
			AddCandidate(*Item, Item->GetItemKey(), Item->GetQuantity(), Item->GetPlacementBoxExtent().GetAbs());
	}

	for (TActorIterator<ABotanicusLargeEquipmentActor> It(World); It; ++It)
	{
		auto* Equipment = *It;
		if (IsValid(Equipment) && Equipment->GetIsReplicated() && !Equipment->IsActorBeingDestroyed() &&
			!Equipment->ActorHasTag(TEXT("BotanicusPlacementPreview")) &&
			!Equipment->GetCarrier() && !Equipment->GetHelper() && !Equipment->IsInPlacementMode())
			AddCandidate(*Equipment, Equipment->GetItemKey(), 1, Equipment->GetPlacementBoxExtent().GetAbs());
	}

	for (const auto& Candidate : Candidates)
		if (IsValid(Candidate.Actor) && !ProtectedContents.Contains(Candidate.Actor))
			TryRefundObject(*Candidate.Actor, Candidate.Key, Candidate.Quantity, Candidate.BlockReason);

	for (auto It = RejectedActors.CreateIterator(); It; ++It)
		if (!It->IsValid() || !ObjectsCurrentlyInside.Contains(*It))
			It.RemoveCurrent();
}

bool ABotanicusRefundZoneActor::TryRefundObject(AActor& Actor, FName ItemKey, int32 Quantity, const FText& BlockReason)
{
	if (!HasAuthority() || !IsValid(&Actor) || Actor.IsActorBeingDestroyed() || ItemKey.IsNone())
		return false;

	auto* GameState = GetWorld()->GetGameState<ABotanicusGameState>();
	const auto* Catalog = GetGameInstance()->GetSubsystem<UBotanicusItemCatalogSubsystem>();
	if (!GameState || !Catalog)
		return false;

	FText Reason = BlockReason;
	const int64 Amount = Reason.IsEmpty() ? EvaluateRefund(*Catalog, *GameState, Actor, ItemKey, Quantity, Reason) : 0;
	const auto* Item = Catalog->FindItem(ItemKey);
	if (Amount <= 0 && Reason.IsEmpty())
		Reason = NSLOCTEXT("BotanicusRefund", "NotRefundable", "Objet protégé ou sans valeur remboursable.");
	if (Amount > MAX_int32 - GameState->GetSharedFunds())
		Reason = NSLOCTEXT("BotanicusRefund", "WalletFull", "Solde maximum atteint. Réessayez après un achat.");

	if (!Reason.IsEmpty())
	{
		if (!RejectedActors.Contains(&Actor))
		{
			RejectedActors.Add(&Actor);
			NotifyPlayers(Reason);
		}
		return false;
	}
	if (!Actor.Destroy())
		return false;

	CompleteRefund(*GameState, *Item, static_cast<int32>(Amount));
	return true;
}

void ABotanicusRefundZoneActor::CompleteRefund(
	ABotanicusGameState& GameState, const FBotanicusItemDefinition& Item, int32 Amount)
{
	GameState.AddSharedFunds(Amount);
	NotifyPlayers(FText::Format(NSLOCTEXT("BotanicusRefund", "Credited", "{0} remboursé : +{1} crédits."),
		Item.DisplayName.IsEmpty() ? FText::FromName(Item.ItemKey) : Item.DisplayName,
		FText::AsNumber(Amount)), true);
	if (auto* GameMode = GetWorld()->GetAuthGameMode<ABotanicusGameMode>())
		GameMode->ScheduleInventoryAutosave();
}

void ABotanicusRefundZoneActor::NotifyPlayers(const FText& Message, bool bRefunded) const
{
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		if (auto* Player = Cast<ABotanicusPlayerController>(It->Get()))
		{
			Player->ClientMessage(Message.ToString());
			if (bRefunded)
				Player->ClientPlayFeedbackAudio(TEXT("Sale"));
		}
	}
}
