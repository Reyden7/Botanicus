#include "BotanicusPlayerController.h"

#include "BotanicusGameMode.h"
#include "BotanicusGameState.h"
#include "Progression/BotanicusUpgradeShopWidget.h"
#include "Progression/BotanicusUpgradeVendor.h"

void ABotanicusPlayerController::ClientOpenUpgradeVendor_Implementation(ABotanicusUpgradeVendor* Vendor)
{
	if (!IsLocalPlayerController() || !IsValid(Vendor) || (UpgradeShopWidget && UpgradeShopWidget->IsInViewport()))
		return;

	UpgradeShopWidget = CreateWidget<UBotanicusUpgradeShopWidget>(this);
	if (!UpgradeShopWidget)
		return;

	bAzertyForwardPressed = bAzertyBackwardPressed = bAzertyLeftPressed = bAzertyRightPressed = false;
	UpgradeShopWidget->OpenFor(Vendor);
	UpgradeShopWidget->AddToPlayerScreen(72);
	SetShowMouseCursor(true);
	FInputModeUIOnly InputMode;
	InputMode.SetWidgetToFocus(UpgradeShopWidget->TakeWidget());
	InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	SetInputMode(InputMode);
}

void ABotanicusPlayerController::ServerBuyVendorUpgrade_Implementation(
	ABotanicusUpgradeVendor* Vendor, EBotanicusUpgradeTrack Track, int32 TargetLevel)
{
	auto* State = GetWorld()->GetGameState<ABotanicusGameState>();
	const bool bAtVendor = IsValid(Vendor) && Vendor->CanTrade(*this);
	UE_LOG(LogTemp, Verbose, TEXT("Vendor purchase %s track %d tier %d at counter %d"), *GetName(), int32(Track), TargetLevel, bAtVendor);
	if (!bAtVendor || !State || !State->BuyVendorUpgrade(Track, TargetLevel))
		return;

	ClientPlayFeedbackAudio(TEXT("Purchase"));
	if (auto* Mode = GetWorld()->GetAuthGameMode<ABotanicusGameMode>())
		Mode->ScheduleInventoryAutosave();
}
