#include "Deliveroohrooh/BotanicusDeliveryOrderManager.h"

#include "BotanicusGameState.h"
#include "Deliveroohrooh/BotanicusDeliveryOrderActors.h"
#include "Deliveroohrooh/BotanicusDeliveryOrderSettings.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Sales/BotanicusCommercialCarnivore.h"

using EOrderState = EBotanicusDeliveryOrderState;
using EDeposit = EBotanicusDeliveryDepositResult;
using EPackaging = EBotanicusOrderPackagingRequirement;

const ABotanicusDeliveryPickupZone* ABotanicusDeliveryOrderManager::FindPickupZone(FName ZoneId) const
{
	if (ZoneId.IsNone())
		return nullptr;
	for (TActorIterator<ABotanicusDeliveryPickupZone> It(GetWorld()); It; ++It)
		if (It->ZoneId == ZoneId)
			return *It;
	return nullptr;
}

EDeposit ABotanicusDeliveryOrderManager::ResolveAssignment(FName ZoneId, FName PlantKey, EPackaging Packaging,
	int32& OrderIndex, int32& LineIndex) const
{
	OrderIndex = INDEX_NONE;
	LineIndex = INDEX_NONE;
	bool bCorrectPackaging = false;
	bool bOtherPackagingNeedsUnit = false;
	const double Now = ServerNow();
	for (int32 Index = 0; Index < Orders.Num(); ++Index)
	{
		const auto& Order = Orders[Index];
		if (!IsPreparing(Order.State) || Order.DeadlineServerSeconds <= Now ||
			(!Order.ZoneId.IsNone() && Order.ZoneId != ZoneId))
			continue;

		for (int32 IndexOfLine = 0; IndexOfLine < Order.Lines.Num(); ++IndexOfLine)
		{
			const auto& Line = Order.Lines[IndexOfLine];
			if (Line.PlantKey != PlantKey)
				continue;
			if (Line.Packaging != Packaging)
			{
				bOtherPackagingNeedsUnit |= Line.Deposited < Line.Required;
				continue;
			}
			bCorrectPackaging = true;
			if (Line.Deposited >= Line.Required)
				continue;

			const auto* Current = Orders.IsValidIndex(OrderIndex) ? &Orders[OrderIndex] : nullptr;
			if (!Current || Order.DeadlineServerSeconds < Current->DeadlineServerSeconds ||
				(Order.DeadlineServerSeconds == Current->DeadlineServerSeconds && Order.Id < Current->Id))
			{
				OrderIndex = Index;
				LineIndex = IndexOfLine;
			}
		}
	}
	if (OrderIndex != INDEX_NONE)
		return EDeposit::Accepted;
	if (bOtherPackagingNeedsUnit)
		return Packaging == EPackaging::HarvestedOnly ? EDeposit::NeedsSalePot : EDeposit::NeedsNoPot;
	return bCorrectPackaging ? EDeposit::QuantityReached : EDeposit::NotRequested;
}

EDeposit ABotanicusDeliveryOrderManager::EvaluateDeposit(FName ZoneId, FName PlantKey, EPackaging Packaging) const
{
	int32 OrderIndex, LineIndex;
	return ResolveAssignment(ZoneId, PlantKey, Packaging, OrderIndex, LineIndex);
}

const FBotanicusDeliveryDeposit* ABotanicusDeliveryOrderManager::GetDeposit(FGuid PlantId) const
{
	return Deposits.FindByPredicate([PlantId](const auto& Entry) { return Entry.PlantId == PlantId; });
}

bool ABotanicusDeliveryOrderManager::DepositPlant(FName ZoneId, FGuid PlantId, AActor* Plant, FGuid& OutOrderId)
{
	OutOrderId.Invalidate();
	auto* Item = Cast<ABotanicusPlaceableItemActor>(Plant);
	const auto* Zone = FindPickupZone(ZoneId);
	if (!HasAuthority() || !Zone || !IsValid(Item) || !PlantId.IsValid() || GetDeposit(PlantId) ||
		Item->GetDeliveryObjectId() != PlantId || Item->GetDeliveryPlatform() != ZoneId ||
		Zone->GetOccupant(Item->GetDeliverySlot()) != Item || Item->ActorHasTag(ShipmentLockedTag))
		return false;

	FName Key;
	EPackaging Packaging;
	int32 OrderIndex, LineIndex;
	if (Zone->InspectItem(*Item, Key, Packaging) != EDeposit::Accepted ||
		ResolveAssignment(ZoneId, Key, Packaging, OrderIndex, LineIndex) != EDeposit::Accepted)
		return false;

	auto& Order = Orders[OrderIndex];
	OutOrderId = Order.Id;
	Order.ZoneId = ZoneId;
	++Order.Lines[LineIndex].Deposited;
	auto& Entry = Deposits.AddDefaulted_GetRef();
	Entry.PlantId = PlantId;
	Entry.OrderId = Order.Id;
	Entry.PlantKey = Key;
	Entry.LineIndex = LineIndex;
	Entry.Packaging = Packaging;
	Entry.Slot = Item->GetDeliverySlot();
	if (Packaging == EPackaging::SalePotRequired)
		Entry.PotId = PlantId;
	DepositActors.Add(PlantId, Item);
	ChangeOrder(Order, IsComplete(Order) ? EOrderState::ReadyForPickup : EOrderState::Preparing);
	UpdateZone(ZoneId);
	return true;
}

bool ABotanicusDeliveryOrderManager::WithdrawPlant(FGuid PlantId)
{
	if (!HasAuthority())
		return false;
	const int32 Index = Deposits.IndexOfByPredicate([PlantId](const auto& Entry) { return Entry.PlantId == PlantId; });
	if (Index == INDEX_NONE || Deposits[Index].bLocked)
		return false;

	const auto Deposit = Deposits[Index];
	auto* Order = FindOrder(Deposit.OrderId);
	if (!Order || !IsPreparing(Order->State) || !Order->Lines.IsValidIndex(Deposit.LineIndex))
		return false;

	auto& Line = Order->Lines[Deposit.LineIndex];
	Line.Deposited = FMath::Max(0, Line.Deposited - 1);
	Deposits.RemoveAtSwap(Index);
	DepositActors.Remove(PlantId);
	const FName ZoneId = Order->ZoneId;
	if (!Order->Lines.ContainsByPredicate([](const auto& Entry) { return Entry.Deposited > 0; }))
		Order->ZoneId = NAME_None;
	ChangeOrder(*Order, EOrderState::Preparing);
	UpdateZone(ZoneId);
	return true;
}

bool ABotanicusDeliveryOrderManager::HasValidDeposit(const FBotanicusDeliveryDeposit& Entry,
	const ABotanicusDeliveryPickupZone& Zone) const
{
	const auto* Item = Cast<ABotanicusPlaceableItemActor>(DepositActors.FindRef(Entry.PlantId).Get());
	FName Plant;
	EPackaging Packaging;
	return IsValid(Item) && Item->GetDeliveryObjectId() == Entry.PlantId &&
		Item->GetDeliveryPlatform() == Zone.ZoneId && Item->GetDeliverySlot() == Entry.Slot &&
		Zone.GetOccupant(Entry.Slot) == Item &&
		Zone.ResolveSlot(Item->GetActorLocation()) == Entry.Slot &&
		Zone.InspectItem(*Item, Plant, Packaging) == EDeposit::Accepted &&
		Plant == Entry.PlantKey && Packaging == Entry.Packaging;
}

bool ABotanicusDeliveryOrderManager::RebindDepositedPlant(FGuid PlantId, AActor* Plant)
{
	if (!HasAuthority() || !IsValid(Plant) || !GetDeposit(PlantId) || DepositActors.FindRef(PlantId).IsValid())
		return false;
	const auto* Entry = GetDeposit(PlantId);
	const auto* Order = FindOrder(Entry->OrderId);
	const auto* Zone = Order ? FindPickupZone(Order->ZoneId) : nullptr;
	if (!Zone)
		return false;

	DepositActors.Add(PlantId, Plant);
	if (HasValidDeposit(*Entry, *Zone))
		return true;
	DepositActors.Remove(PlantId);
	return false;
}

void ABotanicusDeliveryOrderManager::ReconcilePlatform(ABotanicusDeliveryPickupZone& Zone)
{
	if (!HasAuthority())
		return;

	TArray<FGuid> Missing;
	for (const auto& Entry : Deposits)
	{
		const auto* Order = FindOrder(Entry.OrderId);
		if (!Entry.bLocked && Order && Order->ZoneId == Zone.ZoneId && !HasValidDeposit(Entry, Zone))
			Missing.Add(Entry.PlantId);
	}
	for (FGuid Id : Missing)
		WithdrawPlant(Id);

	for (AActor* Actor : Zone.GetDepositedActors())
	{
		auto& Item = *CastChecked<ABotanicusPlaceableItemActor>(Actor);
		const FGuid Id = Item.GetDeliveryObjectId();
		if (Zone.ResolveSlot(Item.GetActorLocation()) != Item.GetDeliverySlot())
		{
			if (!Item.ActorHasTag(ShipmentLockedTag))
				Zone.ReleaseOccupant(Item.GetDeliverySlot());
		}
		else if (!GetDeposit(Id))
		{
			FGuid Assigned;
			DepositPlant(Zone.ZoneId, Id, &Item, Assigned);
		}
	}
}

bool ABotanicusDeliveryOrderManager::GetShipment(FName ZoneId, FBotanicusDeliveryShipment& OutShipment) const
{
	const auto* Shipment = Shipments.FindByPredicate([ZoneId](const auto& Entry) { return Entry.ZoneId == ZoneId; });
	if (!Shipment)
		return false;
	OutShipment = *Shipment;
	return true;
}

void ABotanicusDeliveryOrderManager::UpdateZone(FName ZoneId)
{
	const auto* Zone = FindPickupZone(ZoneId);
	if (!Zone)
		return;
	const int32 Index = Shipments.IndexOfByPredicate([ZoneId](const auto& Shipment) { return Shipment.ZoneId == ZoneId; });
	if (Index != INDEX_NONE && (Shipments[Index].Id.IsValid() || Zone->GetActiveDrone()))
		return;
	const bool bReady = Orders.ContainsByPredicate([ZoneId](const auto& Order)
	{
		return Order.ZoneId == ZoneId && Order.State == EOrderState::ReadyForPickup;
	});
	if (bReady && Index == INDEX_NONE)
	{
		auto& Batch = Shipments.AddDefaulted_GetRef();
		const float DefaultDelay = Settings ? Settings->DroneDelaySeconds : 5.f;
		Batch.ZoneId = ZoneId;
		Batch.PickupServerSeconds = ServerNow() + FMath::Max(.1f, Zone->bOverrideDroneDelay ? Zone->DroneDelaySeconds : DefaultDelay);
	}
	else if (!bReady && Index != INDEX_NONE)
		Shipments.RemoveAtSwap(Index);
	ForceNetUpdate();
}

bool ABotanicusDeliveryOrderManager::CollectValidOrderPlants(const FBotanicusDeliveryOrder& Order,
	const ABotanicusDeliveryPickupZone& Zone, TArray<ABotanicusPlaceableItemActor*>& Plants) const
{
	if (Order.State != EOrderState::ReadyForPickup || Order.ZoneId != Zone.ZoneId ||
		Order.DeadlineServerSeconds <= ServerNow() || !IsComplete(Order))
		return false;

	TArray<int32, TInlineAllocator<8>> Counts;
	Counts.Init(0, Order.Lines.Num());
	TArray<ABotanicusPlaceableItemActor*> ValidPlants;
	for (const auto& Entry : Deposits)
	{
		if (Entry.OrderId != Order.Id)
			continue;
		if (Entry.bLocked || !Order.Lines.IsValidIndex(Entry.LineIndex) || !HasValidDeposit(Entry, Zone))
			return false;
		const auto& Line = Order.Lines[Entry.LineIndex];
		if (Line.PlantKey != Entry.PlantKey || Line.Packaging != Entry.Packaging ||
			++Counts[Entry.LineIndex] > Line.Required ||
			(Entry.Packaging == EPackaging::SalePotRequired && Entry.PotId != Entry.PlantId))
			return false;
		ValidPlants.Add(CastChecked<ABotanicusPlaceableItemActor>(DepositActors.FindRef(Entry.PlantId).Get()));
	}
	for (int32 Index = 0; Index < Counts.Num(); ++Index)
		if (Counts[Index] != Order.Lines[Index].Required)
			return false;
	Plants.Append(ValidPlants);
	return true;
}

TArray<AActor*> ABotanicusDeliveryOrderManager::GetPendingPickupActors(FName ZoneId) const
{
	TArray<AActor*> Result;
	FBotanicusDeliveryShipment Batch;
	const auto* Zone = HasAuthority() ? FindPickupZone(ZoneId) : nullptr;
	if (!Zone || !GetShipment(ZoneId, Batch) || ServerNow() < Batch.PickupServerSeconds)
		return Result;

	if (Batch.Id.IsValid())
	{
		for (const auto& Entry : Deposits)
			if (Entry.bLocked && Batch.OrderIds.Contains(Entry.OrderId))
				if (auto* Item = DepositActors.FindRef(Entry.PlantId).Get())
					Result.Add(Item);
	}
	else
	{
		TArray<ABotanicusPlaceableItemActor*> Plants;
		for (const auto& Order : Orders)
			CollectValidOrderPlants(Order, *Zone, Plants);
		for (auto* Item : Plants)
			Result.Add(Item);
	}
	return Result;
}

void ABotanicusDeliveryOrderManager::RetryPickup(FName ZoneId)
{
	if (!HasAuthority())
		return;
	Shipments.RemoveAllSwap([ZoneId](const auto& Batch) { return Batch.ZoneId == ZoneId && !Batch.Id.IsValid(); });
	UpdateZone(ZoneId);
}

void ABotanicusDeliveryOrderManager::SetDepositLocked(FBotanicusDeliveryDeposit& Entry, bool bLocked)
{
	Entry.bLocked = bLocked;
	if (auto* Item = DepositActors.FindRef(Entry.PlantId).Get())
	{
		if (bLocked)
			Item->Tags.AddUnique(ShipmentLockedTag);
		else
			Item->Tags.Remove(ShipmentLockedTag);
		if (auto* Carnivore = ABotanicusCommercialCarnivore::ForContainer(Item))
			Carnivore->SetInPlayerTransport(bLocked, true);
	}
}

bool ABotanicusDeliveryOrderManager::BeginLoading(ABotanicusDeliveryPickupZone& Zone, FGuid& ShipmentId,
	TArray<FGuid>& OrderIds, TArray<ABotanicusPlaceableItemActor*>& Plants)
{
	ShipmentId.Invalidate();
	OrderIds.Reset();
	Plants.Reset();
	if (!HasAuthority() || !Zone.GetActiveDrone())
		return false;

	ExpireOrders();
	ReconcilePlatform(Zone);
	auto* Batch = Shipments.FindByPredicate([&Zone](const auto& Entry) { return Entry.ZoneId == Zone.ZoneId; });
	if (!Batch || Batch->Id.IsValid() || ServerNow() < Batch->PickupServerSeconds)
		return false;
	for (const auto& Order : Orders)
		if (CollectValidOrderPlants(Order, Zone, Plants))
			OrderIds.Add(Order.Id);

	if (OrderIds.IsEmpty())
		return false;
	ShipmentId = FGuid::NewGuid();
	Batch->Id = ShipmentId;
	Batch->OrderIds = OrderIds;
	for (auto& Entry : Deposits)
		if (OrderIds.Contains(Entry.OrderId))
			SetDepositLocked(Entry, true);

	for (FGuid Id : OrderIds)
	{
		auto& Order = *FindOrder(Id);
		Order.ShipmentId = ShipmentId;
		Order.LockedRemainingSeconds = GetRemainingSeconds(Id);
		ChangeOrder(Order, EOrderState::Loading);
	}
	return true;
}

bool ABotanicusDeliveryOrderManager::CancelLoading(FGuid ShipmentId)
{
	if (!HasAuthority() || !ShipmentId.IsValid())
		return false;
	const int32 Index = Shipments.IndexOfByPredicate([ShipmentId](const auto& Entry) { return Entry.Id == ShipmentId; });
	if (Index == INDEX_NONE)
		return false;
	const auto Batch = Shipments[Index];
	if (Batch.OrderIds.ContainsByPredicate([this](FGuid Id)
		{ const auto* Order = FindOrder(Id); return !Order || (Order->State != EOrderState::Loading && Order->State != EOrderState::InTransit); }))
		return false;
	Shipments.RemoveAtSwap(Index);
	for (auto& Entry : Deposits)
		if (Batch.OrderIds.Contains(Entry.OrderId))
			SetDepositLocked(Entry, false);
	for (FGuid Id : Batch.OrderIds)
	{
		auto* Order = FindOrder(Id);
		Order->DeadlineServerSeconds = ServerNow() + FMath::Max(UE_DOUBLE_SMALL_NUMBER, Order->LockedRemainingSeconds);
		Order->LockedRemainingSeconds = 0.;
		Order->ShipmentId.Invalidate();
		ChangeOrder(*Order, EOrderState::ReadyForPickup);
	}
	if (auto* Zone = const_cast<ABotanicusDeliveryPickupZone*>(FindPickupZone(Batch.ZoneId)))
		ReconcilePlatform(*Zone);
	UpdateZone(Batch.ZoneId);
	return true;
}

bool ABotanicusDeliveryOrderManager::MarkShipmentInTransit(FGuid ShipmentId)
{
	if (!HasAuthority() || !ShipmentId.IsValid())
		return false;
	const auto* Shipment = Shipments.FindByPredicate([ShipmentId](const auto& Entry) { return Entry.Id == ShipmentId; });
	if (!Shipment || Shipment->OrderIds.ContainsByPredicate([this](FGuid Id)
		{ const auto* Order = FindOrder(Id); return !Order || Order->State != EOrderState::Loading; }))
		return false;
	for (FGuid Id : Shipment->OrderIds)
		ChangeOrder(*FindOrder(Id), EOrderState::InTransit);
	return true;
}

bool ABotanicusDeliveryOrderManager::CompleteShipment(const ABotanicusDeliveryDrone& Drone)
{
	auto* State = Shop();
	if (!HasAuthority() || !State || !Drone.ShipmentId.IsValid() ||
		Drone.GetPhase() != EBotanicusDeliveryDronePhase::Departing)
		return false;

	const int32 Index = Shipments.IndexOfByPredicate([&Drone](const auto& Entry) { return Entry.Id == Drone.ShipmentId; });
	if (Index == INDEX_NONE)
		return false;
	const auto Shipment = Shipments[Index];
	auto* Zone = const_cast<ABotanicusDeliveryPickupZone*>(FindPickupZone(Shipment.ZoneId));
	if (!Zone || Zone->GetActiveDrone() != &Drone || Shipment.OrderIds.IsEmpty() ||
		Shipment.OrderIds.ContainsByPredicate([this, &Shipment](FGuid Id)
		{
			const auto* Order = FindOrder(Id);
			return !Order || Order->State != EOrderState::InTransit || Order->ShipmentId != Shipment.Id;
		}))
		return false;

	const int32 Before = State->GetSharedFunds();
	int64 Reward = 0;
	for (const FGuid Id : Shipment.OrderIds)
		Reward += FindOrder(Id)->TotalCredits;
	if (Reward > MAX_int32 - static_cast<int64>(Before))
		return false;

	// Save and replication are deferred to the next tick, after the whole lot is committed.
	for (const auto& Entry : Deposits)
		if (Entry.bLocked && Shipment.OrderIds.Contains(Entry.OrderId))
			Zone->ReleaseOccupant(Entry.Slot);
	for (FGuid Id : Shipment.OrderIds)
	{
		auto* Order = FindOrder(Id);
		EndOrder(*Order, EOrderState::Completed, Order->SuccessReputationPoints, true);
	}
	Shipments.RemoveAtSwap(Index);
	UpdateZone(Shipment.ZoneId);

	const FString Notice = FText::Format(
		NSLOCTEXT("Deliveroohrooh", "ShipmentNotice", "Deliveroohrooh — {0} {0}|plural(one=commande expédiée,other=commandes expédiées)\n+ {1} crédits"),
		Shipment.OrderIds.Num(), FText::AsNumber(State->GetSharedFunds() - Before)).ToString();
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
		if (auto* Player = It->Get())
			Player->ClientMessage(Notice);
	return true;
}
