#include "Delivery/BotanicusDeliveryZoneActor.h"

#include "BotanicusGameMode.h"
#include "BotanicusPlayerController.h"
#include "Delivery/BotanicusDeliveryParcelActor.h"
#include "Delivery/BotanicusProgressionCourier.h"
#include "TimerManager.h"
#include "Visitors/BotanicusVisitorShuttle.h"

void ABotanicusDeliveryZoneActor::ScheduleProgressionCourier(const FBotanicusPendingOrder& Order, float Delay)
{
	if (!HasAuthority() || !Order.OrderId.IsValid())
		return;

	const float ApproachSeconds = FMath::Min(Delay, Order.DeliveryTier == 5 ? 2.2f : 3.2f);
	if (Delay <= ApproachSeconds + .05f)
	{
		StartProgressionCourier(Order.OrderId, Order.DeliveryTier, ApproachSeconds);
		return;
	}
	FTimerHandle Timer;
	const auto Delegate = FTimerDelegate::CreateUObject(this, &ThisClass::StartProgressionCourier,
		Order.OrderId, Order.DeliveryTier, ApproachSeconds);
	GetWorldTimerManager().SetTimer(Timer, Delegate, Delay - ApproachSeconds, false);
}

void ABotanicusDeliveryZoneActor::StartProgressionCourier(FGuid OrderId, uint8 Tier, float ApproachSeconds)
{
	const auto* Mode = GetWorld()->GetAuthGameMode<ABotanicusGameMode>();
	if (!Mode || !Mode->IsCatalogDeliveryPending(OrderId) || ProgressionCourier.IsValid())
		return;

	const bool bDrone = Tier == 5;
	if (bDrone && ABotanicusVisitorShuttle::HasMovingShuttle(*GetWorld()))
		return;
	if (!bDrone && CourierRoadStop.IsNearlyZero())
		return;

	const FVector Stop = bDrone ? GetDeliveryFrame().GetLocation() + FVector(0,0,115) : CourierRoadStop;
	const FRotator Facing = bDrone ? GetDeliveryFrame().Rotator() : FRotator(0, CourierRoadYaw, 0);
	FActorSpawnParameters Spawn;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ProgressionCourier = GetWorld()->SpawnActor<ABotanicusProgressionCourier>(Stop, Facing, Spawn);
	if (auto* Vehicle = ProgressionCourier.Get())
		Vehicle->BeginRoute(Tier, Stop, Facing, ApproachSeconds);
}

bool ABotanicusDeliveryZoneActor::TryFulfillProgressionOrder(const FBotanicusPendingOrder& Order)
{
	auto* Mode = GetWorld()->GetAuthGameMode<ABotanicusGameMode>();
	if (!Mode || !Mode->IsCatalogDeliveryPending(Order.OrderId))
		return false;

	FActorSpawnParameters Spawn;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	auto* Parcel = GetWorld()->SpawnActor<ABotanicusDeliveryParcelActor>(
		ABotanicusDeliveryParcelActor::ResolveParcelClass(*GetWorld(), Order.ItemKey, Order.Quantity),
		GetDeliveryFrame().GetLocation() + FVector(0,0,120), FRotator::ZeroRotator, Spawn);
	if (!Parcel)
		return false;
	Parcel->InitializeParcel(Order.ItemKey, Order.Quantity);
	bool bFallback = false;
	if (!StartParcelDelivery(Parcel, 0, bFallback, 100.f))
	{
		Parcel->Destroy();
		return false;
	}

	Mode->FinishCatalogDelivery(Order.OrderId, true);
	return true;
}
