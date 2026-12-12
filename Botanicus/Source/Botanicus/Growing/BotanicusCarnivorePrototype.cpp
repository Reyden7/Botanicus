#include "Growing/BotanicusCarnivorePrototype.h"
#include "Engine/PlayerStartPIE.h"
#include "Materials/MaterialInstanceDynamic.h"

#include "BotanicusCharacter.h"
#include "BotanicusGameMode.h"
#include "Catalog/BotanicusItemCatalog.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Components/WidgetComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerStart.h"
#include "Hunting/BotanicusPigeon.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "NavigationPath.h"
#include "NavigationSystem.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "QuickBar/BotanicusQuickBarComponent.h"
#include "Styling/CoreStyle.h"
#include "UObject/ConstructorHelpers.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	FName SeedKey()
	{
		static const FName Key(TEXT("SeedPacket_CarnivoreTest"));
		return Key;
	}
}

FName BotanicusCarnivorePrototype::MeatKey()
{
	static const FName Key(TEXT("Meat"));
	return Key;
}

void BotanicusCarnivorePrototype::ApplySeedPacketAppearance(FBotanicusItemDefinition& Seeds)
{
	Seeds.WorldMesh = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(
		TEXT("/Game/Botanicus/Items/itemsMesh/graines/sachetDeGraineCarnivore.sachetDeGraineCarnivore")));
	Seeds.WorldMaterialOverride = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(
		TEXT("/Game/Botanicus/Items/itemsMesh/graines/carnivor.carnivor")));
	Seeds.WorldScale = FVector(.11);
	Seeds.WorldMeshOffset = FVector(0., 0., -11.77);
}

bool BotanicusCarnivorePrototype::IsValidationWorld(const UWorld* World)
{
#if WITH_EDITOR
	return World && World->WorldType == EWorldType::PIE &&
		UGameplayStatics::GetCurrentLevelName(World) == TEXT("Lvl_BuildingTest");
#else
	return false;
#endif
}

const FBotanicusItemDefinition* BotanicusCarnivorePrototype::FindItem(const UWorld* World, FName ItemKey)
{
	if (ItemKey == MeatKey())
	{
		static const FBotanicusItemDefinition Meat = []
		{
			FBotanicusItemDefinition Item;
			Item.ItemKey = MeatKey();
			Item.DisplayName = NSLOCTEXT("Carnivore", "RoastedPigeon", "Pigeon rôti");
			Item.Icon = TSoftObjectPtr<UTexture2D>(FSoftObjectPath(TEXT("/Game/Botanicus/Carnivores/T_Meat_Blockout.T_Meat_Blockout")));
			Item.Category = EBotanicusItemCategory::Supply;
			Item.CatalogTabs = 0;
			Item.bPurchasable = false;
			Item.MaximumStack = 20;
			Item.WorldMesh = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(TEXT("/Game/Botanicus/Carnivores/Hunting/pigeon_dead/poulet_Roti.poulet_Roti")));
			Item.WorldScale = FVector(.045);
			Item.WorldActorClass = TSoftClassPtr<AActor>(FSoftObjectPath(TEXT("/Game/Botanicus/Carnivores/BP_Item_Meat_Blockout.BP_Item_Meat_Blockout_C")));
			Item.HeldItemSettings = {EBotanicusHeldItemProfile::RightHand, FVector(27., 19., 0.)};
			Item.HeldItemSettings.FingerGrip = EBotanicusFingerGrip::SmallObject;
			return Item;
		}();
		return &Meat;
	}
	if (ItemKey == SeedKey() && IsValidationWorld(World))
	{
		static const FBotanicusItemDefinition Seeds = []
		{
			FBotanicusItemDefinition Item;
			Item.ItemKey = SeedKey();
			Item.DisplayName = NSLOCTEXT("Carnivore", "Seed", "Graine de Dionée de test");
			Item.Category = EBotanicusItemCategory::Supply;
			Item.CatalogTabs = 0;
			Item.bPurchasable = false;
			Item.MaximumStack = 20;
			Item.Icon = TSoftObjectPtr<UTexture2D>(FSoftObjectPath(TEXT("/Game/Botanicus/UI/Command/Textures/T_Command_Seeds.T_Command_Seeds")));
			ApplySeedPacketAppearance(Item);
			Item.HeldItemSettings = {EBotanicusHeldItemProfile::RightHand, FVector(28., 18., 2.)};
			Item.HeldItemSettings.FingerGrip = EBotanicusFingerGrip::SmallObject;
			return Item;
		}();
		return &Seeds;
	}
	return nullptr;
}

ABotanicusMeatBlockout::ABotanicusMeatBlockout()
{
	bUseBlueprintAppearance = true;
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Roast(
		TEXT("/Game/Botanicus/Carnivores/Hunting/pigeon_dead/poulet_Roti.poulet_Roti"));
	RoastedMesh = Roast.Object;
	Mesh->SetStaticMesh(RoastedMesh);
	Mesh->SetRelativeTransform(WorldAppearance);
}

void ABotanicusMeatBlockout::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	ApplyItemDefinition();
}

void ABotanicusMeatBlockout::ApplyItemDefinition()
{
	Mesh->SetStaticMesh(RoastedMesh);
	Mesh->SetMaterial(0, RoastedMaterial);
	Mesh->SetRelativeTransform(ActorHasTag(TEXT("BotanicusEquippedPreview")) ? HeldAppearance : WorldAppearance);
}

void ABotanicusMeatBlockout::EquipForRobot(ABotanicusCharacter* Carrier, EBotanicusHeldItemSource Source,
	const FBotanicusHeldItemSettings& Catalogue)
{
	Mesh->SetRelativeTransform(HeldAppearance);
	Super::EquipForRobot(Carrier, Source, Catalogue);
}

void ABotanicusMeatBlockout::ApplyFeedingAppearance(UStaticMeshComponent& Visual) const
{
	Visual.SetStaticMesh(RoastedMesh);
	Visual.SetMaterial(0, RoastedMaterial);
	Visual.SetRelativeTransform(FeedingAppearance);
}

void ABotanicusMeatBlockout::StartHuntingFall(FVector SafeGround, FVector InitialVelocity, const FBotanicusHuntingDropSettings& Settings)
{
	check(HasAuthority());
	if (auto* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld()))
	{
		FNavLocation OnNav;
		if (Nav->ProjectPointToNavigation(SafeGround, OnNav, FVector(200., 200., 150.)))
		{
			RecoveryNavOrigin = OnNav.Location;
			SafeGround = RecoveryNavOrigin;
		}
	}
	FHitResult Floor;
	const FCollisionObjectQueryParams FloorObjects(FCollisionObjectQueryParams::AllStaticObjects);
	if (GetWorld()->LineTraceSingleByObjectType(Floor, SafeGround + FVector(0., 0., 65.),
		SafeGround - FVector(0., 0., 85.), FloorObjects))
		SafeGround = Floor.ImpactPoint;
	PickupRecoveryLocation = SafeGround + FVector::UpVector * (GetPlacementPivotToBottomOffset() + 2.);

	auto* PhysicalMaterial = NewObject<UPhysicalMaterial>(this);
	PhysicalMaterial->Restitution = FMath::Clamp(Settings.Restitution, 0.f, 1.f);
	PhysicalMaterial->bOverrideRestitutionCombineMode = true;
	PhysicalMaterial->RestitutionCombineMode = EFrictionCombineMode::Max;
	Mesh->SetPhysMaterialOverride(PhysicalMaterial);
	Mesh->SetLinearDamping(FMath::Max(0.f, Settings.LinearDamping));
	Mesh->SetUseCCD(true);
	Mesh->SetEnableGravity(true);
	LaunchItem(InitialVelocity);
	// The root mirrors the detached simulated mesh. Clients render the
	// ordinary attached cube from the authoritative actor's movement.
	Mesh->SetIsReplicated(false);
	bHuntingFall = true;
}

void ABotanicusMeatBlockout::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!bHuntingFall)
		return;

	const FVector Location = Mesh->GetComponentLocation();
	if (Mesh->IsSimulatingPhysics() && Location.Z > PickupRecoveryLocation.Z - 1200.)
	{
		SetActorLocationAndRotation(Location, Mesh->GetComponentRotation());
		return;
	}

	bHuntingFall = false;
	bool bRecover = Location.Z <= PickupRecoveryLocation.Z - 1200.;
	if (auto* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld()); !bRecover && Nav && !RecoveryNavOrigin.IsNearlyZero())
	{
		FNavLocation OnNav;
		bRecover = !Nav->ProjectPointToNavigation(Location, OnNav, FVector(100., 100., 85.));
		if (!bRecover)
		{
			const auto* Path = UNavigationSystemV1::FindPathToLocationSynchronously(GetWorld(), RecoveryNavOrigin, OnNav.Location);
			bRecover = !Path || !Path->IsValid() || Path->IsPartial();
		}
	}
	if (bRecover)
	{
		Mesh->SetSimulatePhysics(false);
		Mesh->AttachToComponent(SceneRoot, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
		SetActorLocationAndRotation(PickupRecoveryLocation, FRotator::ZeroRotator, false, nullptr, ETeleportType::TeleportPhysics);
	}
	ForceNetUpdate();
	if (auto* Mode = GetWorld()->GetAuthGameMode<ABotanicusGameMode>())
		Mode->ScheduleInventoryAutosave();
}

FTransform ABotanicusMeatBlockout::GetHuntingSaveTransform() const
{
	return bHuntingFall ? FTransform(FRotator::ZeroRotator, PickupRecoveryLocation, GetActorScale3D()) : GetActorTransform();
}

ABotanicusCarnivoreSupply::ABotanicusCarnivoreSupply()
{
	bAlwaysRelevant = true;
	Mesh->SetRelativeScale3D(FVector(.54, .58, .72));
	Mesh->SetRelativeLocation(FVector(0, 0, 36));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (Cube.Succeeded())
		Mesh->SetStaticMesh(Cube.Object);

	const auto MakeLabel = [&](FName Name, float X, float Yaw)
	{
		auto* Text = CreateDefaultSubobject<UTextRenderComponent>(Name);
		Text->SetupAttachment(SceneRoot);
		Text->SetRelativeLocation(FVector(X, 0., 90.));
		Text->SetRelativeRotation(FRotator(0., Yaw, 0.));
		Text->SetHorizontalAlignment(EHTA_Center);
		Text->SetWorldSize(9.f);
		return Text;
	};
	Label = MakeLabel(TEXT("SupplyLabel"), -28.f, 180.f);
	BackLabel = MakeLabel(TEXT("BackSupplyLabel"), 28.f, 0.f);
}

void ABotanicusCarnivoreSupply::BeginPlay()
{
	Super::BeginPlay();
	if (!BotanicusCarnivorePrototype::IsValidationWorld(GetWorld()))
	{
		if (HasAuthority())
			Destroy();
		return;
	}
	// The controller hides legacy TextRender guidance during PIE. Use a
	// local world widget for the permanent sign and its full Unicode font.
	Label->SetHiddenInGame(true);
	BackLabel->SetHiddenInGame(true);
	if (GetNetMode() != NM_DedicatedServer)
	{
		auto* Sign = NewObject<UWidgetComponent>(this, TEXT("SupplyCaption"));
		Sign->SetupAttachment(SceneRoot);
		Sign->SetRelativeLocation(FVector(-28., 0., 120.));
		Sign->SetRelativeRotation(FRotator(0., 180., 0.));
		Sign->SetRelativeScale3D(FVector(.18));
		Sign->SetWidgetSpace(EWidgetSpace::World);
		Sign->SetDrawSize(FVector2D(560., 90.));
		Sign->SetBlendMode(EWidgetBlendMode::Transparent);
		Sign->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Sign->RegisterComponent();
		Sign->SetSlateWidget(
			SNew(SOverlay)
			+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.Text(bDispenseSeeds ? NSLOCTEXT("Carnivore", "SeedCrateUse", "Graines carnivores — E") :
					NSLOCTEXT("Carnivore", "RoastCrateUse", "Pigeon rôti — E"))
				.Font(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 36))
				.ColorAndOpacity(FLinearColor(1.f, .94f, .79f))
				.ShadowOffset(FVector2D(2., 2.))
				.ShadowColorAndOpacity(FLinearColor::Black)
			]);
	}
	if (auto* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Botanicus/Carnivores/Materials/M_Carnivore_Blockout.M_Carnivore_Blockout")))
	{
		auto* Tint = Mesh->CreateDynamicMaterialInstance(0, Base);
		if (Tint)
			Tint->SetVectorParameterValue(TEXT("Tint"), bDispenseSeeds ? FLinearColor(.07f, .29f, .19f) : FLinearColor(.34f, .085f, .065f));
	}
}

bool ABotanicusCarnivoreSupply::CanInteract_Implementation(AActor* Interactor) const
{
	return BotanicusCarnivorePrototype::IsValidationWorld(GetWorld()) && Super::CanInteract_Implementation(Interactor);
}

FBotanicusInteractionPrompt ABotanicusCarnivoreSupply::GetInteractionPrompt_Implementation(AActor* Interactor) const
{
	FBotanicusInteractionPrompt Prompt;
	Prompt.TargetName = NSLOCTEXT("Carnivore", "ValidationSupply", "Station carnivores");
	Prompt.ActionText = bDispenseSeeds ? NSLOCTEXT("Carnivore", "TakeSeed", "Prendre une graine") :
		NSLOCTEXT("Carnivore", "TakeMeat", "Prendre de la viande");
	Prompt.bCanInteract = CanInteract_Implementation(Interactor);
	return Prompt;
}

void ABotanicusCarnivoreSupply::Interact_Implementation(AActor* Interactor)
{
	auto* Character = Cast<ABotanicusCharacter>(Interactor);
	auto* Inventory = Character ? Character->GetQuickBarComponent() : nullptr;
	if (!HasAuthority() || !Inventory || !CanInteract_Implementation(Interactor))
		return;

	int32 Slot = INDEX_NONE;
	const FName ItemKey = bDispenseSeeds ? SeedKey() : BotanicusCarnivorePrototype::MeatKey();
	if (Inventory->AddItem(ItemKey, 1, Slot))
		Inventory->SelectSlotAuthoritative(Slot);
	else if (auto* Player = Cast<APlayerController>(Character->GetController()))
		Player->ClientMessage(NSLOCTEXT("Carnivore", "HotbarFull", "Hotbar pleine").ToString());
}

APlayerStart* BotanicusCarnivorePrototype::FindValidationStart(UWorld& World)
{
	if (!IsValidationWorld(&World))
		return nullptr;

	APlayerStart* Start = nullptr;
	for (TActorIterator<APlayerStart> It(&World); It; ++It)
	{
		if (It->PlayerStartTag == TEXT("CarnivoreValidation"))
			return *It;
		if (!Start && !It->IsA<APlayerStartPIE>())
			Start = *It;
	}
	return Start;
}
