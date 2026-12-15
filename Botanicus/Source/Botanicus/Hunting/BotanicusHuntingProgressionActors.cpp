#include "Hunting/BotanicusHuntingProgressionActors.h"

#include "Components/StaticMeshComponent.h"
#include "EngineUtils.h"
#include "Hunting/BotanicusPigeon.h"
#include "Materials/MaterialInterface.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

ABotanicusLooseStone::ABotanicusLooseStone()
{
	static ConstructorHelpers::FObjectFinderOptional<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	Mesh->SetStaticMesh(Sphere.Get());
	Mesh->SetRelativeScale3D(FVector(.16,.12,.09));
	InteractionName = NSLOCTEXT("BotanicusHunting", "LooseStone", "Caillou");
}

void ABotanicusLooseStone::BeginPlay()
{
	Super::BeginPlay();
	if (HasAuthority() && GetIsReplicated() && GetItemKey().IsNone())
		InitializePlacedItem(TEXT("ThrowingStone"));
}

ABotanicusPigeonTrap::ABotanicusPigeonTrap()
{
	static ConstructorHelpers::FObjectFinderOptional<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinderOptional<UMaterialInterface> Rope(
		TEXT("/Game/Botanicus/Maps/QuartierBlockout/MI_Quartier_Bois.MI_Quartier_Bois"));
	for (int32 Index = 0; Index < 5; ++Index)
	{
		for (int32 Axis = 0; Axis < 2; ++Axis)
		{
			auto* Strand = CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("Net%d_%d"), Index, Axis));
			Strand->SetupAttachment(SceneRoot);
			Strand->SetStaticMesh(Cube.Get());
			if (Rope.Get())
				Strand->SetMaterial(0, Rope.Get());
			Strand->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Strand->SetRelativeLocation(FRotator(0, Axis * 90, 0).RotateVector(FVector(0, (Index - 2) * 22, 16)));
			Strand->SetRelativeRotation(FRotator(0, Axis * 90, 0));
			Strand->SetRelativeScale3D(FVector(1.05,.034,.034));
		}
	}
}

void ABotanicusPigeonTrap::BeginPlay()
{
	Super::BeginPlay();
	if (HasAuthority() && GetIsReplicated())
		GetWorldTimerManager().SetTimer(CheckTimer, this, &ThisClass::CheckForPigeons, .30f, true);
}

void ABotanicusPigeonTrap::CheckForPigeons()
{
	if (GetItemKey() != TEXT("PigeonTrap") || GetAttachParentActor() || !GetDeliveryPlatform().IsNone()
		|| !GetActorEnableCollision() || ActorHasTag(TEXT("BotanicusPlacementPreview")))
		return;

	const FVector Center = GetActorLocation();
	for (TActorIterator<ABotanicusPigeon> It(GetWorld()); It; ++It)
	{
		const FVector Delta = It->GetActorLocation() - Center;
		if (Delta.Z > 28.f && Delta.Z <= AttractionHeight && Delta.SizeSquared2D() <= FMath::Square(300.f)
			&& It->TryLandInTrap(Center + Delta.GetSafeNormal2D() * FMath::Min(38., Delta.Size2D())))
		{
			break;
		}
	}
}
