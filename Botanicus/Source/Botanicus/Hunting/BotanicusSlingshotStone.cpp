#include "Hunting/BotanicusSlingshotStone.h"

#include "Components/BoxComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Deliveroohrooh/BotanicusDeliveryOrderActors.h"
#include "Engine/World.h"
#include "Hunting/BotanicusPigeon.h"
#include "Kismet/GameplayStatics.h"
#include "UObject/ConstructorHelpers.h"

ABotanicusSlingshotStone::ABotanicusSlingshotStone()
{
	bReplicates = true;
	SetReplicateMovement(true);
	SetNetUpdateFrequency(60.f);
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	Collision = CreateDefaultSubobject<USphereComponent>(TEXT("StoneCollision"));
	SetRootComponent(Collision);
	Collision->InitSphereRadius(4.f);
	Collision->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Collision->SetCanEverAffectNavigation(false);

	StoneMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("StoneMesh"));
	StoneMesh->SetupAttachment(Collision);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	StoneMesh->SetStaticMesh(Sphere.Object);
	StoneMesh->SetRelativeScale3D(FVector(.075, .065, .065));
	StoneMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	StoneMesh->SetCanEverAffectNavigation(false);
}

void ABotanicusSlingshotStone::BeginPlay()
{
	Super::BeginPlay();
	if (HasAuthority())
		SetLifeSpan(FMath::Max(.1f, FlightLifetime));
}

void ABotanicusSlingshotStone::Launch(const FVector& InitialVelocity)
{
	check(HasAuthority());
	Velocity = InitialVelocity;
	SetActorTickEnabled(true);
}

FVector ABotanicusSlingshotStone::GetAcceleration(const UWorld& World) const
{
	return FVector(0., 0., World.GetGravityZ() * GravityScale);
}

FVector ABotanicusSlingshotStone::Travel(const FVector& Velocity, const FVector& Acceleration, double Seconds)
{
	return (Velocity + .5 * Seconds * Acceleration) * Seconds;
}

bool ABotanicusSlingshotStone::Sweep(UWorld& World, const FVector& Start, const FVector& End,
	const AActor* Shooter, FHitResult& Impact) const
{
	FCollisionQueryParams Query(SCENE_QUERY_STAT(BotanicusStone), false, Shooter);
	if (Shooter)
	{
		TArray<AActor*> Attached;
		Shooter->GetAttachedActors(Attached, true, true);
		Query.AddIgnoredActors(Attached);
	}
	const FCollisionObjectQueryParams Objects(ECC_TO_BITFIELD(ECC_WorldStatic) | ECC_TO_BITFIELD(ECC_WorldDynamic) |
		ECC_TO_BITFIELD(ECC_Pawn) | ECC_TO_BITFIELD(ECC_PhysicsBody) | ECC_TO_BITFIELD(ECC_Vehicle) |
		ECC_TO_BITFIELD(ECC_Destructible));
	TArray<FHitResult, FDefaultAllocator> Hits;
	World.SweepMultiByObjectType(Hits, Start, End, FQuat::Identity, Objects,
		FCollisionShape::MakeSphere(FMath::Max(1.f, Collision->GetScaledSphereRadius())), Query);

	for (const FHitResult& Candidate : Hits)
	{
		const auto* Component = Candidate.GetComponent();
		AActor* Actor = Candidate.GetActor();
		if (!IsValid(Component))
			continue;
		if (const auto* Courier = Cast<ABotanicusDeliveryOrderPigeon>(Actor))
		{
			if (Component != Courier->ShotVolume.Get() ||
				Courier->GetFlightState() == EBotanicusDeliveryPigeonState::Delivering ||
				Courier->GetFlightState() == EBotanicusDeliveryPigeonState::Destroyed)
				continue;
		}
		else if (auto* Bird = Cast<ABotanicusPigeon>(Actor))
		{
			if (!Bird->IsHuntingTarget())
				continue;
		}
		else if (Cast<APawn>(Actor) || Cast<ABotanicusDeliveryDrone>(Actor) ||
			(Component->GetCollisionResponseToChannel(ECC_WorldStatic) != ECR_Block &&
			 Component->GetCollisionResponseToChannel(ECC_Visibility) != ECR_Block))
		{
			continue;
		}
		Impact = Candidate;
		return true;
	}
	return false;
}

void ABotanicusSlingshotStone::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!HasAuthority())
		return;

	const FVector Gravity = GetAcceleration(*GetWorld());
	PendingTime += DeltaSeconds;
	while (PendingTime >= BallisticStep)
	{
		PendingTime -= BallisticStep;
		const FVector Start = GetActorLocation();
		const FVector End = Start + Travel(Velocity, Gravity, BallisticStep);
		FHitResult Hit;
		if (Sweep(*GetWorld(), Start, End, GetInstigator(), Hit))
		{
			SetActorLocation(Hit.Location);
			Impact(Hit);
			return;
		}
		Velocity += Gravity * BallisticStep;
		SetActorLocationAndRotation(End, Velocity.Rotation());
	}
}

void ABotanicusSlingshotStone::Impact(const FHitResult& Hit)
{
	if (auto* Wild = Cast<ABotanicusPigeon>(Hit.GetActor()))
		Wild->TryStartHuntingFall(Velocity);
	else if (auto* Courier = Cast<ABotanicusDeliveryOrderPigeon>(Hit.GetActor()))
	{
		const FVector Location = Courier->GetActorLocation();
		const auto Parts = ABotanicusPigeonHitFeedback::CaptureParts(*Courier->FlightVisual, Location);
		if (Courier->NotifyShot())
			MulticastCourierHit(Location, ABotanicusPigeon::SelectCourierHitCry(*GetWorld()), Parts);
	}

	SetActorTickEnabled(false);
	SetActorHiddenInGame(true);
	ForceNetUpdate();
	SetLifeSpan(.2f);
}

void ABotanicusSlingshotStone::MulticastCourierHit_Implementation(FVector_NetQuantize Location, int32 CryIndex,
	const TArray<FBotanicusPigeonHitPart>& Parts)
{
	ABotanicusPigeon::PlayCourierHitEffects(*GetWorld(), Location, CryIndex, Parts);
}
