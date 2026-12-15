#include "BotanicusPlayerController.h"

#include "BotanicusCharacter.h"
#include "BotanicusGameMode.h"
#include "Growing/BotanicusWaterReserveActor.h"
#include "Growing/BotanicusWaterSource.h"
#include "InputCoreTypes.h"
#include "InputKeyEventArgs.h"
#include "Interaction/BotanicusInteractionComponent.h"
#include "UI/BotanicusInteractionTargetWidget.h"

namespace
{
	UBotanicusQuickBarComponent* WaterInventory(const ABotanicusPlayerController& Controller)
	{
		auto* Character = Cast<ABotanicusCharacter>(Controller.GetPawn());
		return Character ? Character->GetQuickBarComponent() : nullptr;
	}
}

AActor* ABotanicusPlayerController::TraceWaterFixture() const
{
	if (!GetPawn() || !GetWorld())
		return nullptr;

	FVector Origin;
	FRotator View;
	GetPlayerViewPoint(Origin, View);
	FHitResult Hit;
	UBotanicusInteractionComponent::TracePastEquippedPreviews(*GetWorld(), *GetPawn(), ECC_Visibility,
		Origin, Origin + View.Vector() * GetWorldInteractionDistance(), Hit);

	auto* Reserve = Cast<ABotanicusWaterReserveActor>(Hit.GetActor());
	if (Reserve && Reserve->IsRealStation())
		return Reserve;

	auto* Source = Cast<ABotanicusWaterSource>(Hit.GetActor());
	if (Source && (Source->IsLake() || Source->GetItemKey() == TEXT("WaterWellKit"))
		&& Source->GetIsReplicated() && !Source->ActorHasTag(TEXT("BotanicusPlacementPreview")))
		return Source;

	if (TraceRefillStationAim(Hit))
		return Cast<ABotanicusWaterReserveActor>(Hit.GetActor());
	return nullptr;
}

bool ABotanicusPlayerController::TryWaterSourceInput(const FInputKeyEventArgs& Params)
{
	if (Params.Event != IE_Pressed || (Params.Key != EKeys::LeftMouseButton && Params.Key != EKeys::RightMouseButton)
		|| IsQuickBarInputBlocked() || ActiveComputerView.IsValid())
		return false;

	AActor* Target = TraceWaterFixture();
	if (!Target)
		return false;

	const auto* Inventory = WaterInventory(*this);
	if (Params.Key == EKeys::LeftMouseButton && Inventory && Inventory->HasSelectedWateringCan())
	{
		ServerFillContainerFromWaterSource(Target);
		return true;
	}

	auto* Lake = Cast<ABotanicusWaterSource>(Target);
	auto* Reserve = Cast<ABotanicusWaterReserveActor>(Target);
	if (Params.Key == EKeys::RightMouseButton &&
		((Lake && Lake->IsLake() && EditingWaterHose.IsValid()) || (Reserve && Reserve->UsesLakeWater() && !Reserve->HasLakeHose())))
	{
		ServerConnectWaterHose(Target);
		if (Reserve)
			EditingWaterHose = Reserve;
		else
			EditingWaterHose.Reset();
		return true;
	}
	return false;
}

bool ABotanicusPlayerController::ShowWaterSourcePrompt(AActor* AimActor) const
{
	const auto* Inventory = WaterInventory(*this);
	const bool bHoldingContainer = Inventory && Inventory->HasSelectedWateringCan();
	if (!bHoldingContainer && !EditingWaterHose.IsValid()
		&& !Cast<ABotanicusWaterSource>(AimActor) && !Cast<ABotanicusWaterReserveActor>(AimActor))
		return false;

	const AActor* Fixture = TraceWaterFixture();
	const auto* LakeOrWell = Cast<ABotanicusWaterSource>(Fixture);
	const auto* Reserve = Cast<ABotanicusWaterReserveActor>(Fixture);
	if (!LakeOrWell && !Reserve)
		return false;

	const FText Name = LakeOrWell
		? (LakeOrWell->IsLake() ? NSLOCTEXT("BotanicusWater", "Lake", "Lac") : NSLOCTEXT("BotanicusWater", "WellName", "Puits"))
		: NSLOCTEXT("BotanicusWater", "Tank", "Réserve d’eau");
	if (LakeOrWell && LakeOrWell->IsLake() && EditingWaterHose.IsValid())
	{
		InteractionTargetWidget->SetContextStatus(NSLOCTEXT("BotanicusWater", "ConnectLake", "Clic droit pour raccorder le tuyau au lac"));
		return true;
	}
	if (bHoldingContainer)
	{
		const bool bBucket = Inventory->GetSelectedSlot().ItemKey == TEXT("WaterBucket");
		InteractionTargetWidget->SetLeftMousePrompt(bBucket
			? NSLOCTEXT("BotanicusWater", "FillBucket", "POUR REMPLIR LE SEAU")
			: NSLOCTEXT("BotanicusWater", "FillCan", "POUR REMPLIR L’ARROSOIR"), Name, false);
		return true;
	}
	if (Reserve && Reserve->UsesLakeWater() && !Reserve->HasLakeHose())
	{
		InteractionTargetWidget->SetContextStatus(NSLOCTEXT("BotanicusWater", "TakeHose", "Clic droit pour prendre le tuyau, puis rejoignez le lac"));
		return true;
	}
	return false;
}

void ABotanicusPlayerController::ServerFillContainerFromWaterSource_Implementation(AActor* Source)
{
	auto* Inventory = WaterInventory(*this);
	if (!Inventory || AreRobotEmoteControlsLocked() || !Inventory->HasSelectedWateringCan()
		|| !Source || TraceWaterFixture() != Source)
		return;
	const float Missing = 1.f - Inventory->GetSelectedWateringCanWaterLevel();
	const float Capacity = Inventory->GetSelectedSlot().ItemKey == TEXT("WaterBucket") ? 1.f / 3.f : 1.f;
	float Added = Missing;
	if (auto* Reserve = Cast<ABotanicusWaterReserveActor>(Source))
		Added = Reserve->WithdrawStoredWater(Missing * Capacity) / Capacity;
	if (Inventory->AddSelectedWateringCanWater(Added))
	{
		if (auto* Mode = GetWorld()->GetAuthGameMode<ABotanicusGameMode>())
			Mode->ScheduleInventoryAutosave();
	}
}

void ABotanicusPlayerController::ServerConnectWaterHose_Implementation(AActor* Source)
{
	if (!Source || AreRobotEmoteControlsLocked() || TraceWaterFixture() != Source)
		return;

	if (auto* Reserve = Cast<ABotanicusWaterReserveActor>(Source); Reserve && Reserve->UsesLakeWater() && !Reserve->HasLakeHose())
	{
		ServerWaterHoseStation = Reserve;
		return;
	}
	if (auto* Lake = Cast<ABotanicusWaterSource>(Source); Lake && Lake->IsLake() && ServerWaterHoseStation.IsValid())
	{
		if (ServerWaterHoseStation->ConnectToLake(*Lake))
		{
			ClientMessage(NSLOCTEXT("BotanicusWater", "HoseConnected", "La réserve est maintenant alimentée par le lac.").ToString());
			if (auto* Mode = GetWorld()->GetAuthGameMode<ABotanicusGameMode>())
				Mode->ScheduleInventoryAutosave();
		}
		ServerWaterHoseStation.Reset();
	}
}
