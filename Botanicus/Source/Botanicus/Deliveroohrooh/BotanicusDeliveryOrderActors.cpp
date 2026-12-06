#include "Deliveroohrooh/BotanicusDeliveryOrderActors.h"

#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Deliveroohrooh/BotanicusDeliveryOrderManager.h"
#include "Engine/StaticMesh.h"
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
	Mesh->SetStaticMesh(BlockoutCube());
	Mesh->SetRelativeScale3D(FVector(.33f, .52f, .18f));
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	BodyCollision = CreateDefaultSubobject<UBoxComponent>(TEXT("BodyCollision"));
	BodyCollision->SetupAttachment(SceneRoot);
	BodyCollision->SetBoxExtent(FVector(17, 26, 9));
	BodyCollision->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	BodyCollision->SetCollisionResponseToAllChannels(ECR_Ignore);
	BodyCollision->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	InteractionAction = NSLOCTEXT("Deliveroohrooh", "PickupPrompt", "pour récupérer la commande");
	InteractionName = NSLOCTEXT("Deliveroohrooh", "CourierName", "Pigeon voyageur");
	PaperSocket = CreateDefaultSubobject<USceneComponent>(TEXT("Serres"));
	PaperSocket->SetupAttachment(SceneRoot);
	PaperSocket->SetRelativeLocation(FVector(0, 0, -16));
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

