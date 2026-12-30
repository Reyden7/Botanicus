#include "Growing/BotanicusPlantPotActor.h"
#include "Growing/BotanicusCarnivoreMobile.h"
#include "BotanicusPlayerController.h"
#include "Components/StaticMeshComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/BoxComponent.h"
#include "Growing/BotanicusCarnivoreBlockout.h"
#include "QuickBar/BotanicusQuickBarComponent.h"
#include "GameFramework/PlayerController.h"
#include "BotanicusCharacter.h"
#include "Growing/BotanicusCarnivorePrototype.h"
#include "Visuals/BotanicusJuiceWorldSubsystem.h"

#include "BotanicusGameState.h"
#include "Engine/World.h"

namespace
{
	double GameMinutes(const AActor& Actor)
	{
		const auto* Clock = Actor.GetWorld() ? Actor.GetWorld()->GetGameState<ABotanicusGameState>() : nullptr;
		return Clock ? Clock->GetElapsedGameMinutes() : 0.;
	}

	bool IsCalm(EBotanicusCarnivoreBehavior Behavior)
	{
		return Behavior == EBotanicusCarnivoreBehavior::Calm || Behavior == EBotanicusCarnivoreBehavior::Satisfied;
	}
}

FBotanicusCarnivoreState ABotanicusPlantPotActor::GetCarnivoreState(int32 Slot) const
{
	return Slot == 0 ? CarnivoreState : FBotanicusCarnivoreState();
}

float ABotanicusPlantPotActor::GetSatietyRatio(int32 Slot) const
{
	const auto* Definition = Slot == 0 && !bElementalDead && CarnivoreState.IsSet() ? GetPlantDefinition() : nullptr;
	return Definition && Definition->bIsCarnivorous ? CarnivoreState.GetRatio(Definition->Carnivorous) : -1.f;
}

bool ABotanicusPlantPotActor::TryFeedPlant(FName FoodItemId, float Amount, int32 Slot)
{
	float AppliedRatio = 0.f;
	return ApplyCarnivoreFood(FoodItemId, Amount, Slot, nullptr, AppliedRatio);
}

const FBotanicusPlantDefinition* ABotanicusPlantPotActor::GetCarnivoreDefinition(int32 Slot) const
{
	return Slot == 0 ? GetPlantDefinition() : nullptr;
}

bool ABotanicusPlantPotActor::ApplyCarnivoreFood(FName FoodItemId, float Amount, int32 Slot,
	UBotanicusQuickBarComponent* Inventory, float& AppliedRatio, bool bMobile)
{
	if (!HasAuthority() || GetNetMode() == NM_Client || Slot != 0 || bMobile != CarnivoreState.bOutside ||
		!HasSoil() || bElementalDead ||
		!FeedCarnivore(CarnivoreState, GetPlantDefinition(), GrowthProgress, Slot, FoodItemId, Amount, Inventory, AppliedRatio))
		return false;
	RefreshVisuals();
	ForceNetUpdate();
	return true;
}

void ABotanicusPlantPotActor::RestoreCarnivore(FBotanicusCarnivoreState& State, const FBotanicusPlantDefinition* Definition, float Growth)
{
	if (Definition && Definition->bIsCarnivorous)
		State.ResumeTransport(Definition->Carnivorous, Growth, GetWorld());
	else
		State = {};
}

bool ABotanicusPlantPotActor::AdvanceCarnivore(FBotanicusCarnivoreState& State, const FBotanicusPlantDefinition& Definition, float Growth, int32 Slot)
{
	if (!Definition.bIsCarnivorous)
		return false;

	const FBotanicusCarnivoreState Previous = State;
	const bool bChanged = State.Advance(Definition.Carnivorous, Growth, GameMinutes(*this));
	if (bChanged)
		NotifyCarnivoreChange(Slot, Previous, State);
	return TryMaintainCarnivoreMobile(State, Definition, Slot) || bChanged;
}

bool ABotanicusPlantPotActor::FeedCarnivore(FBotanicusCarnivoreState& State, const FBotanicusPlantDefinition* Definition,
	float Growth, int32 Slot, FName FoodItemId, float Amount, UBotanicusQuickBarComponent* Inventory, float& AppliedRatio)
{
	if (!Definition || !Definition->bIsCarnivorous || FoodItemId.IsNone() || !FMath::IsFinite(Amount) ||
		Amount <= 0.f || !Definition->Carnivorous.AcceptedFoods.Contains(FoodItemId))
		return false;

	const auto& Settings = Definition->Carnivorous;
	const auto Previous = State;
	const bool bClockChanged = State.Advance(Settings, Growth, GameMinutes(*this), true);
	const auto BeforeFood = State;
	bool bFed = State.TryFeed(Settings, FoodItemId, Amount, !Definition->MobileCarnivore.IsNull());
	// The server changes plant state and stock here on the game thread. Publish
	// events only after the inventory confirms the debit, so consecutive RPCs
	// see the new capacity and cannot both use the same remaining item.
	if (bFed && Inventory)
	{
		const auto Selected = Inventory->GetSelectedSlot();
		if (Selected.ItemKey != FoodItemId || Selected.IsEmpty() || !Inventory->ConsumeSelectedItem(1))
		{
			State = BeforeFood;
			bFed = false;
		}
	}
	AppliedRatio = bFed ? State.GetRatio(Settings) - BeforeFood.GetRatio(Settings) : 0.f;
	if (bFed && !State.bOutside)
	{
		const auto* VisualClass = Definition->CarnivoreVisual.LoadSynchronous();
		const auto* Profile = VisualClass ? VisualClass->GetDefaultObject<ABotanicusCarnivoreBlockout>() : nullptr;
		State.MealEndTime = FMath::Max(GetWorld()->GetTimeSeconds(), State.MealEndTime) + (Profile ? Profile->GetMealDuration() : 0.f);
	}
	if (bClockChanged || bFed)
		NotifyCarnivoreChange(Slot, Previous, State);
	return bFed;
}

namespace
{
	const UBotanicusQuickBarComponent* InventoryFor(const AActor* Actor)
	{
		const auto* Character = Cast<ABotanicusCharacter>(Actor);
		return Character ? Character->GetQuickBarComponent() : nullptr;
	}
}

bool ABotanicusPlantPotActor::CanHarvestCarnivore(int32 Slot) const
{
	const auto* Definition = GetCarnivoreDefinition(Slot);
	return !Definition || !Definition->bIsCarnivorous ||
		GetCarnivoreState(Slot).CanHarvest(Definition->Carnivorous, GetMobileCarnivoreGrowth(Slot), GetWorld()->GetTimeSeconds());
}

FText ABotanicusPlantPotActor::GetAimedCarnivoreHarvestBlockReason(AActor* Interactor) const
{
	return GetCarnivoreHarvestBlockReason(ResolveCarnivoreFeedingSlot(Interactor));
}

FText ABotanicusPlantPotActor::GetCarnivoreHarvestBlockReason(int32 Slot) const
{
	const auto* Definition = GetCarnivoreDefinition(Slot);
	if (!Definition || !Definition->bIsCarnivorous)
		return FText::GetEmpty();

	const auto State = GetCarnivoreState(Slot);
	if (State.bOutside)
		return NSLOCTEXT("Carnivore", "HarvestRooted", "Attendez que la plante regagne son contenant.");
	if (GetMobileCarnivoreGrowth(Slot) < 1.f)
		return NSLOCTEXT("Carnivore", "HarvestMature", "Attendez que la plante atteigne 100 % de croissance.");
	if (Definition->HarvestItemKey.IsNone())
		return NSLOCTEXT("Carnivore", "HarvestItemMissing", "Produit de récolte indisponible.");
	if (GetWorld()->GetTimeSeconds() < State.MealEndTime)
		return NSLOCTEXT("Carnivore", "HarvestMeal", "Attendez que la plante termine son repas.");
	if (!CanHarvestCarnivore(Slot))
		return NSLOCTEXT("Carnivore", "FeedBeforeHarvest", "Nourrissez la plante avant de la récolter.");
	return FText::GetEmpty();
}

bool ABotanicusPlantPotActor::AddHarvestToInventory(UBotanicusQuickBarComponent& QuickBar, const FBotanicusPlantDefinition& Definition,
	FName ProductKey, int32 Slot, int32& AddedSlot)
{
	if (!Definition.bIsCarnivorous)
		return QuickBar.AddItem(ProductKey, FMath::Max(1, Definition.HarvestQuantity), AddedSlot);

	const auto State = GetCarnivoreState(Slot);
	if (!State.PlantId.IsValid() || !CanHarvestCarnivore(Slot))
		return false;
	FBotanicusCarriedItemState Carried;
	Carried.PlantKey = Definition.PlantKey;
	Carried.GrowthProgress = GetMobileCarnivoreGrowth(Slot);
	Carried.SaleCarnivore = State.ForTransport(FBotanicusCarnivoreState::ReadTransportMinute(GetWorld()));
	return QuickBar.AddUniqueItem(ProductKey, Carried, AddedSlot, State.PlantId);
}

bool ABotanicusPlantPotActor::IsFeedingItemSelected(const AActor* Interactor) const
{
	const auto* Inventory = InventoryFor(Interactor);
	return Inventory && Inventory->GetSelectedSlot().ItemKey == BotanicusCarnivorePrototype::MeatKey();
}

FText ABotanicusPlantPotActor::GetCarnivoreFeedingPrompt(AActor* Interactor) const
{
	const int32 Slot = ResolveCarnivoreFeedingSlot(Interactor);
	return GetCarnivoreFoodPromptForSlot(Interactor, Slot, false);
}

FText ABotanicusPlantPotActor::GetCarnivoreFoodPromptForSlot(AActor* Interactor, int32 Slot, bool bMobile) const
{
	if (IsCarnivoreReserved(Slot) && !bMobile)
		return NSLOCTEXT("Carnivore", "ReservedSlot", "Emplacement réservé à la plante échappée");
	if (!IsFeedingItemSelected(Interactor))
		return FText::GetEmpty();

	const auto* Definition = GetCarnivoreDefinition(Slot);
	if (!Definition || !Definition->bIsCarnivorous || !Definition->Carnivorous.AcceptedFoods.Contains(BotanicusCarnivorePrototype::MeatKey()))
		return NSLOCTEXT("Carnivore", "Incompatible", "Aliment incompatible");
	const auto State = GetCarnivoreState(Slot);
	const float Ratio = GetSatietyRatio(Slot);
	if (Ratio < 0.f || (State.Behavior == EBotanicusCarnivoreBehavior::Escaped && Definition->MobileCarnivore.IsNull()))
		return NSLOCTEXT("Carnivore", "Unavailable", "Nourrissage indisponible");
	if (!State.bFeedingActive)
		return NSLOCTEXT("Carnivore", "TooYoung", "Plante trop jeune");
	if (!bMobile && !Definition->MobileCarnivore.IsNull() && State.EscapeHours > 0.f)
		return NSLOCTEXT("CarnivoreMobile", "EscapeFeedPrompt", "Nourrir avant l’évasion");
	if (Ratio >= 1.f)
		return NSLOCTEXT("Carnivore", "Full", "Plante rassasiée");
	return NSLOCTEXT("Carnivore", "Feed", "Nourrir la plante");
}

bool ABotanicusPlantPotActor::TryUseCarnivoreFood(AActor* Interactor, int32 Slot)
{
	auto* Character = Cast<ABotanicusCharacter>(Interactor);
	if (!HasAuthority() || !Character || !IsFeedingItemSelected(Interactor))
		return false;
	FVector Origin;
	if (FeedCarnivoreForPlayer(*Character, Slot, false, Origin))
		MulticastCarnivoreMeal(Slot, Origin);
	else if (auto* Player = Cast<APlayerController>(Character->GetController()))
		Player->ClientMessage(GetCarnivoreFeedingPrompt(Interactor).ToString());
	return true;
}

bool ABotanicusPlantPotActor::FeedCarnivoreForPlayer(ABotanicusCharacter& Character, int32 Slot, bool bMobile, FVector& FoodOrigin)
{
	auto* Inventory = Character.GetQuickBarComponent();
	if (!HasAuthority() || !Inventory || !IsFeedingItemSelected(&Character))
		return false;
	FoodOrigin = Character.GetActorTransform().TransformPosition(FVector(42., 18., 0.));
	if (const auto* Held = Character.GetObservedQuickBarItem(); Held && Held->GetItemKey() == BotanicusCarnivorePrototype::MeatKey())
		FoodOrigin = Held->Mesh->Bounds.Origin;
	float AppliedRatio = 0.f;
	if (!ApplyCarnivoreFood(BotanicusCarnivorePrototype::MeatKey(), 1.f, Slot, Inventory, AppliedRatio, bMobile))
		return false;
	if (auto* Player = Cast<ABotanicusPlayerController>(Character.GetController()))
		Player->ClientShowCarnivoreFeeding(AppliedRatio);
	return true;
}

bool ABotanicusPlantPotActor::FeedMobileCarnivore(ABotanicusCarnivoreMobile& Mobile, ABotanicusCharacter& Feeder, int32 Slot,
	FVector& FoodOrigin)
{
	return IsCarnivoreReserved(Slot) && MobileCarnivores.FindRef(Slot).Get() == &Mobile &&
		FeedCarnivoreForPlayer(Feeder, Slot, true, FoodOrigin);
}

bool ABotanicusPlantPotActor::IsCarnivoreReserved(int32 Slot) const
{
	return GetCarnivoreState(Slot).bOutside;
}

bool ABotanicusPlantPotActor::HasReservedCarnivore() const
{
	for (int32 Slot = 0; Slot < GetAutomaticWateringSlotCount(); ++Slot)
		if (IsCarnivoreReserved(Slot))
			return true;
	return false;
}

FText ABotanicusPlantPotActor::GetCarnivoreReservationPrompt(AActor* Interactor) const
{
	return IsCarnivoreReserved(ResolveCarnivoreFeedingSlot(Interactor))
		? NSLOCTEXT("Carnivore", "ReservedSlot", "Emplacement réservé à la plante échappée")
		: FText::GetEmpty();
}

bool ABotanicusPlantPotActor::IsShowingCarnivoreWarning(AActor* Interactor) const
{
	const int32 Slot = ResolveCarnivoreFeedingSlot(Interactor);
	const auto State = GetCarnivoreState(Slot);
	const auto* Definition = GetCarnivoreDefinition(Slot);
	return Definition && !Definition->MobileCarnivore.IsNull() && !State.bOutside && State.EscapeHours > 0.f;
}

FBotanicusCarnivoreState ABotanicusPlantPotActor::GetSavedCarnivoreState(int32 Slot) const
{
	auto State = GetCarnivoreState(Slot);
	if (const auto* Mobile = MobileCarnivores.FindRef(Slot).Get(); IsValid(Mobile))
	{
		State.SavedMobileLocation = Mobile->GetResumeLocation();
		State.SavedActivity = Mobile->GetResumeActivity();
	}
	return State;
}

FBotanicusCarnivoreState* ABotanicusPlantPotActor::FindMutableCarnivoreState(int32 Slot)
{
	return Slot == 0 ? &CarnivoreState : nullptr;
}

void ABotanicusPlantPotActor::RefreshCarnivorePresentation()
{
	RefreshVisuals();
}

bool ABotanicusPlantPotActor::TryMaintainCarnivoreMobile(FBotanicusCarnivoreState& State, const FBotanicusPlantDefinition& Definition, int32 Slot)
{
	using EBehavior = EBotanicusCarnivoreBehavior;
	if (!HasAuthority() || Definition.MobileCarnivore.IsNull() || IsValid(MobileCarnivores.FindRef(Slot)) ||
		(!State.bOutside && State.Behavior != EBehavior::Escaped))
		return false;
	const double Now = GetWorld()->GetTimeSeconds();
	double& RetryAt = NextEscapeAttempt.FindOrAdd(Slot);
	if (Now < RetryAt)
		return false;
	RetryAt = Now + FMath::Max(.5f, Definition.CarnivoreAI.EscapeRetryInterval);
	UClass* Class = Definition.MobileCarnivore.LoadSynchronous();
	if (!Class)
		return false;

	const auto* Defaults = Class->GetDefaultObject<ABotanicusCarnivoreMobile>();
	const auto& Capsule = *Defaults->GetCapsuleComponent();
	FBotanicusCarnivoreRoute Route;
	const bool bRestored = State.bOutside;
	if (!(bRestored && !State.SavedMobileLocation.IsNearlyZero() &&
		ABotanicusCarnivoreMobile::FindGroundSpot(*this, Capsule, State.SavedMobileLocation, Route.Ground)) &&
		!ABotanicusCarnivoreMobile::FindExit(*this, Slot, Capsule, Definition.CarnivoreAI, Route))
		return false;

	FActorSpawnParameters SpawnInfo;
	SpawnInfo.ObjectFlags |= RF_Transient;
	SpawnInfo.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	const FVector SpawnLocation = bRestored ? Route.Ground : Route.AboveSoil;
	const FRotator SpawnRotation(0., bRestored ? GetActorRotation().Yaw :
		(Route.Edge - Route.AboveSoil).Rotation().Yaw, 0.);
	auto* Mobile = GetWorld()->SpawnActor<ABotanicusCarnivoreMobile>(Class, SpawnLocation, SpawnRotation, SpawnInfo);
	if (!Mobile)
		return false;
	MobileCarnivores.Add(Slot, Mobile);
	State.bOutside = true;
	State.SavedMobileLocation = Route.Ground;
	Mobile->Initialize(*this, Slot, Route, bRestored);
	return true;
}

void ABotanicusPlantPotActor::FinishCarnivoreReturn(ABotanicusCarnivoreMobile& Mobile, int32 Slot, bool bCompletedReturn)
{
	auto* State = HasAuthority() ? FindMutableCarnivoreState(Slot) : nullptr;
	if (!State || !State->bOutside || MobileCarnivores.FindRef(Slot).Get() != &Mobile)
		return;
	State->bOutside = false;
	if (bCompletedReturn)
		State->EscapeHours = 0.f;
	else if (const auto* Definition = GetCarnivoreDefinition(Slot))
		NextEscapeAttempt.FindOrAdd(Slot) = GetWorld()->GetTimeSeconds() +
			FMath::Max(.5f, Definition->CarnivoreAI.EscapeRetryInterval);
	State->SavedActivity = EBotanicusCarnivoreActivity::Potted;
	State->SavedMobileLocation = FVector::ZeroVector;
	MobileCarnivores.Remove(Slot);
	Mobile.Destroy();
	RefreshCarnivorePresentation();
	ForceNetUpdate();
}

const ABotanicusCarnivoreBlockout* ABotanicusPlantPotActor::GetCarnivoreVisual(int32 Slot) const
{
	const auto* Found = CarnivoreVisuals.Find(Slot);
	return Found && IsValid(Found->Get()) ? Found->Get() : nullptr;
}

int32 ABotanicusPlantPotActor::FindCarnivoreAimSlot(const UPrimitiveComponent* Component) const
{
	for (const auto& Pair : CarnivoreAimVolumes)
		if (Pair.Value == Component)
			return Pair.Key;
	return INDEX_NONE;
}

bool ABotanicusPlantPotActor::UpdateCarnivoreVisual(int32 Slot, const FBotanicusPlantDefinition* Definition, float Growth, bool bLiving)
{
	auto* World = GetWorld();
	const bool bHasPresentation = World && World->IsGameWorld() &&
		Definition && Definition->bIsCarnivorous && !Definition->CarnivoreVisual.IsNull() && bLiving;
	const float Height = bHasPresentation ? FMath::Lerp(Definition->MinimumGrowthVisualHeight, Definition->MatureGrowthVisualHeight, Growth) : 0.f;
	const FVector Soil = bHasPresentation ? GetSoilSurfaceForSlot(Slot) : FVector::ZeroVector;
	const bool bCanAim = bHasPresentation && GetIsReplicated() && !ActorHasTag(TEXT("BotanicusPlacementPreview"));
	auto* Aim = CarnivoreAimVolumes.FindRef(Slot).Get();
	if (bCanAim)
	{
		if (!Aim)
		{
			// Aim is resolved against the rooted plant slot on both peers. Its
			// size has no dependency on jaw transforms or cosmetic replication.
			Aim = NewObject<UBoxComponent>(this, NAME_None, RF_Transient);
			Aim->SetupAttachment(GetRootComponent());
			Aim->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
			Aim->SetCollisionResponseToAllChannels(ECR_Ignore);
			Aim->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
			Aim->SetGenerateOverlapEvents(false);
			Aim->SetCanEverAffectNavigation(false);
			Aim->RegisterComponent();
			CarnivoreAimVolumes.Add(Slot, Aim);
		}
		const float Width = FMath::Clamp(Height * .24f, 6.f, 14.f);
		const FVector Extent(Width, Width, Height * .5f);
		if (!Aim->GetUnscaledBoxExtent().Equals(Extent, .25f))
			Aim->SetBoxExtent(Extent, false);
		Aim->SetWorldLocation(Soil + FVector(0., 0., Height * .5f));
	}
	else if (Aim)
	{
		Aim->DestroyComponent();
		CarnivoreAimVolumes.Remove(Slot);
	}
	const bool bWanted = bHasPresentation && GetNetMode() != NM_DedicatedServer;
	auto* Visual = CarnivoreVisuals.FindRef(Slot).Get();
	if (!bWanted)
	{
		if (IsValid(Visual))
			Visual->Destroy();
		CarnivoreVisuals.Remove(Slot);
		return false;
	}
	if (!IsValid(Visual))
	{
		UClass* Class = Definition->CarnivoreVisual.LoadSynchronous();
		if (!Class)
			return false;
		FActorSpawnParameters SpawnInfo;
		SpawnInfo.Owner = this;
		SpawnInfo.ObjectFlags |= RF_Transient;
		SpawnInfo.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Visual = World->SpawnActor<ABotanicusCarnivoreBlockout>(Class, Soil, GetActorRotation(), SpawnInfo);
		if (!Visual)
			return false;
		Visual->AttachToActor(this, FAttachmentTransformRules::KeepWorldTransform);
		CarnivoreVisuals.Add(Slot, Visual);
	}
	Visual->SetActorLocation(Soil);
	const auto State = GetCarnivoreState(Slot);
	Visual->SetPlantPresentation(State.Behavior, Height);
	UBotanicusJuiceWorldSubsystem::SetNormalPlant(Visual->GetCanopy(),
		Definition->Element == EBotanicusPlantElement::Normal && !ActorHasTag(TEXT("BotanicusPlacementPreview"))
			? Definition->PlantKey : NAME_None,
		Growth);
	Visual->SetEscapeWarning(!Definition->MobileCarnivore.IsNull() && State.EscapeHours > 0.f
		? FMath::Clamp(State.EscapeHours / FMath::Max(.001f, Definition->Carnivorous.EscapeGracePeriod), 0.f, 1.f)
		: 0.f);
	return true;
}

void ABotanicusPlantPotActor::MulticastCarnivoreMeal_Implementation(int32 Slot, FVector_NetQuantize10 From)
{
	if (auto* Visual = CarnivoreVisuals.FindRef(Slot).Get(); IsValid(Visual))
		Visual->PlayMeal(From);
}

void ABotanicusPlantPotActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	for (auto& Pair : CarnivoreVisuals)
		if (IsValid(Pair.Value))
			Pair.Value->Destroy();
	CarnivoreVisuals.Reset();
	for (const auto& Pair : MobileCarnivores)
		if (IsValid(Pair.Value))
			Pair.Value->Destroy();
	MobileCarnivores.Reset();
	Super::EndPlay(EndPlayReason);
}

void ABotanicusPlantPotActor::OnRep_CarnivoreState(const FBotanicusCarnivoreState& Previous)
{
	NotifyCarnivoreChange(0, Previous, CarnivoreState);
	RefreshVisuals();
}

void ABotanicusPlantPotActor::NotifyCarnivoreChange(int32 Slot, const FBotanicusCarnivoreState& Previous, const FBotanicusCarnivoreState& Current)
{
	if (!Current.IsSet())
		return;

	using EBehavior = EBotanicusCarnivoreBehavior;
	using EVisual = EBotanicusCarnivoreVisualEvent;
	const auto Broadcast = [this, Slot](EVisual Event) { OnCarnivoreVisualEvent.Broadcast(Slot, Event); };
	if (!Previous.IsSet() || Previous.Behavior != Current.Behavior)
	{
		switch (Current.Behavior)
		{
		case EBehavior::Hungry:
			Broadcast(EVisual::Hungry);
			break;
		case EBehavior::Aggressive:
			Broadcast(EVisual::Aggressive);
			break;
		case EBehavior::Escaped:
			Broadcast(EVisual::Escaped);
			break;
		case EBehavior::Calm:
		case EBehavior::Satisfied:
			if (Previous.IsSet() && !IsCalm(Previous.Behavior))
				Broadcast(EVisual::ReturnedToCalm);
			Broadcast(EVisual::Calm);
			break;
		}
	}
	if (Previous.IsSet() && Previous.FeedRevision != Current.FeedRevision)
	{
		Broadcast(EVisual::Fed);
		Broadcast(EVisual::Chew);
	}
}
