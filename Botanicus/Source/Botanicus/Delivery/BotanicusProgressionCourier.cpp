#include "Delivery/BotanicusProgressionCourier.h"

#include "Components/StaticMeshComponent.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

ABotanicusProgressionCourier::ABotanicusProgressionCourier()
{
	bReplicates = true;
	SetReplicateMovement(true);
	SetNetUpdateFrequency(25.f);
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	SetActorEnableCollision(false);
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("RouteRoot")));

	static ConstructorHelpers::FObjectFinderOptional<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinderOptional<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinderOptional<UMaterialInterface> Dark(TEXT("/Game/Botanicus/Maps/QuartierBlockout/MI_Quartier_Ardoise.MI_Quartier_Ardoise"));
	static ConstructorHelpers::FObjectFinderOptional<UMaterialInterface> Rust(TEXT("/Game/Botanicus/Maps/QuartierBlockout/MI_Quartier_TerreCuite.MI_Quartier_TerreCuite"));
	static ConstructorHelpers::FObjectFinderOptional<UMaterialInterface> Green(TEXT("/Game/Botanicus/Maps/QuartierBlockout/MI_Quartier_Sauge.MI_Quartier_Sauge"));
	static ConstructorHelpers::FObjectFinderOptional<UMaterialInterface> Standard(TEXT("/Game/Botanicus/Maps/QuartierBlockout/MI_Quartier_Calcaire.MI_Quartier_Calcaire"));
	static ConstructorHelpers::FObjectFinderOptional<UMaterialInterface> Fast(TEXT("/Game/Botanicus/Maps/QuartierBlockout/MI_Quartier_Ocre.MI_Quartier_Ocre"));
	static ConstructorHelpers::FObjectFinderOptional<UMaterialInterface> Blue(TEXT("/Game/Botanicus/Maps/QuartierBlockout/MI_Quartier_Verre.MI_Quartier_Verre"));
	OldPaint = Rust.Get();
	RepairedPaint = Green.Get();
	StandardPaint = Standard.Get();
	FastPaint = Fast.Get();
	DronePaint = Blue.Get();

	const auto Part = [this](FName Name, UStaticMesh* Mesh, UMaterialInterface* Material, FVector Position, FVector Size)
	{
		auto* Component = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Component->SetupAttachment(GetRootComponent());
		Component->SetStaticMesh(Mesh);
		Component->SetMaterial(0, Material);
		Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Component->SetRelativeLocation(Position);
		Component->SetRelativeScale3D(Size * .01);
		return Component;
	};

	CargoCabin = Part(TEXT("Cargo"), Cube.Get(), OldPaint, FVector(-69,0,124), FVector(228,166,154));
	Cab = Part(TEXT("DrivingCab"), Cube.Get(), Blue.Get(), FVector(105,0,104), FVector(113,153,124));
	for (int32 Index = 0; Index < 4; ++Index)
	{
		const float X = Index < 2 ? -112 : 105;
		const float Y = Index % 2 ? -83 : 83;
		auto* Wheel = Part(*FString::Printf(TEXT("Wheel%d"), Index), Cylinder.Get(), Dark.Get(),
			FVector(X,Y,34), FVector(63,63,29));
		Wheel->SetRelativeRotation(FRotator(0,0,90));
		Wheels.Add(Wheel);
		auto* Engine = Part(*FString::Printf(TEXT("Rotor%d"), Index), Cylinder.Get(), FastPaint,
			FVector(.59f * X, Y, 110), FVector(82,82,13));
		Engine->SetVisibility(false);
		Engines.Add(Engine);
	}
}

void ABotanicusProgressionCourier::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ABotanicusProgressionCourier, Tier);
}

void ABotanicusProgressionCourier::BeginRoute(uint8 InTier, const FVector& Position, const FRotator& Facing,
	float SecondsUntilDrop)
{
	Tier = FMath::Min<uint8>(InTier, 5);
	Stop = Position;
	const bool bDrone = Tier == 5;
	Approach = bDrone ? FVector(0,0,1400) : -Facing.Vector() * (Tier < 2 ? 520. : 690. + Tier * 95.);
	ArrivalSeconds = FMath::Max(.15f, SecondsUntilDrop);
	SetActorLocationAndRotation(Stop + Approach, Facing);
	UpdateAppearance();
	SetActorTickEnabled(true);
	ForceNetUpdate();
}

void ABotanicusProgressionCourier::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!HasAuthority())
		return;

	Elapsed += DeltaSeconds;
	if (Elapsed < ArrivalSeconds)
	{
		const float Progress = FMath::SmoothStep(0.f, 1.f, Elapsed / ArrivalSeconds);
		SetActorLocation(Stop + Approach * (1.f - Progress));
	}
	else if (Elapsed < ArrivalSeconds + 1.4f)
	{
		SetActorLocation(Stop);
	}
	else
	{
		const float Travel = (Elapsed - ArrivalSeconds - 1.4f) / ArrivalSeconds;
		if (Travel >= 1.f)
		{
			Destroy();
			return;
		}
		SetActorLocation(Stop + Approach * FMath::SmoothStep(0.f, 1.f, Travel) * (Tier == 5 ? 1.f : -1.f));
	}
}

void ABotanicusProgressionCourier::UpdateAppearance()
{
	const bool bDrone = Tier == 5;
	UMaterialInterface* Paints[] = {OldPaint, RepairedPaint, StandardPaint, FastPaint, RepairedPaint, DronePaint};
	CargoCabin->SetMaterial(0, Paints[FMath::Min<int32>(Tier, 5)]);
	CargoCabin->SetRelativeLocation(bDrone ? FVector(0,0,80) : FVector(-69,0,124));
	CargoCabin->SetRelativeScale3D(bDrone ? FVector(1.38,1.14,.46) : FVector(2.28,1.66,1.54));
	CargoCabin->SetRelativeRotation(Tier == 0 ? FRotator(-3,0,3) : FRotator::ZeroRotator);
	Cab->SetVisibility(!bDrone);
	for (const auto& Wheel : Wheels)
		Wheel->SetVisibility(!bDrone);
	for (const auto& Engine : Engines)
		Engine->SetVisibility(bDrone);
}
