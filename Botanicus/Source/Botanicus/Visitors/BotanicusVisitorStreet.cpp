// Copyright Epic Games, Inc. All Rights Reserved.

#include "Visitors/BotanicusVisitorStreet.h"

#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
constexpr double RoadSurfaceHeight = 1.5;
constexpr float WheelRadius = 35.f;
constexpr float CruiseSpeed = 690.f;
constexpr float Acceleration = 240.f;
constexpr float Braking = 410.f;
constexpr float SafetyGap = 60.f;
}

ABotanicusVisitorCar::ABotanicusVisitorCar()
{
	bReplicates = true;
	SetReplicateMovement(true);
	SetNetUpdateFrequency(25.f);
	SetMinNetUpdateFrequency(12.f);
	PrimaryActorTick.bCanEverTick = true;

	Hull = CreateDefaultSubobject<UBoxComponent>(TEXT("Hull"));
	SetRootComponent(Hull);
	Hull->InitBoxExtent(GetHullExtent());
	Hull->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	Hull->SetCanEverAffectNavigation(false);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Material(
		TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));

	const auto AddPart = [this](const FName Name, UStaticMesh* Mesh, const FVector& Position,
		const FVector& Scale, const FRotator& Rotation = FRotator::ZeroRotator)
	{
		auto* Part = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Part->SetupAttachment(Hull);
		Part->SetStaticMesh(Mesh);
		Part->SetMaterial(0, Material.Object);
		Part->SetCollisionProfileName(TEXT("NoCollision"));
		Part->SetCanEverAffectNavigation(false);
		Part->SetRelativeTransform(FTransform(Rotation, Position, Scale));
		return Part;
	};

	Body = AddPart(TEXT("Body"), Sphere.Object, FVector(0, 0, -29), FVector(4.4, 1.96, 1.12));
	AddPart(TEXT("Undercarriage"), Cube.Object, FVector(0, 0, -53), FVector(3.88, 1.43, .23));
	AddPart(TEXT("CabinGlass"), Sphere.Object, FVector(-26, 0, 17), FVector(2.84, 1.69, 1.54));
	AddPart(TEXT("Roof"), Sphere.Object, FVector(-33, 0, 67), FVector(1.82, 1.38, .52));
	AddPart(TEXT("Headlights"), Cube.Object, FVector(187, 0, -30), FVector(.15, .95, .15));
	AddPart(TEXT("TailLights"), Cube.Object, FVector(-193, 0, -27), FVector(.15, 1.04, .13));

	for (int32 Index = 0; Index < 4; ++Index)
	{
		const double X = Index < 2 ? 133.0 : -133.0;
		const double Side = Index % 2 == 0 ? 1.0 : -1.0;
		auto* Wheel = AddPart(FName(*FString::Printf(TEXT("Wheel%d"), Index)), Cylinder.Object,
			FVector(X, Side * 84.0, WheelRadius - GetHullExtent().Z), FVector(.70, .70, .29));
		Wheels.Add(Wheel);
		auto* Hub = AddPart(FName(*FString::Printf(TEXT("Hub%d"), Index)), Cylinder.Object,
			FVector(0, 0, Side * 50.0), FVector(.62, .62, .15));
		Hub->SetupAttachment(Wheel);
		Wheel->SetRelativeRotation(FRotator(0, 0, 90));
	}
}

void ABotanicusVisitorCar::BeginPlay()
{
	Super::BeginPlay();

	TArray<UStaticMeshComponent*> Parts;
	GetComponents(Parts);
	for (UStaticMeshComponent* Part : Parts)
	{
		const FString Name = Part->GetName();
		FLinearColor Color(.095f, .33f, .28f);
		if (Name == TEXT("CabinGlass"))
			Color = FLinearColor(.025f, .075f, .11f);
		else if (Name == TEXT("Undercarriage") || Name.StartsWith(TEXT("Wheel")))
			Color = FLinearColor(.018f, .02f, .022f);
		else if (Name == TEXT("TailLights"))
			Color = FLinearColor(.62f, .018f, .012f);
		else if (Name == TEXT("Headlights") || Name == TEXT("Roof") || Name.StartsWith(TEXT("Hub")))
			Color = FLinearColor(.73f, .64f, .49f);

		if (auto* Material = Part->CreateDynamicMaterialInstance(0))
			Material->SetVectorParameterValue(TEXT("Color"), Color);
	}
}

void ABotanicusVisitorCar::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ABotanicusVisitorCar, bParked);
}

void ABotanicusVisitorCar::PostNetReceiveLocationAndRotation()
{
	ReplicatedLocation = FRepMovement::RebaseOntoLocalOrigin(GetReplicatedMovement().Location, this);
	bHasReplicatedLocation = true;
}

void ABotanicusVisitorCar::StartArrival(const FVector& Stop, const FVector& Exit)
{
	Destination = Stop;
	RoadExit = Exit;
	Speed = 0.f;
	bDriving = true;
}

void ABotanicusVisitorCar::Depart()
{
	Destination = RoadExit;
	bParked = false;
	bDeparting = true;
	bDriving = true;
	ForceNetUpdate();
}

void ABotanicusVisitorCar::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const FVector PreviousLocation = GetActorLocation();
	if (!HasAuthority())
	{
		if (bHasReplicatedLocation)
			SetActorLocation(FMath::VInterpTo(PreviousLocation, ReplicatedLocation, DeltaSeconds, 15.f));
	}
	else if (bDriving)
	{
		const FVector ToGoal = Destination - PreviousLocation;
		const double Remaining = ToGoal.Size();
		const FVector Direction = ToGoal.GetSafeNormal();
		const double BrakingDistance = FMath::Square(Speed) / (2.f * Braking);
		const double LookAhead = FMath::Min(Remaining, BrakingDistance + SafetyGap);
		FCollisionQueryParams Query(SCENE_QUERY_STAT(BotanicusCarBraking), false, this);
		FHitResult Obstacle;
		const FVector Extent = Hull->GetScaledBoxExtent();
		const FCollisionShape Shape = FCollisionShape::MakeBox(Extent);
		const bool bObstacle = LookAhead > UE_SMALL_NUMBER && GetWorld()->SweepSingleByProfile(Obstacle,
			PreviousLocation, PreviousLocation + Direction * LookAhead, GetActorQuat(),
			Hull->GetCollisionProfileName(), Shape, Query);
		const double ClearDistance = bObstacle ? FMath::Max(0.0, Obstacle.Distance - SafetyGap) : Remaining;
		const float TargetSpeed = FMath::Min(CruiseSpeed, static_cast<float>(FMath::Sqrt(2.f * Braking * ClearDistance)));
		Speed = FMath::FInterpConstantTo(Speed, TargetSpeed, DeltaSeconds, Speed < TargetSpeed ? Acceleration : Braking);
		FHitResult Impact;
		const double Step = FMath::Min(Remaining, Speed * DeltaSeconds);
		if (Step > UE_SMALL_NUMBER)
			SetActorLocation(PreviousLocation + Direction * Step, true, &Impact);
		if (Impact.bBlockingHit)
			Speed = 0.f;

		if (FVector::DistSquared(GetActorLocation(), Destination) < FMath::Square(2.f))
		{
			if (bDeparting)
			{
				Destroy();
				return;
			}
			bDriving = false;
			bParked = true;
			Speed = 0.f;
			ForceNetUpdate();
		}
	}

	const double DrivenDistance = FVector::Dist2D(PreviousLocation, GetActorLocation());
	if (DrivenDistance > UE_SMALL_NUMBER)
	{
		WheelAngle = FMath::Fmod(WheelAngle + FMath::RadiansToDegrees(DrivenDistance / WheelRadius), 360.0);
		for (UStaticMeshComponent* Wheel : Wheels)
			Wheel->SetRelativeRotation(FQuat(FVector::RightVector, FMath::DegreesToRadians(WheelAngle))
				* FRotator(0, 0, 90).Quaternion());
	}
}

ABotanicusVisitorStreet::ABotanicusVisitorStreet()
{
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Street")));
	RoadSurface = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("RoadSurface"));
	RoadSurface->SetupAttachment(GetRootComponent());
	RoadSurface->SetCollisionProfileName(TEXT("NoCollision"));
	RoadSurface->SetCastShadow(false);
	RoadSurface->SetCanEverAffectNavigation(false);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Plane(TEXT("/Engine/BasicShapes/Plane.Plane"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Asphalt(
		TEXT("/Game/Botanicus/Materials/Floor/M_Floor_street_Inst.M_Floor_street_Inst"));
	RoadSurface->SetStaticMesh(Plane.Object);
	RoadSurface->SetMaterial(0, Asphalt.Object);
	CarClass = ABotanicusVisitorCar::StaticClass();
}

void ABotanicusVisitorStreet::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	RoadSurface->SetRelativeLocation(FVector((ExitLength - ApproachLength) * .5, 0, RoadSurfaceHeight));
	RoadSurface->SetRelativeScale3D(FVector((ApproachLength + ExitLength) / 100.f, RoadWidth / 100.f, 1));
}

FVector ABotanicusVisitorStreet::GetLanePoint(double Distance) const
{
	return GetActorTransform().TransformPosition(FVector(Distance, LaneOffset,
		RoadSurfaceHeight + ABotanicusVisitorCar::GetHullExtent().Z + 3));
}

TArray<FVector> ABotanicusVisitorStreet::GetWalkway() const
{
	TArray<FVector> Points;
	Points.Reserve(Walkway.Num());
	for (const FVector& Point : Walkway)
		Points.Add(GetActorTransform().TransformPosition(Point));
	return Points;
}

ABotanicusVisitorCar* ABotanicusVisitorStreet::SpawnCar(AActor& SpawningOwner) const
{
	if (!CarClass || !GetWorld())
		return nullptr;

	const FVector Start = GetLanePoint(-ApproachLength + 250.f);
	const FVector Stop = GetLanePoint(0.f);
	const FVector Exit = GetLanePoint(ExitLength - 250.f);
	const FRotator Heading = (Exit - Start).Rotation();
	const FCollisionQueryParams Query(SCENE_QUERY_STAT(BotanicusCarRoute), false, this);
	const FCollisionShape Shape = FCollisionShape::MakeBox(ABotanicusVisitorCar::GetHullExtent() + FVector(12, 12, 0));
	for (const FVector& Location : {Start, Stop})
	{
		if (GetWorld()->OverlapBlockingTestByProfile(Location, Heading.Quaternion(), TEXT("BlockAllDynamic"), Shape, Query))
		{

			return nullptr;
		}
	}

	FActorSpawnParameters Params;
	Params.Owner = &SpawningOwner;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::DontSpawnIfColliding;
	auto* Car = GetWorld()->SpawnActor<ABotanicusVisitorCar>(CarClass, Start, Heading, Params);

	if (Car)
		Car->StartArrival(Stop, Exit);
	return Car;
}
