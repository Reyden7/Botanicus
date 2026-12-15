#include "Progression/BotanicusUpgradeVendor.h"

#include "BotanicusPlayerController.h"
#include "Components/BoxComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Interaction/BotanicusInteractionComponent.h"
#include "UObject/ConstructorHelpers.h"

ABotanicusUpgradeVendor::ABotanicusUpgradeVendor()
{
	InteractionAction = NSLOCTEXT("BotanicusVendor", "Talk", "Parler au vendeur");
	InteractionName = NSLOCTEXT("BotanicusVendor", "Shop", "Dépôt des améliorations");
	bUseBlueprintAppearance = true;
	bUseSkeletalMeshAppearance = true;
	static ConstructorHelpers::FObjectFinderOptional<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	Mesh->SetStaticMesh(Cube.Get());
	Mesh->SetRelativeLocation(FVector(0, 0, 82));
	Mesh->SetRelativeScale3D(FVector(.55, .55, 1.65));
	SkeletalMeshVisual->SetRelativeRotation(FRotator(0, -90, 0));

	// The sales window sits in front of the counter so it can be used while
	// aiming at either the counter or the vendor.
	auto* Window = CreateDefaultSubobject<UBoxComponent>(TEXT("SalesWindow"));
	Window->SetupAttachment(SceneRoot);
	Window->SetRelativeLocation(FVector(171, 0, 110));
	Window->SetBoxExtent(FVector(8, 130, 102));
	Window->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Window->SetCollisionResponseToAllChannels(ECR_Ignore);
	Window->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	Window->SetGenerateOverlapEvents(false);
	Window->SetCanEverAffectNavigation(false);
}

bool ABotanicusUpgradeVendor::CanTrade(const ABotanicusPlayerController& Controller) const
{
	const APawn* Pawn = Controller.GetPawn();
	if (!bInteractionEnabled || !Pawn || Pawn->GetWorld() != GetWorld())
		return false;

	FVector Eye;
	FRotator View;
	Controller.GetPlayerViewPoint(Eye, View);
	const FVector Target = Mesh->GetComponentLocation() + FVector(0, 0, 42);
	if (FVector::DistSquared(Eye, Target) > FMath::Square(Controller.GetWorldInteractionDistance() + 70.f))
		return false;

	FHitResult Hit;
	return !UBotanicusInteractionComponent::TracePastEquippedPreviews(*GetWorld(), *Pawn, ECC_Visibility, Eye, Target, Hit)
		|| Hit.GetActor() == this;
}

void ABotanicusUpgradeVendor::RequestUpgrade(ABotanicusPlayerController* Controller,
	EBotanicusUpgradeTrack Track, int32 TargetLevel)
{
	if (Controller && Controller->IsLocalPlayerController() && Controller->GetWorld() == GetWorld())
		Controller->ServerBuyVendorUpgrade(this, Track, TargetLevel);
}

void ABotanicusUpgradeVendor::Interact_Implementation(AActor* Interactor)
{
	const auto* Pawn = Cast<APawn>(Interactor);
	auto* Controller = Pawn ? Cast<ABotanicusPlayerController>(Pawn->GetController()) : nullptr;
	if (HasAuthority() && Controller && CanTrade(*Controller))
		Controller->ClientOpenUpgradeVendor(this);
}
