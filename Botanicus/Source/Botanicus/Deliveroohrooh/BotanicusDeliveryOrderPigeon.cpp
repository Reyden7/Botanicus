#include "Deliveroohrooh/BotanicusDeliveryOrderActors.h"

#include "BotanicusCharacter.h"
#include "BotanicusPlayerController.h"
#include "Components/BoxComponent.h"
#include "Deliveroohrooh/BotanicusDeliveryOrderManager.h"
#include "Deliveroohrooh/BotanicusDeliveryOrderSettings.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "Growing/BotanicusCarnivorePrototype.h"
#include "Hunting/BotanicusPigeon.h"

using EPigeonState = EBotanicusDeliveryPigeonState;

ABotanicusDeliveryOrderFlightRoute::ABotanicusDeliveryOrderFlightRoute()
{
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("FlightRoute")));
	Start = CreateDefaultSubobject<USceneComponent>(TEXT("Start"));
	HoverGround = CreateDefaultSubobject<USceneComponent>(TEXT("HoverGround"));
	Exit = CreateDefaultSubobject<USceneComponent>(TEXT("Exit"));
	Start->SetupAttachment(GetRootComponent());
	HoverGround->SetupAttachment(GetRootComponent());
	Exit->SetupAttachment(GetRootComponent());
}

double ABotanicusDeliveryOrderPigeon::FlightNow() const
{
	const auto* State = GetWorld()->GetGameState<AGameStateBase>();
	return State ? State->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
}

bool ABotanicusDeliveryOrderPigeon::BeginCourierFlight(ABotanicusDeliveryOrderManager& InManager, FGuid InOrderId,
	const ABotanicusDeliveryOrderFlightRoute& Route, ABotanicusDeliveryOrderPaper& InPaper)
{
	const FTransform Hover = Route.HoverGround->GetComponentTransform();
	HoverGroundLocation = Hover.TransformPositionNoScale(ArrivalOffset);
	ExitLocation = Route.Exit->GetComponentTransform().TransformPositionNoScale(ExitOffset);
	const FVector Stop = HoverGroundLocation + FVector(0., 0., HoverHeight);
	const FVector Start = GetActorLocation();
	const double Distance = FVector::Dist(Start, Stop);
	if (!HasAuthority() || Flight.bInitialized || Distance < 1. || FVector::DistSquared(Stop, ExitLocation) < 1.)
		return false;

	FBotanicusDeliveryOrder Order;
	const FGuid NewCarrierId = FGuid::NewGuid();
	if (!InManager.GetOrder(InOrderId, Order) || !InPaper.BindOrder(InOrderId) || !InPaper.CarryWithPigeon(*this) ||
		!InManager.StartCarrierApproach(InOrderId, NewCarrierId))
		return false;

	Manager = &InManager;
	Paper = &InPaper;
	OrderId = InOrderId;
	CarrierId = NewCarrierId;
	Flight.bInitialized = true;
	Flight.Start = Start;
	Flight.End = Stop;
	Flight.StartedAt = FlightNow();
	Flight.EaseExponent = FMath::Clamp(ApproachDeceleration, 1.f, 4.f);
	Flight.Duration = static_cast<float>(Distance * Flight.EaseExponent / FMath::Max(1.f, FlightSpeed));
	Flight.StartRotation = GetActorRotation();
	Flight.EndRotation = FRotator(0., (Stop - Start).Rotation().Yaw, 0.);
	if (Order.State == EBotanicusDeliveryOrderState::AwaitingPickup && InManager.CarrierAwaitingPickup(OrderId, CarrierId))
	{
		Flight.State = EPigeonState::Hovering;
		Flight.Duration = 0.f;
	}

	OnRep_Flight();
	ForceNetUpdate();
	return true;
}

bool ABotanicusDeliveryOrderPigeon::ResumeCourierDeparture(ABotanicusDeliveryOrderManager& InManager,
	const FBotanicusDeliveryOrder& Order, const ABotanicusDeliveryOrderFlightRoute& Route)
{
	if (!HasAuthority() || Flight.bInitialized || !Order.Id.IsValid() || !Order.CarrierId.IsValid())
		return false;
	OrderId = Order.Id;
	CarrierId = Order.CarrierId;
	Manager = &InManager;
	ExitLocation = Route.Exit->GetComponentTransform().TransformPositionNoScale(ExitOffset);
	Flight.bInitialized = true;
	BeginDeparture();
	return true;
}

void ABotanicusDeliveryOrderPigeon::OnRep_Flight()
{
	const bool bHovering = Flight.bInitialized && Flight.State == EPigeonState::Hovering;
	InteractionVolume->SetCollisionEnabled(bHovering ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
	if (Flight.bInitialized && GetWorld())
		UpdateFlightPose(FlightNow());
}

void ABotanicusDeliveryOrderPigeon::UpdateFlightPose(double Now)
{
	const double Elapsed = FMath::Max(0., Now - Flight.StartedAt);
	FVector Position;
	FRotator Rotation;
	if (Flight.State == EPigeonState::Hovering || Flight.State == EPigeonState::Delivering)
	{
		const double Phase = Elapsed * 2. * UE_DOUBLE_PI * FMath::Max(0.f, HoverFrequency);
		const double Blend = FMath::SmoothStep(0., .6, Elapsed);
		Rotation = Flight.EndRotation;
		const FVector Side = FRotationMatrix(Rotation).GetUnitAxis(EAxis::Y);
		Position = Flight.End + FVector::UpVector * (FMath::Sin(Phase) * Blend * HoverAmplitude) +
			Side * (FMath::Sin(Phase * .71) * Blend * HoverHorizontalAmplitude);
	}
	else
	{
		const double Alpha = FMath::Clamp(Elapsed / FMath::Max(.01f, Flight.Duration), 0., 1.);
		const double Path = Flight.State == EPigeonState::Departing
			? FMath::Pow(Alpha, Flight.EaseExponent)
			: 1. - FMath::Pow(1. - Alpha, Flight.EaseExponent);
		Position = FMath::Lerp(Flight.Start, Flight.End, Path);
		const double Turn = FMath::SmoothStep(0., .22, Alpha);
		Rotation = FQuat::Slerp(Flight.StartRotation.Quaternion(), Flight.EndRotation.Quaternion(), Turn).Rotator();
	}
	SetActorLocationAndRotation(Position, Rotation);
}

void ABotanicusDeliveryOrderPigeon::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!Flight.bInitialized || Flight.State == EPigeonState::Destroyed)
		return;

	const double Now = FlightNow();
	UpdateFlightPose(Now);
	if (!HasAuthority())
		return;

	if ((Flight.State == EPigeonState::Approaching || Flight.State == EPigeonState::Hovering) && !Paper.IsValid())
	{
		Destroy();
		return;
	}

	if (Now < Flight.StartedAt + Flight.Duration)
		return;

	if (Flight.State == EPigeonState::Departing)
		Destroy();
	else if (Flight.State == EPigeonState::Approaching)
	{
		if (!Manager.IsValid() || !Manager->CarrierAwaitingPickup(OrderId, CarrierId))
		{
			Destroy();
			return;
		}
		Flight.State = EPigeonState::Hovering;
		Flight.StartedAt += Flight.Duration;
		Flight.Duration = 0.f;
		OnRep_Flight();
		ForceNetUpdate();
	}
}

void ABotanicusDeliveryOrderPigeon::EndPlay(const EEndPlayReason::Type Reason)
{
	if (HasAuthority() && Reason == EEndPlayReason::Destroyed && Manager.IsValid())
		Manager->CourierRemoved(*this);
	Super::EndPlay(Reason);
}

bool ABotanicusDeliveryOrderPigeon::CanInteract_Implementation(AActor* Interactor) const
{
	const auto* Pawn = Cast<ABotanicusCharacter>(Interactor);
	return bInteractionEnabled && Flight.bInitialized && Flight.State == EPigeonState::Hovering && Pawn &&
		FVector::DistSquared(Pawn->GetPawnViewLocation(), GetActorLocation()) <= FMath::Square(InteractionDistance);
}

FBotanicusInteractionPrompt ABotanicusDeliveryOrderPigeon::GetInteractionPrompt_Implementation(AActor* Interactor) const
{
	FBotanicusInteractionPrompt Prompt = Super::GetInteractionPrompt_Implementation(Interactor);
	Prompt.bCanInteract = CanInteract_Implementation(Interactor);
	return Prompt;
}

void ABotanicusDeliveryOrderPigeon::Interact_Implementation(AActor* Interactor)
{
	auto* Pawn = Cast<ABotanicusCharacter>(Interactor);
	auto* Controller = Pawn ? Pawn->GetController<ABotanicusPlayerController>() : nullptr;
	auto* Orders = Manager.Get();
	auto* Carried = Paper.Get();
	if (!HasAuthority() || !CanInteract_Implementation(Interactor) || !Controller || !Orders ||
		!Carried || Carried->GetAttachParentActor() != this)
		return;

	if (!Controller->CanReceiveDeliveryPaper())
	{
		Controller->ClientMessage(NSLOCTEXT("Deliveroohrooh", "FreeHands", "Libérez vos mains pour récupérer la commande.").ToString());
		return;
	}

	FBotanicusDeliveryOrder Order;
	if (!Orders->GetOrder(OrderId, Order) || Order.State != EBotanicusDeliveryOrderState::AwaitingPickup ||
		Order.CarrierId != CarrierId || Order.PaperId != Carried->PaperId)
		return;

	// Claim before attaching. Shot and interaction RPCs run on the same server game thread.
	Flight.State = EPigeonState::Delivering;
	if (!Carried->GiveTo(*Pawn) || !Orders->CollectOrder(OrderId, CarrierId))
	{
		if (Carried->GetAttachParentActor() != this)
			Carried->CarryWithPigeon(*this);
		Flight.State = EPigeonState::Hovering;
		return;
	}
	Paper.Reset();
	BeginDeparture();
}

void ABotanicusDeliveryOrderPigeon::BeginDeparture()
{
	const FVector Start = GetActorLocation();
	Flight.State = EPigeonState::Departing;
	Flight.Start = Start;
	Flight.End = ExitLocation;
	Flight.StartRotation = GetActorRotation();
	Flight.EndRotation = (ExitLocation - Start).Rotation();
	Flight.StartedAt = FlightNow();
	Flight.EaseExponent = FMath::Clamp(DepartureAcceleration, 1.f, 4.f);
	Flight.Duration = FMath::Max(.1f, static_cast<float>(
		FVector::Dist(Start, ExitLocation) * Flight.EaseExponent / FMath::Max(1.f, DepartureSpeed)));
	OnRep_Flight();
	ForceNetUpdate();
}

bool ABotanicusDeliveryOrderPigeon::IsShotVolumeHit(FVector Start, FVector End) const
{
	FHitResult Hit;
	return ShotVolume->LineTraceComponent(Hit, Start, End, FCollisionQueryParams::DefaultQueryParam);
}

bool ABotanicusDeliveryOrderPigeon::NotifyShot()
{
	auto* Orders = Manager.Get();
	if (!HasAuthority() || !Orders || !Flight.bInitialized ||
		Flight.State == EPigeonState::Delivering || Flight.State == EPigeonState::Destroyed)
		return false;

	const EPigeonState Previous = Flight.State;
	const bool bDelivered = Previous == EPigeonState::Departing;
	Flight.State = EPigeonState::Destroyed;
	bool bPenalized = false;
	if (!Orders->ResolveCourierShot(OrderId, CarrierId, bDelivered, bPenalized))
	{
		Flight.State = Previous;
		return false;
	}
	SetActorEnableCollision(false);

	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		if (auto* Player = It->Get())
		{
			if (!bDelivered)
				Player->ClientMessage(NSLOCTEXT("Deliveroohrooh", "OrderDestroyed", "Commande Deliveroohrooh détruite").ToString(),
					NAME_None, 2.f);
			if (bPenalized)
			{
				const FString Notice = NSLOCTEXT("Deliveroohrooh", "ReputationLoss", "Réputation du magasin : -0,2").ToString();
				if (bDelivered)
					Player->ClientMessage(Notice);
				else
				{
					FTimerHandle MessageTimer;
					const TWeakObjectPtr<APlayerController> Recipient(Player);
					GetWorldTimerManager().SetTimer(MessageTimer, [Recipient, Notice]
					{
						if (auto* Controller = Recipient.Get())
							Controller->ClientMessage(Notice);
					}, 2.f, false);
				}
			}
		}
	}

	const auto* Settings = Orders->Settings.Get();
	if (Settings && Settings->bCourierDropsMeat)
	{
		if (UClass* MeatClass = Settings->CourierMeatClass.LoadSynchronous())
		{
			FActorSpawnParameters Spawn;
			Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			auto* Meat = GetWorld()->SpawnActor<ABotanicusMeatBlockout>(MeatClass, GetActorLocation(), FRotator::ZeroRotator, Spawn);
			if (Meat)
			{
				const FBotanicusHuntingDropSettings Drop;
				Meat->InitializePlacedItem(BotanicusCarnivorePrototype::MeatKey(), Drop.MeatUnitsPerPigeon);
				Meat->StartHuntingFall(HoverGroundLocation, FVector::ZeroVector, Drop);
			}
		}
	}

	Destroy();
	return true;
}

