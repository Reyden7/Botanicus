#include "BotanicusPlayerController.h"

#include "BotanicusCharacter.h"
#include "BotanicusGameMode.h"
#include "Catalog/BotanicusItemCatalogSubsystem.h"
#include "Components/StaticMeshComponent.h"
#include "Deliveroohrooh/BotanicusDeliveryOrderActors.h"
#include "Deliveroohrooh/BotanicusDeliveryOrderManager.h"
#include "EngineUtils.h"
#include "Engine/GameInstance.h"
#include "Growing/BotanicusWateringCanActor.h"
#include "QuickBar/BotanicusQuickBarComponent.h"
#include "Sales/BotanicusCommercialCarnivore.h"
#include "Sales/BotanicusSalePotActor.h"
#include "UI/BotanicusInteractionTargetWidget.h"
#include "Visuals/BotanicusJuiceWorldSubsystem.h"

#define LOCTEXT_NAMESPACE "DeliveroohroohPlatformInput"

using EDeposit = EBotanicusDeliveryDepositResult;
using EPackaging = EBotanicusOrderPackagingRequirement;

ABotanicusDeliveryPickupZone* ABotanicusPlayerController::TraceDeliveryPlatform(int32& Slot,
	ABotanicusPlaceableItemActor*& Occupant) const
{
	Slot = INDEX_NONE;
	Occupant = nullptr;
	const APawn* ControlledPawn = GetPawn();
	if (!ControlledPawn)
		return nullptr;

	FVector Eye;
	FRotator View;
	GetPlayerViewPoint(Eye, View);
	FCollisionQueryParams Query(SCENE_QUERY_STAT(DeliveryPlatformAim), false, ControlledPawn);
	if (LocalQuickBarItemPreview)
		Query.AddIgnoredActor(LocalQuickBarItemPreview);
	if (LocalInspectedQuickBarItem)
		Query.AddIgnoredActor(LocalInspectedQuickBarItem);
	if (ServerMovedPlaceableItem)
		Query.AddIgnoredActor(ServerMovedPlaceableItem);
	FHitResult Hit;
	if (!GetWorld()->LineTraceSingleByChannel(Hit, Eye, Eye + View.Vector() * 700., ECC_Visibility, Query))
		return nullptr;

	auto* Zone = Cast<ABotanicusDeliveryPickupZone>(Hit.GetActor());
	if (Zone && Hit.Distance <= Zone->InteractionDistance)
	{
		Slot = Zone->ResolveSlot(Hit.ImpactPoint);
		return Zone;
	}
	if (auto* Item = Cast<ABotanicusPlaceableItemActor>(Hit.GetActor()); Item && !Item->GetDeliveryPlatform().IsNone())
	{
		for (TActorIterator<ABotanicusDeliveryPickupZone> It(GetWorld()); It; ++It)
			if (It->ZoneId == Item->GetDeliveryPlatform() && Hit.Distance <= It->InteractionDistance &&
				It->GetOccupant(Item->GetDeliverySlot()) == Item)
			{
				Occupant = Item;
				Slot = Item->GetDeliverySlot();
				return *It;
			}
	}
	return nullptr;
}

FText ABotanicusPlayerController::GetDeliveryPlacementFeedback(ABotanicusDeliveryPickupZone& Zone, int32 Slot,
	const ABotanicusPlaceableItemActor* MovedItem, int32 InventorySlot, bool& bAllowed) const
{
	bAllowed = false;
	if (Slot == INDEX_NONE)
		return LOCTEXT("AimAtSlot", "Visez un emplacement de la plateforme.");
	if (Zone.GetOccupant(Slot))
		return Zone.GetDepositMessage(EDeposit::Occupied);
	const auto* Orders = Zone.GetOrderManager();
	if (!Orders)
		return LOCTEXT("NoManager", "Les commandes Deliveroohrooh sont indisponibles.");

	FName Plant;
	EPackaging Packaging = EPackaging::HarvestedOnly;
	EDeposit Result = EDeposit::InvalidItem;
	if (MovedItem)
		Result = Zone.InspectItem(*MovedItem, Plant, Packaging);
	else if (const auto* Holder = Cast<ABotanicusCharacter>(GetPawn()))
		Result = Zone.InspectSlot(this, Holder->GetQuickBarComponent()->GetSlot(InventorySlot), Plant, Packaging);
	if (Result == EDeposit::Accepted)
		Result = Orders->EvaluateDeposit(Zone.ZoneId, Plant, Packaging);
	bAllowed = Result == EDeposit::Accepted;
	return Zone.GetDepositMessage(Result);
}

bool ABotanicusPlayerController::TryUpdateDeliveryPlatformPlacement()
{
	int32 Slot;
	ABotanicusPlaceableItemActor* Occupant;
	auto* Zone = TraceDeliveryPlatform(Slot, Occupant);
	if (!Zone)
	{
		if (!LocalDeliveryPlacementFeedback.IsEmpty() && LocalQuickBarItemPreview->IsHidden())
			LocalQuickBarItemPreview->SetActorHiddenInGame(false);
		LocalDeliveryPlacementFeedback = FText::GetEmpty();
		return false;
	}
	LocalDeliveryPlacementFeedback = GetDeliveryPlacementFeedback(*Zone, Slot, LocalMovedPlaceableItem,
		LocalQuickBarItemSlotIndex, bLocalQuickBarItemPlacementValid);
	LocalQuickBarItemPreview->SetActorHiddenInGame(Slot == INDEX_NONE);
	if (Slot != INDEX_NONE)
	{
		LocalQuickBarItemPreview->SetActorScale3D(LocalMovedPlaceableItem
			? LocalMovedPlaceableItem->GetActorScale3D() : FVector::OneVector);
		const auto Transform = Zone->GetDepositTransform(Slot, QuickBarItemPlacementYaw, *LocalQuickBarItemPreview);
		LocalQuickBarItemPreview->SetActorTransform(Transform, false, nullptr, ETeleportType::TeleportPhysics);
		if (bLocalQuickBarItemPlacementValid && !Zone->HasClearFootprint(*LocalQuickBarItemPreview))
		{
			bLocalQuickBarItemPlacementValid = false;
			LocalDeliveryPlacementFeedback = LOCTEXT("Clearance", "Cet objet déborde sur un dépôt voisin.");
		}
		LocalQuickBarItemPreview->ConfigureAsLocalPreview(bLocalQuickBarItemPlacementValid);
		if (auto* Material = bLocalQuickBarItemPlacementValid ? Zone->ValidPreviewMaterial.Get() : Zone->InvalidPreviewMaterial.Get())
		{
			if (auto* Juice = GetWorld()->GetSubsystem<UBotanicusJuiceWorldSubsystem>())
				Juice->ClearPlacementHologram(LocalQuickBarItemPreview);
			LocalQuickBarItemPreview->ApplyPlacementMaterial(Material);
		}
	}
	return true;
}

bool ABotanicusPlayerController::TryConfirmDeliveryPlatformPlacement()
{
	int32 Slot;
	ABotanicusPlaceableItemActor* Occupant;
	auto* Zone = TraceDeliveryPlatform(Slot, Occupant);
	if (!Zone)
		return false;

	TryUpdateDeliveryPlatformPlacement();
	if (bLocalQuickBarItemPlacementValid)
		ServerDepositDeliveryItem(Zone, Slot, LocalMovedPlaceableItem, LocalQuickBarItemSlotIndex,
			LocalQuickBarItemInstanceId, LocalQuickBarItemKey, QuickBarItemPlacementYaw);
	else
		ClientMessage(LocalDeliveryPlacementFeedback.ToString());
	return true;
}

void ABotanicusPlayerController::ServerDepositDeliveryItem_Implementation(ABotanicusDeliveryPickupZone* Zone, int32 Destination,
	ABotanicusPlaceableItemActor* MovedItem, int32 SlotIndex, FGuid InstanceId, FName ItemKey, float Yaw)
{
	auto* Holder = Cast<ABotanicusCharacter>(GetPawn());
	auto* Bar = Holder ? Holder->GetQuickBarComponent() : nullptr;
	int32 Aimed;
	ABotanicusPlaceableItemActor* Occupant;
	if (!Bar || !IsValid(Zone) || AreRobotEmoteControlsLocked() || !FMath::IsFinite(Yaw) ||
		TraceDeliveryPlatform(Aimed, Occupant) != Zone || Aimed != Destination ||
		(MovedItem && (MovedItem != ServerMovedPlaceableItem || MovedItem->GetAttachParentActor() ||
			!MovedItem->GetDeliveryPlatform().IsNone())) ||
		(!MovedItem && (IsValid(ServerMovedPlaceableItem) || SlotIndex != Bar->GetSelectedSlotIndex())))
		return;

	const auto Entry = Bar->GetSlot(SlotIndex);
	if (!MovedItem && (Entry.IsEmpty() || Entry.InstanceId != InstanceId || Entry.ItemKey != ItemKey))
		return;
	bool bAllowed;
	const FText Feedback = GetDeliveryPlacementFeedback(*Zone, Destination, MovedItem, SlotIndex, bAllowed);
	if (!bAllowed)
	{
		ClientMessage(Feedback.ToString());
		return;
	}

	auto* Orders = Zone->GetOrderManager();
	if (!Orders)
		return;
	auto* Item = MovedItem;
	const bool bSpawned = !Item;
	if (bSpawned)
	{
		const auto* Catalog = GetGameInstance()->GetSubsystem<UBotanicusItemCatalogSubsystem>();
		const auto* Definition = Catalog ? Catalog->FindItem(ItemKey) : nullptr;
		if (!Definition || Definition->WeightClass != EBotanicusItemWeightClass::Hotbar)
			return;
		UClass* ItemClass = Definition->WorldActorClass.LoadSynchronous();
		if (!ItemClass || !ItemClass->IsChildOf(ABotanicusPlaceableItemActor::StaticClass()))
			ItemClass = ABotanicusPlaceableItemActor::StaticClass();
		FActorSpawnParameters Spawn;
		Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Item = GetWorld()->SpawnActor<ABotanicusPlaceableItemActor>(ItemClass, Zone->GetActorLocation(), FRotator::ZeroRotator, Spawn);
		if (!Item)
			return;
		Item->InitializePlacedItem(ItemKey, 1);
		ApplyCarriedItemState(Entry, Item);
		if (!Entry.CarriedState.bHasSalePotState)
			Item->SetLooseCarnivoreState(Entry.CarriedState.SaleCarnivore);
	}
	if (!Item || Item->GetQuantity() != 1)
		return;

	const FTransform Previous = Item->GetActorTransform();
	FGuid Id = Item->GetDeliveryObjectId();
	if (!Id.IsValid())
		Id = bSpawned && Entry.Quantity == 1 && Entry.InstanceId.IsValid() ? Entry.InstanceId : FGuid::NewGuid();
	Item->SetActorTransform(Zone->GetDepositTransform(Destination, Yaw, *Item), false, nullptr, ETeleportType::TeleportPhysics);
	const bool bOccupies = Zone->HasClearFootprint(*Item) && Zone->TryOccupy(Destination, *Item, Id);
	FGuid Assigned;
	const bool bReserved = bOccupies && Orders->DepositPlant(Zone->ZoneId, Id, Item, Assigned);
	if (!bReserved || (bSpawned && !Bar->RemoveQuantity(SlotIndex, 1)))
	{
		if (bReserved)
			Orders->WithdrawPlant(Id);
		if (bOccupies)
			Zone->ReleaseOccupant(Destination);
		if (bSpawned)
			Item->Destroy();
		else
			Item->SetActorTransform(Previous, false, nullptr, ETeleportType::TeleportPhysics);
		ClientMessage(LOCTEXT("Unavailable", "Le dépôt n’a pas pu être validé. Visez une autre place.").ToString());
		return;
	}

	if (MovedItem)
		ReleaseServerMovedPlaceableItem();
	Item->SetOwner(nullptr);
	Item->SetNetDormancy(DORM_Awake);
	Item->FlushNetDormancy();
	Item->ForceNetUpdate();
	UBotanicusJuiceWorldSubsystem::PlacementSucceeded(Item, Holder);
	ClientFinishDeliveryPlacement(MovedItem, InstanceId);
}

void ABotanicusPlayerController::ClientFinishDeliveryPlacement_Implementation(ABotanicusPlaceableItemActor* MovedItem, FGuid InstanceId)
{
	if ((MovedItem && LocalMovedPlaceableItem == MovedItem) ||
		(!MovedItem && LocalQuickBarItemInstanceId == InstanceId && InstanceId.IsValid()))
		CancelQuickBarItemPlacement();
}

bool ABotanicusPlayerController::TryRecoverAimedDeliveryItem()
{
	int32 Slot;
	ABotanicusPlaceableItemActor* Occupant;
	if (!TraceDeliveryPlatform(Slot, Occupant) || !Occupant)
		return false;
	ServerRecoverDeliveryItem(Occupant);
	return true;
}

void ABotanicusPlayerController::ServerRecoverDeliveryItem_Implementation(ABotanicusPlaceableItemActor* Item)
{
	auto* Holder = Cast<ABotanicusCharacter>(GetPawn());
	auto* Bar = Holder ? Holder->GetQuickBarComponent() : nullptr;
	int32 Slot;
	ABotanicusPlaceableItemActor* Occupant;
	auto* Zone = TraceDeliveryPlatform(Slot, Occupant);
	if (!Bar || !IsValid(Item) || !Zone || Occupant != Item || Item->GetQuantity() != 1 ||
		AreRobotEmoteControlsLocked() || IsQuickBarInputBlocked() || HasCarriedTransplant() ||
		Holder->IsCarryingEquipment() || IsValid(Holder->GetHeldWateringCan()))
		return;

	auto* Orders = Zone->GetOrderManager();
	const FGuid Id = Item->GetDeliveryObjectId();
	const auto* Reservation = Orders ? Orders->GetDeposit(Id) : nullptr;
	if (Item->ActorHasTag(ABotanicusDeliveryOrderManager::ShipmentLockedTag) || (Reservation && Reservation->bLocked))
	{
		ClientMessage(Zone->GetDepositMessage(EDeposit::Locked).ToString());
		return;
	}
	if (const auto* Pot = Cast<ABotanicusSalePotActor>(Item); Pot && Pot->HasEscapedSaleCarnivore())
	{
		ClientMessage(Zone->GetDepositMessage(EDeposit::Escaped).ToString());
		return;
	}

	FBotanicusCarriedItemState Carried;
	if (const auto* Pot = Cast<ABotanicusSalePotActor>(Item))
	{
		Carried.bHasSalePotState = true;
		Carried.SaleSoilItemKey = Pot->GetSoilItemKey();
		Carried.SalePlantItemKey = Pot->GetPlantItemKey();
		Carried.SaleCarnivore = Pot->GetSaleCarnivoreState().ForTransport(
			FBotanicusCarnivoreState::ReadTransportMinute(GetWorld()));
	}
	else
		Carried.SaleCarnivore = Item->GetLooseCarnivoreState();

	int32 Added = INDEX_NONE;
	if (!Bar->AddUniqueItem(Item->GetItemKey(), Carried, Added, Id))
	{
		ClientMessage(LOCTEXT("InventoryFull", "Libérez un emplacement dans la hotbar.").ToString());
		return;
	}
	if (Reservation && !Orders->WithdrawPlant(Id))
	{
		Bar->RemoveQuantity(Added, 1);
		return;
	}
	Zone->ReleaseOccupant(Slot);
	Item->Destroy();
	Bar->SelectSlotAuthoritative(Added);
	if (auto* Mode = GetWorld()->GetAuthGameMode<ABotanicusGameMode>())
		Mode->ScheduleInventoryAutosave();
}

bool ABotanicusPlayerController::TryRefreshDeliveryPlatformContext(AActor* TargetActor, AActor*& OutlineTarget)
{
	const auto* Item = Cast<ABotanicusPlaceableItemActor>(TargetActor);
	if (IsValid(LocalQuickBarItemPreview) && !LocalDeliveryPlacementFeedback.IsEmpty())
	{
		InteractionTargetWidget->SetContextStatus(LocalDeliveryPlacementFeedback);
		return true;
	}
	if (Item && !Item->GetDeliveryPlatform().IsNone())
	{
		int32 Slot;
		ABotanicusPlaceableItemActor* Occupant;
		if (auto* Zone = TraceDeliveryPlatform(Slot, Occupant); Zone && Occupant == Item)
		{
			const auto* Orders = Zone->GetOrderManager();
			const auto* Reservation = Orders ? Orders->GetDeposit(Item->GetDeliveryObjectId()) : nullptr;
			if (Reservation && Reservation->bLocked)
				InteractionTargetWidget->SetContextStatus(Zone->GetDepositMessage(EDeposit::Locked));
			else
			{
				OutlineTarget = TargetActor;
				InteractionTargetWidget->SetKeyboardPrompt(LOCTEXT("Recover", "pour reprendre"),
					LOCTEXT("Deposit", "Dépôt Deliveroohrooh"));
			}
			return true;
		}
	}
	return false;
}

#undef LOCTEXT_NAMESPACE
