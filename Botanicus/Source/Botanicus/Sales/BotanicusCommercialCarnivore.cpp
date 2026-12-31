#include "Sales/BotanicusCommercialCarnivore.h"

#include "Components/PrimitiveComponent.h"
#include "Growing/BotanicusCarnivoreBlockout.h"
#include "Components/StaticMeshComponent.h"
#include "Net/UnrealNetwork.h"
#include "Sales/BotanicusSalePotActor.h"
#include "Sales/BotanicusSalesDisplayActor.h"
#include "UI/BotanicusPlantContextSubsystem.h"

ABotanicusCommercialCarnivore::ABotanicusCommercialCarnivore()
{
	bNetUseOwnerRelevancy = true;
	PrimaryActorTick.TickInterval = .25f;

	// Use the original plant, jaw, food and escape implementation. The actual
	// sale pot supplies the container geometry and the commercial interaction.
	// The base actor makes its Mesh visible again during construction.
	Mesh->SetStaticMesh(nullptr);
	TInlineComponentArray<UPrimitiveComponent*> Parts(this);
	for (auto* Part : Parts)
	{
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetVisibility(false);
		Part->SetCanEverAffectNavigation(false);
	}
}

void ABotanicusCommercialCarnivore::BeginPlay()
{
	AActor::BeginPlay();
	if (GetIsReplicated())
		if (auto* Context = GetWorld()->GetSubsystem<UBotanicusPlantContextSubsystem>())
			Context->RegisterPlant(this);
	RefreshVisuals();
}

void ABotanicusCommercialCarnivore::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ABotanicusCommercialCarnivore, bCheckedOut);
}

ABotanicusCommercialCarnivore* ABotanicusCommercialCarnivore::ForContainer(const AActor* Container)
{
	if (const auto* Pot = Cast<ABotanicusSalePotActor>(Container))
		return Pot->GetCommercialCarnivore();
	if (const auto* Display = Cast<ABotanicusSalesDisplayActor>(Container))
		return Display->GetCommercialCarnivore();
	return nullptr;
}

void ABotanicusCommercialCarnivore::Sync(AActor& Container, TObjectPtr<ABotanicusCommercialCarnivore>& Plant,
	const FBotanicusPlantDefinition* Species, const FBotanicusCarnivoreState& SeedState, const FVector& Soil, bool bTaken)
{
	if (!Container.HasAuthority() || !Container.GetWorld() || !Container.GetWorld()->IsGameWorld() ||
		!Container.HasActorBegunPlay() || Container.IsActorBeingDestroyed())
		return;
	if (!Species || !Species->bIsCarnivorous || !SeedState.IsSet())
	{
		Remove(Plant);
		return;
	}

	if (IsValid(Plant) && Plant->GetCarnivoreState().PlantId != SeedState.PlantId)
		Remove(Plant);

	if (!IsValid(Plant))
	{
		const bool bWorldItem = Container.GetIsReplicated() && !Container.ActorHasTag(TEXT("BotanicusPlacementPreview")) &&
			!Container.ActorHasTag(TEXT("BotanicusEquippedPreview")) && !Container.ActorHasTag(TEXT("BotanicusObservedHeldItem"));
		FActorSpawnParameters Spawn;
		Spawn.Owner = &Container;
		Spawn.ObjectFlags |= RF_Transient;
		Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Spawn.CustomPreSpawnInitialization = [bWorldItem](AActor* Actor)
		{
			Actor->SetReplicates(bWorldItem);
			Actor->SetActorEnableCollision(bWorldItem);
		};
		Plant = Container.GetWorld()->SpawnActor<ABotanicusCommercialCarnivore>(
			ABotanicusCommercialCarnivore::StaticClass(), Soil, Container.GetActorRotation(), Spawn);
		if (!Plant)
			return;
		Plant->AttachToActor(&Container, FAttachmentTransformRules::KeepWorldTransform);
		Plant->bPlayerTransport = !bWorldItem;
		Plant->RestoreGrowingState(true, Species->PlantKey, .55f, 1.f, 1.f, false, {}, SeedState);
	}
	else
	{
		Plant->SetActorLocation(Soil);
	}
	Plant->SetCheckedOut(bTaken);
}

void ABotanicusCommercialCarnivore::Remove(TObjectPtr<ABotanicusCommercialCarnivore>& Plant)
{
	if (IsValid(Plant) && Plant->HasAuthority())
		Plant->Destroy();
	Plant = nullptr;
}

void ABotanicusCommercialCarnivore::Tick(float DeltaSeconds)
{
	AActor::Tick(DeltaSeconds);
	if (!HasAuthority() || !GetIsReplicated() || bCheckedOut || bPlayerTransport)
		return;
	const auto* Species = GetCarnivoreDefinition(0);
	if (Species && AdvanceCarnivore(*FindMutableCarnivoreState(0), *Species, GetGrowthProgress(), 0))
	{
		RefreshVisuals();
		ForceNetUpdate();
	}
}

void ABotanicusCommercialCarnivore::SetInPlayerTransport(bool bCarried, bool bFreezeSatietyOnResume)
{
	if (!HasAuthority() || bPlayerTransport == bCarried)
		return;
	bPlayerTransport = bCarried;
	const auto* Species = GetCarnivoreDefinition(0);
	auto* State = FindMutableCarnivoreState(0);
	if (!Species || !State->IsSet())
		return;
	if (bCarried)
		*State = State->ForTransport(FBotanicusCarnivoreState::ReadTransportMinute(GetWorld()));
	else
	{
		if (bFreezeSatietyOnResume)
			State->TransportStartMinute = -1.;
		State->ResumeTransport(Species->Carnivorous, GetGrowthProgress(), GetWorld());
	}
	ForceNetUpdate();
}

void ABotanicusCommercialCarnivore::SetCheckedOut(bool bTaken)
{
	if (bCheckedOut == bTaken)
		return;
	bCheckedOut = bTaken;
	if (!bCheckedOut)
		if (const auto* Species = GetCarnivoreDefinition(0))
			FindMutableCarnivoreState(0)->Restore(Species->Carnivorous, GetGrowthProgress(),
				FBotanicusCarnivoreState::ReadGameMinutes(GetWorld()));
	OnRep_CheckedOut();
	ForceNetUpdate();
}

void ABotanicusCommercialCarnivore::OnRep_CheckedOut()
{
	RefreshVisuals();
}

void ABotanicusCommercialCarnivore::BeginPrimaryUse(AActor* Interactor)
{
	if (!bCheckedOut && !bPlayerTransport)
		TryUseCarnivoreFood(Interactor, 0);
}

void ABotanicusCommercialCarnivore::RefreshVisuals()
{
	const FBotanicusPlantDefinition* Species = GetCarnivoreDefinition(0);
	const bool bLiving = !bCheckedOut && !HasReservedCarnivore();
	const bool bHasVisual = UpdateCarnivoreVisual(0, Species, GetGrowthProgress(), bLiving);
	RefreshPlantAmbience(0, bHasVisual ? GetCarnivoreVisual(0)->GetCanopy() : nullptr, bLiving ? Species : nullptr);
}
