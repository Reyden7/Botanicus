#include "BotanicusPlayerController.h"

#include "BotanicusCharacter.h"
#include "Catalog/BotanicusItemCatalog.h"
#include "Hunting/BotanicusHuntingRifle.h"

void ABotanicusPlayerController::EquipHuntingRifleView(ABotanicusCharacter& Hunter)
{
	if (IsValid(HuntingRifleView) && HuntingRifleView->GetOwner() != &Hunter)
		ClearHuntingRifleView();

	if (!IsValid(HuntingRifleView))
	{
		const auto* Definition = ABotanicusHuntingRifle::FindItem(ABotanicusHuntingRifle::RifleKey());
		UClass* RifleClass = Definition->WorldActorClass.LoadSynchronous();
		if (!RifleClass || !RifleClass->IsChildOf<ABotanicusHuntingRifle>())
			return;

		FActorSpawnParameters Spawn;
		Spawn.Owner = &Hunter;
		Spawn.ObjectFlags |= RF_Transient;
		Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Spawn.CustomPreSpawnInitialization = [](AActor* Actor)
		{
			Actor->Tags.AddUnique(TEXT("BotanicusEquippedPreview"));
			Actor->Tags.AddUnique(TEXT("BotanicusHuntingFirstPerson"));
			Actor->SetReplicates(false);
			Actor->SetActorEnableCollision(false);
			Actor->SetActorHiddenInGame(true);
		};
		HuntingRifleView = GetWorld()->SpawnActor<ABotanicusHuntingRifle>(RifleClass, Hunter.GetActorTransform(), Spawn);
		if (!IsValid(HuntingRifleView))
			return;
		HuntingRifleView->InitializeFirstPersonView();
	}
	HuntingRifleView->SetFirstPersonEquipping(true);
}

void ABotanicusPlayerController::ClearHuntingRifleView()
{
	if (IsValid(HuntingRifleView))
		HuntingRifleView->Destroy();
	HuntingRifleView = nullptr;
}

void ABotanicusPlayerController::UpdateHuntingRifleView(const FMinimalViewInfo& View, float DeltaSeconds, bool bFirstPerson)
{
	if (!IsValid(HuntingRifleView))
		return;
	const auto* Hunter = Cast<ABotanicusCharacter>(GetPawn());
	if (!bFirstPerson || !Hunter || HuntingRifleView->GetOwner() != Hunter ||
		!HuntingRifleView->UpdateFirstPersonView(View, DeltaSeconds, *Hunter))
		ClearHuntingRifleView();
}

