#include "Deliveroohrooh/BotanicusDeliveryOrderActors.h"

#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Deliveroohrooh/BotanicusDeliveryOrderManager.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	UStaticMesh* BlockoutCube()
	{
		static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
		return Cube.Object;
	}
}

ABotanicusDeliveryOrderPigeon::ABotanicusDeliveryOrderPigeon()
{
	bUseBlueprintAppearance = true;
	bAlwaysRelevant = true;
	SetReplicateMovement(false);
	PrimaryActorTick.bCanEverTick = true;
	Mesh->SetStaticMesh(nullptr);
	Mesh->SetVisibility(false);
	Mesh->SetHiddenInGame(true);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	FlightVisual = CreateDefaultSubobject<USceneComponent>(TEXT("FlightVisual"));
	FlightVisual->SetupAttachment(SceneRoot);
	LeftWing = CreateDefaultSubobject<USceneComponent>(TEXT("LeftWing"));
	LeftWing->SetupAttachment(FlightVisual);
	LeftWing->SetRelativeLocation(FVector(4., -12., 3.));
	RightWing = CreateDefaultSubobject<USceneComponent>(TEXT("RightWing"));
	RightWing->SetupAttachment(FlightVisual);
	RightWing->SetRelativeLocation(FVector(4., 12., 3.));

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Palette(
		TEXT("/Game/Botanicus/Carnivores/Materials/M_Carnivore_Blockout.M_Carnivore_Blockout"));
	BlockoutPalette = Palette.Object;
	const auto AddPart = [this](FName Name, USceneComponent* Parent, UStaticMesh* Shape, FVector Location, FVector Scale)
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
	auto* Cube = BlockoutCube();
	AddPart(TEXT("Body"), FlightVisual, Sphere.Object, FVector::ZeroVector, FVector(.65, .33, .30));
	AddPart(TEXT("Head"), FlightVisual, Sphere.Object, FVector(25., 0., 11.), FVector(.25));
	AddPart(TEXT("Beak"), FlightVisual, Cube, FVector(38., 0., 9.), FVector(.14, .09, .055));
	AddPart(TEXT("Tail"), FlightVisual, Cube, FVector(-36., 0., 1.), FVector(.30, .30, .06));
	AddPart(TEXT("FeathersL"), LeftWing, Sphere.Object, FVector(-9., -24., 0.), FVector(.40, .59, .08));
	AddPart(TEXT("FeathersR"), RightWing, Sphere.Object, FVector(-9., 24., 0.), FVector(.40, .59, .08));
	AddPart(TEXT("FootL"), FlightVisual, Cube, FVector(-3., -7., -18.), FVector(.13, .05, .06));
	AddPart(TEXT("FootR"), FlightVisual, Cube, FVector(-3., 7., -18.), FVector(.13, .05, .06));
	BodyCollision = CreateDefaultSubobject<UBoxComponent>(TEXT("BodyCollision"));
	BodyCollision->SetupAttachment(SceneRoot);
	BodyCollision->SetBoxExtent(FVector(17, 26, 9));
	BodyCollision->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	BodyCollision->SetCollisionResponseToAllChannels(ECR_Ignore);
	BodyCollision->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	InteractionAction = NSLOCTEXT("Deliveroohrooh", "PickupPrompt", "pour récupérer la commande");
	InteractionName = NSLOCTEXT("Deliveroohrooh", "CourierName", "Pigeon voyageur");
	PaperSocket = CreateDefaultSubobject<USceneComponent>(TEXT("Serres"));
	PaperSocket->SetupAttachment(FlightVisual);
	PaperSocket->SetRelativeLocationAndRotation(FVector(-3., 0., -23.4), FRotator(0., 90., 0.));
	InteractionVolume = CreateDefaultSubobject<UBoxComponent>(TEXT("InteractionVolume"));
	InteractionVolume->SetupAttachment(SceneRoot);
	InteractionVolume->SetBoxExtent(FVector(35));
	InteractionVolume->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	InteractionVolume->SetCollisionResponseToAllChannels(ECR_Ignore);
	InteractionVolume->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	ShotVolume = CreateDefaultSubobject<UBoxComponent>(TEXT("ShotVolume"));
	ShotVolume->SetupAttachment(SceneRoot);
	ShotVolume->SetBoxExtent(FVector(18, 30, 12));
	ShotVolume->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	ShotVolume->SetCollisionResponseToAllChannels(ECR_Ignore);
	ShotVolume->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
}

void ABotanicusDeliveryOrderPigeon::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ABotanicusDeliveryOrderPigeon, OrderId);
	DOREPLIFETIME(ABotanicusDeliveryOrderPigeon, CarrierId);
	DOREPLIFETIME(ABotanicusDeliveryOrderPigeon, Flight);
}

