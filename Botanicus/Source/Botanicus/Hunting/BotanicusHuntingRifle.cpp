#include "Hunting/BotanicusHuntingRifle.h"
#include "Hunting/BotanicusSlingshot.h"

#include "Catalog/BotanicusItemCatalog.h"
#include "Components/StaticMeshComponent.h"
#include "Components/WidgetComponent.h"
#include "Growing/BotanicusCarnivorePrototype.h"
#include "Presentation/BotanicusHeldItemComponent.h"
#include "Styling/CoreStyle.h"
#include "UObject/ConstructorHelpers.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

ABotanicusHuntingRifle::ABotanicusHuntingRifle()
{
	bUseBlueprintAppearance = true;
	InitializeFirstPersonComponents();
	Mesh->SetupAttachment(FPSWeaponPivot);
	Mesh->SetRelativeScale3D(FVector(.63, .115, .12));

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	static ConstructorHelpers::FObjectFinderOptional<UStaticMesh> OpticShape(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Accent(
		TEXT("/Game/Botanicus/Carnivores/Materials/MI_Meat_Blockout.MI_Meat_Blockout"));
	const auto AddPart = [&](FName Name, UStaticMesh* Geometry, FVector Position, FVector Scale, bool bAccent)
	{
		auto* Part = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		LegacyRifleParts.Add(Part);
		Part->SetupAttachment(FPSWeaponPivot);
		Part->SetStaticMesh(Geometry);
		Part->SetRelativeLocation(Position);
		Part->SetRelativeScale3D(Scale);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetCanEverAffectNavigation(false);
		if (bAccent && Accent.Succeeded())
			Part->SetMaterial(0, Accent.Object);
	};

	AddPart(TEXT("Rear"), Cube.Object, FVector(-32., 0., -3.), FVector(.25, .138, .19), true);
	AddPart(TEXT("Front"), Cube.Object, FVector(35., 0., 2.), FVector(.35, .074, .085), false);
	AddPart(TEXT("Tip"), Sphere.Object, FVector(52., 0., 2.), FVector(.10, .14, .14), true);
	AddPart(TEXT("Handle"), Cube.Object, FVector(-8., 0., -10.), FVector(.125, .09, .18), true);
	AddPart(TEXT("Support"), Cube.Object, FVector(20., 0., -7.), FVector(.24, .115, .085), true);
	AddPart(TEXT("OpticMount"), Cube.Object, FVector(4., 0., 10.), FVector(.21, .075, .085), true);
	AddPart(TEXT("Optic"), OpticShape.Get(), FVector(4., 0., 16.), FVector(.10, .10, .28), false);
	LegacyRifleParts.Last()->SetRelativeRotation(FRotator(90., 0., 0.));

	RightHandGrip->SetupAttachment(SceneRoot);
	RightHandGrip->SetRelativeLocationAndRotation(FVector(-8., 1., -10.), FRotator(2., -10., 4.));
	LeftHandGrip->SetupAttachment(SceneRoot);
	LeftHandGrip->SetRelativeLocationAndRotation(FVector(21., -2., -7.), FRotator(-6., 6., 0.));
	HeldItemGrip->bOverrideCatalogueGrip = true;
	HeldItemGrip->GripSettings = {EBotanicusHeldItemProfile::TwoHands, FVector(33., 3., -4.), FRotator::ZeroRotator, true};
	HeldItemGrip->GripSettings.AimPitchLimit = 72.0f;
	HeldItemGrip->GripSettings.FingerGrip = EBotanicusFingerGrip::Cylinder;
}

FName ABotanicusHuntingRifle::RifleKey()
{
	// Stable item identity for existing hotbars, shelves and saves.
	static const FName Key(TEXT("HuntingRifle"));
	return Key;
}

const FBotanicusItemDefinition* ABotanicusHuntingRifle::FindItem(FName ItemKey)
{
	if (ItemKey != RifleKey())
		return nullptr;

	static const FBotanicusItemDefinition Definition = []
	{
		FBotanicusItemDefinition Item;
		Item.ItemKey = RifleKey();
		Item.DisplayName = NSLOCTEXT("BotanicusHunting", "SlingshotName", "Lance-pierre");
		Item.Category = EBotanicusItemCategory::Supply;
		Item.Icon = TSoftObjectPtr<UTexture2D>(FSoftObjectPath(TEXT("/Game/Botanicus/UI/Command/Textures/T_Command_TabTools.T_Command_TabTools")));
		Item.WeightClass = EBotanicusItemWeightClass::Hotbar;
		Item.CatalogTabs = static_cast<int32>(EBotanicusCatalogTab::GardeningTools);
		Item.bPurchasable = true;
		Item.Price = 95;
		Item.AllowedPlacementSurfaces = static_cast<int32>(EBotanicusPlacementSurface::Floor);
		Item.MaximumStack = 1;
		Item.WorldScale = FVector::OneVector;
		Item.WorldActorClass = TSoftClassPtr<AActor>(FSoftObjectPath(
			TEXT("/Game/Botanicus/Carnivores/Hunting/BP_Item_Slingshot.BP_Item_Slingshot_C")));
		return Item;
	}();
	return &Definition;
}

FVector ABotanicusHuntingRifle::GetPlacementBoxExtent() const
{
	return FVector(58., 8., 13.) * GetActorScale3D().GetAbs();
}

float ABotanicusHuntingRifle::GetPlacementPivotToBottomOffset() const
{
	return 19. * FMath::Abs(GetActorScale3D().Z);
}

void ABotanicusHuntingRifle::BeginPlay()
{
	Super::BeginPlay();
	if (bValidationPickup && !BotanicusCarnivorePrototype::IsValidationWorld(GetWorld()))
	{
		if (HasAuthority())
			Destroy();
		return;
	}
	if (!bValidationPickup)
		return;
	if (!IsA<ABotanicusSlingshot>())
	{
		if (HasAuthority())
		{
			FActorSpawnParameters Spawn;
			Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			Spawn.CustomPreSpawnInitialization = [](AActor* Pickup)
			{
				CastChecked<ABotanicusSlingshot>(Pickup)->bValidationPickup = true;
			};
			GetWorld()->SpawnActor<ABotanicusSlingshot>(ABotanicusSlingshot::ResolveItemClass(), GetActorTransform(), Spawn);
			Destroy();
		}
		return;
	}
	if (HasAuthority())
		InitializePlacedItem(RifleKey());
	if (GetNetMode() == NM_DedicatedServer)
		return;

	auto* Sign = NewObject<UWidgetComponent>(this, TEXT("HuntingPickupSign"));
	Sign->SetupAttachment(SceneRoot);
	Sign->SetRelativeLocation(FVector(0., 0., 53.));
	Sign->SetRelativeRotation(FRotator(0., 180., 0.));
	Sign->SetRelativeScale3D(FVector(.19));
	Sign->SetWidgetSpace(EWidgetSpace::World);
	Sign->SetDrawSize(FVector2D(560., 72.));
	Sign->SetBlendMode(EWidgetBlendMode::Transparent);
	Sign->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Sign->RegisterComponent();
	Sign->SetSlateWidget(
		SNew(SOverlay)
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			SNew(STextBlock)
			.Text(NSLOCTEXT("BotanicusHunting", "SlingshotPickupSign", "Lance-pierre — E"))
			.Font(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 32))
			.ColorAndOpacity(FLinearColor(1.f, .94f, .79f))
			.ShadowOffset(FVector2D(2., 2.))
			.ShadowColorAndOpacity(FLinearColor::Black)
		]);
}

