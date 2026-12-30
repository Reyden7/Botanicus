#include "BotanicusCharacter.h"
#include "Components/PrimitiveComponent.h"

#include "Catalog/BotanicusItemCatalogSubsystem.h"
#include "Components/SkeletalMeshComponent.h"
#include "Delivery/BotanicusPlaceableItemActor.h"
#include "Deliveroohrooh/BotanicusDeliveryOrderActors.h"
#include "Engine/GameInstance.h"
#include "Growing/BotanicusWaterReserveActor.h"
#include "Growing/BotanicusWateringCanActor.h"
#include "GameFramework/GameStateBase.h"
#include "Hunting/BotanicusSlingshot.h"
#include "Presentation/BotanicusHeldItemComponent.h"
#include "Presentation/BotanicusTransplantPresentation.h"
#include "QuickBar/BotanicusQuickBarComponent.h"

void ABotanicusCharacter::EndPlay(const EEndPlayReason::Type Reason)
{
	ResetRobotEmoteAudio();
	UpdateHeldItemVisibility(nullptr);
	if (ABotanicusPlaceableItemActor* Item = ObservedQuickBarItem.Get())
		Item->Destroy();
	ObservedQuickBarItem.Reset();
	Super::EndPlay(Reason);
}

void ABotanicusCharacter::RegisterHeldItem(UBotanicusHeldItemComponent* Item, bool bRegister)
{
	if (bRegister)
		HeldItemSources.AddUnique(Item);
	else
		HeldItemSources.Remove(Item);
}

UBotanicusHeldItemComponent* ABotanicusCharacter::GetRobotHeldGrip() const
{
	UBotanicusHeldItemComponent* Active = nullptr;
	if (!GetCarriedParcelForAnimation() && !IsCarryingEquipment())
	{
		for (const TWeakObjectPtr<UBotanicusHeldItemComponent>& Source : HeldItemSources)
		{
			UBotanicusHeldItemComponent* Grip = Source.Get();
			if (Grip && Grip->HasMount() && (Grip->GetSource() == EBotanicusHeldItemSource::QuickBar || !Grip->GetOwner()->IsHidden())
				&& (!Active || Grip->GetSource() > Active->GetSource()))
			{
				Active = Grip;
			}
		}
	}

	return Active;
}

void ABotanicusCharacter::UpdateDeliveryPaperGrip(ABotanicusDeliveryOrderPaper* Paper, bool bReading)
{
	if (bReading)
		ReadingDeliveryPaper = Paper;
	else if (ReadingDeliveryPaper.Get() == Paper)
		ReadingDeliveryPaper.Reset();
}

void ABotanicusCharacter::SetPresentedLakeHose(ABotanicusWaterReserveActor* Reserve, bool bHeld)
{
	if (bHeld)
		PresentedLakeHose = Reserve;
	else if (PresentedLakeHose.Get() == Reserve)
		PresentedLakeHose.Reset();
}

ABotanicusWaterReserveActor* ABotanicusCharacter::GetPresentedLakeHose() const
{
	return PresentedLakeHose.Get();
}

FBotanicusHeldItemPose ABotanicusCharacter::UpdateHeldItemPose(float DeltaSeconds, const FBotanicusRobotToolMotion& Motion,
	bool bSuppressHeldItem)
{
	UBotanicusHeldItemComponent* Active = GetRobotHeldGrip();
	const auto* Hose = GetPresentedLakeHose();
	const bool bSuppressPose = IsUsingOrderComputer() || bSuppressHeldItem;
	const bool bHideItem = bSuppressPose || Hose;
	if (ABotanicusPlaceableItemActor* Item = ObservedQuickBarItem.Get())
		Item->SetActorHiddenInGame(bHideItem || Item->GetHeldItemGrip() != Active);
	AActor* ItemToHide = bHideItem && Active && Active->GetSource() != EBotanicusHeldItemSource::QuickBar
		? Active->GetOwner() : nullptr;
	if (!IsLocallyControlled())
		UpdateHeldItemVisibility(ItemToHide);
	if (Hose && !bSuppressPose && !GetCarriedParcelForAnimation() && !IsCarryingEquipment())
	{
		FBotanicusHeldItemPose Pose;
		Pose.Right = Hose->GetLakeHoseHandGrip(*this);
		Pose.FingerGrip = EBotanicusFingerGrip::Cylinder;
		return Pose;
	}
	if (!bHideItem && !GetCarriedParcelForAnimation() && !IsCarryingEquipment())
	{
		if (const auto* Paper = ReadingDeliveryPaper.Get())
			return Paper->GetReadingGrip();
	}
	if (!Active || bHideItem)
		return {};
	Active->SetToolMotion(Motion);
	return Active->UpdateMount(DeltaSeconds);
}

void ABotanicusCharacter::UpdateHeldItemVisibility(AActor* ItemToHide)
{
	if (HiddenHeldItem.Get() != ItemToHide || (!ItemToHide && !HiddenHeldPrimitives.IsEmpty()))
	{
		for (const FHiddenHeldPrimitive& Hidden : HiddenHeldPrimitives)
		{
			if (auto* Primitive = Hidden.Component.Get())
			{
				Primitive->SetRenderInMainPass(Hidden.bMainPass);
				Primitive->SetRenderInDepthPass(Hidden.bDepthPass);
				Primitive->SetRenderCustomDepth(Hidden.bCustomDepth);
				Primitive->SetCastShadow(Hidden.bCastShadow);
			}
		}
		HiddenHeldPrimitives.Reset();
		HiddenHeldItem = ItemToHide;
		if (ItemToHide)
		{
			TInlineComponentArray<UPrimitiveComponent*> Meshes(ItemToHide);
			for (auto* Primitive : Meshes)
			{
				HiddenHeldPrimitives.Add({Primitive, !!Primitive->bRenderInMainPass, !!Primitive->bRenderInDepthPass,
					!!Primitive->bRenderCustomDepth, !!Primitive->CastShadow});
				// Disabling the colour pass alone still leaves a depth silhouette.
				Primitive->SetRenderInMainPass(false);
				Primitive->SetRenderInDepthPass(false);
				Primitive->SetRenderCustomDepth(false);
				Primitive->SetCastShadow(false);
			}
		}
	}
}

ABotanicusPlaceableItemActor* ABotanicusCharacter::GetObservedQuickBarItem() const
{
	ABotanicusPlaceableItemActor* Item = ObservedQuickBarItem.Get();
	return Item && !Item->IsHidden() ? Item : nullptr;
}

void ABotanicusCharacter::SetObservedTransplant(const FBotanicusObservedTransplant& State)
{
	if (!HasAuthority() || ObservedTransplant == State) return;
	ObservedTransplant = State;
	OnRep_ObservedTransplant();
	ForceNetUpdate();
}

void ABotanicusCharacter::OnRep_ObservedTransplant()
{
	if (const auto* QuickBar = GetQuickBarComponent())
		SetObservedQuickBarItem(QuickBar->GetObservedEquippedItem(), true);
}

void ABotanicusCharacter::SetObservedQuickBarItem(FName ItemKey, bool bRebuild)
{
	const bool bTransplant = !ObservedTransplant.PlantKey.IsNone() && !ObservedTransplant.ItemKey.IsNone();
	if (bTransplant) ItemKey = ObservedTransplant.ItemKey;
	if (ABotanicusPlaceableItemActor* Previous = ObservedQuickBarItem.Get())
	{
		if (!bRebuild && Previous->GetItemKey() == ItemKey && !IsLocallyControlled())
		{
			if (auto* Bucket = Cast<ABotanicusWateringCanActor>(Previous); Bucket && Bucket->IsBucket())
				Bucket->RestoreWaterLevel(GetQuickBarComponent()->GetObservedBucketWaterLevel());
			return;
		}
		ObservedQuickBarItem.Reset();
		Previous->Destroy();
	}
	if (ItemKey.IsNone() || IsLocallyControlled() || GetNetMode() == NM_DedicatedServer)
		return;

	const UGameInstance* Instance = GetGameInstance();
	const auto* Catalog = Instance ? Instance->GetSubsystem<UBotanicusItemCatalogSubsystem>() : nullptr;
	const FBotanicusItemDefinition* Definition = Catalog ? Catalog->FindItem(ItemKey) : nullptr;
	if (!Definition || Definition->WeightClass != EBotanicusItemWeightClass::Hotbar)
		return;
	UClass* Class = Definition->WorldActorClass.LoadSynchronous();
	if (!Class || !Class->IsChildOf(ABotanicusPlaceableItemActor::StaticClass()))
		Class = ABotanicusPlaceableItemActor::StaticClass();

	const auto* Defaults = Class->GetDefaultObject<ABotanicusPlaceableItemActor>();
	const auto& Settings = Definition->HeldItemSettings;
	if (!bTransplant && (Defaults->UsesDedicatedHeldPresentation() ||
		Defaults->GetHeldItemGrip()->ResolveSettings(Settings).Profile == EBotanicusHeldItemProfile::None))
		return;

	FActorSpawnParameters Params;
	Params.Owner = this;
	Params.CustomPreSpawnInitialization = [](AActor* Actor)
	{
		Actor->Tags.AddUnique(TEXT("BotanicusEquippedPreview"));
		Actor->Tags.AddUnique(TEXT("BotanicusObservedHeldItem"));
		Actor->SetReplicates(false);
		Actor->SetActorEnableCollision(false);
	};
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	auto* Item = GetWorld()->SpawnActor<ABotanicusPlaceableItemActor>(Class, GetActorTransform(), Params);
	if (!Item)
		return;
	ObservedQuickBarItem = Item;
	Item->InitializePlacedItem(ItemKey);
	if (auto* Bucket = Cast<ABotanicusWateringCanActor>(Item); Bucket && Bucket->IsBucket())
		Bucket->RestoreWaterLevel(GetQuickBarComponent()->GetObservedBucketWaterLevel());
	Item->ConfigureAsEquippedQuickBarPreview();
	Item->SetActorTickEnabled(false);
	if (!bTransplant || !BotanicusTransplantPresentation::Configure(*Item, *this, ObservedTransplant.PlantKey,
		ObservedTransplant.Growth, ObservedTransplant.VisualSize))
	{
		Item->AttachToComponent(GetMesh(), FAttachmentTransformRules::KeepWorldTransform);
		Item->EquipForRobot(this, EBotanicusHeldItemSource::QuickBar, Settings);
	}
	UpdateHeldItemPose(0.f);
}


void ABotanicusCharacter::UpdateObservedSlingshot(float DeltaSeconds)
{
	if (auto* Tool = Cast<ABotanicusSlingshot>(ObservedQuickBarItem.Get()))
	{
		const auto* GameState = GetWorld()->GetGameState();
		const double Now = GameState ? GameState->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
		const float Charge = SlingshotChargeAt >= 0. ? Tool->GetChargeFraction(Now - SlingshotChargeAt) : 0.f;
		const bool bReleased = ObservedSlingshotRelease != SlingshotRelease;
		Tool->UpdateBand(Charge, DeltaSeconds, bReleased);
		Tool->UpdateStretchSound(SlingshotChargeAt, Now);
	}
	ObservedSlingshotRelease = SlingshotRelease;
}

void ABotanicusCharacter::SetSlingshotCharge(double StartedAt)
{
	check(HasAuthority());
	SlingshotChargeAt = StartedAt;
	ForceNetUpdate();
}

void ABotanicusCharacter::NotifySlingshotRelease(float Power, const FVector& Origin)
{
	check(HasAuthority());
	++SlingshotRelease;
	ForceNetUpdate();
	MulticastSlingshotReleaseAudio(Power, Origin);
}

void ABotanicusCharacter::MulticastSlingshotReleaseAudio_Implementation(float Power, FVector_NetQuantize Origin)
{
	if (IsLocallyControlled() || GetNetMode() == NM_DedicatedServer)
		return;

	auto* Tool = Cast<ABotanicusSlingshot>(ObservedQuickBarItem.Get());
	if (Tool)
		Tool->StopStretchSound(true);
	const auto* Profile = Tool ? Tool : ABotanicusSlingshot::ResolveItemClass()->GetDefaultObject<ABotanicusSlingshot>();
	Profile->PlayReleaseSounds(*GetWorld(), Tool ? Tool->GetSoundLocation() : FVector(Origin), Power);
}
