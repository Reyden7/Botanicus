#include "Deliveroohrooh/BotanicusDeliveryOrderActors.h"

#include "Catalog/BotanicusItemCatalogSubsystem.h"
#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Deliveroohrooh/BotanicusDeliveryOrderManager.h"
#include "Engine/GameInstance.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "Growing/BotanicusMultiPlantPotActor.h"
#include "Growing/BotanicusPlantPotActor.h"
#include "Growing/BotanicusPlantSubsystem.h"
#include "QuickBar/BotanicusQuickBarComponent.h"
#include "Sales/BotanicusSalePotActor.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

#define LOCTEXT_NAMESPACE "DeliveroohroohPlatform"

using EDeposit = EBotanicusDeliveryDepositResult;
using EPackaging = EBotanicusOrderPackagingRequirement;
using EOrderState = EBotanicusDeliveryOrderState;

namespace
{
EDeposit InspectHarvest(const UObject* Context, FName Product, const FBotanicusCarnivoreState& Carnivore,
	FName& Plant)
{
	const auto* World = Context->GetWorld();
	const auto* Game = World ? World->GetGameInstance() : nullptr;
	const auto* Plants = Game ? Game->GetSubsystem<UBotanicusPlantSubsystem>() : nullptr;
	const auto* Items = Game ? Game->GetSubsystem<UBotanicusItemCatalogSubsystem>() : nullptr;
	const auto* Species = Plants ? Plants->FindPlantByHarvestItem(Product) : nullptr;
	const auto* Definition = Items ? Items->FindItem(Product) : nullptr;
	if (!Species || !Definition || !Definition->bWholePlant)
		return EDeposit::InvalidItem;
	if (Carnivore.bOutside)
		return EDeposit::Escaped;
	Plant = Species->PlantKey;
	return EDeposit::Accepted;
}
}

ABotanicusDeliveryPickupZone::ABotanicusDeliveryPickupZone()
{
	bUseBlueprintAppearance = true;
	bAlwaysRelevant = true;
	bInteractionEnabled = false;
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = .25f;
	HarvestedOffset.SetScale3D(FVector(.14));

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	Mesh->SetStaticMesh(Cube.Object);
	Mesh->SetRelativeScale3D(FVector(4.6, 4.6, .10));
	Mesh->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);

	DepositVolume = CreateDefaultSubobject<UBoxComponent>(TEXT("Depot"));
	DepositVolume->SetupAttachment(SceneRoot);
	DepositVolume->SetRelativeLocation(FVector(0, 0, 100));
	DepositVolume->SetBoxExtent(FVector(230, 230, 100));
	DepositVolume->SetCollisionProfileName(TEXT("OverlapAllDynamic"));
	DepositVolume->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);

	PlacementSurface = CreateDefaultSubobject<UBoxComponent>(TEXT("PlacementSurface"));
	PlacementSurface->SetupAttachment(SceneRoot);
	PlacementSurface->SetRelativeLocation(FVector(0, 0, 5.5));
	PlacementSurface->SetBoxExtent(FVector(230, 230, .5));
	PlacementSurface->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	PlacementSurface->SetCollisionResponseToAllChannels(ECR_Ignore);
	PlacementSurface->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);

	DepositAnchors = CreateDefaultSubobject<USceneComponent>(TEXT("DepositAnchors"));
	DepositAnchors->SetupAttachment(SceneRoot);
	SlotMarkers = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("SlotMarkers"));
	SlotMarkers->SetupAttachment(DepositAnchors);
	SlotMarkers->SetStaticMesh(Cube.Object);
	SlotMarkers->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SlotMarkers->SetCastShadow(false);

	PickupPoint = CreateDefaultSubobject<USceneComponent>(TEXT("CentreRecuperation"));
	PickupPoint->SetupAttachment(SceneRoot);
	PickupPoint->SetRelativeLocation(FVector(0, 0, 100));
	ApproachPoint = CreateDefaultSubobject<USceneComponent>(TEXT("PointApproche"));
	ApproachPoint->SetupAttachment(SceneRoot);
	ApproachPoint->SetRelativeLocation(FVector(-650, 0, 440));
	DroneSpawnPoint = CreateDefaultSubobject<USceneComponent>(TEXT("DroneSpawnPoint"));
	DroneSpawnPoint->SetupAttachment(SceneRoot);
	DroneHoverPoint = CreateDefaultSubobject<USceneComponent>(TEXT("DroneHoverPoint"));
	DroneHoverPoint->SetupAttachment(SceneRoot);
	DroneDeparturePoint = CreateDefaultSubobject<USceneComponent>(TEXT("DroneDeparturePoint"));
	DroneDeparturePoint->SetupAttachment(SceneRoot);
	DroneDespawnPoint = CreateDefaultSubobject<USceneComponent>(TEXT("DroneDespawnPoint"));
	DroneDespawnPoint->SetupAttachment(SceneRoot);

	Indicator = CreateDefaultSubobject<UTextRenderComponent>(TEXT("Indicateur"));
	Indicator->SetupAttachment(SceneRoot);
	Indicator->SetRelativeLocationAndRotation(FVector(-222, 0, 157), FRotator(0, 180, 0));
	Indicator->SetHorizontalAlignment(EHTA_Center);
	Indicator->SetWorldSize(17.f);
	Indicator->SetTextRenderColor(FColor(202, 244, 209));
	Indicator->SetText(LOCTEXT("Brand", "deliveroohrooh\nZone de récupération des commandes"));

	ContextPanel = CreateDefaultSubobject<UTextRenderComponent>(TEXT("ContextPanel"));
	ContextPanel->SetupAttachment(Indicator);
	ContextPanel->SetRelativeLocation(FVector(0, 0, -42));
	ContextPanel->SetHorizontalAlignment(EHTA_Center);
	ContextPanel->SetWorldSize(10.f);
	ContextPanel->SetTextRenderColor(FColor(241, 238, 216));
}

void ABotanicusDeliveryPickupZone::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	ContextPanel->SetCullDistance(ConsultationDistance);
	const FVector2D Half = SlotSize * .5;
	SlotMarkers->ClearInstances();
	for (int32 Slot = 0; Slot < GetSlotCount(); ++Slot)
	{
		const auto Location = GetLocalSlot(Slot) - FVector(0., 0., .4);
		SlotMarkers->AddInstance(FTransform(FRotator::ZeroRotator, Location,
			FVector(Half.X / 50., Half.Y / 50., .006)));
	}
}

void ABotanicusDeliveryPickupZone::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ABotanicusDeliveryPickupZone, Occupants);
	DOREPLIFETIME(ABotanicusDeliveryPickupZone, ActiveDrone);
}

ABotanicusDeliveryOrderManager* ABotanicusDeliveryPickupZone::GetOrderManager() const
{
	if (!OrderManager.IsValid())
		OrderManager = ABotanicusDeliveryOrderManager::Find(GetWorld());
	return OrderManager.Get();
}

FVector ABotanicusDeliveryPickupZone::GetLocalSlot(int32 Slot) const
{
	const int32 Width = FMath::Max(1, Columns);
	return SlotOrigin + FVector((Slot / Width) * FMath::Max(1., Spacing.X),
		(Slot % Width) * FMath::Max(1., Spacing.Y), 0.);
}

int32 ABotanicusDeliveryPickupZone::ResolveSlot(FVector HitLocation) const
{
	const auto VolumePoint = DepositVolume->GetComponentTransform().InverseTransformPosition(HitLocation).GetAbs();
	const auto VolumeExtent = DepositVolume->GetUnscaledBoxExtent();
	if (VolumePoint.X > VolumeExtent.X || VolumePoint.Y > VolumeExtent.Y || VolumePoint.Z > VolumeExtent.Z)
		return INDEX_NONE;
	const FVector Local = DepositAnchors->GetComponentTransform().InverseTransformPosition(HitLocation) - SlotOrigin;
	const double Horizontal = FMath::Max(1., Spacing.Y);
	const double Vertical = FMath::Max(1., Spacing.X);
	const int32 Col = FMath::RoundToInt(Local.Y / Horizontal);
	const int32 Row = FMath::RoundToInt(Local.X / Vertical);
	if (Col < 0 || Col >= FMath::Max(1, Columns) || Row < 0 || Row >= FMath::Max(1, Rows) ||
		FMath::Abs(Local.X - Row * Vertical) > SlotSize.X * .5 ||
		FMath::Abs(Local.Y - Col * Horizontal) > SlotSize.Y * .5)
		return INDEX_NONE;
	return Row * FMath::Max(1, Columns) + Col;
}

FTransform ABotanicusDeliveryPickupZone::GetDepositTransform(int32 Slot, float RequestedYaw,
	const ABotanicusPlaceableItemActor& Item) const
{
	const auto& Offset = Item.IsA<ABotanicusSalePotActor>() ? SalePotOffset : HarvestedOffset;
	const FVector PreferredScale = Offset.GetScale3D().GetAbs().ComponentMax(FVector(.01));
	const FVector Footprint = Item.GetPlacementBoxExtent().GetAbs() * PreferredScale * 2.;
	const double Available = FMath::Max(1., FMath::Min(SlotSize.X, SlotSize.Y) - 4.);
	const FVector AppliedScale = PreferredScale * FMath::Min(1., Available / FMath::Max(1., Footprint.Size2D()));

	const FTransform Frame = DepositAnchors->GetComponentTransform();
	FVector Position = Frame.TransformPosition(GetLocalSlot(Slot) + Offset.GetLocation());
	Position.Z += Item.GetPlacementPivotToBottomOffset() * AppliedScale.Z;
	const FRotator Rotation = Offset.Rotator() + FRotator(0., RequestedYaw, 0.);
	return FTransform(Rotation, Position, Item.GetActorScale3D() * AppliedScale);
}

ABotanicusPlaceableItemActor* ABotanicusDeliveryPickupZone::GetOccupant(int32 Slot) const
{
	return Occupants.IsValidIndex(Slot) && IsValid(Occupants[Slot]) ? Occupants[Slot].Get() : nullptr;
}

bool ABotanicusDeliveryPickupZone::TryOccupy(int32 Slot, ABotanicusPlaceableItemActor& Item, FGuid Id)
{
	if (!HasAuthority() || !ContainsSlot(Slot) || GetOccupant(Slot) || !Id.IsValid() ||
		Item.GetWorld() != GetWorld() || Occupants.Contains(&Item))
		return false;
	if (Occupants.Num() < GetSlotCount())
		Occupants.SetNum(GetSlotCount());
	Occupants[Slot] = &Item;
	Item.SetDeliveryLocation(ZoneId, Slot, Id);
	ForceNetUpdate();
	return true;
}

bool ABotanicusDeliveryPickupZone::HasClearFootprint(const ABotanicusPlaceableItemActor& Item) const
{
	const FVector Centre = Item.GetActorLocation();
	const FVector Extent = Item.GetPlacementBoxExtent().GetAbs();
	for (const auto& Other : Occupants)
		if (IsValid(Other) && Other != &Item && !Other->IsDeliveryCargo())
		{
			const FVector Delta = (Centre - Other->GetActorLocation()).GetAbs();
			const FVector Combined = Extent + Other->GetPlacementBoxExtent().GetAbs();
			if (Delta.X + 2. < Combined.X && Delta.Y + 2. < Combined.Y)
				return false;
		}
	return true;
}

void ABotanicusDeliveryPickupZone::ReleaseOccupant(int32 Slot)
{
	if (!HasAuthority() || !Occupants.IsValidIndex(Slot))
		return;
	if (auto* Item = GetOccupant(Slot))
		Item->SetDeliveryLocation(NAME_None, INDEX_NONE, Item->GetDeliveryObjectId());
	Occupants[Slot] = nullptr;
	ForceNetUpdate();
}

EDeposit ABotanicusDeliveryPickupZone::InspectItem(const ABotanicusPlaceableItemActor& Item,
	FName& Plant, EPackaging& Packaging)
{
	Plant = NAME_None;
	if (const auto* SalePot = Cast<ABotanicusSalePotActor>(&Item))
	{
		Packaging = EPackaging::SalePotRequired;
		if (!SalePot->IsReadyForSale())
			return EDeposit::EmptyPot;
		return InspectHarvest(&Item, SalePot->GetPlantItemKey(), SalePot->GetSaleCarnivoreState(), Plant);
	}
	Packaging = EPackaging::HarvestedOnly;
	if (const auto* Grow = Cast<ABotanicusPlantPotActor>(&Item); Grow && !Grow->GetPlantKey().IsNone() &&
		Grow->GetGrowthProgress() < 1.f)
		return EDeposit::Immature;
	return InspectHarvest(&Item, Item.GetItemKey(), Item.GetLooseCarnivoreState(), Plant);
}

EDeposit ABotanicusDeliveryPickupZone::InspectSlot(const UObject* Context, const FBotanicusQuickBarSlot& Item,
	FName& Plant, EPackaging& Packaging)
{
	Plant = NAME_None;
	const auto& State = Item.CarriedState;
	Packaging = State.bHasSalePotState ? EPackaging::SalePotRequired : EPackaging::HarvestedOnly;
	if (State.bHasSalePotState && State.SalePlantItemKey.IsNone())
		return EDeposit::EmptyPot;
	if (State.bHasPlantPotState && !State.PlantKey.IsNone() && State.GrowthProgress < 1.f)
		return EDeposit::Immature;
	if (!State.bHasSalePotState && State.SaleCarnivore.IsSet() && State.GrowthProgress > 0.f &&
		State.GrowthProgress < .999f)
		return EDeposit::Immature;
	return InspectHarvest(Context, State.bHasSalePotState ? State.SalePlantItemKey : Item.ItemKey,
		State.SaleCarnivore, Plant);
}

FText ABotanicusDeliveryPickupZone::GetDepositMessage(EDeposit Result)
{
	switch (Result)
	{
	case EDeposit::Accepted: return LOCTEXT("Accepted", "Déposer pour la commande");
	case EDeposit::Immature: return LOCTEXT("Immature", "La plante doit être à 100 % de croissance.");
	case EDeposit::EmptyPot: return LOCTEXT("EmptyPot", "Le pot de vente est vide.");
	case EDeposit::Escaped: return LOCTEXT("Escaped", "La plante carnivore a quitté son pot.");
	case EDeposit::NeedsSalePot: return LOCTEXT("NeedsSalePot", "Cette commande nécessite un pot de vente.");
	case EDeposit::NeedsNoPot: return LOCTEXT("NeedsNoPot", "Cette commande nécessite une plante sans pot.");
	case EDeposit::NotRequested: return LOCTEXT("NotRequested", "Cette plante n’est demandée par aucune commande active.");
	case EDeposit::QuantityReached: return LOCTEXT("QuantityReached", "La quantité nécessaire est déjà atteinte.");
	case EDeposit::Occupied: return LOCTEXT("Occupied", "Cet emplacement est déjà occupé.");
	case EDeposit::Locked: return LOCTEXT("Locked", "Cet objet est verrouillé pour l’expédition.");
	default: return LOCTEXT("Invalid", "Déposez une plante récoltée ou un pot de vente préparé.");
	}
}

TArray<AActor*> ABotanicusDeliveryPickupZone::GetDepositedActors() const
{
	TArray<AActor*> Actors;
	for (const auto& Item : Occupants)
		if (IsValid(Item))
			Actors.Add(Item.Get());
	return Actors;
}

TArray<FBotanicusDeliveryOrder> ABotanicusDeliveryPickupZone::GetAssociatedOrders(bool bReadyOnly) const
{
	const auto* Manager = GetOrderManager();
	auto Orders = Manager ? Manager->GetOpenOrders() : TArray<FBotanicusDeliveryOrder>();
	Orders.RemoveAll([&](const auto& Order)
	{
		return (Order.ZoneId != ZoneId && (!Order.ZoneId.IsNone() || Order.State != EOrderState::Active)) ||
			(bReadyOnly && Order.State != EOrderState::ReadyForPickup && Order.State != EOrderState::DroneIncoming);
	});
	return Orders;
}

TArray<AActor*> ABotanicusDeliveryPickupZone::GetPendingPickupActors() const
{
	const auto* Manager = GetOrderManager();
	return Manager ? Manager->GetPendingPickupActors(ZoneId) : TArray<AActor*>();
}

const ABotanicusDeliveryDrone* ABotanicusDeliveryPickupZone::GetActiveDrone() const
{
	return IsValid(ActiveDrone) ? ActiveDrone.Get() : nullptr;
}

void ABotanicusDeliveryPickupZone::DroneRemoved(const ABotanicusDeliveryDrone& Drone)
{
	if (HasAuthority() && ActiveDrone == &Drone)
	{
		ActiveDrone = nullptr;
		ForceNetUpdate();
	}
}

FText ABotanicusDeliveryPickupZone::GetStatusText() const
{
	int32 Preparing = 0, Ready = 0, Harvested = 0, Potted = 0, Occupied = 0;
	for (const auto& Order : GetAssociatedOrders(false))
	{
		Preparing += Order.State == EOrderState::Active || Order.State == EOrderState::Preparing;
		Ready += Order.State == EOrderState::ReadyForPickup || Order.State == EOrderState::DroneIncoming;
	}
	for (const auto& Item : Occupants)
		if (IsValid(Item))
		{
			++Occupied;
			FName Plant;
			EPackaging Packaging;
			if (InspectItem(*Item, Plant, Packaging) == EDeposit::Accepted)
			{
				Harvested += Packaging == EPackaging::HarvestedOnly;
				Potted += Packaging == EPackaging::SalePotRequired;
			}
		}

	FBotanicusDeliveryShipment Shipment;
	const auto* Orders = GetOrderManager();
	FText Status = Preparing > 0 ? LOCTEXT("Preparing", "Commandes en préparation") : LOCTEXT("Waiting", "En attente de plantes");
	if (const auto* Drone = GetActiveDrone())
	{
		switch (Drone->GetPhase())
		{
		case EBotanicusDeliveryDronePhase::Incoming:
		case EBotanicusDeliveryDronePhase::Approaching:
		case EBotanicusDeliveryDronePhase::Hovering:
			Status = LOCTEXT("DroneApproaching", "Drone en approche"); break;
		case EBotanicusDeliveryDronePhase::Scanning:
			Status = LOCTEXT("DroneScanning", "Analyse des commandes"); break;
		case EBotanicusDeliveryDronePhase::Loading:
			Status = LOCTEXT("DroneLoading", "Récupération en cours"); break;
		case EBotanicusDeliveryDronePhase::Departing:
			Status = LOCTEXT("DroneDeparting", "Drone en départ"); break;
		default:
			break;
		}
	}
	else if (Orders && Orders->GetShipment(ZoneId, Shipment))
	{
		const auto* Clock = GetWorld()->GetGameState<AGameStateBase>();
		const bool bPickupDue = Clock && Clock->GetServerWorldTimeSeconds() >= Shipment.PickupServerSeconds;
		Status = Shipment.Id.IsValid() ? LOCTEXT("Loading", "Récupération en cours")
			: bPickupDue ? LOCTEXT("WaitingDrone", "Drone attendu") : LOCTEXT("Ready", "Commandes prêtes");
	}

	return FText::Format(LOCTEXT("Summary", "{0}\nEn préparation {1} · Complètes {2}\nSans pot {3} · Avec pot {4} · Places libres {5}"),
		Status, FText::AsNumber(Preparing), FText::AsNumber(Ready), FText::AsNumber(Harvested),
		FText::AsNumber(Potted), FText::AsNumber(GetSlotCount() - Occupied));
}

void ABotanicusDeliveryPickupZone::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (auto* Orders = HasAuthority() ? GetOrderManager() : nullptr)
	{
		Orders->ReconcilePlatform(*this);
		FBotanicusDeliveryShipment Batch;
		const auto* Clock = GetWorld()->GetGameState<AGameStateBase>();
		if (!GetActiveDrone() && DroneClass && Clock && Orders->GetShipment(ZoneId, Batch) &&
			!Batch.Id.IsValid() && Clock->GetServerWorldTimeSeconds() >= Batch.PickupServerSeconds &&
			!Orders->GetPendingPickupActors(ZoneId).IsEmpty())
		{
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			ActiveDrone = GetWorld()->SpawnActor<ABotanicusDeliveryDrone>(DroneClass,
				DroneSpawnPoint->GetComponentLocation(), DroneSpawnPoint->GetComponentRotation(), Params);
			if (IsValid(ActiveDrone) && !ActiveDrone->StartPickup(*this))
				ActiveDrone->Destroy();
			ForceNetUpdate();
		}
	}
	if (GetNetMode() != NM_DedicatedServer)
	{
		const auto Text = GetStatusText();
		if (!ContextPanel->Text.EqualTo(Text))
			ContextPanel->SetText(Text);
	}
}

#undef LOCTEXT_NAMESPACE

