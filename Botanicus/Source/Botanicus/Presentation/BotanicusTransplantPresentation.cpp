#include "Presentation/BotanicusTransplantPresentation.h"

#include "BotanicusCharacter.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Presentation/BotanicusHeldItemComponent.h"
#include "Delivery/BotanicusPlaceableItemActor.h"
#include "Engine/GameInstance.h"
#include "Engine/StaticMesh.h"
#include "Growing/BotanicusPlantSubsystem.h"

bool BotanicusTransplantPresentation::Configure(ABotanicusPlaceableItemActor& Item, ABotanicusCharacter& Carrier,
	FName PlantKey, float Growth, float VisualSize)
{
	const auto* Instance = Item.GetGameInstance();
	const auto* Plants = Instance ? Instance->GetSubsystem<UBotanicusPlantSubsystem>() : nullptr;
	const auto* Definition = Plants ? Plants->FindPlant(PlantKey) : nullptr;
	if (Definition)
	{
		const auto& Reference = Growth >= 0.999f ? Definition->MatureGrowthMesh
			: Growth >= 0.70f ? Definition->LargeGrowthMesh
			: Growth >= 0.30f ? Definition->MediumGrowthMesh : Definition->SmallGrowthMesh;
		if (UStaticMesh* Mesh = Reference.LoadSynchronous())
		{
			const float MeshHeight = FMath::Max(0.01f, Mesh->GetBoundingBox().GetSize().Z);
			const float MinimumHeight = FMath::Max(0.1f, Definition->MinimumGrowthVisualHeight);
			const float MatureHeight = FMath::Max(MinimumHeight, Definition->MatureGrowthVisualHeight);
			const FVector Scale(FMath::Lerp(MinimumHeight, MatureHeight, FMath::Clamp(Growth, 0.02f, 1.0f))
				* VisualSize / MeshHeight);
			const FRotator Rotation(0, UBotanicusPlantSubsystem::GetPlantVisualYaw(VisualSize), 0);
			Item.Mesh->SetStaticMesh(Mesh);
			Item.Mesh->EmptyOverrideMaterials();
			Item.Mesh->SetRelativeScale3D(Scale);
			Item.Mesh->SetRelativeLocationAndRotation(Rotation.RotateVector(
				UBotanicusPlantSubsystem::GetGrowthMeshOriginOffset(Item, *Mesh, Scale)), Rotation);
		}
	}

	static const TSoftObjectPtr<UStaticMesh> RootAsset(FSoftObjectPath(
		TEXT("/Game/Botanicus/Items/itemsMesh/plantes/commun/Rempotage/racines.racines")));
	UStaticMesh* RootMesh = RootAsset.LoadSynchronous();
	if (!RootMesh || !Item.GetRootComponent()) return false;

	auto* Roots = NewObject<UStaticMeshComponent>(&Item, TEXT("CarriedPlantRoots"));
	Item.AddInstanceComponent(Roots);
	Roots->SetupAttachment(Item.GetRootComponent());
	Roots->SetStaticMesh(RootMesh);
	Roots->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Roots->SetGenerateOverlapEvents(false);
	Roots->SetCanEverAffectNavigation(false);
	Roots->SetCastShadow(false);
	const FBox Bounds = RootMesh->GetBoundingBox();
	const FVector PlantContact(Bounds.GetCenter().X, Bounds.GetCenter().Y, Bounds.Max.Z);
	// The FBX pivot is offset. Align its soil surface to the plant's local origin at hand scale.
	constexpr float RootBallHeight = 17.0f;
	const float WorldScale = RootBallHeight / FMath::Max(0.01f, Bounds.GetSize().Z);
	const FVector Scale = FVector(WorldScale) * FTransform::GetSafeScaleReciprocal(Item.GetActorScale3D());
	Roots->SetRelativeScale3D(Scale);
	Roots->SetRelativeLocation(-PlantContact * Scale);
	Roots->RegisterComponent();

	auto* SoilGrip = NewObject<USceneComponent>(&Item, TEXT("RootBallGrip"));
	Item.AddInstanceComponent(SoilGrip);
	SoilGrip->SetupAttachment(Roots);
	SoilGrip->SetRelativeLocationAndRotation(PlantContact + FVector(
		-Bounds.GetExtent().X * 0.38, Bounds.GetExtent().Y * 0.86, -Bounds.GetSize().Z * 0.13),
		FRotator(-56.43, 148.97, -58.95));
	SoilGrip->RegisterComponent();

	FBotanicusHeldItemSettings Settings;
	Settings.Profile = EBotanicusHeldItemProfile::RightHand;
	Settings.CarryRelativeLocation = Carrier.IsLocallyControlled() ? FVector(47, 19, 26) : FVector(34, 16, -3);
	Settings.bUseAuthoredGrips = true;
	Settings.FingerGrip = EBotanicusFingerGrip::Cylinder;
	Settings.CarrySwayMaxAngle = 0.8f;
	Settings.CarrySwayMaxOffset = 0.5f;
	Item.AttachToComponent(Carrier.GetMesh(), FAttachmentTransformRules::KeepWorldTransform);
	Item.GetHeldItemGrip()->Bind(&Carrier, *Item.GetRootComponent(), *Roots, nullptr, SoilGrip,
		EBotanicusHeldItemSource::QuickBar, Settings, true);
	Item.GetHeldItemGrip()->LockRightGrip();
	return true;
}
