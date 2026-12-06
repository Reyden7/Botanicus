#include "Deliveroohrooh/BotanicusDeliveryOrderActors.h"

#include "Components/AudioComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Curves/CurveFloat.h"
#include "Deliveroohrooh/BotanicusDeliveryOrderManager.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/GameStateBase.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "Sales/BotanicusCommercialCarnivore.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"

using EPhase = EBotanicusDeliveryDronePhase;

namespace
{
constexpr double BeamFadeSeconds = .25;

double FlightDuration(const FVector& A, const FVector& B, double Speed)
{
	return FMath::Max(.1, FVector::Dist(A, B) / FMath::Max(Speed, 1.));
}
}

ABotanicusDeliveryDrone::ABotanicusDeliveryDrone()
{
	bUseBlueprintAppearance = true;
	bInteractionEnabled = false;
	bAlwaysRelevant = true;
	SetReplicateMovement(false);
	PrimaryActorTick.bCanEverTick = true;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Hologram(
		TEXT("/Game/Botanicus/Materials/Silhouette/M_Silhouette_Hologram_Blue.M_Silhouette_Hologram_Blue"));

	Mesh->SetStaticMesh(Cube.Object);
	Mesh->SetRelativeScale3D(FVector(1.7, 1.15, .28));
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	CargoRoot = CreateDefaultSubobject<USceneComponent>(TEXT("Chargement"));
	CargoRoot->SetupAttachment(SceneRoot);
	CargoRoot->SetRelativeLocation(FVector(0, 0, -30));

	CargoBay = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CargoBay"));
	CargoBay->SetupAttachment(CargoRoot);
	CargoBay->SetStaticMesh(Cube.Object);
	CargoBay->SetRelativeScale3D(FVector(1.3, .92, .16));
	CargoBay->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	for (int32 Index = 0; Index < 4; ++Index)
	{
		auto* Point = CreateDefaultSubobject<USceneComponent>(FName(*FString::Printf(TEXT("Cargo%d"), Index + 1)));
		Point->SetupAttachment(CargoRoot);
		Point->SetRelativeLocation(FVector((Index / 2) * 55 - 27.5, (Index % 2) * 48 - 24, 0));
		CargoPoints.Add(Point);

		auto* Blade = CreateDefaultSubobject<UStaticMeshComponent>(FName(*FString::Printf(TEXT("Propeller%d"), Index + 1)));
		Blade->SetupAttachment(SceneRoot);
		Blade->SetStaticMesh(Cube.Object);
		Blade->SetRelativeLocation(FVector((Index / 2) ? 73 : -73, (Index % 2) ? 72 : -72, 23));
		Blade->SetRelativeScale3D(FVector(.62, .13, .055));
		Blade->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Propellers.Add(Blade);
	}

	CollectionBeamOrigin = CreateDefaultSubobject<USceneComponent>(TEXT("CollectionBeamOrigin"));
	CollectionBeamOrigin->SetupAttachment(CargoRoot);
	CollectionBeamOrigin->SetRelativeLocation(FVector(0, 0, -10));
	CollectionBeamEffect = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CollectionBeamEffect"));
	CollectionBeamEffect->SetupAttachment(CollectionBeamOrigin);
	CollectionBeamEffect->SetStaticMesh(Cylinder.Object);
	CollectionBeamEffect->SetMaterial(0, Hologram.Object);
	CollectionBeamEffect->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	CollectionBeamEffect->SetCastShadow(false);
	CollectionBeamEffect->SetVisibility(false);

	DroneLights = CreateDefaultSubobject<UPointLightComponent>(TEXT("DroneLights"));
	DroneLights->SetupAttachment(CargoRoot);
	DroneLights->SetRelativeLocation(FVector(0, 0, -15));
	DroneLights->SetIntensity(180.f);
	DroneLights->SetAttenuationRadius(165.f);
	DroneLights->SetLightColor(BeamColor);
	DroneLights->SetCastShadows(false);

	DroneAudio = CreateDefaultSubobject<UAudioComponent>(TEXT("DroneAudio"));
	DroneAudio->SetupAttachment(SceneRoot);
	DroneAudio->bAutoActivate = false;
}

void ABotanicusDeliveryDrone::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ABotanicusDeliveryDrone, Zone);
	DOREPLIFETIME(ABotanicusDeliveryDrone, Flight);
	DOREPLIFETIME(ABotanicusDeliveryDrone, Cargo);
	DOREPLIFETIME(ABotanicusDeliveryDrone, HoverStarted);
	DOREPLIFETIME(ABotanicusDeliveryDrone, ShipmentId);
	DOREPLIFETIME(ABotanicusDeliveryDrone, CarriedOrders);
}

double ABotanicusDeliveryDrone::ServerNow() const
{
	const auto* Clock = GetWorld()->GetGameState<AGameStateBase>();
	return Clock ? Clock->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
}

bool ABotanicusDeliveryDrone::StartPickup(ABotanicusDeliveryPickupZone& PickupZone)
{
	if (!HasAuthority() || Flight.Phase != EPhase::Inactive)
		return false;
	Manager = PickupZone.GetOrderManager();
	if (!Manager.IsValid())
		return false;

	Zone = &PickupZone;
	const FVector Spawn = Zone->DroneSpawnPoint->GetComponentLocation();
	const FVector Approach = Zone->ApproachPoint->GetComponentLocation();
	SetActorLocationAndRotation(Spawn, FRotator(0, (Approach - Spawn).Rotation().Yaw, 0), false);
	SetFlight(EPhase::Incoming, Spawn, Approach, Approach, FlightDuration(Spawn, Approach, ApproachSpeed), ServerNow());
	return true;
}

void ABotanicusDeliveryDrone::SetFlight(EPhase Phase, const FVector& Start, const FVector& Waypoint,
	const FVector& End, double Duration, double Now)
{
	Flight.Phase = Phase;
	Flight.Start = Start;
	Flight.Waypoint = Waypoint;
	Flight.End = End;
	Flight.Duration = Duration;
	Flight.Started = Now;
	ForceNetUpdate();
}

void ABotanicusDeliveryDrone::SetStationaryPhase(EPhase Phase, double Duration, double Now)
{
	const FVector Hover = Zone->DroneHoverPoint->GetComponentLocation();
	SetFlight(Phase, Hover, Hover, Hover, Duration, Now);
}

FVector ABotanicusDeliveryDrone::GetTravelPosition(double Elapsed) const
{
	const double Alpha = FMath::Clamp(Elapsed / FMath::Max(Flight.Duration, .01), 0., 1.);
	const double T = FlightCurve && Alpha > 0. && Alpha < 1.
		? FMath::Clamp(static_cast<double>(FlightCurve->GetFloatValue(Alpha)), 0., 1.) : Alpha;
	if (Flight.Phase == EPhase::Incoming)
		return FMath::Lerp(Flight.Start, Flight.End, T * (.55 + T * (.9 - .45 * T)));
	if (Flight.Phase == EPhase::Approaching)
		return FMath::Lerp(Flight.Start, Flight.End, FMath::Lerp(T, T + T * T * (1. - T),
			static_cast<double>(ApproachDeceleration)));

	const FVector In = Flight.Waypoint - Flight.Start;
	const FVector Out = Flight.End - Flight.Waypoint;
	const FVector Tangent = (Flight.End - Flight.Start).GetSafeNormal();
	const double FirstLength = In.Size(), SecondLength = Out.Size();
	const double Distance = (FirstLength + SecondLength) *
		FMath::Lerp(T, T * (.5 + T * (.75 - .25 * T)), static_cast<double>(DepartureAcceleration));
	if (Distance < FirstLength)
		return FMath::CubicInterp(Flight.Start, In, Flight.Waypoint, Tangent * FirstLength, Distance / FirstLength);
	return FMath::CubicInterp(Flight.Waypoint, Tangent * SecondLength, Flight.End, Out,
		FMath::Clamp((Distance - FirstLength) / FMath::Max(1., SecondLength), 0., 1.));
}

void ABotanicusDeliveryDrone::UpdatePose(double Now, float DeltaSeconds)
{
	const bool bTravel = Flight.Phase == EPhase::Incoming || Flight.Phase == EPhase::Approaching || Flight.Phase == EPhase::Departing;
	if (bTravel)
	{
		const double Elapsed = FMath::Clamp(Now - Flight.Started, 0., Flight.Duration);
		const FVector Position = GetTravelPosition(Elapsed);
		const FVector Direction = GetTravelPosition(Elapsed + .035) - GetTravelPosition(Elapsed - .035);
		FRotator Facing = GetActorRotation();
		if (!Direction.IsNearlyZero(.01))
			Facing = FMath::RInterpTo(Facing, FRotator(0, Direction.Rotation().Yaw, 0), DeltaSeconds, 5.f);
		SetActorLocationAndRotation(Position, Facing, false);
	}
	else if (Flight.Phase >= EPhase::Hovering && Flight.Phase <= EPhase::Loading)
	{
		const double HoverAge = FMath::Max(0., Now - HoverStarted);
		const double Bob = FMath::Sin(HoverAge * 2.7) * HoverOscillation * FMath::Clamp(HoverAge * 2., 0., 1.);
		SetActorLocation(Flight.End + FVector(0, 0, Bob), false);
	}
}

void ABotanicusDeliveryDrone::UpdateCargo(double Now)
{
	if (Flight.Phase != EPhase::Loading && Flight.Phase != EPhase::Departing)
		return;
	for (int32 Index = 0; Index < Cargo.Num(); ++Index)
	{
		const auto& Entry = Cargo[Index];
		if (!IsValid(Entry.Item) || !Entry.Item->IsDeliveryCargo() ||
			Entry.Item->GetDeliveryObjectId() != Entry.ItemId || Now < Entry.LiftTime)
			continue;

		const double T = FMath::Clamp((Now - Entry.LiftTime) / FMath::Max(.1f, LiftSeconds), 0., 1.);
		const double Ease = T * T * (3. - 2. * T);
		const FVector Destination = CargoPoints.IsEmpty()
			? CargoRoot->GetComponentLocation() : CargoPoints[Index % CargoPoints.Num()]->GetComponentLocation();
		FVector Position = FMath::Lerp(Entry.Origin.GetLocation(), Destination, Ease);
		Position.Z += FMath::Sin(PI * Ease) * 40.;
		Entry.Item->SetActorLocation(Position, false, nullptr, ETeleportType::TeleportPhysics);
		if (HasAuthority() && T >= 1. && !Entry.Item->IsHidden())
		{
			Entry.Item->SetActorHiddenInGame(true);
			Entry.Item->ForceNetUpdate();
			if (auto* Carnivore = ABotanicusCommercialCarnivore::ForContainer(Entry.Item))
				Carnivore->SetActorHiddenInGame(true);
		}
	}
}

bool ABotanicusDeliveryDrone::HasIntactCargo() const
{
	const auto* Orders = Manager.Get();
	if (!Orders || !IsValid(Zone) || Cargo.IsEmpty())
		return false;
	for (const auto& Entry : Cargo)
	{
		const auto* Reservation = Orders->GetDeposit(Entry.ItemId);
		if (!IsValid(Entry.Item) || Entry.Item->GetDeliveryObjectId() != Entry.ItemId ||
			Zone->GetOccupant(Entry.Item->GetDeliverySlot()) != Entry.Item || !Reservation ||
			!Reservation->bLocked || !CarriedOrders.Contains(Reservation->OrderId))
			return false;
	}
	return true;
}

void ABotanicusDeliveryDrone::Advance(double Now)
{
	auto* Orders = Manager.Get();
	if (!Orders || !IsValid(Zone))
	{
		AbortPickup();
		return;
	}
	if (Now < Flight.Started + Flight.Duration)
		return;
	if (ShipmentId.IsValid() && !HasIntactCargo())
	{
		AbortPickup();
		return;
	}

	switch (Flight.Phase)
	{
	case EPhase::Incoming:
	{
		const FVector Hover = Zone->DroneHoverPoint->GetComponentLocation();
		SetFlight(EPhase::Approaching, Flight.End, Hover, Hover, FlightDuration(Flight.End, Hover, ApproachSpeed), Now);
		break;
	}
	case EPhase::Approaching:
		HoverStarted = Now;
		SetStationaryPhase(EPhase::Hovering, FMath::Max(0.f, HoverSettleSeconds), Now);
		break;
	case EPhase::Hovering:
		SetStationaryPhase(EPhase::Scanning, FMath::Max(0.f, ScanSeconds), Now);
		break;
	case EPhase::Scanning:
	{
		TArray<ABotanicusPlaceableItemActor*> Plants;
		if (!Orders->BeginLoading(*Zone, ShipmentId, CarriedOrders, Plants))
		{
			AbortPickup();
			return;
		}
		Plants.Sort([](const auto& A, const auto& B) { return A.GetDeliverySlot() < B.GetDeliverySlot(); });
		const double Interval = FMath::Max(0.f, LiftInterval);
		for (auto* Item : Plants)
		{
			auto& Entry = Cargo.AddDefaulted_GetRef();
			Entry.Item = Item;
			Entry.ItemId = Item->GetDeliveryObjectId();
			Entry.Origin = Item->GetActorTransform();
			Entry.LiftTime = Now + (Cargo.Num() - 1) * Interval;
			Item->BeginDeliveryCargo();
		}
		SetStationaryPhase(EPhase::Loading, (Cargo.Num() - 1) * Interval + FMath::Max(.1f, LiftSeconds), Now);
		break;
	}
	case EPhase::Loading:
	{
		const FVector Start = GetActorLocation();
		const FVector Via = Zone->DroneDeparturePoint->GetComponentLocation();
		const FVector End = Zone->DroneDespawnPoint->GetComponentLocation();
		if (!Orders->MarkShipmentInTransit(ShipmentId))
		{
			AbortPickup();
			return;
		}
		SetFlight(EPhase::Departing, Start, Via, End,
			FlightDuration(Start, Via, DepartureSpeed) + FlightDuration(Via, End, DepartureSpeed), Now);
		break;
	}
	case EPhase::Departing:
		// Commit only after the actual flight has reached its authored exit point.
		if (!GetActorLocation().Equals(Flight.End, 2.) || !Orders->CompleteShipment(*this))
			AbortPickup();
		else
		{
			Flight.Phase = EPhase::Completed;
			Destroy();
		}
		break;
	default:
		break;
	}
}

void ABotanicusDeliveryDrone::PlayCue(USoundBase* Cue)
{
	if (Cue)
		UGameplayStatics::SpawnSoundAttached(Cue, DroneAudio, NAME_None, FVector::ZeroVector,
			EAttachLocation::KeepRelativeOffset, true, 1.f, 1.f, 0.f, RuntimeAttenuation);
}

void ABotanicusDeliveryDrone::UpdatePresentation(double Now, float DeltaSeconds)
{
	if (!RuntimeAttenuation)
	{
		RuntimeAttenuation = Attenuation;
		if (!RuntimeAttenuation)
		{
			RuntimeAttenuation = NewObject<USoundAttenuation>(this);
			RuntimeAttenuation->Attenuation.AttenuationShapeExtents = FVector(AudioInnerRadius, 0, 0);
			RuntimeAttenuation->Attenuation.FalloffDistance = AudioFalloff;
		}
		DroneAudio->AttenuationSettings = RuntimeAttenuation;
		if (PropellerLoop)
		{
			DroneAudio->SetSound(PropellerLoop);
			DroneAudio->Play();
		}
	}
	if (PresentedPhase != Flight.Phase)
	{
		PresentedPhase = Flight.Phase;
		if (Now - Flight.Started < .65)
		{
			if (PresentedPhase == EPhase::Incoming)
				PlayCue(ArrivalSound);
			else if (PresentedPhase == EPhase::Loading)
				PlayCue(BeamSound);
			else if (PresentedPhase == EPhase::Departing)
			{
				PlayCue(LoadedSound);
				PlayCue(DepartureSound);
			}
		}
	}
	for (int32 Index = 0; Index < Propellers.Num(); ++Index)
		if (auto* Propeller = Propellers[Index].Get())
			Propeller->AddLocalRotation(FRotator(0, DeltaSeconds * PropellerSpeed * (Index % 2 ? 1.f : -1.f), 0));

	const double Age = FMath::Max(0., Now - Flight.Started);
	const double Beam = Flight.Phase == EPhase::Loading ? FMath::Min(1., Age / BeamFadeSeconds)
		: Flight.Phase == EPhase::Departing ? FMath::Max(0., 1. - Age / BeamFadeSeconds) : 0.;
	CollectionBeamEffect->SetVisibility(Beam > 0. && IsValid(Zone));
	if (Beam > 0. && IsValid(Zone))
	{
		if (!BeamMaterial)
		{
			BeamMaterial = CollectionBeamEffect->CreateDynamicMaterialInstance(0);
			if (BeamMaterial)
			{
				BeamMaterial->SetVectorParameterValue(TEXT("BodyTint"), BeamColor);
				BeamMaterial->SetVectorParameterValue(TEXT("RimTint"), BeamColor);
			}
		}
		if (BeamMaterial)
		{
			BeamMaterial->SetScalarParameterValue(TEXT("Opacity"), BeamOpacity * Beam);
			BeamMaterial->SetScalarParameterValue(TEXT("Emission"), BeamIntensity * Beam);
		}
		const FVector From = CollectionBeamOrigin->GetComponentLocation();
		const FVector To = Zone->PickupPoint->GetComponentLocation();
		const FVector Ray = From - To;
		CollectionBeamEffect->SetWorldLocationAndRotation((From + To) * .5, FRotationMatrix::MakeFromZ(Ray).Rotator());
		CollectionBeamEffect->SetWorldScale3D(FVector(BeamRadius / 50., BeamRadius / 50., Ray.Size() / 100.));
	}
	while (Flight.Phase == EPhase::Loading && Cargo.IsValidIndex(PresentedCargo) && Cargo[PresentedCargo].LiftTime <= Now)
	{
		if (Now - Cargo[PresentedCargo].LiftTime < .24)
			PlayCue(CollectionSound);
		++PresentedCargo;
	}
}

void ABotanicusDeliveryDrone::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (Flight.Phase == EPhase::Inactive || Flight.Phase >= EPhase::Completed)
		return;
	const double Now = ServerNow();
	UpdatePose(Now, DeltaSeconds);
	UpdateCargo(Now);
	if (HasAuthority())
		Advance(Now);
	if (IsValid(this) && GetNetMode() != NM_DedicatedServer && Flight.Phase < EPhase::Completed)
		UpdatePresentation(Now, DeltaSeconds);
}

void ABotanicusDeliveryDrone::AbortPickup()
{
	Flight.Phase = EPhase::Aborted;
	Destroy();
}

void ABotanicusDeliveryDrone::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (HasAuthority() && EndPlayReason == EEndPlayReason::Destroyed && GetWorld() && !GetWorld()->bIsTearingDown)
	{
		if (Flight.Phase != EPhase::Completed)
		{
			for (const auto& Entry : Cargo)
				if (IsValid(Entry.Item))
				{
					Entry.Item->RestoreDeliveryCargo();
					if (auto* Carnivore = ABotanicusCommercialCarnivore::ForContainer(Entry.Item))
						Carnivore->SetActorHiddenInGame(false);
				}
			if (auto* Orders = Manager.Get())
			{
				if (ShipmentId.IsValid())
					Orders->CancelLoading(ShipmentId);
				else if (IsValid(Zone))
					Orders->RetryPickup(Zone->ZoneId);
			}
		}
		if (IsValid(Zone))
			Zone->DroneRemoved(*this);
	}
	Super::EndPlay(EndPlayReason);
}

