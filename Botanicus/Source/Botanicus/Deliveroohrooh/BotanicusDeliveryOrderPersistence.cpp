#include "Deliveroohrooh/BotanicusDeliveryOrderManager.h"

#include "BotanicusCharacter.h"
#include "BotanicusGameMode.h"
#include "BotanicusPlayerController.h"
#include "Deliveroohrooh/BotanicusDeliveryOrderActors.h"
#include "Deliveroohrooh/BotanicusDeliveryOrderSettings.h"
#include "EngineUtils.h"
#include "TimerManager.h"

using EOrderState = EBotanicusDeliveryOrderState;

void ABotanicusDeliveryOrderManager::CapturePhysicalPapers(FBotanicusDeliveryOrderSnapshot& Snapshot) const
{
	Snapshot.UnmountedPapers.Reset();
	for (const auto& Entry : PendingHeldPapers)
		if (const auto* Order = FindOrder(Entry.OrderId); Order && !IsTerminal(Order->State))
			Snapshot.UnmountedPapers.Add(Entry);

	auto* Mode = GetWorld()->GetAuthGameMode<ABotanicusGameMode>();
	for (const auto& Entry : Papers)
	{
		const auto* Order = FindOrder(Entry.Key);
		const auto* Paper = Cast<ABotanicusDeliveryOrderPaper>(Entry.Value.Get());
		if (!Paper || !Order || Order->State != EOrderState::Collected || Paper->PaperId != Order->PaperId)
			continue;

		auto& Saved = Snapshot.UnmountedPapers.AddDefaulted_GetRef();
		Saved.OrderId = Order->Id;
		Saved.WorldTransform = Paper->GetActorTransform();
		if (const auto* Holder = Cast<ABotanicusCharacter>(Paper->GetAttachParentActor()))
		{
			Saved.WorldTransform = Paper->GetRecoveryTransform(*Holder);
			if (Mode && Holder->GetController())
				Saved.HolderKey = Mode->GetPlayerSaveKey(Holder->GetController());
			Saved.bUnrolled = Paper->Presentation == EBotanicusDeliveryPaperState::Unrolled;
		}
	}
}

bool ABotanicusDeliveryOrderManager::RestorePaper(const FBotanicusSavedDeliveryPaper& Saved,
	ABotanicusCharacter* Holder)
{
	const auto* Order = FindOrder(Saved.OrderId);
	if (!Order || Order->State != EOrderState::Collected || Order->DeadlineServerSeconds <= ServerNow() ||
		Papers.FindRef(Saved.OrderId).IsValid() || !Settings || !Settings->PaperClass)
		return false;

	FActorSpawnParameters Spawn;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	auto* Paper = GetWorld()->SpawnActor<ABotanicusDeliveryOrderPaper>(Settings->PaperClass, Saved.WorldTransform, Spawn);
	if (!Paper)
		return false;
	if (!Paper->BindOrder(Saved.OrderId))
	{
		Paper->Destroy();
		return false;
	}
	if (!Holder || !Paper->RestoreToHand(*Holder, Saved.bUnrolled))
		Paper->RestoreOnGround(Saved.WorldTransform);
	return true;
}

void ABotanicusDeliveryOrderManager::RestorePhysicalPapers(const TArray<FBotanicusSavedDeliveryPaper>& SavedPapers)
{
	const auto* Clock = Shop();
	if (!Clock || !Settings || !Settings->PaperClass)
		return;

	TSet<FGuid> Recovered;
	for (const auto& Entry : SavedPapers)
	{
		const auto* Order = FindOrder(Entry.OrderId);
		if (!Order || Order->State != EOrderState::Collected || Recovered.Contains(Entry.OrderId))
			continue;
		Recovered.Add(Entry.OrderId);
		if (Entry.HolderKey.IsEmpty())
			RestorePaper(Entry);
		else
			PendingHeldPapers.Add(Entry);
	}

	// Older saves contain the order but lack a location for a paper away from the board.
	TActorIterator<ABotanicusDeliveryOrderBoard> Board(GetWorld());
	if (Board)
	{
		const FVector NearBoard = Board->GetActorLocation() + Board->GetActorForwardVector() * 85.;
		FCollisionQueryParams Query(SCENE_QUERY_STAT(DeliveryOrderPaperRecovery), false, *Board);
		FHitResult Hit;
		const bool bFloor = GetWorld()->LineTraceSingleByChannel(
			Hit, NearBoard + FVector(0., 0., 75.), NearBoard - FVector(0., 0., 450.), ECC_Visibility, Query);
		const FVector Origin = bFloor ? Hit.ImpactPoint + FVector(0., 0., 4.) : NearBoard;
		int32 Index = 0;
		for (const auto& Order : Orders)
			if (Order.State == EOrderState::Collected && !Recovered.Contains(Order.Id))
			{
				FBotanicusSavedDeliveryPaper Entry;
				Entry.OrderId = Order.Id;
				Entry.WorldTransform.SetLocation(Origin + Board->GetActorRightVector() * (Index++ * 24.));
				RestorePaper(Entry);
			}
	}
	if (!PendingHeldPapers.IsEmpty())
		GetWorldTimerManager().SetTimer(AbsentPaperTimer, this, &ABotanicusDeliveryOrderManager::ReleaseAbsentPapers, 5.f);
}

void ABotanicusDeliveryOrderManager::RestorePaperHolder(AController* Controller)
{
	auto* Mode = HasAuthority() ? GetWorld()->GetAuthGameMode<ABotanicusGameMode>() : nullptr;
	auto* Player = Cast<ABotanicusPlayerController>(Controller);
	if (!Mode || !Player || !Player->GetPawn() || PendingHeldPapers.IsEmpty())
		return;
	const FString Key = Mode->GetPlayerSaveKey(Controller);
	for (int32 Index = PendingHeldPapers.Num() - 1; Index >= 0; --Index)
		if (PendingHeldPapers[Index].HolderKey == Key)
		{
			auto* Holder = Player->CanReceiveDeliveryPaper() ? Cast<ABotanicusCharacter>(Player->GetPawn()) : nullptr;
			RestorePaper(PendingHeldPapers[Index], Holder);
			PendingHeldPapers.RemoveAtSwap(Index);
		}
	if (PendingHeldPapers.IsEmpty())
		GetWorldTimerManager().ClearTimer(AbsentPaperTimer);
}

void ABotanicusDeliveryOrderManager::ReleasePaperHolder(AController* Controller)
{
	auto* Holder = Controller && HasAuthority() ? Cast<ABotanicusCharacter>(Controller->GetPawn()) : nullptr;
	if (!Holder)
		return;
	TArray<AActor*> Attached;
	Holder->GetAttachedActors(Attached);
	for (auto* Actor : Attached)
		if (auto* Paper = Cast<ABotanicusDeliveryOrderPaper>(Actor))
			Paper->ReleaseForDisconnect(*Holder);
}

void ABotanicusDeliveryOrderManager::ReleaseAbsentPapers()
{
	auto PapersToRelease = MoveTemp(PendingHeldPapers);
	PendingHeldPapers.Reset();
	for (const auto& Entry : PapersToRelease)
		RestorePaper(Entry);
}

void ABotanicusDeliveryOrderManager::RestoreCourier(const FBotanicusDeliveryOrderSnapshot& Snapshot)
{
	if (!Settings || !Settings->PigeonClass || !Settings->PaperClass || ActiveCourier.IsValid())
		return;
	TActorIterator<ABotanicusDeliveryOrderFlightRoute> Route(GetWorld());
	if (!Route)
		return;

	if (RestoredPendingOrder.IsValid() && DispatchCourier(RestoredPendingOrder, **Route))
	{
		RestoredPendingOrder.Invalidate();
		return;
	}

	auto* Order = FindOrder(Snapshot.DepartingCourierOrder);
	if (!Order || !Order->CarrierId.IsValid() || IsCarrierState(Order->State))
		return;
	FActorSpawnParameters Spawn;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	auto* Pigeon = GetWorld()->SpawnActor<ABotanicusDeliveryOrderPigeon>(
		Settings->PigeonClass, Snapshot.DepartingCourierTransform, Spawn);
	if (!Pigeon || !Pigeon->ResumeCourierDeparture(*this, *Order, **Route))
	{
		if (Pigeon)
			Pigeon->Destroy();
		Order->CarrierId.Invalidate();
		return;
	}
	ActiveCourier = Pigeon;
}

