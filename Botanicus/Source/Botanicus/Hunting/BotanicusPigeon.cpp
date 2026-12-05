#include "Hunting/BotanicusPigeon.h"
#include "Growing/BotanicusPlantSubsystem.h"

#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Growing/BotanicusCarnivorePrototype.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	constexpr float PigeonCollisionRadius = 52.f;
}

FVector FBotanicusPigeonRoute::PointAt(double FlightTime) const
{
	const FVector Side(-Direction.Y, Direction.X, 0.);
	const double Distance = FlightTime * Speed;
	const double Height = AltitudeVariation * FMath::Sin(FlightTime * .72 + Phase);
	if (bCrossing)
	{
		const double Length = Radius * 1.72;
		const double Progress = FMath::Clamp(Distance / Length, 0., 1.);
		const double Drift = Radius * .17 * FMath::Sin(UE_PI * Progress) * FMath::Cos(Phase);
		return Center + Direction * (Length * (Progress - .5)) + Side * Drift + FVector(0., 0., Height);
	}
	const double Angle = Phase + Distance / Radius;
	return Center + (Direction * FMath::Cos(Angle) + Side * FMath::Sin(Angle)) * Radius + FVector(0., 0., Height);
}

bool FBotanicusPigeonRoute::IsComplete(double FlightTime) const
{
	const double Distance = FlightTime * Speed;
	return Distance >= (bCrossing ? 1.72 * Radius : (2. * UE_PI * Radius * 1.2));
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
}

void ABotanicusPigeon::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ABotanicusPigeon, State);
}

void ABotanicusPigeon::OnRep_State()
{
	if (State == EBotanicusPigeonState::Hit || State == EBotanicusPigeonState::Despawning)
	{
		SetActorHiddenInGame(true);
		SetActorEnableCollision(false);
	}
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
	if (State != EBotanicusPigeonState::Flying && State != EBotanicusPigeonState::Gliding)
		return;

	if (HasAuthority() && FlightManager.IsValid())
	{
		Elapsed += DeltaSeconds;
		const FVector Goal = Route.PointAt(Elapsed);
		const FVector Tangent = Route.PointAt(Elapsed + .035) - Goal;
		FRotator TargetRotation = Tangent.Rotation();
		const float Bank = FMath::FindDeltaAngleDegrees(static_cast<float>(GetActorRotation().Yaw), static_cast<float>(TargetRotation.Yaw));
		TargetRotation.Roll = FMath::Clamp(Bank * 10.f, -26.f, 26.f);
		const auto Facing = FMath::RInterpTo(GetActorRotation(), TargetRotation, DeltaSeconds, 6.f);
		FHitResult Hit;
		SetActorLocationAndRotation(Goal, Facing, true, &Hit);
		if (Hit.IsValidBlockingHit() || Route.IsComplete(Elapsed))
		{
			SetState(EBotanicusPigeonState::Despawning);
			Destroy();
			return;
		}
		if (Elapsed >= NextFlightState)
		{
			const bool bGlide = State == EBotanicusPigeonState::Flying;
			SetState(bGlide ? EBotanicusPigeonState::Gliding : EBotanicusPigeonState::Flying);
			NextFlightState = Elapsed + (bGlide ? GlideDuration : FMath::FRandRange(1.8f, 4.f));
		}
	}
	if (GetNetMode() != NM_DedicatedServer)
		AnimateFlight(DeltaSeconds);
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
	const float Desired = State == EBotanicusPigeonState::Gliding ? 6.f
		: 45.f * FMath::Sin((Time * WingbeatFrequency) * 2. * UE_PI + Phase);
	WingAngle = FMath::FInterpTo(WingAngle, Desired, DeltaSeconds, 19.f);
	LeftWing->SetRelativeRotation(FRotator(0., 0., WingAngle));
	RightWing->SetRelativeRotation(FRotator(0., 0., -WingAngle));
}

bool ABotanicusPigeon::TryGenerateMeat()
{
	if (!HasAuthority() || !FlightManager.IsValid() ||
		(State != EBotanicusPigeonState::Flying && State != EBotanicusPigeonState::Gliding))
		return false;

	auto* MeatClass = LoadClass<ABotanicusMeatBlockout>(nullptr,
		TEXT("/Game/Botanicus/Carnivores/BP_Item_Meat_Blockout.BP_Item_Meat_Blockout_C"));
	if (!MeatClass)
		return false;

	// Claim before creating the item. All shots are handled on the game thread.
	const auto PreviousState = State;
	SetState(EBotanicusPigeonState::Hit);
	FActorSpawnParameters Spawn;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	auto* Meat = GetWorld()->SpawnActor<ABotanicusMeatBlockout>(MeatClass, GetActorLocation(), FRotator::ZeroRotator, Spawn);
	if (!Meat)
	{
		SetActorHiddenInGame(false);
		SetActorEnableCollision(true);
		SetState(PreviousState);
		return false;
	}
	const auto& Settings = FlightManager->GetDropSettings();
	Meat->InitializePlacedItem(BotanicusCarnivorePrototype::MeatKey(), FMath::Clamp(Settings.MeatUnitsPerPigeon, 1, 20));
	Meat->StartHuntingFall(FlightManager->GetActorLocation(), GetActorForwardVector() * 45. + FVector(0., 0., -30.), Settings);
	Destroy();
	return true;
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

void ABotanicusPigeonManager::RefreshPopulation()
{
	if (!UBotanicusPlantSubsystem::AreCarnivoresUnlocked(GetWorld()))
		return;
	Population.RemoveAll([](const auto& Bird) { return !Bird.IsValid(); });
	const double Now = GetWorld()->GetTimeSeconds();
	while (Population.Num() + PendingSpawns.Num() < TargetPopulation)
	{
		PendingSpawns.Add(Now + FMath::FRandRange(MinimumRenewalDelay, FMath::Max(MinimumRenewalDelay, MaximumRenewalDelay)));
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

bool ABotanicusPigeonManager::SpawnPigeon()
{
	if (!PigeonClass)
		return false;

	const FVector Origin = GetActorLocation();
	const float MaxAltitude = FMath::Max(MinimumAltitude, MaximumAltitude);
	const float Variation = FMath::Min(115.f, (MaxAltitude - MinimumAltitude) * .25f);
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
		if (BirthCount == 0 && Attempt == 0)
			NewRoute.Direction = GetActorForwardVector().GetSafeNormal2D();
		NewRoute.AltitudeVariation = Variation;
		if (!NewRoute.bCrossing)
			NewRoute.Center += FVector(NewRoute.Direction.Y, -NewRoute.Direction.X, 0.) * (FlightRadius * .10f);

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

