#include "Deliveroohrooh/BotanicusDeliveryOrderActors.h"

#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Deliveroohrooh/BotanicusDeliveryOrderManager.h"
#include "Engine/StaticMesh.h"
#include "UI/BotanicusDeliveryOrderPaperWidget.h"
#include "UObject/ConstructorHelpers.h"

const FName ABotanicusDeliveryOrderBoard::MainShopBoardId(TEXT("MainShop"));

ABotanicusDeliveryOrderBoard::ABotanicusDeliveryOrderBoard()
{
	bUseBlueprintAppearance = true;
	bInteractionEnabled = false;
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = .25f;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	Mesh->SetStaticMesh(Cube.Object);
	Mesh->SetRelativeScale3D(FVector(.08, 1.6, .96));
	Mesh->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);

	DisplaySurface = CreateDefaultSubobject<UBoxComponent>(TEXT("DisplaySurface"));
	DisplaySurface->SetupAttachment(SceneRoot);
	DisplaySurface->SetRelativeLocation(FVector(-4.2, 0., 0.));
	DisplaySurface->SetBoxExtent(FVector(.7, 81., 49.));
	DisplaySurface->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	DisplaySurface->SetCollisionResponseToAllChannels(ECR_Ignore);
	DisplaySurface->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);

	PlayerVolume = CreateDefaultSubobject<UBoxComponent>(TEXT("PlayerVolume"));
	PlayerVolume->SetupAttachment(SceneRoot);
	PlayerVolume->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	PaperAnchors = CreateDefaultSubobject<USceneComponent>(TEXT("PaperAnchors"));
	PaperAnchors->SetupAttachment(SceneRoot);

	SlotMarkers = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("SlotMarkers"));
	SlotMarkers->SetupAttachment(PaperAnchors);
	SlotMarkers->SetStaticMesh(Cube.Object);
	SlotMarkers->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SlotMarkers->SetCastShadow(false);
	PreviewMesh = Cube.Object;
	DetailsWidgetClass = UBotanicusDeliveryOrderPaperWidget::StaticClass();
}

void ABotanicusDeliveryOrderBoard::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	const float Reach = FMath::Max(PlacementDistance, ConsultationDistance);
	PlayerVolume->SetRelativeLocation(FVector(-Reach * .5, 0., 0.));
	PlayerVolume->SetBoxExtent(FVector(Reach * .5 + 2., Reach + 120., Reach + 120.));
	RefreshMarkers(GetWorld() && GetWorld()->IsGameWorld() ? GetSlotCount() : Columns * 2);
}

void ABotanicusDeliveryOrderBoard::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const int32 Count = GetSlotCount();
	if (Count != RenderedSlots)
		RefreshMarkers(Count);
}

ABotanicusDeliveryOrderManager* ABotanicusDeliveryOrderBoard::GetOrderManager() const
{
	if (!OrderManager.IsValid())
		OrderManager = ABotanicusDeliveryOrderManager::Find(GetWorld());
	return OrderManager.Get();
}

int32 ABotanicusDeliveryOrderBoard::GetSlotCount() const
{
	const auto* Orders = GetOrderManager();
	return Orders ? Orders->GetCapacity() : 0;
}

FTransform ABotanicusDeliveryOrderBoard::GetLocalSlotTransform(int32 Slot) const
{
	const int32 Width = FMath::Max(1, Columns);
	const FVector Offset(0., (Slot % Width) * FMath::Max(1., Spacing.X), -(Slot / Width) * FMath::Max(1., Spacing.Y));
	return FTransform(PaperRotation, SlotOrigin + Offset, PaperScale);
}

FTransform ABotanicusDeliveryOrderBoard::GetSlotTransform(int32 Slot) const
{
	return GetLocalSlotTransform(Slot) * PaperAnchors->GetComponentTransform();
}

int32 ABotanicusDeliveryOrderBoard::ResolveSlot(FVector HitLocation) const
{
	const FVector Local = PaperAnchors->GetComponentTransform().InverseTransformPosition(HitLocation) - SlotOrigin;
	const double Horizontal = FMath::Max(1., Spacing.X);
	const double Vertical = FMath::Max(1., Spacing.Y);
	const int32 Width = FMath::Max(1, Columns);
	const int32 Col = FMath::RoundToInt(Local.Y / Horizontal);
	const int32 Row = FMath::RoundToInt(-Local.Z / Vertical);
	if (Col < 0 || Col >= Width || Row < 0 || FMath::Abs(Local.Y - Col * Horizontal) > SlotSize.X * .5 ||
		FMath::Abs(Local.Z + Row * Vertical) > SlotSize.Y * .5)
		return INDEX_NONE;

	const int32 Slot = Row * Width + Col;
	return Slot < GetSlotCount() ? Slot : INDEX_NONE;
}

bool ABotanicusDeliveryOrderBoard::CanReach(FVector Eye, FVector Hit, bool bPlacement) const
{
	const FVector Local = PlayerVolume->GetComponentTransform().InverseTransformPosition(Eye);
	const FVector Extent = PlayerVolume->GetUnscaledBoxExtent();
	return FMath::Abs(Local.X) <= Extent.X && FMath::Abs(Local.Y) <= Extent.Y && FMath::Abs(Local.Z) <= Extent.Z &&
		FVector::DistSquared(Eye, Hit) <= FMath::Square(bPlacement ? PlacementDistance : ConsultationDistance) &&
		DisplaySurface->GetComponentTransform().InverseTransformPosition(Eye).X < 0.;
}

bool ABotanicusDeliveryOrderBoard::GetDisplayedOrder(int32 Slot, FBotanicusDeliveryOrder& Order) const
{
	const auto* Manager = GetOrderManager();
	return Manager && Manager->GetBoardOrder(BoardId, Slot, Order);
}

FVector ABotanicusDeliveryOrderBoard::GetDetailLocation(int32 Slot) const
{
	return PaperAnchors->GetComponentTransform().TransformPosition(GetLocalSlotTransform(Slot).GetLocation() + DetailOffset);
}

void ABotanicusDeliveryOrderBoard::RefreshMarkers(int32 Count)
{
	RenderedSlots = Count;
	SlotMarkers->ClearInstances();
	FVector RequiredExtent = DisplaySurface->GetUnscaledBoxExtent();
	for (int32 Slot = 0; Slot < Count; ++Slot)
	{
		const auto Transform = GetLocalSlotTransform(Slot);
		const FVector Position = Transform.GetLocation();
		RequiredExtent.Y = FMath::Max(RequiredExtent.Y, FMath::Abs(Position.Y) + SlotSize.X * .5);
		RequiredExtent.Z = FMath::Max(RequiredExtent.Z, FMath::Abs(Position.Z) + SlotSize.Y * .5);
		if (GetNetMode() != NM_DedicatedServer)
			SlotMarkers->AddInstance(FTransform(FRotator::ZeroRotator, Position + FVector(1.7, 0., 0.),
				FVector(.004, SlotSize.X / 100., SlotSize.Y / 100.)));
	}
	DisplaySurface->SetBoxExtent(RequiredExtent);
}

