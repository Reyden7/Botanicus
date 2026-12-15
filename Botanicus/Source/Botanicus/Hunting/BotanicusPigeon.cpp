#include "Hunting/BotanicusPigeon.h"
#include "Growing/BotanicusPlantSubsystem.h"

#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Delivery/BotanicusDeliveryZoneActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Growing/BotanicusCarnivorePrototype.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"
#include "Visitors/BotanicusVisitorZoneActor.h"

namespace
{
	constexpr float PigeonCollisionRadius = 52.f;
	constexpr double LandingClearance = 175.;

	struct FLandingFootprint
	{
		FTransform Frame;
		FVector2D HalfExtent;

		bool OverlapsFlight(const FBotanicusPigeonRoute& Route) const
		{
			const FVector Center = Frame.InverseTransformPositionNoScale(Route.Center);
			const FVector Side(-Route.Direction.Y, Route.Direction.X, 0.);
			const FVector AlongAxis = Frame.InverseTransformVectorNoScale(Route.Direction)
				* (Route.Radius * (Route.bCrossing ? .86 : 1.));
			const FVector SideAxis = Frame.InverseTransformVectorNoScale(Side)
				* (Route.Radius * (Route.bCrossing ? .17 : 1.));

			// Project the whole loop onto each pad axis. The straight stopover
			// leg between two points on this loop also stays within these bounds.
			const double AlongExtent = FMath::Sqrt(FMath::Square(AlongAxis.X) + FMath::Square(SideAxis.X));
			const double SideExtent = FMath::Sqrt(FMath::Square(AlongAxis.Y) + FMath::Square(SideAxis.Y));
			return FMath::Abs(Center.X) <= HalfExtent.X + AlongExtent + LandingClearance
				&& FMath::Abs(Center.Y) <= HalfExtent.Y + SideExtent + LandingClearance;
		}
	};

	TArray<FLandingFootprint, TInlineAllocator<4>> GetLandingFootprints(UWorld& World)
	{
		TArray<FLandingFootprint, TInlineAllocator<4>> Footprints;
		for (TActorIterator<ABotanicusVisitorZoneActor> Zone(&World); Zone; ++Zone)
		{
			if (Zone->GetZoneType() == EBotanicusVisitorZoneType::Parking)
			{
				const FRotator Heading(0., Zone->GetActorRotation().Yaw, 0.);
				const FVector Extent = Zone->GetZoneExtent() * Zone->GetActorScale3D().GetAbs();
				Footprints.Add({FTransform(Heading, Zone->GetActorLocation()), FVector2D(Extent.X, Extent.Y)});
			}
		}

		for (TActorIterator<ABotanicusDeliveryZoneActor> Zone(&World); Zone; ++Zone)
		{
			FVector Center, Extent;
			Zone->GetActorBounds(false, Center, Extent);
			Footprints.Add({FTransform(Center), FVector2D(Extent.X, Extent.Y)});
		}
		return Footprints;
	}
}

bool FBotanicusPigeonRoute::PlaceOutsideShop(const FTransform& Frame, const FVector2D& HalfExtent, float Range, int32 Side)
{
	if (HalfExtent.X < 400. || HalfExtent.Y < 400. || Range < 600.f)
		return false;

	const bool bEastWestSide = Side < 2;
	const double Sign = Side % 2 == 0 ? 1. : -1.;
	const FVector Outward = bEastWestSide ? FVector(Sign, 0., 0.) : FVector(0., Sign, 0.);
	const FVector Along = bEastWestSide ? FVector(0., 1., 0.) : FVector(1., 0., 0.);
	const double AcrossExtent = bEastWestSide ? HalfExtent.X : HalfExtent.Y;
	const double AlongExtent = bEastWestSide ? HalfExtent.Y : HalfExtent.X;
	const double Clearance = FMath::Min(400., Range * .25);
	const double MaxRadius = bCrossing ? FMath::Min3(AlongExtent, 1500., (Range - Clearance) / .34)
		: FMath::Min3(AlongExtent, 750., (Range - Clearance) * .5);
	Radius = static_cast<float>(FMath::FRandRange(MaxRadius * .65, MaxRadius));

	// Keep every point in a strip outside one wall, including the crossing's side drift.
	const double Drift = bCrossing ? Radius * .17 : Radius;
	const double HalfLength = bCrossing ? Radius * .86 : Radius;
	const double Outside = FMath::FRandRange(Clearance + Drift, Range - Drift);
	const double OffCenter = FMath::FRandRange(-AlongExtent + HalfLength, AlongExtent - HalfLength);
	const double Altitude = Center.Z;
	Center = Frame.TransformPositionNoScale(Outward * (AcrossExtent + Outside) + Along * OffCenter);
	Center.Z = Altitude;
	Direction = Frame.TransformVectorNoScale(Along * (FMath::RandBool() ? 1. : -1.));
	return true;
}

FVector FBotanicusPigeonRoute::PointAt(double FlightTime) const
{
	const FVector Side(-Direction.Y, Direction.X, 0.);
	const double Distance = FlightTime * Speed;
	const double Height = AltitudeVariation * FMath::Sin(FlightTime * .72 + Phase);
	if (bCrossing)
	{
		const double HalfLength = Radius * .86;
		const double Angle = Distance / HalfLength;
		const double Drift = Radius * .17 * FMath::Sin(Angle);
		return Center - Direction * (HalfLength * FMath::Cos(Angle)) + Side * Drift + FVector(0., 0., Height);
	}
	const double Angle = Phase + Distance / Radius;
	return Center + (Direction * FMath::Cos(Angle) + Side * FMath::Sin(Angle)) * Radius + FVector(0., 0., Height);
}


ABotanicusPigeon::ABotanicusPigeon()
{
	bReplicates = true;
	bAlwaysRelevant = true;
	SetReplicateMovement(true);
	SetNetUpdateFrequency(24.f);
	PrimaryActorTick.bCanEverTick = true;

	BodyCollision = CreateDefaultSubobject<USphereComponent>(TEXT("BirdCollision"));
	SetRootComponent(BodyCollision);
	BodyCollision->InitSphereRadius(PigeonCollisionRadius);
	BodyCollision->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	BodyCollision->SetCollisionObjectType(ECC_Pawn);
	BodyCollision->SetCollisionResponseToAllChannels(ECR_Ignore);
	BodyCollision->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
	BodyCollision->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
	BodyCollision->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	BodyCollision->SetGenerateOverlapEvents(false);
	BodyCollision->SetCanEverAffectNavigation(false);

	FlightVisual = CreateDefaultSubobject<USceneComponent>(TEXT("FlightVisual"));
	FlightVisual->SetupAttachment(BodyCollision);
	LeftWing = CreateDefaultSubobject<USceneComponent>(TEXT("LeftWing"));
	LeftWing->SetupAttachment(FlightVisual);
	LeftWing->SetRelativeLocation(FVector(4., -12., 3.));
	RightWing = CreateDefaultSubobject<USceneComponent>(TEXT("RightWing"));
	RightWing->SetupAttachment(FlightVisual);
	RightWing->SetRelativeLocation(FVector(4., 12., 3.));

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	const auto AddPart = [&](FName Name, USceneComponent* Parent, UStaticMesh* Shape, FVector Location, FVector Scale)
	{
		auto* Part = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Part->SetupAttachment(Parent);
		Part->SetStaticMesh(Shape);
		Part->SetRelativeLocation(Location);
		Part->SetRelativeScale3D(Scale);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetCanEverAffectNavigation(false);
		BlockoutParts.Add(Part);
	};
	AddPart(TEXT("Body"), FlightVisual, Sphere.Object, FVector::ZeroVector, FVector(.65, .33, .30));
	AddPart(TEXT("Head"), FlightVisual, Sphere.Object, FVector(25., 0., 11.), FVector(.25));
	AddPart(TEXT("Beak"), FlightVisual, Cube.Object, FVector(38., 0., 9.), FVector(.14, .09, .055));
	AddPart(TEXT("Tail"), FlightVisual, Cube.Object, FVector(-36., 0., 1.), FVector(.30, .30, .06));
	AddPart(TEXT("FeathersL"), LeftWing, Sphere.Object, FVector(-9., -24., 0.), FVector(.40, .59, .08));
	AddPart(TEXT("FeathersR"), RightWing, Sphere.Object, FVector(-9., 24., 0.), FVector(.40, .59, .08));
	AddPart(TEXT("FootL"), FlightVisual, Cube.Object, FVector(-3., -7., -18.), FVector(.13, .05, .06));
	AddPart(TEXT("FootR"), FlightVisual, Cube.Object, FVector(-3., 7., -18.), FVector(.13, .05, .06));
}

void ABotanicusPigeon::BeginPlay()
{
	Super::BeginPlay();
	if (GetNetMode() == NM_DedicatedServer)
		return;
	if (!HasAuthority())
	{
		// Interpolate only the local mesh. The query sphere follows Unreal's
		// replicated transform and remains authoritative for shot validation.
		VisualRelativeTransform = FlightVisual->GetRelativeTransform();
		FlightVisual->SetAbsolute(true, true, false);
		const FTransform VisualTarget = VisualRelativeTransform * GetActorTransform();
		FlightVisual->SetWorldLocationAndRotation(VisualTarget.GetLocation(), VisualTarget.Rotator());
	}

	auto* Palette = LoadObject<UMaterialInterface>(nullptr,
		TEXT("/Game/Botanicus/Carnivores/Materials/M_Carnivore_Blockout.M_Carnivore_Blockout"));
	if (!Palette)
		return;

	for (const auto& Part : BlockoutParts)
	{
		// Blueprint components may override the visual independently of flight.
		if (!Part || !Part->GetStaticMesh() || Part->GetMaterial(0) != Part->GetStaticMesh()->GetMaterial(0))
			continue;
		if (auto* Color = Part->CreateDynamicMaterialInstance(0, Palette))
		{
			const bool bWing = Part->GetAttachParent() == LeftWing || Part->GetAttachParent() == RightWing;
			const FLinearColor Tint = bWing ? FLinearColor(.24f, .29f, .39f) : FLinearColor(.45f, .52f, .62f);
			Color->SetVectorParameterValue(TEXT("Tint"), Tint);
		}
	}
}

void ABotanicusPigeon::SetFlight(ABotanicusPigeonManager& Manager, const FBotanicusPigeonRoute& NewRoute)
{
	check(HasAuthority());
	FlightManager = &Manager;
	Route = NewRoute;
	NextFlightState = FMath::FRandRange(1.0, 3.5);
	NextStopoverAt = GetWorld()->GetTimeSeconds() + FMath::FRandRange(18., 42.);
}

void ABotanicusPigeon::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ABotanicusPigeon, State);
	DOREPLIFETIME(ABotanicusPigeon, FallAudioStartedAt);
}

void ABotanicusPigeon::OnRep_State()
{
	const bool bFalling = State == EBotanicusPigeonState::Falling;
	const bool bNearGround = State == EBotanicusPigeonState::Landing || State == EBotanicusPigeonState::Grounded ||
		State == EBotanicusPigeonState::TakingOff || State == EBotanicusPigeonState::Stunned;
	const bool bHuntingVisualHidden = State == EBotanicusPigeonState::Hit || State == EBotanicusPigeonState::Despawning;
	SetActorHiddenInGame(bHuntingVisualHidden);
	SetActorEnableCollision(IsHuntingTarget() || bFalling);
	const float AliveRadius = bNearGround ? FMath::Max(22.f, FallCollisionRadius) : PigeonCollisionRadius;
	BodyCollision->SetSphereRadius(bFalling ? FallCollisionRadius : AliveRadius);
	BodyCollision->SetCollisionResponseToChannel(ECC_Visibility, IsHuntingTarget() ? ECR_Block : ECR_Ignore);
	if (bFalling)
		SyncFallingSound();
	else if (!IsHuntingTarget())
		StopFallingSound(true);
}

void ABotanicusPigeon::SetState(EBotanicusPigeonState NewState)
{
	State = NewState;
	OnRep_State();
	ForceNetUpdate();
}

void ABotanicusPigeon::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!IsHuntingTarget())
	{
		if (State == EBotanicusPigeonState::Falling && HasAuthority())
			TickHuntingFall(DeltaSeconds);
		if (GetNetMode() != NM_DedicatedServer &&
			(State == EBotanicusPigeonState::Falling || State == EBotanicusPigeonState::Landed))
			AnimateFlight(DeltaSeconds);
		return;
	}

	if (HasAuthority() && FlightManager.IsValid())
	{
		if (State == EBotanicusPigeonState::Landing || State == EBotanicusPigeonState::TakingOff)
			TickStopover(DeltaSeconds);
		else if (State == EBotanicusPigeonState::Grounded || State == EBotanicusPigeonState::Stunned)
		{
			if (GetWorld()->GetTimeSeconds() >= TakeoffAt)
				SetState(EBotanicusPigeonState::TakingOff);
		}
		else
			TickFlight(DeltaSeconds);
	}
	if (GetNetMode() != NM_DedicatedServer)
		AnimateFlight(DeltaSeconds);
}

void ABotanicusPigeon::TickFlight(float DeltaSeconds)
{
	const double Now = GetWorld()->GetTimeSeconds();
	if (Route.Speed > 0.f && Now >= NextStopoverAt)
	{
		NextStopoverAt = Now + FMath::FRandRange(5., 9.);
		if (TryStartStopover())
			return;
	}

	Elapsed += DeltaSeconds;
	const double FlightDirection = bFlyingBackwards ? -1. : 1.;
	const double NextFlightTime = FlightTime + DeltaSeconds * FlightDirection;
	const FVector Goal = Route.PointAt(NextFlightTime);
	const FVector Tangent = Route.PointAt(NextFlightTime + .035 * FlightDirection) - Goal;
	FRotator TargetRotation = Tangent.IsNearlyZero() ? GetActorRotation() : Tangent.Rotation();
	const float Bank = FMath::FindDeltaAngleDegrees(static_cast<float>(GetActorRotation().Yaw), static_cast<float>(TargetRotation.Yaw));
	TargetRotation.Roll = FMath::Clamp(Bank * 10.f, -26.f, 26.f);
	const auto Facing = FMath::RInterpTo(GetActorRotation(), TargetRotation, DeltaSeconds, 6.f);
	FHitResult Hit;
	SetActorLocationAndRotation(Goal, Facing, true, &Hit);
	if (Hit.bBlockingHit)
	{
		// Keep the last clear point on this loop and turn away from the obstruction.
		bFlyingBackwards = !bFlyingBackwards;
	}
	else
	{
		FlightTime = NextFlightTime;
	}
	if (Elapsed >= NextFlightState)
	{
		const bool bGlide = State == EBotanicusPigeonState::Flying;
		SetState(bGlide ? EBotanicusPigeonState::Gliding : EBotanicusPigeonState::Flying);
		NextFlightState = Elapsed + (bGlide ? GlideDuration : FMath::FRandRange(1.8f, 4.f));
	}
}

bool ABotanicusPigeon::TryLandInTrap(const FVector& TrapGround)
{
	const double Now = GetWorld()->GetTimeSeconds();
	if (!HasAuthority() || !FlightManager.IsValid() || Now < TrapImmuneUntil
		|| (State != EBotanicusPigeonState::Flying && State != EBotanicusPigeonState::Gliding)
		|| FlightManager->IsInShopFootprint(TrapGround, 70.))
		return false;

	const FVector Air = GetActorLocation();
	const float Radius = FMath::Max(22.f, FallCollisionRadius);
	const FVector Endpoint = TrapGround + FVector::UpVector * (Radius + 14.);
	const FCollisionQueryParams Query(SCENE_QUERY_STAT(PigeonTrap), false, this);
	const FCollisionObjectQueryParams Surfaces(ECC_TO_BITFIELD(ECC_WorldStatic) | ECC_TO_BITFIELD(ECC_WorldDynamic));
	FHitResult Obstacle;
	if (GetWorld()->SweepSingleByObjectType(Obstacle, Air, Endpoint, FQuat::Identity, Surfaces,
		FCollisionShape::MakeSphere(Radius), Query))
		return false;

	StopoverAir = Air;
	StopoverGround = Endpoint;
	StopoverProgress = 0.;
	StopoverDuration = FMath::Clamp(FVector::Distance(Air, Endpoint) / 650., .5, 2.);
	TrapImmuneUntil = Now + 30.;
	bTrapLanding = true;
	SetState(EBotanicusPigeonState::Landing);
	return true;
}

bool ABotanicusPigeon::TryStartStopover()
{
	const auto& Manager = *FlightManager.Get();
	const FVector OverGround = Route.PointAt(FlightTime + (bFlyingBackwards ? -1.65 : 1.65));
	if (Manager.IsInShopFootprint(OverGround, 70.))
		return false;

	const FCollisionQueryParams Query(SCENE_QUERY_STAT(BotanicusPigeonStopover), false, this);
	const FCollisionObjectQueryParams Surfaces(ECC_TO_BITFIELD(ECC_WorldStatic) | ECC_TO_BITFIELD(ECC_WorldDynamic));
	const double ShopHeight = Manager.GetActorLocation().Z;
	FHitResult Floor;
	if (!GetWorld()->LineTraceSingleByObjectType(Floor, OverGround, FVector(OverGround.X, OverGround.Y, ShopHeight - 500.),
		Surfaces, Query) || Floor.ImpactNormal.Z < .85 || Floor.ImpactPoint.Z > ShopHeight + 130.)
		return false;

	const float Radius = FMath::Max(22.f, FallCollisionRadius);
	const FVector Ground = Floor.ImpactPoint + FVector::UpVector * (Radius + 4.);
	const FVector Air = GetActorLocation();
	FHitResult Obstacle;
	if (GetWorld()->SweepSingleByObjectType(Obstacle, Air, Ground, FQuat::Identity, Surfaces,
		FCollisionShape::MakeSphere(Radius), Query))
		return false;

	StopoverAir = Air;
	StopoverGround = Ground;
	StopoverProgress = 0.;
	StopoverDuration = FMath::Clamp(FVector::Distance(Air, Ground) / 400., 2.2, 4.5);
	SetState(EBotanicusPigeonState::Landing);
	return true;
}

void ABotanicusPigeon::TickStopover(float DeltaSeconds)
{
	const bool bLanding = State == EBotanicusPigeonState::Landing;
	const double Step = DeltaSeconds / StopoverDuration;
	const double Progress = FMath::Clamp(StopoverProgress + (bLanding ? Step : -Step * 1.25), 0., 1.);
	const FVector Goal = FMath::Lerp(StopoverAir, StopoverGround, FMath::SmoothStep(0., 1., Progress));
	const FVector Travel = StopoverGround - StopoverAir;
	const double Yaw = (bLanding ? Travel : -Travel).Rotation().Yaw;
	const double Pitch = FMath::Sin(UE_PI * Progress) * (bLanding ? -12. : 19.);
	const auto Facing = FMath::RInterpTo(GetActorRotation(), FRotator(Pitch, Yaw, 0.), DeltaSeconds, 6.f);
	FHitResult Hit;
	SetActorLocationAndRotation(Goal, Facing, true, &Hit);
	if (Hit.bBlockingHit)
	{
		bTrapLanding = false;
		SetState(bLanding ? EBotanicusPigeonState::TakingOff : EBotanicusPigeonState::Landing);
		return;
	}

	StopoverProgress = Progress;
	if (bLanding && Progress == 1.)
	{
		SetActorRotation(FRotator(0., Yaw, 0.));
		TakeoffAt = GetWorld()->GetTimeSeconds() + (bTrapLanding ? 12. : FMath::FRandRange(3., 6.));
		SetState(bTrapLanding ? EBotanicusPigeonState::Stunned : EBotanicusPigeonState::Grounded);
		bTrapLanding = false;
	}
	else if (!bLanding && Progress == 0.)
	{
		const FCollisionQueryParams Query(SCENE_QUERY_STAT(BotanicusPigeonResumeFlight), false, this);
		const FCollisionObjectQueryParams Surfaces(ECC_TO_BITFIELD(ECC_WorldStatic) | ECC_TO_BITFIELD(ECC_WorldDynamic));
		if (GetWorld()->OverlapAnyTestByObjectType(Goal, FQuat::Identity, Surfaces,
			FCollisionShape::MakeSphere(PigeonCollisionRadius), Query))
		{
			SetState(EBotanicusPigeonState::Landing);
			return;
		}

		// Rejoin the loop heading away from the landing site.
		bFlyingBackwards = !bFlyingBackwards;
		NextFlightState = Elapsed + FMath::FRandRange(1., 3.5);
		NextStopoverAt = GetWorld()->GetTimeSeconds() + FMath::FRandRange(18., 42.);
		SetState(EBotanicusPigeonState::Flying);
	}
}

void ABotanicusPigeon::AnimateFlight(float DeltaSeconds)
{
	if (!HasAuthority())
	{
		const FTransform VisualTarget = VisualRelativeTransform * GetActorTransform();
		FlightVisual->SetWorldLocationAndRotation(
			FMath::VInterpTo(FlightVisual->GetComponentLocation(), VisualTarget.GetLocation(), DeltaSeconds, 21.f),
			FMath::RInterpTo(FlightVisual->GetComponentRotation(), VisualTarget.Rotator(), DeltaSeconds, 18.f));
	}
	const double Time = GetWorld()->GetTimeSeconds();
	const double Phase = static_cast<double>(GetUniqueID() % 28) * .17;
	const float Desired = !IsHuntingTarget() || State == EBotanicusPigeonState::Gliding ? 6.f
		: 45.f * FMath::Sin((Time * WingbeatFrequency) * 2. * UE_PI + Phase);
	WingAngle = FMath::FInterpTo(WingAngle, Desired, DeltaSeconds, 19.f);
	const bool bResting = State == EBotanicusPigeonState::Grounded || State == EBotanicusPigeonState::Stunned;
	WingFold = FMath::FInterpTo(WingFold, bResting ? 1.f : 0.f, DeltaSeconds, 10.f);
	const float Flap = WingAngle * (1.f - WingFold);
	LeftWing->SetRelativeRotation(FRotator(0., -55.f * WingFold, Flap));
	RightWing->SetRelativeRotation(FRotator(0., 55.f * WingFold, -Flap));
}

ABotanicusPigeonManager::ABotanicusPigeonManager()
{
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("FlightZone"));
	PigeonClass = ABotanicusPigeon::StaticClass();
}

void ABotanicusPigeonManager::BeginPlay()
{
	Super::BeginPlay();
	if (!HasAuthority())
		return;

	const int32 Maximum = FMath::Clamp(MaximumPigeons, 0, 24);
	TargetPopulation = FMath::RandRange(FMath::Clamp(MinimumPigeons, 0, Maximum), Maximum);
	PendingSpawns.Init(GetWorld()->GetTimeSeconds(), TargetPopulation);
	RefreshPopulation();
	GetWorldTimerManager().SetTimer(PopulationTimer, this, &ABotanicusPigeonManager::RefreshPopulation, .35f, true);
}

void ABotanicusPigeonManager::EndPlay(const EEndPlayReason::Type Reason)
{
	GetWorldTimerManager().ClearTimer(PopulationTimer);
	if (Reason == EEndPlayReason::Destroyed)
		for (const auto& Bird : Population)
			if (auto* Actor = Bird.Get())
				Actor->Destroy();
	Super::EndPlay(Reason);
}

void ABotanicusPigeonManager::NotifyPigeonKilled(ABotanicusPigeon& Bird)
{
	if (Population.RemoveSingleSwap(TWeakObjectPtr<ABotanicusPigeon>(&Bird)) > 0)
		PendingSpawns.Add(GetWorld()->GetTimeSeconds() + RespawnDelay);
}

void ABotanicusPigeonManager::RefreshPopulation()
{
	if (!UBotanicusPlantSubsystem::AreCarnivoresUnlocked(GetWorld()))
		return;
	Population.RemoveAll([](const auto& Bird) { return !Bird.IsValid(); });
	const double Now = GetWorld()->GetTimeSeconds();
	while (Population.Num() + PendingSpawns.Num() < TargetPopulation)
	{
		PendingSpawns.Add(Now + RespawnDelay);
	}
	for (int32 Index = PendingSpawns.Num() - 1; Index >= 0; --Index)
	{
		if (PendingSpawns[Index] > Now)
			continue;

		if (SpawnPigeon())
			PendingSpawns.RemoveAtSwap(Index);
		else
			PendingSpawns[Index] = Now + 1.;
	}
}

FTransform ABotanicusPigeonManager::GetShopFlightFrame() const
{
	const FRotator Heading(0., GetActorRotation().Yaw, 0.);
	const FVector Offset = Heading.RotateVector(FVector(ShopCenterOffset, 0.));
	return FTransform(Heading, GetActorLocation() + Offset);
}

bool ABotanicusPigeonManager::IsInShopFootprint(const FVector& Position, double Margin) const
{
	if (ShopHalfExtent.X <= 0. || ShopHalfExtent.Y <= 0.)
		return false;

	const FVector Local = GetShopFlightFrame().InverseTransformPositionNoScale(Position);
	return FMath::Abs(Local.X) <= ShopHalfExtent.X + Margin &&
		FMath::Abs(Local.Y) <= ShopHalfExtent.Y + Margin;
}

bool ABotanicusPigeonManager::SpawnPigeon()
{
	if (!PigeonClass)
		return false;

	const FVector Origin = GetActorLocation();
	const float MaxAltitude = FMath::Max(MinimumAltitude, MaximumAltitude);
	const float Variation = FMath::Min(115.f, (MaxAltitude - MinimumAltitude) * .25f);
	const auto LandingFootprints = GetLandingFootprints(*GetWorld());
	for (int32 Attempt = 0; Attempt < 12; ++Attempt)
	{
		const float Heading = FMath::FRandRange(-180.f, 180.f);
		FBotanicusPigeonRoute NewRoute;
		NewRoute.bCrossing = BirthCount % 2 == 1;
		NewRoute.Center = Origin + FVector(0., 0., FMath::FRandRange(MinimumAltitude + Variation, MaxAltitude - Variation));
		NewRoute.Direction = FVector(1., 0., 0.).RotateAngleAxis(Heading, FVector::UpVector);
		NewRoute.Radius = NewRoute.bCrossing ? FlightRadius : FlightRadius * FMath::FRandRange(.32f, .64f);
		NewRoute.Speed = FMath::FRandRange(MinimumSpeed, FMath::Max(MinimumSpeed, MaximumSpeed));
		NewRoute.Phase = BirthCount == 0 && Attempt == 0 ? 0.f : FMath::FRandRange(0.f, 2.f * UE_PI);
		NewRoute.AltitudeVariation = Variation;
		const int32 Side = (BirthCount + Attempt) % 4;
		if (!NewRoute.PlaceOutsideShop(GetShopFlightFrame(), ShopHalfExtent, ExteriorFlightRange, Side))
		{
			if (BirthCount == 0 && Attempt == 0)
				NewRoute.Direction = GetActorForwardVector().GetSafeNormal2D();
			if (!NewRoute.bCrossing)
				NewRoute.Center += FVector(NewRoute.Direction.Y, -NewRoute.Direction.X, 0.) * (FlightRadius * .10f);
		}

		if (LandingFootprints.ContainsByPredicate([&NewRoute](const FLandingFootprint& Footprint)
			{ return Footprint.OverlapsFlight(NewRoute); }))
		{
			continue;
		}

		const FVector Start = NewRoute.PointAt(0.);
		const auto Footprint = FCollisionShape::MakeSphere(PigeonCollisionRadius);
		const FCollisionObjectQueryParams Objects(FCollisionObjectQueryParams::InitType::AllStaticObjects);
		FHitResult Hit;
		if (GetWorld()->OverlapAnyTestByObjectType(Start, FQuat::Identity, Objects, Footprint) ||
			GetWorld()->SweepSingleByObjectType(Hit, Start, NewRoute.PointAt(.75), FQuat::Identity, Objects, Footprint))
			continue;

		const FRotator Rotation = (NewRoute.PointAt(.1) - Start).Rotation();
		FActorSpawnParameters Spawn;
		Spawn.ObjectFlags |= RF_Transient;
		Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (auto* Bird = GetWorld()->SpawnActor<ABotanicusPigeon>(PigeonClass, Start, Rotation, Spawn))
		{
			Bird->SetFlight(*this, NewRoute);
			Population.Add(Bird);
			++BirthCount;
			return true;
		}
	}
	return false;
}

