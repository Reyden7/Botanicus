// Copyright Epic Games, Inc. All Rights Reserved.

#include "QuickBar/BotanicusQuickBarComponent.h"
#include "Tools/BotanicusMultiToolComponent.h"

#include "BotanicusCharacter.h"
#include "BotanicusPlayerController.h"
#include "BotanicusGameMode.h"
#include "Catalog/BotanicusItemCatalogSubsystem.h"
#include "Engine/GameInstance.h"
#include "GameFramework/Pawn.h"
#include "ItemDataAsset.h"
#include "ItemDataSubsystem.h"
#include "Net/UnrealNetwork.h"

UBotanicusQuickBarComponent::UBotanicusQuickBarComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
	Slots.SetNum(SlotCount);
}

void UBotanicusQuickBarComponent::BeginPlay()
{
	Super::BeginPlay();

	if (GetOwner() && GetOwner()->HasAuthority() && Slots.Num() != SlotCount)
	{
		Slots.SetNum(SlotCount);
	}
}

void UBotanicusQuickBarComponent::GetLifetimeReplicatedProps(
	TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	// Keep the inventory private. Observers receive the active item and its public visual state.
	DOREPLIFETIME_CONDITION(UBotanicusQuickBarComponent, Slots, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(UBotanicusQuickBarComponent, SelectedSlotIndex, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(UBotanicusQuickBarComponent, ObservedEquippedItem, COND_SkipOwner);
	DOREPLIFETIME_CONDITION(UBotanicusQuickBarComponent, ObservedBucketFill, COND_SkipOwner);
}

TArray<FBotanicusQuickBarSlot> UBotanicusQuickBarComponent::GetSlots() const
{
	return Slots;
}

FBotanicusQuickBarSlot UBotanicusQuickBarComponent::GetSlot(int32 SlotIndex) const
{
	return IsValidSlotIndex(SlotIndex) ? Slots[SlotIndex] : FBotanicusQuickBarSlot();
}

int32 UBotanicusQuickBarComponent::GetSelectedSlotIndex() const
{
	return SelectedSlotIndex;
}

FBotanicusQuickBarSlot UBotanicusQuickBarComponent::GetSelectedSlot() const
{
	return GetSlot(SelectedSlotIndex);
}

UItemDataAsset* UBotanicusQuickBarComponent::GetItemDataForSlot(int32 SlotIndex) const
{
	const FBotanicusQuickBarSlot Slot = GetSlot(SlotIndex);
	if (Slot.IsEmpty() || !GetWorld())
	{
		return nullptr;
	}

	return UItemDataSubsystem::Get(this).GetItemDataAsset(Slot.ItemKey);
}

UItemDataAsset* UBotanicusQuickBarComponent::GetSelectedItemData() const
{
	return GetItemDataForSlot(SelectedSlotIndex);
}

bool UBotanicusQuickBarComponent::SetSlotItem(int32 SlotIndex, FName ItemKey)
{
	AActor* OwnerActor = GetOwner();
	if (!OwnerActor || !OwnerActor->HasAuthority() ||
		!IsValidSlotIndex(SlotIndex) ||
		!IsItemKeyValid(ItemKey))
	{
		return false;
	}

	FBotanicusQuickBarSlot& Slot = Slots[SlotIndex];
	if (Slot.ItemKey == ItemKey && !Slot.IsEmpty())
	{
		return true;
	}

	Slot.ItemKey = ItemKey;
	Slot.Quantity = 1;
	Slot.InstanceId = FGuid::NewGuid();
	OnQuickBarChanged.Broadcast();

	if (SlotIndex == SelectedSlotIndex)
	{
		BroadcastSelection();
	}

	OwnerActor->ForceNetUpdate();
	if (ABotanicusGameMode* GameMode =
		GetWorld()->GetAuthGameMode<ABotanicusGameMode>())
	{
		GameMode->ScheduleInventoryAutosave();
	}
	return true;
}

bool UBotanicusQuickBarComponent::ClearSlot(int32 SlotIndex)
{
	AActor* OwnerActor = GetOwner();
	if (!OwnerActor || !OwnerActor->HasAuthority() || !IsValidSlotIndex(SlotIndex))
	{
		return false;
	}

	if (Slots[SlotIndex].IsEmpty())
	{
		return true;
	}

	Slots[SlotIndex] = FBotanicusQuickBarSlot();
	OnQuickBarChanged.Broadcast();

	if (SlotIndex == SelectedSlotIndex)
	{
		BroadcastSelection();
	}

	OwnerActor->ForceNetUpdate();
	if (ABotanicusGameMode* GameMode =
		GetWorld()->GetAuthGameMode<ABotanicusGameMode>())
	{
		GameMode->ScheduleInventoryAutosave();
	}
	return true;
}

bool UBotanicusQuickBarComponent::AddItem(
	FName ItemKey,
	int32 Quantity,
	int32& OutSlotIndex)
{
	OutSlotIndex = INDEX_NONE;

	AActor* OwnerActor = GetOwner();
	if (!OwnerActor || !OwnerActor->HasAuthority() ||
		Quantity <= 0 ||
		!IsItemKeyValid(ItemKey))
	{
		return false;
	}

    if(ItemKey==TEXT("BoxCutter") || ItemKey==TEXT("GardenTrowel"))ItemKey=UBotanicusMultiToolComponent::ItemKey();
    if(ItemKey==UBotanicusMultiToolComponent::ItemKey())
        for(int32 I=0;I<Slots.Num();++I)if(!Slots[I].IsEmpty() && Slots[I].ItemKey==ItemKey){OutSlotIndex=I;return true;}
	int32 MaximumStack = 1;
	if (UGameInstance* GameInstance = GetWorld()->GetGameInstance())
	{
		if (const UBotanicusItemCatalogSubsystem* Catalog =
			GameInstance->GetSubsystem<
				UBotanicusItemCatalogSubsystem>())
		{
			if (const FBotanicusItemDefinition* Definition =
				Catalog->FindItem(ItemKey))
			{
				MaximumStack =
					FMath::Max(1, Definition->MaximumStack);
			}
		}
	}

	int32 AvailableCapacity = 0;
	for (const FBotanicusQuickBarSlot& Slot : Slots)
	{
		if (Slot.IsEmpty())
		{
			AvailableCapacity += MaximumStack;
		}
		else if (Slot.ItemKey == ItemKey)
		{
			AvailableCapacity +=
				FMath::Max(0, MaximumStack - Slot.Quantity);
		}
	}
	if (AvailableCapacity < Quantity)
	{
		return false;
	}

	int32 RemainingQuantity = Quantity;
	for (int32 SlotIndex = 0; SlotIndex < Slots.Num(); ++SlotIndex)
	{
		FBotanicusQuickBarSlot& Slot = Slots[SlotIndex];
		if (Slot.IsEmpty() ||
			Slot.ItemKey != ItemKey ||
			Slot.Quantity >= MaximumStack)
		{
			continue;
		}

		const int32 AddedQuantity =
			FMath::Min(
				RemainingQuantity,
				MaximumStack - Slot.Quantity);
		Slot.Quantity += AddedQuantity;
		RemainingQuantity -= AddedQuantity;
		if (OutSlotIndex == INDEX_NONE)
		{
			OutSlotIndex = SlotIndex;
		}
		if (RemainingQuantity == 0)
		{
			break;
		}
	}

	for (int32 SlotIndex = 0;
		 RemainingQuantity > 0 && SlotIndex < Slots.Num();
		 ++SlotIndex)
	{
		FBotanicusQuickBarSlot& Slot = Slots[SlotIndex];
		if (!Slot.IsEmpty())
		{
			continue;
		}

		const int32 AddedQuantity =
			FMath::Min(RemainingQuantity, MaximumStack);
		Slot.ItemKey = ItemKey;
		Slot.Quantity = AddedQuantity;
		Slot.InstanceId = FGuid::NewGuid();
		RemainingQuantity -= AddedQuantity;
		if (OutSlotIndex == INDEX_NONE)
		{
			OutSlotIndex = SlotIndex;
		}
	}

	OnQuickBarChanged.Broadcast();
	if (OutSlotIndex == SelectedSlotIndex)
	{
		BroadcastSelection();
	}
	OwnerActor->ForceNetUpdate();
	if (ABotanicusGameMode* GameMode =
		GetWorld()->GetAuthGameMode<ABotanicusGameMode>())
	{
		GameMode->ScheduleInventoryAutosave();
	}
	return RemainingQuantity == 0;
}

bool UBotanicusQuickBarComponent::AddUniqueItem(
	FName ItemKey,
	const FBotanicusCarriedItemState& State,
	int32& OutSlotIndex, FGuid PreservedInstanceId)
{
	OutSlotIndex = INDEX_NONE;
	AActor* OwnerActor = GetOwner();
	if (!OwnerActor || !OwnerActor->HasAuthority() ||
		!IsItemKeyValid(ItemKey))
	{
		return false;
	}

    if(ItemKey==TEXT("BoxCutter") || ItemKey==TEXT("GardenTrowel"))ItemKey=UBotanicusMultiToolComponent::ItemKey();
    if(ItemKey==UBotanicusMultiToolComponent::ItemKey())
        for(int32 I=0;I<Slots.Num();++I)if(!Slots[I].IsEmpty() && Slots[I].ItemKey==ItemKey){OutSlotIndex=I;return true;}
	if(PreservedInstanceId.IsValid() && Slots.ContainsByPredicate([&](const auto& S){return !S.IsEmpty() && S.InstanceId==PreservedInstanceId;}))return false;
	for (int32 SlotIndex = 0; SlotIndex < Slots.Num(); ++SlotIndex)
	{
		if (!Slots[SlotIndex].IsEmpty())
		{
			continue;
		}

		FBotanicusQuickBarSlot& Slot = Slots[SlotIndex];
		Slot.ItemKey = ItemKey;
		Slot.Quantity = 1;
		Slot.InstanceId = PreservedInstanceId.IsValid() ? PreservedInstanceId:FGuid::NewGuid();
		Slot.CarriedState = State;
		OutSlotIndex = SlotIndex;
		break;
	}

	if (OutSlotIndex == INDEX_NONE)
	{
		return false;
	}

	OnQuickBarChanged.Broadcast();
	if (OutSlotIndex == SelectedSlotIndex)
	{
		BroadcastSelection();
	}
	OwnerActor->ForceNetUpdate();
	if (ABotanicusGameMode* GameMode =
			GetWorld()->GetAuthGameMode<ABotanicusGameMode>())
	{
		GameMode->ScheduleInventoryAutosave();
	}
	return true;
}

bool UBotanicusQuickBarComponent::RemoveQuantity(int32 SlotIndex, int32 Quantity)
{
	AActor* OwnerActor = GetOwner();
	if (!OwnerActor || !OwnerActor->HasAuthority() ||
		!IsValidSlotIndex(SlotIndex) ||
		Quantity <= 0)
	{
		return false;
	}

	FBotanicusQuickBarSlot& Slot = Slots[SlotIndex];
	if (Slot.IsEmpty() || Quantity > Slot.Quantity)
	{
		return false;
	}

	Slot.Quantity -= Quantity;
	if (Slot.Quantity == 0)
	{
		Slot = FBotanicusQuickBarSlot();
	}

	OnQuickBarChanged.Broadcast();
	if (SlotIndex == SelectedSlotIndex)
	{
		BroadcastSelection();
	}

	OwnerActor->ForceNetUpdate();
	if (ABotanicusGameMode* GameMode =
		GetWorld()->GetAuthGameMode<ABotanicusGameMode>())
	{
		GameMode->ScheduleInventoryAutosave();
	}
	return true;
}

bool UBotanicusQuickBarComponent::RemoveItem(FName ItemKey, int32 Quantity)
{
	AActor* OwnerActor = GetOwner();
	if (!OwnerActor || !OwnerActor->HasAuthority() || ItemKey.IsNone() ||
		Quantity <= 0 || GetTotalQuantity(ItemKey) < Quantity)
	{
		return false;
	}

	int32 Remaining = Quantity;
	bool bSelectionChanged = false;
	for (int32 SlotIndex = 0; SlotIndex < Slots.Num() && Remaining > 0; ++SlotIndex)
	{
		FBotanicusQuickBarSlot& Slot = Slots[SlotIndex];
		if (Slot.IsEmpty() || Slot.ItemKey != ItemKey)
		{
			continue;
		}
		const int32 Removed = FMath::Min(Remaining, Slot.Quantity);
		Slot.Quantity -= Removed;
		Remaining -= Removed;
		bSelectionChanged |= SlotIndex == SelectedSlotIndex;
		if (Slot.Quantity == 0)
		{
			Slot = FBotanicusQuickBarSlot();
		}
	}

	OnQuickBarChanged.Broadcast();
	if (bSelectionChanged)
	{
		BroadcastSelection();
	}
	OwnerActor->ForceNetUpdate();
	if (ABotanicusGameMode* GameMode =
			GetWorld()->GetAuthGameMode<ABotanicusGameMode>())
	{
		GameMode->ScheduleInventoryAutosave();
	}
	return Remaining == 0;
}

bool UBotanicusQuickBarComponent::SetCarriedItemState(
	int32 SlotIndex,
	const FBotanicusCarriedItemState& State)
{
	AActor* OwnerActor = GetOwner();
	if (!OwnerActor || !OwnerActor->HasAuthority() ||
		!IsValidSlotIndex(SlotIndex) ||
		Slots[SlotIndex].IsEmpty())
	{
		return false;
	}

	Slots[SlotIndex].CarriedState = State;
	OnQuickBarChanged.Broadcast();
	if (SlotIndex == SelectedSlotIndex)
	{
		BroadcastSelection();
	}
	OwnerActor->ForceNetUpdate();
	return true;
}

bool UBotanicusQuickBarComponent::ConsumeSelectedItem(int32 Quantity)
{
	return RemoveQuantity(SelectedSlotIndex, Quantity);
}

bool UBotanicusQuickBarComponent::HasSelectedWateringCan() const
{
	const FBotanicusQuickBarSlot Slot = GetSelectedSlot();
	return !Slot.IsEmpty() && (Slot.ItemKey == TEXT("WateringCan") || Slot.ItemKey == TEXT("WaterBucket"));
}

float UBotanicusQuickBarComponent::GetSelectedWateringCanWaterLevel() const
{
	if (!HasSelectedWateringCan())
	{
		return 0.0f;
	}

	const FBotanicusCarriedItemState& State =
		Slots[SelectedSlotIndex].CarriedState;
	// Old saves did not serialize the reservoir because the watering can used
	// to be carried as a separate actor. Treat those instances as full.
	return State.bHasWateringCanState
		? FMath::Clamp(State.WateringCanWaterLevel, 0.0f, 1.0f)
		: 1.0f;
}

bool UBotanicusQuickBarComponent::ConsumeSelectedWateringCanWater(
	float Amount)
{
	AActor* OwnerActor = GetOwner();
	if (!OwnerActor || !OwnerActor->HasAuthority() ||
		Amount <= 0.0f || !HasSelectedWateringCan())
	{
		return false;
	}

	FBotanicusCarriedItemState& State =
		Slots[SelectedSlotIndex].CarriedState;
	const float PreviousLevel = State.bHasWateringCanState
		? FMath::Clamp(State.WateringCanWaterLevel, 0.0f, 1.0f)
		: 1.0f;
	if (PreviousLevel <= KINDA_SMALL_NUMBER)
	{
		return false;
	}

	State.bHasWateringCanState = true;
	const float CapacityMultiplier = GetSelectedSlot().ItemKey == TEXT("WaterBucket") ? 3.f : 1.f;
	State.WateringCanWaterLevel = FMath::Max(0.0f, PreviousLevel - Amount * CapacityMultiplier);
	OnQuickBarChanged.Broadcast();
	BroadcastSelection();
	OwnerActor->ForceNetUpdate();
	if (ABotanicusGameMode* GameMode =
		GetWorld()->GetAuthGameMode<ABotanicusGameMode>())
	{
		GameMode->ScheduleInventoryAutosave();
	}
	return true;
}

bool UBotanicusQuickBarComponent::AddSelectedWateringCanWater(float Amount)
{
	AActor* OwnerActor = GetOwner();
	if (!OwnerActor || !OwnerActor->HasAuthority() ||
		Amount <= 0.0f || !HasSelectedWateringCan())
	{
		return false;
	}

	FBotanicusCarriedItemState& State =
		Slots[SelectedSlotIndex].CarriedState;
	const float PreviousLevel = State.bHasWateringCanState
		? FMath::Clamp(State.WateringCanWaterLevel, 0.0f, 1.0f)
		: 1.0f;
	if (PreviousLevel >= 1.0f - KINDA_SMALL_NUMBER)
	{
		return false;
	}

	State.bHasWateringCanState = true;
	State.WateringCanWaterLevel =
		FMath::Clamp(PreviousLevel + Amount, 0.0f, 1.0f);
	OnQuickBarChanged.Broadcast();
	BroadcastSelection();
	OwnerActor->ForceNetUpdate();
	if (ABotanicusGameMode* GameMode =
		GetWorld()->GetAuthGameMode<ABotanicusGameMode>())
	{
		GameMode->ScheduleInventoryAutosave();
	}
	return true;
}

int32 UBotanicusQuickBarComponent::GetTotalQuantity(FName ItemKey) const
{
	if (ItemKey.IsNone())
	{
		return 0;
	}

	int32 TotalQuantity = 0;
	for (const FBotanicusQuickBarSlot& Slot : Slots)
	{
		if (!Slot.IsEmpty() && Slot.ItemKey == ItemKey)
		{
			TotalQuantity += Slot.Quantity;
		}
	}

	return TotalQuantity;
}

void UBotanicusQuickBarComponent::ApplySavedState(
	const TArray<FBotanicusQuickBarSlot>& SavedSlots,
	int32 SavedSelectedSlotIndex)
{
	AActor* OwningActor = GetOwner();
	if (!OwningActor || !OwningActor->HasAuthority())
	{
		return;
	}

	Slots.SetNum(SlotCount);
	for (int32 SlotIndex = 0; SlotIndex < SlotCount; ++SlotIndex)
	{
		if (!SavedSlots.IsValidIndex(SlotIndex) ||
			SavedSlots[SlotIndex].IsEmpty() ||
			!IsItemKeyValid(SavedSlots[SlotIndex].ItemKey))
		{
			Slots[SlotIndex] = FBotanicusQuickBarSlot();
			continue;
		}

		Slots[SlotIndex] = SavedSlots[SlotIndex];
		if (!Slots[SlotIndex].InstanceId.IsValid())
		{
			Slots[SlotIndex].InstanceId = FGuid::NewGuid();
		}
	}

	SelectedSlotIndex = FMath::Clamp(
		SavedSelectedSlotIndex,
		0,
		SlotCount - 1);
    NormalizeMultiToolSlots();
	OnQuickBarChanged.Broadcast();
	BroadcastSelection();
}

void UBotanicusQuickBarComponent::SelectSlot(int32 SlotIndex)
{
	if (!IsValidSlotIndex(SlotIndex) || !CanLocallyControlQuickBar())
	{
		return;
	}
	const APawn* OwnerPawn = Cast<APawn>(GetOwner());
	const ABotanicusPlayerController* BotanicusController = OwnerPawn
		? Cast<ABotanicusPlayerController>(OwnerPawn->GetController())
		: nullptr;
	if (BotanicusController &&
		BotanicusController->IsMovingWorldItemOutsideInventory())
	{
		return;
	}

	if (auto* Tool = GetOwner()->FindComponentByClass<UBotanicusMultiToolComponent>())
		Tool->NotifyManualSelection(Slots[SlotIndex].ItemKey == UBotanicusMultiToolComponent::ItemKey());
	SetSelectedSlotInternal(SlotIndex);

	if (GetOwner() && !GetOwner()->HasAuthority())
	{
		ServerSelectSlot(SlotIndex);
	}
}

void UBotanicusQuickBarComponent::SelectNextSlot()
{
	const APawn* OwnerPawn = Cast<APawn>(GetOwner());
	const ABotanicusPlayerController* BotanicusController =
		OwnerPawn
			? Cast<ABotanicusPlayerController>(OwnerPawn->GetController())
			: nullptr;
	if (BotanicusController &&
		BotanicusController->IsQuickBarInputBlocked())
	{
		return;
	}

	SelectSlot((SelectedSlotIndex + 1) % SlotCount);
}

void UBotanicusQuickBarComponent::SelectPreviousSlot()
{
	const APawn* OwnerPawn = Cast<APawn>(GetOwner());
	const ABotanicusPlayerController* BotanicusController =
		OwnerPawn
			? Cast<ABotanicusPlayerController>(OwnerPawn->GetController())
			: nullptr;
	if (BotanicusController &&
		BotanicusController->IsQuickBarInputBlocked())
	{
		return;
	}

	SelectSlot((SelectedSlotIndex - 1 + SlotCount) % SlotCount);
}

void UBotanicusQuickBarComponent::SelectSlotAuthoritative(
	int32 SlotIndex)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() ||
		!IsValidSlotIndex(SlotIndex))
	{
		return;
	}

	SetSelectedSlotInternal(SlotIndex);
}

void UBotanicusQuickBarComponent::RequestSwapSlots(
	int32 SourceSlotIndex,
	int32 TargetSlotIndex)
{
	if (!CanLocallyControlQuickBar() ||
		!IsValidSlotIndex(SourceSlotIndex) ||
		!IsValidSlotIndex(TargetSlotIndex) ||
		SourceSlotIndex == TargetSlotIndex ||
		Slots[SourceSlotIndex].IsEmpty())
	{
		return;
	}

	if (GetOwner() && GetOwner()->HasAuthority())
	{
		ServerSwapSlots_Implementation(
			SourceSlotIndex,
			TargetSlotIndex);
	}
	else
	{
		ServerSwapSlots(SourceSlotIndex, TargetSlotIndex);
	}
}

bool UBotanicusQuickBarComponent::SwapSlotsAuthoritative(
	int32 SourceSlotIndex,
	int32 TargetSlotIndex)
{
	AActor* OwnerActor = GetOwner();
	if (!OwnerActor || !OwnerActor->HasAuthority() ||
		!IsValidSlotIndex(SourceSlotIndex) ||
		!IsValidSlotIndex(TargetSlotIndex) ||
		SourceSlotIndex == TargetSlotIndex ||
		Slots[SourceSlotIndex].IsEmpty())
	{
		return false;
	}

	Swap(Slots[SourceSlotIndex], Slots[TargetSlotIndex]);
	if (SelectedSlotIndex == SourceSlotIndex)
	{
		SelectedSlotIndex = TargetSlotIndex;
	}
	else if (SelectedSlotIndex == TargetSlotIndex)
	{
		SelectedSlotIndex = SourceSlotIndex;
	}

	OnQuickBarChanged.Broadcast();
	BroadcastSelection();
	OwnerActor->ForceNetUpdate();
	if (ABotanicusGameMode* GameMode =
			GetWorld()->GetAuthGameMode<ABotanicusGameMode>())
	{
		GameMode->ScheduleInventoryAutosave();
	}
	return true;
}

void UBotanicusQuickBarComponent::ActivateSelectedSlot()
{
	if (!CanLocallyControlQuickBar() || GetSelectedSlot().IsEmpty())
	{
		return;
	}
	const APawn* OwnerPawn = Cast<APawn>(GetOwner());
	const ABotanicusPlayerController* BotanicusController = OwnerPawn
		? Cast<ABotanicusPlayerController>(OwnerPawn->GetController())
		: nullptr;
	if (BotanicusController &&
		BotanicusController->IsMovingWorldItemOutsideInventory())
	{
		return;
	}

	if (GetOwner() && GetOwner()->HasAuthority())
	{
		ActivateSelectedSlotOnServer();
	}
	else
	{
		ServerActivateSelectedSlot();
	}
}

void UBotanicusQuickBarComponent::SelectSlot1()
{
	SelectSlot(0);
}

void UBotanicusQuickBarComponent::SelectSlot2()
{
	SelectSlot(1);
}

void UBotanicusQuickBarComponent::SelectSlot3()
{
	SelectSlot(2);
}

void UBotanicusQuickBarComponent::SelectSlot4()
{
	SelectSlot(3);
}

void UBotanicusQuickBarComponent::SelectSlot5()
{
	SelectSlot(4);
}

void UBotanicusQuickBarComponent::SelectSlot6()
{
	SelectSlot(5);
}

void UBotanicusQuickBarComponent::SelectSlot7()
{
	SelectSlot(6);
}

void UBotanicusQuickBarComponent::SelectSlot8()
{
	SelectSlot(7);
}

void UBotanicusQuickBarComponent::SelectSlot9()
{
	SelectSlot(8);
}

void UBotanicusQuickBarComponent::SelectSlot10()
{
	SelectSlot(9);
}

bool UBotanicusQuickBarComponent::IsValidSlotIndex(int32 SlotIndex) const
{
	return Slots.IsValidIndex(SlotIndex) && SlotIndex >= 0 && SlotIndex < SlotCount;
}

bool UBotanicusQuickBarComponent::IsItemKeyValid(FName ItemKey) const
{
	if (ItemKey.IsNone() || !GetWorld())
	{
		return false;
	}

	const UGameInstance* GameInstance = GetWorld()->GetGameInstance();
	const UBotanicusItemCatalogSubsystem* Catalog =
		GameInstance
			? GameInstance->GetSubsystem<
				UBotanicusItemCatalogSubsystem>()
			: nullptr;
	const FBotanicusItemDefinition* Definition =
		Catalog ? Catalog->FindItem(ItemKey) : nullptr;
	if (Definition)
	{
		return Definition->WeightClass ==
			EBotanicusItemWeightClass::Hotbar;
	}

	// ItemData enriches an item with its icon and authored mesh, but native
	// Botanicus catalogue items must remain usable before their optional
	// DataAsset is created (notably the elemental seed packets).
	return UItemDataSubsystem::Get(this).IsKeyValid(ItemKey);
}

bool UBotanicusQuickBarComponent::CanLocallyControlQuickBar() const
{
	const APawn* OwnerPawn = Cast<APawn>(GetOwner());
	if (!OwnerPawn || !OwnerPawn->IsLocallyControlled())
	{
		return false;
	}

	return true;
}

void UBotanicusQuickBarComponent::SetSelectedSlotInternal(int32 SlotIndex)
{
	if (!IsValidSlotIndex(SlotIndex) || SelectedSlotIndex == SlotIndex)
	{
		return;
	}

	SelectedSlotIndex = SlotIndex;
	BroadcastSelection();

	if (GetOwner() && GetOwner()->HasAuthority())
	{
		GetOwner()->ForceNetUpdate();
	}
}

void UBotanicusQuickBarComponent::BroadcastSelection()
{
	const FBotanicusQuickBarSlot Slot = GetSelectedSlot();
	if (GetOwner()->HasAuthority())
	{
		const FName ItemKey = Slot.IsEmpty() ? NAME_None : Slot.ItemKey;
		const uint8 BucketFill = ItemKey == TEXT("WaterBucket")
			? static_cast<uint8>(FMath::RoundToInt(GetSelectedWateringCanWaterLevel() * 255.f)) : 0;
		if (ObservedEquippedItem != ItemKey || ObservedBucketFill != BucketFill)
		{
			ObservedEquippedItem = ItemKey;
			ObservedBucketFill = BucketFill;
			OnRep_ObservedEquippedItem();
		}
	}
	OnSelectedSlotChanged.Broadcast(SelectedSlotIndex, Slot);
}

void UBotanicusQuickBarComponent::OnRep_ObservedEquippedItem()
{
	if (ABotanicusCharacter* Character = Cast<ABotanicusCharacter>(GetOwner()))
		Character->SetObservedQuickBarItem(ObservedEquippedItem);
}

void UBotanicusQuickBarComponent::ActivateSelectedSlotOnServer()
{
	AActor* OwnerActor = GetOwner();
	if (!OwnerActor || !OwnerActor->HasAuthority() ||
		!IsValidSlotIndex(SelectedSlotIndex))
	{
		return;
	}
	const APawn* OwnerPawn = Cast<APawn>(OwnerActor);
	const ABotanicusPlayerController* BotanicusController = OwnerPawn
		? Cast<ABotanicusPlayerController>(OwnerPawn->GetController())
		: nullptr;
	if (BotanicusController &&
		BotanicusController->IsMovingWorldItemOutsideInventory())
	{
		return;
	}

	const FBotanicusQuickBarSlot Slot = Slots[SelectedSlotIndex];
	if (Slot.IsEmpty() || !IsItemKeyValid(Slot.ItemKey))
	{
		return;
	}

	OnSlotActivated.Broadcast(SelectedSlotIndex, Slot);
}

void UBotanicusQuickBarComponent::OnRep_Slots()
{
	if (Slots.Num() != SlotCount)
	{
		Slots.SetNum(SlotCount);
	}

	for (FBotanicusQuickBarSlot& Slot : Slots)
	{
		if (Slot.IsEmpty())
		{
			Slot = FBotanicusQuickBarSlot();
		}
	}

	OnQuickBarChanged.Broadcast();
	BroadcastSelection();
}

void UBotanicusQuickBarComponent::OnRep_SelectedSlotIndex()
{
	SelectedSlotIndex = FMath::Clamp(SelectedSlotIndex, 0, SlotCount - 1);
	BroadcastSelection();
}

void UBotanicusQuickBarComponent::ServerSelectSlot_Implementation(int32 SlotIndex)
{
	const APawn* OwnerPawn = Cast<APawn>(GetOwner());
	const ABotanicusPlayerController* BotanicusController = OwnerPawn
		? Cast<ABotanicusPlayerController>(OwnerPawn->GetController())
		: nullptr;
	if (IsValidSlotIndex(SlotIndex) &&
		(!BotanicusController ||
		 !BotanicusController->IsMovingWorldItemOutsideInventory()))
	{
		if (auto* Tool = GetOwner()->FindComponentByClass<UBotanicusMultiToolComponent>())
			Tool->NotifyManualSelection(Slots[SlotIndex].ItemKey == UBotanicusMultiToolComponent::ItemKey());
		SetSelectedSlotInternal(SlotIndex);
	}
}

void UBotanicusQuickBarComponent::ServerActivateSelectedSlot_Implementation()
{
	ActivateSelectedSlotOnServer();
}

void UBotanicusQuickBarComponent::ServerSwapSlots_Implementation(
	int32 SourceSlotIndex,
	int32 TargetSlotIndex)
{
	SwapSlotsAuthoritative(SourceSlotIndex, TargetSlotIndex);
}

bool UBotanicusQuickBarComponent::NormalizeMultiToolSlots()
{
    if(!GetOwner() || !GetOwner()->HasAuthority())return false;
    const FName Key=UBotanicusMultiToolComponent::ItemKey();
    int32 Tool=INDEX_NONE,Replacement=INDEX_NONE;bool bChanged=false,bSelectedLegacy=false;
    for(int32 I=0;I<Slots.Num();++I)
        if(!Slots[I].IsEmpty() && Slots[I].ItemKey==Key && Tool==INDEX_NONE)Tool=I;
    for(int32 I=0;I<Slots.Num();++I)
    {
        auto& S=Slots[I];if(S.IsEmpty())continue;
        const bool bLegacy=S.ItemKey==TEXT("BoxCutter") || S.ItemKey==TEXT("GardenTrowel");
        if(bLegacy || (S.ItemKey==Key && I!=Tool))
        {
            bSelectedLegacy|=SelectedSlotIndex==I;
            if(Replacement==INDEX_NONE)Replacement=I;
            S=FBotanicusQuickBarSlot();bChanged=true;
        }
    }
    if(Tool==INDEX_NONE)
    {
        if(Replacement==INDEX_NONE)for(int32 I=0;I<Slots.Num();++I)if(Slots[I].IsEmpty()){Replacement=I;break;}
        if(Replacement!=INDEX_NONE && IsItemKeyValid(Key))
        {auto& S=Slots[Replacement];S.ItemKey=Key;S.Quantity=1;S.InstanceId=FGuid::NewGuid();Tool=Replacement;bChanged=true;}
    }
    if(Tool!=INDEX_NONE && bSelectedLegacy)SelectedSlotIndex=Tool;
    if(bChanged){OnQuickBarChanged.Broadcast();BroadcastSelection();GetOwner()->ForceNetUpdate();}
    return Tool!=INDEX_NONE;
}
