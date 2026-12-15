// Copyright Epic Games, Inc. All Rights Reserved.

#include "Delivery/BotanicusPlaceableItemActor.h"
#include "Presentation/BotanicusHeldItemComponent.h"
#include "Visuals/BotanicusJuiceWorldSubsystem.h"

#include "Catalog/BotanicusItemCatalogSubsystem.h"
#include "Components/MeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/StaticMesh.h"
#include "Growing/BotanicusPlantSubsystem.h"
#include "ItemDataAsset.h"
#include "ItemDataSubsystem.h"
#include "Materials/MaterialInterface.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
void GatherPreviewMeshComponents(
	AActor* RootActor,
	TArray<UMeshComponent*>& OutMeshComponents,
	TSet<const AActor*>& VisitedActors)
{
	if (!IsValid(RootActor) || VisitedActors.Contains(RootActor))
	{
		return;
	}
	VisitedActors.Add(RootActor);

	TInlineComponentArray<UMeshComponent*> DirectMeshComponents(RootActor);
	for (UMeshComponent* MeshComponent : DirectMeshComponents)
	{
		OutMeshComponents.AddUnique(MeshComponent);
	}

	TArray<AActor*> AttachedActors;
	RootActor->GetAttachedActors(AttachedActors);
	for (AActor* AttachedActor : AttachedActors)
	{
		GatherPreviewMeshComponents(
			AttachedActor,
			OutMeshComponents,
			VisitedActors);
	}
}

void GatherPreviewMeshComponents(
	AActor* RootActor,
	TArray<UMeshComponent*>& OutMeshComponents)
{
	TSet<const AActor*> VisitedActors;
	GatherPreviewMeshComponents(
		RootActor,
		OutMeshComponents,
		VisitedActors);
}
}

ABotanicusPlaceableItemActor::ABotanicusPlaceableItemActor()
{
	HeldItemGrip = CreateDefaultSubobject<UBotanicusHeldItemComponent>(TEXT("HeldItemGrip"));
	RightHandGrip = CreateDefaultSubobject<USceneComponent>(TEXT("RightHandGrip"));
	RightHandGrip->SetupAttachment(Mesh);
	LeftHandGrip = CreateDefaultSubobject<USceneComponent>(TEXT("LeftHandGrip"));
	LeftHandGrip->SetupAttachment(Mesh);

	bAlwaysRelevant = true;
	SetReplicateMovement(true);
	PrimaryActorTick.bCanEverTick = true;
	// Derived placeable actors use Tick for continuous gameplay actions
	// (watering, filling soil, shelf feedback, checkout state, etc.).
	// Keep it enabled even when this base class is not currently simulating
	// a thrown item.
	PrimaryActorTick.bStartWithTickEnabled = true;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeFinder(
		TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (CubeFinder.Succeeded())
	{
		Mesh->SetStaticMesh(CubeFinder.Object);
	}
	Mesh->SetRelativeScale3D(FVector(0.4f));

	static ConstructorHelpers::FObjectFinder<UMaterialInterface>
		ValidPlacementMaterialFinder(
			TEXT("/Game/Botanicus/Materials/Silhouette/M_Silhouette_Hologram_Blue.M_Silhouette_Hologram_Blue"));
	if (ValidPlacementMaterialFinder.Succeeded())
	{
		ValidPlacementMaterial = ValidPlacementMaterialFinder.Object;
	}

	static ConstructorHelpers::FObjectFinder<UMaterialInterface>
		InvalidPlacementMaterialFinder(
			TEXT("/Game/EasyBuildingSystem/Materials/Instances/Dummy/MI_CanNot_Build.MI_CanNot_Build"));
	if (InvalidPlacementMaterialFinder.Succeeded())
	{
		InvalidPlacementMaterial = InvalidPlacementMaterialFinder.Object;
	}

	InteractionAction = FText::GetEmpty();
	InteractionName = FText::GetEmpty();
}

void ABotanicusPlaceableItemActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (!HasAuthority() || !Mesh || !Mesh->IsSimulatingPhysics())
	{
		return;
	}

	ThrowElapsedTime += DeltaSeconds;
	const bool bHasSettled =
		ThrowElapsedTime >= 0.35f &&
		(Mesh->IsAnyRigidBodyAwake() == false ||
		 Mesh->GetPhysicsLinearVelocity().SizeSquared() <
			 FMath::Square(8.0f));
	if (!bHasSettled && ThrowElapsedTime < 12.0f)
	{
		return;
	}

	const FTransform SettledMeshTransform =
		Mesh->GetComponentTransform();
	Mesh->SetSimulatePhysics(false);
	SetActorLocationAndRotation(
		SettledMeshTransform.GetLocation(),
		SettledMeshTransform.GetRotation(),
		false,
		nullptr,
		ETeleportType::TeleportPhysics);
	Mesh->AttachToComponent(
		SceneRoot,
		FAttachmentTransformRules::SnapToTargetNotIncludingScale);
	Mesh->SetRelativeLocationAndRotation(
		FVector::ZeroVector,
		FRotator::ZeroRotator);
	ForceNetUpdate();
}

void ABotanicusPlaceableItemActor::GetLifetimeReplicatedProps(
	TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ABotanicusPlaceableItemActor, ItemKey);
	DOREPLIFETIME(ABotanicusPlaceableItemActor, DeliveryPlatform);
	DOREPLIFETIME(ABotanicusPlaceableItemActor, DeliverySlot);
	DOREPLIFETIME(ABotanicusPlaceableItemActor, DeliveryObjectId);
	DOREPLIFETIME(ABotanicusPlaceableItemActor, DeliveryCargo);
	DOREPLIFETIME(ABotanicusPlaceableItemActor, Quantity);
}

bool ABotanicusPlaceableItemActor::CanInteract_Implementation(
	AActor* Interactor) const
{
	return false;
}

void ABotanicusPlaceableItemActor::InitializePlacedItem(
	FName InItemKey,
	int32 InQuantity)
{
	if (!InItemKey.IsNone())
	{
		ItemKey = InItemKey;
	}
	Quantity = FMath::Max(1, InQuantity);
	ApplyItemDefinition();
	ForceNetUpdate();
}

void ABotanicusPlaceableItemActor::ConfigureAsLocalPreview(
	bool bIsValid)
{
	SetReplicates(false);
	SetActorEnableCollision(false);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	const bool bIsPlacementSilhouette =
		ActorHasTag(TEXT("BotanicusPlacementPreview"));
    auto* Juice=GetWorld() ? GetWorld()->GetSubsystem<UBotanicusJuiceWorldSubsystem>() : nullptr;
    if(Juice && bIsPlacementSilhouette && !ActorHasTag(TEXT("BotanicusEquippedPreview")) && !ActorHasTag(TEXT("BotanicusJuiceRemotePreview")) && Juice->SetPlacementHologram(this,bIsValid))
    {
        TArray<UMeshComponent*> Meshes;GatherPreviewMeshComponents(this,Meshes);
        for(auto* Part:Meshes) if(Part) {Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);Part->SetRenderCustomDepth(false);}
        return;
    }
    if(Juice) Juice->ClearPlacementHologram(this);
    UMaterialInterface* PreviewMaterial = bIsPlacementSilhouette
		? (bIsValid ? ValidPlacementMaterial : InvalidPlacementMaterial)
		: nullptr;
	if (PreviewMaterial)
	{
		ApplyPlacementMaterial(PreviewMaterial);
	}
	else
	{
		RestorePlacementMaterials();
	}
	TArray<UMeshComponent*> MeshComponents;
	GatherPreviewMeshComponents(this, MeshComponents);
	for (UMeshComponent* MeshComponent : MeshComponents)
	{
		if (MeshComponent)
		{
			MeshComponent->SetCollisionEnabled(
				ECollisionEnabled::NoCollision);
			MeshComponent->SetOverlayMaterial(nullptr);
			MeshComponent->SetRenderCustomDepth(bIsPlacementSilhouette);
			MeshComponent->SetCustomDepthStencilValue(bIsValid ? 1 : 2);
		}
	}
}

void ABotanicusPlaceableItemActor::EquipForRobot(ABotanicusCharacter* Carrier, EBotanicusHeldItemSource Source,
	const FBotanicusHeldItemSettings& Catalogue)
{
	UPrimitiveComponent* Geometry = UsesSkeletalMeshAppearance() && SkeletalMeshVisual->GetSkeletalMeshAsset()
		? static_cast<UPrimitiveComponent*>(SkeletalMeshVisual) : Mesh.Get();
	HeldItemGrip->Bind(Carrier, *SceneRoot, *Geometry, LeftHandGrip, RightHandGrip, Source,
		HeldItemGrip->ResolveSettings(Catalogue));
}

void ABotanicusPlaceableItemActor::ConfigureAsEquippedQuickBarPreview()
{
	ConfigureAsLocalPreview(true);
	ConfigureAsLocalInspection();

	const UGameInstance* GameInstance = GetGameInstance();
	const auto* Plants = GameInstance ? GameInstance->GetSubsystem<UBotanicusPlantSubsystem>() : nullptr;
	if (Plants && Plants->FindPlantByHarvestItem(ItemKey))
	{
		// The full-size plant mesh is reduced to hand scale in both player views.
		SetActorScale3D(GetActorScale3D() * 0.25f);
	}
}

void ABotanicusPlaceableItemActor::ConfigureAsLocalInspection()
{
	Tags.AddUnique(TEXT("BotanicusInspectionPreview"));
    if(GetWorld()) if(auto* Juice=GetWorld()->GetSubsystem<UBotanicusJuiceWorldSubsystem>()) Juice->ClearPlacementHologram(this);
	SetReplicates(false);
	SetActorEnableCollision(false);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	RestorePlacementMaterials();
	TArray<UMeshComponent*> MeshComponents;
	GatherPreviewMeshComponents(this, MeshComponents);
	for (UMeshComponent* MeshComponent : MeshComponents)
	{
		if (MeshComponent)
		{
			MeshComponent->SetOverlayMaterial(nullptr);
			MeshComponent->SetRenderCustomDepth(false);
		}
	}
}

void ABotanicusPlaceableItemActor::ApplyPlacementMaterial(
	UMaterialInterface* Material)
{
	if (!Material)
	{
		return;
	}

	if (PreviewMaterialMeshes.IsEmpty())
	{
		TArray<UMeshComponent*> MeshComponents;
		GatherPreviewMeshComponents(this, MeshComponents);
		for (UMeshComponent* MeshComponent : MeshComponents)
		{
			if (!MeshComponent)
			{
				continue;
			}
			const int32 MaterialCount = MeshComponent->GetNumMaterials();
			PreviewMaterialMeshes.Add(MeshComponent);
			PreviewMaterialCounts.Add(MaterialCount);
			for (int32 Index = 0; Index < MaterialCount; ++Index)
			{
				PreviewOriginalMaterials.Add(MeshComponent->GetMaterial(Index));
			}
		}
	}

	for (int32 MeshIndex = 0; MeshIndex < PreviewMaterialMeshes.Num(); ++MeshIndex)
	{
		UMeshComponent* MeshComponent = PreviewMaterialMeshes[MeshIndex];
		if (!MeshComponent)
		{
			continue;
		}
		for (int32 Index = 0; Index < PreviewMaterialCounts[MeshIndex]; ++Index)
		{
			MeshComponent->SetMaterial(Index, Material);
		}
		MeshComponent->SetOverlayMaterial(nullptr);
	}
}

void ABotanicusPlaceableItemActor::RestorePlacementMaterials()
{
	int32 MaterialOffset = 0;
	for (int32 MeshIndex = 0; MeshIndex < PreviewMaterialMeshes.Num(); ++MeshIndex)
	{
		UMeshComponent* MeshComponent = PreviewMaterialMeshes[MeshIndex];
		const int32 MaterialCount = PreviewMaterialCounts.IsValidIndex(MeshIndex)
			? PreviewMaterialCounts[MeshIndex]
			: 0;
		if (MeshComponent)
		{
			for (int32 Index = 0; Index < MaterialCount; ++Index)
			{
				if (PreviewOriginalMaterials.IsValidIndex(MaterialOffset + Index))
				{
					MeshComponent->SetMaterial(
						Index,
						PreviewOriginalMaterials[MaterialOffset + Index]);
				}
			}
			MeshComponent->SetOverlayMaterial(nullptr);
		}
		MaterialOffset += MaterialCount;
	}
	PreviewMaterialMeshes.Reset();
	PreviewOriginalMaterials.Reset();
	PreviewMaterialCounts.Reset();
}

void ABotanicusPlaceableItemActor::LaunchItem(
	const FVector& InitialVelocity)
{
	if (!HasAuthority() || !Mesh ||
		InitialVelocity.IsNearlyZero())
	{
		return;
	}

	SetNetDormancy(DORM_Awake);
	FlushNetDormancy();
	Mesh->SetIsReplicated(true);
	Mesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Mesh->SetCollisionProfileName(TEXT("PhysicsActor"));
	Mesh->SetSimulatePhysics(true);
	Mesh->WakeAllRigidBodies();
	Mesh->SetPhysicsLinearVelocity(InitialVelocity);
	Mesh->SetPhysicsAngularVelocityInDegrees(
		FVector(0.0f, 180.0f, 120.0f));
	ThrowElapsedTime = 0.0f;
	ForceNetUpdate();
}

FVector ABotanicusPlaceableItemActor::GetPlacementBoxExtent() const
{
	if (!Mesh || !Mesh->GetStaticMesh())
	{
		return FVector(20.0f);
	}

	return Mesh->GetStaticMesh()->GetBounds().BoxExtent *
		Mesh->GetComponentScale().GetAbs();
}

float ABotanicusPlaceableItemActor::
	GetPlacementPivotToBottomOffset() const
{
	if (!Mesh || !Mesh->GetStaticMesh())
	{
		return GetPlacementBoxExtent().Z;
	}

	const FBoxSphereBounds WorldBounds = Mesh->CalcBounds(
		Mesh->GetComponentTransform());
	const float MeshBottom =
		WorldBounds.Origin.Z - WorldBounds.BoxExtent.Z;
	// Keep this value signed. A Blueprint may intentionally move its visual
	// mesh above or below the actor pivot; clamping negative values discarded
	// that designer-authored offset and made the object float after moving it.
	return GetActorLocation().Z - MeshBottom;
}

void ABotanicusPlaceableItemActor::SetDeliveryLocation(FName Zone, int32 Slot, FGuid Id)
{
	if (!HasAuthority())
		return;
	DeliveryPlatform = Zone;
	DeliverySlot = Slot;
	DeliveryObjectId = Id;
	ForceNetUpdate();
}

void ABotanicusPlaceableItemActor::BeginDeliveryCargo()
{
	if (!HasAuthority() || IsDeliveryCargo())
		return;
	DeliveryCargo.Origin = GetActorTransform();
	DeliveryCargo.bInFlight = true;
	SetActorEnableCollision(false);
	SetReplicateMovement(false);
	ForceNetUpdate();
}

void ABotanicusPlaceableItemActor::RestoreDeliveryCargo()
{
	if (!HasAuthority() || !IsDeliveryCargo())
		return;
	const auto Previous = DeliveryCargo;
	DeliveryCargo = {};
	SetActorHiddenInGame(false);
	OnRep_DeliveryCargo(Previous);
	SetReplicateMovement(true);
	ForceNetUpdate();
}

FTransform ABotanicusPlaceableItemActor::GetDeliverySaveTransform() const
{
	return IsDeliveryCargo() ? DeliveryCargo.Origin : GetActorTransform();
}

void ABotanicusPlaceableItemActor::OnRep_DeliveryCargo(const FBotanicusDeliveryCargoState& Previous)
{
	// An abort returns to the last replicated position, which may not produce a movement delta.
	if (Previous.bInFlight && !IsDeliveryCargo())
		SetActorTransform(Previous.Origin, false, nullptr, ETeleportType::TeleportPhysics);
	SetActorEnableCollision(!IsDeliveryCargo());
}

void ABotanicusPlaceableItemActor::OnRep_ItemKey()
{
	ApplyItemDefinition();
}

void ABotanicusPlaceableItemActor::ApplyItemDefinition()
{
	if (UsesBlueprintAppearance())
	{
		return;
	}

	const UGameInstance* GameInstance = GetGameInstance();
	const auto* Catalog = GameInstance ? GameInstance->GetSubsystem<UBotanicusItemCatalogSubsystem>() : nullptr;
	const auto* Definition = Catalog ? Catalog->FindItem(ItemKey) : nullptr;

	// An explicit material goes with the catalogue mesh and its slot layout.
	UStaticMesh* ResolvedMesh = Definition && !Definition->WorldMaterialOverride.IsNull()
		? Definition->WorldMesh.LoadSynchronous() : nullptr;
	UMaterialInterface* Material = ResolvedMesh ? Definition->WorldMaterialOverride.LoadSynchronous() : nullptr;
	bool bUsesItemDataMesh = false;

	if (!ResolvedMesh && !ItemKey.IsNone())
	{
		const UItemDataAsset* ItemData =
			UItemDataSubsystem::Get(this).GetItemDataAsset(ItemKey);
		if (ItemData)
		{
			ResolvedMesh =
				ItemData->GetItemStaticMesh().LoadSynchronous();
			bUsesItemDataMesh = IsValid(ResolvedMesh);
		}
	}

	if (!ResolvedMesh && Definition)
	{
		ResolvedMesh = Definition->WorldMesh.LoadSynchronous();
	}

	if (ResolvedMesh)
	{
		Mesh->SetStaticMesh(ResolvedMesh);
	}

	if (Material || bAppliedCatalogueAppearance)
	{
		Mesh->SetMaterial(0, Material);
		Mesh->SetRelativeLocation(Material ? Definition->WorldMeshOffset : FVector::ZeroVector);
		bAppliedCatalogueAppearance = Material != nullptr;
	}

	// Imported ItemData meshes are already authored at their in-game size.
	// Catalogue meshes use the scale from their own definition.
	Mesh->SetRelativeScale3D(
		bUsesItemDataMesh || !Definition
			? FVector::OneVector
			: Definition->WorldScale);
}
