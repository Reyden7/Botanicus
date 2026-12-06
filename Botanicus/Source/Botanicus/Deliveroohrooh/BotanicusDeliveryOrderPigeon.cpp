#include "Deliveroohrooh/BotanicusDeliveryOrderActors.h"

#include "BotanicusCharacter.h"
#include "BotanicusPlayerController.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Deliveroohrooh/BotanicusDeliveryOrderManager.h"
#include "Deliveroohrooh/BotanicusDeliveryOrderSettings.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "Growing/BotanicusCarnivorePrototype.h"
#include "Hunting/BotanicusPigeon.h"
#include "Materials/MaterialInstanceDynamic.h"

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

void ABotanicusDeliveryOrderPigeon::BeginPlay()
{
	Super::BeginPlay();
	if (GetNetMode() == NM_DedicatedServer || !BlockoutPalette)
		return;
	for (const auto& Part : BlockoutParts)
		if (Part && Part->GetStaticMesh() && Part->GetMaterial(0) == Part->GetStaticMesh()->GetMaterial(0))
			if (auto* Material = Part->CreateDynamicMaterialInstance(0, BlockoutPalette))
			{
				const auto* Parent = Part->GetAttachParent();
				Material->SetVectorParameterValue(TEXT("Tint"), Parent == LeftWing || Parent == RightWing ? WingTint : BodyTint);
			}
}

void ABotanicusDeliveryOrderPigeon::AnimateWings(double Now, float DeltaSeconds)
{
	const double Phase = static_cast<double>(GetUniqueID() % 28) * .17;
	const bool bMoving = Flight.State == EPigeonState::Approaching || Flight.State == EPigeonState::Departing;
	const double FlapSeconds = 3.2;
	const double Cycle = FlapSeconds + FMath::Max(0.f, GlideDuration);
	const bool bGliding = bMoving && FMath::Fmod(FMath::Max(0., Now - Flight.StartedAt), Cycle) >= FlapSeconds;
	const float Desired = bGliding ? 6.f : 45.f * FMath::Sin(Now * WingbeatFrequency * 2. * UE_PI + Phase);
	WingAngle = FMath::FInterpTo(WingAngle, Desired, DeltaSeconds, 19.f);
	LeftWing->SetRelativeRotation(FRotator(0., 0., WingAngle));
	RightWing->SetRelativeRotation(FRotator(0., 0., -WingAngle));
}

void ABotanicusDeliveryOrderPigeon::SetFlightPoints(const TArray<FVector>& Points)
{
	Flight.Points.Reset();
	Flight.Distances.Reset();
	Flight.ResumeDistance = 0.;
	for (const FVector& Point : Points)
	{
		const double Length = Flight.Points.IsEmpty() ? 0. : FVector::Dist(Point, Flight.Points.Last());
		if (Flight.Points.IsEmpty() || Length >= 1.)
		{
			Flight.Distances.Add(Flight.Distances.IsEmpty() ? 0. : Flight.Distances.Last() + Length);
			Flight.Points.Add(Point);
		}
	}
}

FVector ABotanicusDeliveryOrderPigeon::EvaluateFlight(double Distance, FVector* OutTangent) const
{
	const auto& Points = Flight.Points;
	const auto& Distances = Flight.Distances;
	if (Points.Num() == 1)
	{
		if (OutTangent)
			*OutTangent = Flight.StartRotation.Vector();
		return Points[0];
	}
	int32 Segment = 0;
	while (Segment + 2 < Distances.Num() && Distance > Distances[Segment + 1])
		++Segment;
	const FVector A = Points[Segment], B = Points[Segment + 1];
	const double Length = Distances[Segment + 1] - Distances[Segment];
	const FVector Along = (B - A) / Length;
	const FVector Before = Segment > 0 ? (A - Points[Segment - 1]).GetSafeNormal() : Along;
	const FVector Beyond = Segment + 2 < Points.Num() ? (Points[Segment + 2] - B).GetSafeNormal() : Along;
	const FVector StartTangent = (Before + Along) * (.5 * Length);
	const FVector EndTangent = (Along + Beyond) * (.5 * Length);
	const double Alpha = FMath::Clamp((Distance - Distances[Segment]) / Length, 0., 1.);
	if (OutTangent)
		*OutTangent = FMath::CubicInterpDerivative(A, StartTangent, B, EndTangent, Alpha);
	return FMath::CubicInterp(A, StartTangent, B, EndTangent, Alpha);
}

double ABotanicusDeliveryOrderPigeon::FindNearbyFlightDistance(FVector Location) const
{
	const double Length = Flight.Distances.Last();
	const int32 Steps = FMath::Clamp(FMath::CeilToInt(Length / 20.), 16, 512);
	FVector Previous = Flight.Points[0];
	double BestDistance = 0., BestGap = TNumericLimits<double>::Max();
	for (int32 Index = 1; Index <= Steps; ++Index)
	{
		const FVector Point = EvaluateFlight(Length * Index / Steps);
		const FVector Projection = FMath::ClosestPointOnSegment(Location, Previous, Point);
		const double Gap = FVector::DistSquared(Location, Projection);
		if (Gap < BestGap)
		{
			BestGap = Gap;
			const double SegmentFraction = FVector::Dist(Previous, Projection) / FMath::Max(.01, FVector::Dist(Previous, Point));
			BestDistance = Length * (Index - 1 + SegmentFraction) / Steps;
		}
		Previous = Point;
	}
	return BestDistance;
}

void ABotanicusDeliveryOrderPigeon::ReadDepartureRoute(const ABotanicusDeliveryOrderFlightRoute& Route)
{
	DeparturePath.Reset();
	const FTransform Hover = Route.HoverGround->GetComponentTransform();
	DeparturePath.Add(Hover.TransformPositionNoScale(ArrivalOffset) + FVector::UpVector * HoverHeight);
	for (const FVector& Point : Route.DepartureWaypoints)
		DeparturePath.Add(Route.GetActorTransform().TransformPosition(Point));
	DeparturePath.Add(Route.Exit->GetComponentTransform().TransformPositionNoScale(ExitOffset));
}

double ABotanicusDeliveryOrderPigeon::FlightNow() const
{
	const auto* State = GetWorld()->GetGameState<AGameStateBase>();
	return State ? State->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
}

bool ABotanicusDeliveryOrderPigeon::BeginCourierFlight(ABotanicusDeliveryOrderManager& InManager, FGuid InOrderId,
	const ABotanicusDeliveryOrderFlightRoute& Route, ABotanicusDeliveryOrderPaper& InPaper)
{
	if (!HasAuthority() || Flight.bInitialized)
		return false;

	ReadDepartureRoute(Route);
	const FVector Stop = DeparturePath[0];
	TArray<FVector> Path;
	Path.Add(GetActorLocation());
	for (const FVector& Point : Route.ArrivalWaypoints)
		Path.Add(Route.GetActorTransform().TransformPosition(Point));
	Path.Add(Stop);
	SetFlightPoints(Path);
	if (Flight.Points.Num() < 2 || FVector::DistSquared(Stop, DeparturePath.Last()) < 1.)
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
	Flight.StartedAt = FlightNow();
	Flight.EaseExponent = FMath::Clamp(ApproachDeceleration, 1.f, 4.f);
	Flight.Duration = static_cast<float>(Flight.Distances.Last() * Flight.EaseExponent / FMath::Max(1.f, FlightSpeed));
	Flight.StartRotation = GetActorRotation();
	const FVector Inbound = Flight.Points.Last() - Flight.Points[Flight.Points.Num() - 2];
	Flight.EndRotation = FRotator(0., Route.bUseHoverPointYaw ? Route.HoverGround->GetComponentRotation().Yaw
		: Inbound.Rotation().Yaw, 0.);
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
	ReadDepartureRoute(Route);
	Flight.bInitialized = true;
	BeginDeparture(true);
	return true;
}

void ABotanicusDeliveryOrderPigeon::OnRep_Flight()
{
	const bool bHovering = Flight.bInitialized && Flight.State == EPigeonState::Hovering;
	InteractionVolume->SetCollisionEnabled(bHovering ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
	if (Flight.bInitialized && !Flight.Points.IsEmpty() && GetWorld())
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
		Position = Flight.Points.Last() + FVector::UpVector * (FMath::Sin(Phase) * Blend * HoverAmplitude) +
			Side * (FMath::Sin(Phase * .71) * Blend * HoverHorizontalAmplitude);
	}
	else
	{
		const double Alpha = FMath::Clamp(Elapsed / FMath::Max(.01f, Flight.Duration), 0., 1.);
		const bool bLeaving = Flight.State == EPigeonState::Departing;
		const double Path = bLeaving ? FMath::Pow(Alpha, Flight.EaseExponent)
			: 1. - FMath::Pow(1. - Alpha, Flight.EaseExponent);
		const double Distance = FMath::Lerp(Flight.ResumeDistance, Flight.Distances.Last(), Path);
		FVector Tangent;
		Position = EvaluateFlight(Distance, &Tangent);
		Rotation = Tangent.Rotation();
		Rotation.Pitch = FMath::Clamp(Rotation.Pitch, -24., 24.);
		const double Takeoff = FMath::SmoothStep(0., .20, Alpha);
		Rotation = FQuat::Slerp(Flight.StartRotation.Quaternion(), Rotation.Quaternion(), Takeoff).Rotator();
		if (!bLeaving)
		{
			const double Settle = 1. - FMath::SmoothStep(0., 180., Flight.Distances.Last() - Distance);
			Rotation = FQuat::Slerp(Rotation.Quaternion(), Flight.EndRotation.Quaternion(), Settle).Rotator();
		}
	}
	SetActorLocationAndRotation(Position, Rotation);
}

void ABotanicusDeliveryOrderPigeon::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!Flight.bInitialized || Flight.Points.IsEmpty() || Flight.State == EPigeonState::Destroyed)
		return;

	const double Now = FlightNow();
	UpdateFlightPose(Now);
	if (GetNetMode() != NM_DedicatedServer)
		AnimateWings(Now, DeltaSeconds);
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

void ABotanicusDeliveryOrderPigeon::BeginDeparture(bool bRestoring)
{
	const FVector Start = GetActorLocation();
	TArray<FVector> Path = DeparturePath;
	if (!bRestoring || Path.Num() == 2)
		Path[0] = Start;
	SetFlightPoints(Path);
	// A save records the bird's position. Find its place on the outbound route
	// so a restored bird already outside does not go back through the door.
	if (bRestoring && Path.Num() > 2)
		Flight.ResumeDistance = FindNearbyFlightDistance(Start);

	Flight.State = EPigeonState::Departing;
	Flight.StartRotation = GetActorRotation();
	Flight.StartedAt = FlightNow();
	Flight.EaseExponent = FMath::Clamp(DepartureAcceleration, 1.f, 4.f);
	Flight.Duration = FMath::Max(.1f, static_cast<float>(
		(Flight.Distances.Last() - Flight.ResumeDistance) * Flight.EaseExponent / FMath::Max(1.f, DepartureSpeed)));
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
				Meat->StartHuntingFall(DeparturePath[0] - FVector::UpVector * HoverHeight, FVector::ZeroVector, Drop);
			}
		}
	}

	Destroy();
	return true;
}

