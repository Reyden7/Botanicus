#include "Deliveroohrooh/BotanicusDeliveryOrderManager.h"

#include "BotanicusCharacter.h"
#include "BotanicusGameMode.h"
#include "BotanicusGameState.h"
#include "Deliveroohrooh/BotanicusDeliveryOrderSettings.h"
#include "Deliveroohrooh/BotanicusDeliveryOrderActors.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

using EOrderState = EBotanicusDeliveryOrderState;

const FName ABotanicusDeliveryOrderManager::ShipmentLockedTag(TEXT("BotanicusDeliveryShipmentLocked"));

ABotanicusDeliveryOrderManager::ABotanicusDeliveryOrderManager()
{
	bReplicates = true;
	bAlwaysRelevant = true;
	PrimaryActorTick.bCanEverTick = false;
	static ConstructorHelpers::FObjectFinderOptional<UBotanicusDeliveryOrderSettings> Config(
		TEXT("/Game/Botanicus/Deliveroohrooh/Data/DA_Deliveroohrooh_Settings.DA_Deliveroohrooh_Settings"));
	Settings = Config.Get();
}

ABotanicusDeliveryOrderManager* ABotanicusDeliveryOrderManager::Find(const UWorld* World)
{
	if (!World)
		return nullptr;
	for (TActorIterator<ABotanicusDeliveryOrderManager> It(World); It; ++It)
		return *It;
	return nullptr;
}

bool ABotanicusDeliveryOrderManager::CanUseDevelopmentButton(const UWorld* World)
{
#if WITH_EDITOR
	return World && World->WorldType == EWorldType::PIE;
#else
	return false;
#endif
}

void ABotanicusDeliveryOrderManager::BeginPlay()
{
	Super::BeginPlay();
	if (HasAuthority())
		GetWorldTimerManager().SetTimer(MaintenanceTimer, this, &ABotanicusDeliveryOrderManager::Maintain, .25f, true);
}

void ABotanicusDeliveryOrderManager::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ABotanicusDeliveryOrderManager, Orders);
	DOREPLIFETIME(ABotanicusDeliveryOrderManager, Shipments);
	DOREPLIFETIME(ABotanicusDeliveryOrderManager, Deposits);
}

void ABotanicusDeliveryOrderManager::OnRep_Data()
{
	OnOrdersChanged.Broadcast();
}

ABotanicusGameState* ABotanicusDeliveryOrderManager::Shop() const
{
	return GetWorld() ? GetWorld()->GetGameState<ABotanicusGameState>() : nullptr;
}

double ABotanicusDeliveryOrderManager::ServerNow() const
{
	const auto* State = Shop();
	return State ? State->GetServerWorldTimeSeconds() : 0.;
}

bool ABotanicusDeliveryOrderManager::IsTerminal(EOrderState State)
{
	return State >= EOrderState::Completed;
}

bool ABotanicusDeliveryOrderManager::IsCarrierState(EOrderState State)
{
	return State <= EOrderState::AwaitingPickup;
}

bool ABotanicusDeliveryOrderManager::IsPreparing(EOrderState State)
{
	return State >= EOrderState::Active && State <= EOrderState::DroneIncoming;
}

bool ABotanicusDeliveryOrderManager::IsComplete(const FBotanicusDeliveryOrder& Order)
{
	return !Order.Lines.IsEmpty() && !Order.Lines.ContainsByPredicate(
		[](const auto& Line) { return Line.Deposited != Line.Required; });
}

FBotanicusDeliveryOrder* ABotanicusDeliveryOrderManager::FindOrder(FGuid Id)
{
	return Orders.FindByPredicate([Id](const auto& Order) { return Order.Id == Id; });
}

const FBotanicusDeliveryOrder* ABotanicusDeliveryOrderManager::FindOrder(FGuid Id) const
{
	return Orders.FindByPredicate([Id](const auto& Order) { return Order.Id == Id; });
}

bool ABotanicusDeliveryOrderManager::GetOrder(FGuid Id, FBotanicusDeliveryOrder& OutOrder) const
{
	const auto* Order = FindOrder(Id);
	if (!Order)
		return false;
	OutOrder = *Order;
	return true;
}

TArray<FBotanicusDeliveryOrder> ABotanicusDeliveryOrderManager::GetOpenOrders() const
{
	return Orders.FilterByPredicate([](const auto& Order) { return !IsTerminal(Order.State); });
}

int32 ABotanicusDeliveryOrderManager::GetCapacity() const
{
	const auto* State = Shop();
	return Settings && State ? Settings->GetCapacity(State->GetMainShopLevel()) : 0;
}

double ABotanicusDeliveryOrderManager::GetRemainingSeconds(FGuid OrderId) const
{
	const auto* Order = FindOrder(OrderId);
	if (!Order || IsTerminal(Order->State) || Order->DeadlineServerSeconds <= 0.)
		return 0.;
	if (Order->State == EOrderState::Loading || Order->State == EOrderState::InTransit)
		return Order->LockedRemainingSeconds;
	return FMath::Max(0., Order->DeadlineServerSeconds - ServerNow());
}

FText ABotanicusDeliveryOrderManager::GetTimerText(FGuid OrderId, FLinearColor& Color) const
{
	const auto* Order = FindOrder(OrderId);
	Color = FLinearColor::White;
	if (!Order || IsTerminal(Order->State) || IsCarrierState(Order->State))
		return FText::GetEmpty();
	if (Order->State == EOrderState::Loading || Order->State == EOrderState::InTransit)
		return NSLOCTEXT("Deliveroohrooh", "Shipping", "En cours d’expédition");

	const double Left = GetRemainingSeconds(OrderId);
	const int32 Seconds = FMath::CeilToInt(FMath::Min(Left, static_cast<double>(MAX_int32 - 1)));
	const float Warning = Settings ? FMath::Max(1.f, Settings->TimerWarningSeconds) : 60.f;
	Color = FMath::Lerp(FLinearColor(1.f, .19f, .09f), FLinearColor::White,
		FMath::Clamp(static_cast<float>(Left / Warning), 0.f, 1.f));
	return Seconds >= 3600
		? FText::FromString(FString::Printf(TEXT("%02d:%02d:%02d"), Seconds / 3600, Seconds / 60 % 60, Seconds % 60))
		: FText::FromString(FString::Printf(TEXT("%02d:%02d"), Seconds / 60, Seconds % 60));
}

void ABotanicusDeliveryOrderManager::ChangeOrder(FBotanicusDeliveryOrder& Order, EOrderState State)
{
	Order.State = State;
	ForceNetUpdate();
	if (!bFeedbackQueued)
	{
		bFeedbackQueued = true;
		GetWorldTimerManager().SetTimerForNextTick(this, &ABotanicusDeliveryOrderManager::BroadcastServerChange);
	}
	if (auto* Mode = GetWorld()->GetAuthGameMode<ABotanicusGameMode>())
		Mode->ScheduleInventoryAutosave();
}

void ABotanicusDeliveryOrderManager::BroadcastServerChange()
{
	bFeedbackQueued = false;
	OnRep_Data();
}

bool ABotanicusDeliveryOrderManager::StartCarrierApproach(FGuid OrderId, FGuid CarrierId)
{
	auto* Order = HasAuthority() ? FindOrder(OrderId) : nullptr;
	if (!Order || !IsCarrierState(Order->State) || Order->CarrierId.IsValid() || !CarrierId.IsValid())
		return false;
	Order->CarrierId = CarrierId;
	ChangeOrder(*Order, EOrderState::Incoming);
	return true;
}

bool ABotanicusDeliveryOrderManager::CarrierAwaitingPickup(FGuid OrderId, FGuid CarrierId)
{
	auto* Order = HasAuthority() ? FindOrder(OrderId) : nullptr;
	if (!Order || Order->State != EOrderState::Incoming || Order->CarrierId != CarrierId)
		return false;
	ChangeOrder(*Order, EOrderState::AwaitingPickup);
	return true;
}

bool ABotanicusDeliveryOrderManager::CollectOrder(FGuid OrderId, FGuid CarrierId)
{
	auto* Order = HasAuthority() ? FindOrder(OrderId) : nullptr;
	if (!Order || Order->State != EOrderState::AwaitingPickup || Order->CarrierId != CarrierId || !Shop())
		return false;
	Order->DeadlineServerSeconds = ServerNow() + Order->DurationSeconds;
	ChangeOrder(*Order, EOrderState::Collected);
	return true;
}

bool ABotanicusDeliveryOrderManager::RegisterPaper(FGuid OrderId, AActor* Paper)
{
	const auto* Order = HasAuthority() ? FindOrder(OrderId) : nullptr;
	if (!Order || IsTerminal(Order->State) || !IsValid(Paper) || Paper->GetWorld() != GetWorld())
		return false;

	for (const auto& Entry : Papers)
		if (Entry.Key != OrderId && Entry.Value.Get() == Paper)
			return false;

	auto& Bound = Papers.FindOrAdd(OrderId);
	if (Bound.IsValid() && Bound.Get() != Paper)
		return false;
	Bound = Paper;
	return true;
}

bool ABotanicusDeliveryOrderManager::GetBoardOrder(FName BoardId, int32 Slot, FBotanicusDeliveryOrder& OutOrder) const
{
	if (BoardId.IsNone() || Slot < 0)
		return false;
	const auto* Match = Orders.FindByPredicate([BoardId, Slot](const auto& Entry)
	{
		const FName Id = Entry.BoardId.IsNone() ? ABotanicusDeliveryOrderBoard::MainShopBoardId : Entry.BoardId;
		return Entry.BoardSlot == Slot && Id == BoardId && !IsTerminal(Entry.State);
	});
	if (!Match)
		return false;
	OutOrder = *Match;
	return true;
}

bool ABotanicusDeliveryOrderManager::TryDisplayOrder(ABotanicusDeliveryOrderBoard& Board,
	ABotanicusDeliveryOrderPaper& Paper, const ABotanicusCharacter& Holder, int32 Slot)
{
	if (!HasAuthority() || Board.GetWorld() != GetWorld() || Board.BoardId.IsNone() ||
		Paper.GetAttachParentActor() != &Holder || Slot < 0 || Slot >= GetCapacity() || !Paper.IsReadyForBoard())
		return false;

	ExpireOrders();
	auto* Order = FindOrder(Paper.OrderId);
	const auto* Registered = Papers.Find(Paper.OrderId);
	FBotanicusDeliveryOrder Existing;
	if (!Order || Order->State != EOrderState::Collected || Paper.PaperId != Order->PaperId ||
		!Registered || Registered->Get() != &Paper || GetBoardOrder(Board.BoardId, Slot, Existing) ||
		!Paper.MountOnBoard(Board, Slot))
		return false;

	Order->BoardSlot = Slot;
	Order->BoardId = Board.BoardId;
	ChangeOrder(*Order, EOrderState::Active);
	return true;
}

bool ABotanicusDeliveryOrderManager::CarrierDestroyed(FGuid OrderId, FGuid CarrierId)
{
	auto* Order = HasAuthority() ? FindOrder(OrderId) : nullptr;
	if (!Order || !CarrierId.IsValid() || Order->CarrierId != CarrierId || !IsCarrierState(Order->State))
		return false;
	constexpr int32 RequiredPenalty = 20;
	const int32 Penalty = Settings
		? FMath::Clamp(Settings->CarrierLossReputationPoints, RequiredPenalty, RequiredPenalty) : RequiredPenalty;
	EndOrder(*Order, EOrderState::Destroyed, -Penalty, false);
	return true;
}

bool ABotanicusDeliveryOrderManager::ResolveCourierShot(FGuid OrderId, FGuid CarrierId, bool bHasDelivered, bool& bPenalized)
{
	bPenalized = false;
	auto* Order = HasAuthority() ? FindOrder(OrderId) : nullptr;
	if (!Order || !CarrierId.IsValid() || Order->CarrierId != CarrierId)
		return false;
	if (!bHasDelivered)
		return bPenalized = CarrierDestroyed(OrderId, CarrierId);

	// Claim the impact once without changing the collected order, its paper or its deadline.
	Order->CarrierId.Invalidate();
	if (Settings && Settings->bPenalizeAfterHandoff)
	{
		if (auto* State = Shop())
		{
			State->AdjustDeliveryOrderReputation(-Settings->CarrierLossReputationPoints);
			bPenalized = true;
		}
	}
	ForceNetUpdate();
	return true;
}

void ABotanicusDeliveryOrderManager::CourierRemoved(ABotanicusDeliveryOrderPigeon& Pigeon)
{
	if (!HasAuthority() || ActiveCourier.Get(true) != &Pigeon)
		return;
	ActiveCourier.Reset();
	NextArrivalSeconds = 0.;
	auto* Order = FindOrder(Pigeon.OrderId);
	if (Order && Order->CarrierId == Pigeon.CarrierId)
	{
		Order->CarrierId.Invalidate();
		if (IsCarrierState(Order->State))
			EndOrder(*Order, EOrderState::Cancelled, 0, false);
		else
			ChangeOrder(*Order, Order->State);
	}
}

bool ABotanicusDeliveryOrderManager::CancelOrder(FGuid OrderId)
{
	if (!HasAuthority())
		return false;
	ExpireOrders();
	auto* Order = FindOrder(OrderId);
	if (!Order || Order->State >= EOrderState::Loading)
		return false;
	if (RestoredPendingOrder == OrderId)
		RestoredPendingOrder.Invalidate();
	EndOrder(*Order, EOrderState::Cancelled, 0, false);
	return true;
}

void ABotanicusDeliveryOrderManager::EndOrder(FBotanicusDeliveryOrder& Order, EOrderState State,
	int32 Reputation, bool bConsumePlants)
{
	// Seal the terminal state before callbacks or financial side effects can re-enter.
	const FGuid Id = Order.Id;
	const FName ZoneId = Order.ZoneId;
	const int32 Reward = Order.TotalCredits;
	Order.BoardSlot = INDEX_NONE;
	Order.BoardId = NAME_None;
	Order.DeadlineServerSeconds = 0.;
	Order.LockedRemainingSeconds = 0.;
	Order.State = State;

	TArray<TWeakObjectPtr<AActor>> ActorsToRemove;
	TWeakObjectPtr<AActor> Paper;
	if (Papers.RemoveAndCopyValue(Id, Paper))
		ActorsToRemove.Add(Paper);
	Deposits.RemoveAll([&](const auto& Deposit)
	{
		if (Deposit.OrderId != Id)
			return false;
		TWeakObjectPtr<AActor> Plant;
		DepositActors.RemoveAndCopyValue(Deposit.PlantId, Plant);
		if (Plant.IsValid() && bConsumePlants)
			ActorsToRemove.Add(Plant);
		return true;
	});
	UpdateZone(ZoneId);
	ChangeOrder(Order, State);
	if (auto* StateData = Shop())
	{
		if (State == EOrderState::Completed)
			StateData->AddSharedFunds(FMath::Min(Reward, MAX_int32 - StateData->GetSharedFunds()));
		const int32 Before = StateData->GetShopReputationPoints();
		StateData->AdjustDeliveryOrderReputation(Reputation);
		if (State == EOrderState::Expired)
		{
			FNumberFormattingOptions Format;
			Format.SetMaximumFractionalDigits(2);
			const FText Delta = FText::AsNumber((StateData->GetShopReputationPoints() - Before) / 100., &Format);
			const FString Notice = FText::Format(NSLOCTEXT("Deliveroohrooh", "ExpiredReputationNotice",
				"Commande Deliveroohrooh expirée\nRéputation du magasin : {0}"), Delta).ToString();
			for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
				if (auto* Player = It->Get())
					Player->ClientMessage(Notice);
		}
	}
	for (const auto& Actor : ActorsToRemove)
		if (Actor.IsValid())
			Actor->Destroy();
}

bool ABotanicusDeliveryOrderManager::ExpireOrders()
{
	if (!HasAuthority())
		return false;
	const double Now = ServerNow();
	bool bExpired = false;
	for (auto& Order : Orders)
	{
		if (Order.State >= EOrderState::Collected && Order.State < EOrderState::Loading
			&& Order.DeadlineServerSeconds > 0. && Now >= Order.DeadlineServerSeconds)
		{
			EndOrder(Order, EOrderState::Expired, -Order.ExpiryReputationPoints, false);
			bExpired = true;
		}
	}
	return bExpired;
}

void ABotanicusDeliveryOrderManager::Maintain()
{
	ExpireOrders();
	if (!Settings || !Settings->bEnabled || !Settings->bScheduleOrders ||
		ActiveCourier.IsValid() || !IsArrivalDaylight())
	{
		NextArrivalSeconds = 0.;
		return;
	}
	const double Now = ServerNow();
	if (NextArrivalSeconds <= 0.)
		NextArrivalSeconds = Now + Settings->DrawArrivalDelay();

	if (Now >= NextArrivalSeconds)
	{
		FGuid Id;
		if (GenerateAndDispatch(false, Id) != EBotanicusDeliveryOrderResult::Success)
			NextArrivalSeconds = Now + Settings->DrawArrivalDelay();
	}
}

void ABotanicusDeliveryOrderManager::CaptureSnapshot(FBotanicusDeliveryOrderSnapshot& OutSnapshot) const
{
	OutSnapshot.Orders.Reset();
	OutSnapshot.Deposits = Deposits;
	OutSnapshot.PendingPickups.Reset();
	for (const auto& Batch : Shipments)
		if (!Batch.Id.IsValid())
			OutSnapshot.PendingPickups.Add({Batch.ZoneId, FMath::Max(0., Batch.PickupServerSeconds - ServerNow())});
	for (const auto& Order : Orders)
		OutSnapshot.Orders.Add({Order, GetRemainingSeconds(Order.Id)});
	CapturePhysicalPapers(OutSnapshot);
	OutSnapshot.DepartingCourierOrder.Invalidate();
	if (const auto* Pigeon = ActiveCourier.Get(); Pigeon && Pigeon->GetFlightState() == EBotanicusDeliveryPigeonState::Departing)
	{
		OutSnapshot.DepartingCourierOrder = Pigeon->OrderId;
		OutSnapshot.DepartingCourierTransform = Pigeon->GetActorTransform();
	}
}

void ABotanicusDeliveryOrderManager::RestoreSnapshot(const FBotanicusDeliveryOrderSnapshot& Snapshot)
{
	if (!HasAuthority() || !Orders.IsEmpty())
		return;

	const double Now = ServerNow();
	for (const auto& Entry : Snapshot.Orders)
	{
		auto Order = Entry.Order;
		if (!Order.Id.IsValid() || FindOrder(Order.Id))
			continue;

		if (Order.Id != Snapshot.DepartingCourierOrder)
			Order.CarrierId.Invalidate();
		if (IsCarrierState(Order.State))
		{
			if (RestoredPendingOrder.IsValid())
				continue;
			RestoredPendingOrder = Order.Id;
		}
		else if (!IsTerminal(Order.State))
		{
			if (Order.State >= EOrderState::ReadyForPickup)
				Order.State = EOrderState::Preparing;
			Order.ShipmentId.Invalidate();
			Order.DeadlineServerSeconds = Now + FMath::Max(Entry.RemainingSeconds, UE_SMALL_NUMBER);
		}
		if (!IsTerminal(Order.State))
			for (auto& Line : Order.Lines)
				Line.Deposited = 0;
		Orders.Add(MoveTemp(Order));
	}
	for (const auto& Pending : Snapshot.PendingPickups)
		if (!Pending.ZoneId.IsNone())
		{
			auto& Batch = Shipments.AddDefaulted_GetRef();
			Batch.ZoneId = Pending.ZoneId;
			Batch.PickupServerSeconds = Now + FMath::Max(0., Pending.RemainingSeconds);
		}
	RestorePlatformOccupants();
	for (auto Deposit : Snapshot.Deposits)
	{
		auto* Order = FindOrder(Deposit.OrderId);
		if (!Order || !IsPreparing(Order->State) || !Order->Lines.IsValidIndex(Deposit.LineIndex) || GetDeposit(Deposit.PlantId))
			continue;
		AActor* Item = nullptr;
		if (const auto* Zone = FindPickupZone(Order->ZoneId))
			Item = Zone->GetOccupant(Deposit.Slot);
		auto& Line = Order->Lines[Deposit.LineIndex];
		if (!Item || Line.PlantKey != Deposit.PlantKey || Line.Packaging != Deposit.Packaging || Line.Deposited >= Line.Required)
			continue;

		Deposit.bLocked = false;
		Deposits.Add(Deposit);
		if (RebindDepositedPlant(Deposit.PlantId, Item))
			++Line.Deposited;
		else
			Deposits.Pop();
	}
	for (auto& Order : Orders)
		if (IsPreparing(Order.State) && IsComplete(Order))
			Order.State = EOrderState::ReadyForPickup;
	for (TActorIterator<ABotanicusDeliveryPickupZone> It(GetWorld()); It; ++It)
		UpdateZone(It->ZoneId);
	RestoreDisplayedPapers();
	RestorePhysicalPapers(Snapshot.UnmountedPapers);
	RestoreCourier(Snapshot);
	ForceNetUpdate();
	OnRep_Data();
}

void ABotanicusDeliveryOrderManager::RestorePlatformOccupants()
{
	for (TActorIterator<ABotanicusPlaceableItemActor> It(GetWorld()); It; ++It)
	{
		if (It->GetDeliveryPlatform().IsNone())
			continue;
		auto* Zone = const_cast<ABotanicusDeliveryPickupZone*>(FindPickupZone(It->GetDeliveryPlatform()));
		const FGuid Id = It->GetDeliveryObjectId();
		const int32 Slot = It->GetDeliverySlot();
		if (!Zone || Zone->ResolveSlot(It->GetActorLocation()) != Slot || !Zone->TryOccupy(Slot, **It, Id))
			It->SetDeliveryLocation(NAME_None, INDEX_NONE, Id);
	}
}

void ABotanicusDeliveryOrderManager::RestoreDisplayedPapers()
{
	if (!Settings || !Settings->PaperClass)
		return;

	for (TActorIterator<ABotanicusDeliveryOrderBoard> It(GetWorld()); It; ++It)
	{
		auto& Board = **It;
		for (int32 Slot = 0; Slot < GetCapacity(); ++Slot)
		{
			FBotanicusDeliveryOrder Order;
			if (!GetBoardOrder(Board.BoardId, Slot, Order) || Papers.FindRef(Order.Id).IsValid() ||
				Order.DeadlineServerSeconds <= ServerNow())
				continue;
			FActorSpawnParameters Spawn;
			Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			auto* Paper = GetWorld()->SpawnActor<ABotanicusDeliveryOrderPaper>(
				Settings->PaperClass, Board.GetSlotTransform(Slot), Spawn);
			if (Paper && (!Paper->BindOrder(Order.Id) || !Paper->MountOnBoard(Board, Slot)))
				Paper->Destroy();
		}
	}
}
