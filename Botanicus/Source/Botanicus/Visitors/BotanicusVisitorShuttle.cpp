// Copyright Epic Games, Inc. All Rights Reserved.

#include "Visitors/BotanicusVisitorShuttle.h"

#include "Botanicus.h"
#include "Components/AudioComponent.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "GameFramework/GameStateBase.h"
#include "Net/UnrealNetwork.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"

namespace
{
constexpr float ApproachDistance = 6500.f;
constexpr float ApproachTime = 8.f;
constexpr float DepartureTime = 8.f;
constexpr float ThrusterFlightLevel = .9f;
constexpr float ThrusterLandingLevel = .13f;
constexpr float TakeoffCrossfadeTime = 1.65f;
constexpr float DoorAudioMargin = .3f;

FVector GetCruiseExtent(const FVector& HullExtent)
{
	return FVector(HullExtent.Size2D() + 50.0, HullExtent.Size2D() + 50.0, HullExtent.Z + 8.0);
}

bool IsClear(UWorld& World, const FVector& From, const FVector& To, const FQuat& Rotation,
	const FVector& Extent, const AActor* Ignore, bool bLogBlocker = false)
{
	const FCollisionQueryParams Query(SCENE_QUERY_STAT(BotanicusShuttleFlight), false, Ignore);
	FHitResult Hit;
	const bool bBlocked = World.SweepSingleByChannel(Hit, From, To, Rotation, ECC_WorldDynamic,
		FCollisionShape::MakeBox(Extent), Query);
	UE_CLOG(bBlocked && bLogBlocker, LogBotanicus, Verbose,
		TEXT("Shuttle column at %s blocked by %s"), *From.ToCompactString(), *GetNameSafe(Hit.GetActor()));
	return !bBlocked;
}

FTransform At(const FVector& Location, const FQuat& Rotation)
{
	return FTransform(Rotation, Location);
}
}

ABotanicusVisitorShuttle::ABotanicusVisitorShuttle()
{
	bReplicates = true;
	bAlwaysRelevant = true;
	SetReplicateMovement(false);
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	Hull = CreateDefaultSubobject<UBoxComponent>(TEXT("Hull"));
	SetRootComponent(Hull);
	Hull->SetCollisionObjectType(ECC_WorldDynamic);
	Hull->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Hull->SetCollisionResponseToAllChannels(ECR_Ignore);
	Hull->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	Hull->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
	Hull->SetGenerateOverlapEvents(false);
	Hull->SetCanEverAffectNavigation(false);

	ShipMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ShuttleMesh"));
	ShipMesh->SetupAttachment(Hull);
	ShipMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ShipMesh->SetCanEverAffectNavigation(false);

	ThrusterAudio = CreateDefaultSubobject<UAudioComponent>(TEXT("ShuttleThrusterAudio"));
	TransitionAudio = CreateDefaultSubobject<UAudioComponent>(TEXT("ShuttleTransitionAudio"));
	DoorAudio = CreateDefaultSubobject<UAudioComponent>(TEXT("ShuttleDoorAudio"));
	for (UAudioComponent* Audio : {ThrusterAudio.Get(), TransitionAudio.Get(), DoorAudio.Get()})
	{
		Audio->SetupAttachment(Hull);
		Audio->bAutoActivate = false;
		Audio->bAllowSpatialization = true;
		Audio->bStopWhenOwnerDestroyed = true;
	}
}

void ABotanicusVisitorShuttle::BeginPlay()
{
	Super::BeginPlay();
	// The server uses the clip durations to schedule disembarkation and takeoff.
	DoorOpenSound = LoadObject<USoundBase>(nullptr,
		TEXT("/Game/Botanicus/Audio/Visitors/SW_VisitorShuttleDoorOpen.SW_VisitorShuttleDoorOpen"));
	DoorCloseSound = LoadObject<USoundBase>(nullptr,
		TEXT("/Game/Botanicus/Audio/Visitors/SW_VisitorShuttleDoorClose.SW_VisitorShuttleDoorClose"));
	if (GetNetMode() == NM_DedicatedServer)
		return;

	auto* Attenuation = LoadObject<USoundAttenuation>(nullptr,
		TEXT("/Game/Botanicus/Audio/Delivery/SA_DeliveryShip.SA_DeliveryShip"));
	ThrusterAudio->AttenuationSettings = Attenuation;
	TransitionAudio->AttenuationSettings = Attenuation;
	DoorAudio->AttenuationSettings = Attenuation;
	ThrusterAudio->SetSound(LoadObject<USoundBase>(nullptr,
		TEXT("/Game/Botanicus/Audio/Visitors/SW_VisitorShuttleThruster.SW_VisitorShuttleThruster")));
	LandingSound = LoadObject<USoundBase>(nullptr,
		TEXT("/Game/Botanicus/Audio/Visitors/SW_VisitorShuttleLanding.SW_VisitorShuttleLanding"));
	TakeoffSound = LoadObject<USoundBase>(nullptr,
		TEXT("/Game/Botanicus/Audio/Visitors/SW_VisitorShuttleTakeoff.SW_VisitorShuttleTakeoff"));
	const float Elapsed = Flight.HeldElapsed >= 0.f ? Flight.HeldElapsed : ServerNow() - Flight.StartedAt;
	UpdateFlightAudio(FMath::Max(0.f, Elapsed));
}

void ABotanicusVisitorShuttle::EndPlay(const EEndPlayReason::Type Reason)
{
	GetWorldTimerManager().ClearTimer(ThrusterFadeTimer);
	Super::EndPlay(Reason);
}

const TCHAR* ABotanicusVisitorShuttle::GetDefaultMeshPath()
{
	return TEXT("/Game/spaceship/Meshes/Examples/SM_StarSparrow01.SM_StarSparrow01");
}

void ABotanicusVisitorShuttle::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ABotanicusVisitorShuttle, Appearance);
	DOREPLIFETIME(ABotanicusVisitorShuttle, AppearanceScale);
	DOREPLIFETIME(ABotanicusVisitorShuttle, Flight);
}

bool ABotanicusVisitorShuttle::HasMovingShuttle(UWorld& World)
{
	for (TActorIterator<ABotanicusVisitorShuttle> It(&World); It; ++It)
	{
		if (It->HoldsAirspace())
			return true;
	}
	return false;
}

bool ABotanicusVisitorShuttle::FindFlightPath(UWorld& World, const FTransform& Landing, const FVector& HullExtent,
	const AActor* Ignore, FVector& OutHover, FVector& OutFarPoint)
{
	const FVector Ground = Landing.GetLocation();
	const FVector CruiseExtent = GetCruiseExtent(HullExtent);
	const float FirstHeading = FMath::FRandRange(0.f, 360.f);
	for (const float Altitude : {2200.f, 3400.f, 5000.f})
	{
		const FVector Hover = Ground + FVector::UpVector * Altitude;
		if (!IsClear(World, Ground, Hover, Landing.GetRotation(), HullExtent + FVector(25, 25, 3), Ignore, true))
			break;

		for (int32 Direction = 0; Direction < 8; ++Direction)
		{
			const FVector Far = Hover + FRotator(0, FirstHeading + 45.f * Direction, 0).Vector() * ApproachDistance;
			if (IsClear(World, Far, Hover, FQuat::Identity, CruiseExtent, Ignore))
			{
				OutHover = Hover;
				OutFarPoint = Far;
				return true;
			}
		}
	}
	return false;
}

void ABotanicusVisitorShuttle::StartArrival(UStaticMesh* Mesh, float Scale, const FTransform& Landing,
	const FVector& Hover, const FVector& Far)
{
	Appearance = Mesh;
	AppearanceScale = Scale;
	OnRep_Appearance();
	LandingTransform = Landing;
	HoverPoint = Hover;
	FarPoint = Far;
	const FQuat Heading = (Hover - Far).Rotation().Quaternion();
	SetPhase(EBotanicusShuttlePhase::Approach, At(Far, Heading), At(Hover, Landing.GetRotation()), ApproachTime);
}

bool ABotanicusVisitorShuttle::CanDisembark() const
{
	return IsParked() && ServerNow() - Flight.StartedAt >= Flight.Duration;
}

bool ABotanicusVisitorShuttle::TryDepart()
{
	if (!CanDisembark() || !FindFlightPath(*GetWorld(), LandingTransform, Hull->GetUnscaledBoxExtent(), this,
		HoverPoint, FarPoint))
		return false;

	const float DoorClosingTime = DoorCloseSound ? DoorCloseSound->GetDuration() + DoorAudioMargin : 0.f;
	SetPhase(EBotanicusShuttlePhase::ClosingDoors, LandingTransform, LandingTransform, DoorClosingTime);
	return true;
}

double ABotanicusVisitorShuttle::ServerNow() const
{
	const auto* State = GetWorld()->GetGameState();
	return State ? State->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
}

void ABotanicusVisitorShuttle::SetPhase(EBotanicusShuttlePhase Phase, const FTransform& From, const FTransform& To, float Duration)
{
	Flight = {Phase, From, To, ServerNow(), Duration, -1.f};
	LastElapsed = 0.f;
	OnRep_Flight();
	ForceNetUpdate();
}

FTransform ABotanicusVisitorShuttle::SampleFlight(float Elapsed) const
{
	if (Flight.Duration <= 0.f)
		return Flight.To;

	const double Alpha = FMath::Clamp(Elapsed / Flight.Duration, 0.f, 1.f);
	const double Travel = FMath::InterpEaseInOut(0.0, 1.0, Alpha, 2.0);
	const double Turn = Flight.Phase == EBotanicusShuttlePhase::Approach
		? FMath::SmoothStep(0.55, 1.0, Alpha) : FMath::SmoothStep(0.0, 0.45, Alpha);
	return At(FMath::Lerp(Flight.From.GetLocation(), Flight.To.GetLocation(), Travel),
		FQuat::Slerp(Flight.From.GetRotation(), Flight.To.GetRotation(), Turn));
}

void ABotanicusVisitorShuttle::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const double Now = ServerNow();
	if (Flight.Phase == EBotanicusShuttlePhase::ClosingDoors)
	{
		if (HasAuthority() && Now - Flight.StartedAt >= Flight.Duration)
			CompletePhase();
		return;
	}

	const bool bHeld = Flight.HeldElapsed >= 0.f;
	const float Elapsed = FMath::Min(Flight.Duration, bHeld
		? Flight.HeldElapsed + (HasAuthority() ? DeltaSeconds : 0.f)
		: static_cast<float>(Now - Flight.StartedAt));
	const FTransform Next = SampleFlight(Elapsed);
	if (HasAuthority())
	{
		const FVector Extent = Hull->GetUnscaledBoxExtent();
		const bool bCruising = Flight.Phase == EBotanicusShuttlePhase::Approach || Flight.Phase == EBotanicusShuttlePhase::Departure;
		if (!IsClear(*GetWorld(), GetActorLocation(), Next.GetLocation(), bCruising ? FQuat::Identity : Next.GetRotation(),
			bCruising ? GetCruiseExtent(Extent) : Extent + FVector(25, 25, 3), this))
		{
			if (!bHeld)
			{
				Flight.HeldElapsed = LastElapsed;
				BlockedSince = Now;
				ForceNetUpdate();
			}
			else if (Flight.Phase == EBotanicusShuttlePhase::Landing && Now - BlockedSince > 8.0)
			{
				// The touchdown area became occupied. Retire through the same clear approach.
				const FTransform Up = At(HoverPoint, LandingTransform.GetRotation());
				SetPhase(EBotanicusShuttlePhase::Takeoff, GetActorTransform(), Up,
					FMath::Max(1.f, static_cast<float>(FVector::Dist(GetActorLocation(), HoverPoint) / 650.f)));
			}
			return;
		}
		if (bHeld)
		{
			Flight.StartedAt = Now - Elapsed;
			Flight.HeldElapsed = -1.f;
			ForceNetUpdate();
		}
		LastElapsed = Elapsed;
	}

	SetActorTransform(Next, false, nullptr, ETeleportType::TeleportPhysics);
	if (HasAuthority() && Elapsed >= Flight.Duration)
		CompletePhase();
}

void ABotanicusVisitorShuttle::CompletePhase()
{
	switch (Flight.Phase)
	{
	case EBotanicusShuttlePhase::Approach:
		SetPhase(EBotanicusShuttlePhase::Landing, GetActorTransform(), LandingTransform,
			FVector::Dist(HoverPoint, LandingTransform.GetLocation()) / 550.f);
		break;
	case EBotanicusShuttlePhase::Landing:
	{
		const float DoorOpeningTime = DoorOpenSound ? DoorOpenSound->GetDuration() + DoorAudioMargin : .85f;
		SetPhase(EBotanicusShuttlePhase::Parked, LandingTransform, LandingTransform, DoorOpeningTime);
		break;
	}
	case EBotanicusShuttlePhase::ClosingDoors:
		SetPhase(EBotanicusShuttlePhase::Takeoff, LandingTransform, At(HoverPoint, LandingTransform.GetRotation()),
			FVector::Dist(LandingTransform.GetLocation(), HoverPoint) / 650.f);
		break;
	case EBotanicusShuttlePhase::Takeoff:
		SetPhase(EBotanicusShuttlePhase::Departure, GetActorTransform(),
			At(FarPoint, (FarPoint - HoverPoint).Rotation().Quaternion()), DepartureTime);
		break;
	case EBotanicusShuttlePhase::Departure:
		Destroy();
		break;
	default:
		break;
	}
}

void ABotanicusVisitorShuttle::OnRep_Appearance()
{
	if (!Appearance)
		return;
	const FBoxSphereBounds Bounds = Appearance->GetBounds();
	Hull->SetBoxExtent(Bounds.BoxExtent * AppearanceScale);
	ShipMesh->SetStaticMesh(Appearance);
	ShipMesh->SetRelativeScale3D(FVector(AppearanceScale));
	ShipMesh->SetRelativeLocation(-Bounds.Origin * AppearanceScale);
}

void ABotanicusVisitorShuttle::OnRep_Flight()
{
	const float Elapsed = Flight.HeldElapsed >= 0.f ? Flight.HeldElapsed : ServerNow() - Flight.StartedAt;
	SetActorTransform(SampleFlight(Elapsed), false, nullptr, ETeleportType::TeleportPhysics);
	const bool bClosingDoors = Flight.Phase == EBotanicusShuttlePhase::ClosingDoors;
	Hull->SetCollisionEnabled((IsParked() || bClosingDoors) ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
	SetActorTickEnabled(HoldsAirspace() && (!bClosingDoors || HasAuthority()));
	UpdateFlightAudio(FMath::Max(0.f, Elapsed));
}

void ABotanicusVisitorShuttle::SetThrusterLevel(float FadeSeconds, float Level)
{
	if (ThrusterAudio->IsPlaying())
		ThrusterAudio->AdjustVolume(FadeSeconds, Level, EAudioFaderCurve::SCurve);
	else if (ThrusterAudio->Sound)
		ThrusterAudio->FadeIn(FadeSeconds, Level, 0.f, EAudioFaderCurve::SCurve);
}

void ABotanicusVisitorShuttle::PlayDoorSound(USoundBase* Sound, float Elapsed)
{
	if (!Sound || Elapsed >= Sound->GetDuration())
		return;

	DoorAudio->SetSound(Sound);
	DoorAudio->Play(Elapsed);
}

bool ABotanicusVisitorShuttle::PlayTransition(USoundBase* Sound, float FadeSeconds, float Elapsed)
{
	if (!Sound || Elapsed >= Sound->GetDuration())
		return false;

	TransitionAudio->SetSound(Sound);
	TransitionAudio->FadeIn(FadeSeconds, 1.f, Elapsed, EAudioFaderCurve::SCurve);
	return true;
}

void ABotanicusVisitorShuttle::CrossfadeToThrusters(float FadeSeconds)
{
	SetThrusterLevel(FadeSeconds, ThrusterFlightLevel);
	if (TransitionAudio->IsPlaying())
		TransitionAudio->FadeOut(FadeSeconds, 0.f, EAudioFaderCurve::SCurve);
}

void ABotanicusVisitorShuttle::UpdateFlightAudio(float Elapsed)
{
	// A traffic hold or a time correction can update the flight without changing its phase.
	if (!HasActorBegunPlay() || GetNetMode() == NM_DedicatedServer || Flight.Phase == AudioPhase)
		return;

	const EBotanicusShuttlePhase Previous = AudioPhase;
	AudioPhase = Flight.Phase;
	switch (AudioPhase)
	{
	case EBotanicusShuttlePhase::Approach:
		SetThrusterLevel(.65f, ThrusterFlightLevel);
		break;
	case EBotanicusShuttlePhase::Landing:
		PlayTransition(LandingSound, .6f, Elapsed);
		SetThrusterLevel(.85f, ThrusterLandingLevel);
		break;
	case EBotanicusShuttlePhase::Parked:
		GetWorldTimerManager().ClearTimer(ThrusterFadeTimer);
		if (ThrusterAudio->IsPlaying())
			ThrusterAudio->FadeOut(.5f, 0.f, EAudioFaderCurve::SCurve);
		if (TransitionAudio->IsPlaying())
			TransitionAudio->FadeOut(.5f, 0.f, EAudioFaderCurve::SCurve);
		PlayDoorSound(DoorOpenSound, Elapsed);
		break;
	case EBotanicusShuttlePhase::ClosingDoors:
		PlayDoorSound(DoorCloseSound, Elapsed);
		break;
	case EBotanicusShuttlePhase::Takeoff:
	{
		if (!PlayTransition(TakeoffSound, .22f, Elapsed))
		{
			SetThrusterLevel(.8f, ThrusterFlightLevel);
			break;
		}
		const float Remaining = TakeoffSound->GetDuration() - Elapsed;
		const float Delay = Remaining - TakeoffCrossfadeTime;
		if (Delay > 0.f)
		{
			const auto Fade = FTimerDelegate::CreateUObject(this, &ThisClass::CrossfadeToThrusters, TakeoffCrossfadeTime);
			GetWorldTimerManager().SetTimer(ThrusterFadeTimer, Fade, Delay, false);
		}
		else
			CrossfadeToThrusters(FMath::Max(.2f, Remaining));
		break;
	}
	case EBotanicusShuttlePhase::Departure:
		// When takeoff was received, let its crossfade continue through the start of departure.
		if (Previous != EBotanicusShuttlePhase::Takeoff)
			SetThrusterLevel(.75f, ThrusterFlightLevel);
		break;
	default:
		break;
	}
}
