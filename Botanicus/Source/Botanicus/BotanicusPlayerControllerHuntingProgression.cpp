#include "BotanicusPlayerController.h"

#include "BotanicusCharacter.h"
#include "BotanicusGameMode.h"
#include "BotanicusGameState.h"
#include "Camera/PlayerCameraManager.h"
#include "Hunting/BotanicusPigeon.h"
#include "Hunting/BotanicusSlingshotStone.h"
#include "InputCoreTypes.h"
#include "InputKeyEventArgs.h"

bool ABotanicusPlayerController::TryStarterHuntingInput(const FInputKeyEventArgs& Params)
{
	if (Params.Event != IE_Pressed || (Params.Key != EKeys::LeftMouseButton && Params.Key != EKeys::RightMouseButton)
		|| IsQuickBarInputBlocked() || bCheckoutContextBlocked || bShowMouseCursor || IsLookInputIgnored())
		return false;

	const auto* Hunter = Cast<ABotanicusCharacter>(GetPawn());
	if (!Hunter || Hunter->IsUsingOrderComputer() || GetViewTarget() != Hunter)
		return false;
	const auto Slot = Hunter->GetQuickBarComponent()->GetSelectedSlot();
	const bool bRifle = Slot.ItemKey == TEXT("ScopedHuntingRifle");
	if (bRifle && Params.Key == EKeys::RightMouseButton)
	{
		bScopedHuntingAim = !bScopedHuntingAim;
		if (PlayerCameraManager)
		{
			if (bScopedHuntingAim)
				PlayerCameraManager->SetFOV(42.f);
			else
				PlayerCameraManager->UnlockFOV();
		}
		return true;
	}
	if (Params.Key != EKeys::LeftMouseButton || (!bRifle && Slot.ItemKey != TEXT("ThrowingStone")))
		return false;

	ServerFireStarterHuntingTool(Slot.InstanceId);
	return true;
}

void ABotanicusPlayerController::ClearScopedHuntingAim()
{
	if (!bScopedHuntingAim)
		return;

	bScopedHuntingAim = false;
	if (PlayerCameraManager)
		PlayerCameraManager->UnlockFOV();
}

void ABotanicusPlayerController::ServerFireStarterHuntingTool_Implementation(FGuid SlotId)
{
	auto* Hunter = Cast<ABotanicusCharacter>(GetPawn());
	auto* Inventory = Hunter ? Hunter->GetQuickBarComponent() : nullptr;
	if (!Inventory || IsQuickBarInputBlocked() || bCheckoutContextBlocked || Hunter->IsUsingOrderComputer()
		|| GetWorld()->GetTimeSeconds() < NextHuntingShotAt)
		return;

	const auto Slot = Inventory->GetSelectedSlot();
	if (Slot.IsEmpty() || Slot.InstanceId != SlotId)
		return;

	const FVector Origin = Hunter->GetPawnViewLocation();
	const FVector Direction = GetControlRotation().Vector();
	if (Slot.ItemKey == TEXT("ScopedHuntingRifle"))
	{
		const auto* State = GetWorld()->GetGameState<ABotanicusGameState>();
		if (!State || !State->GetVendorProgression().CanOrder(Slot.ItemKey))
			return;

		NextHuntingShotAt = GetWorld()->GetTimeSeconds() + .55;
		FHitResult Hit;
		FCollisionQueryParams Query(SCENE_QUERY_STAT(BotanicusScopedRifle), false, Hunter);
		if (GetWorld()->LineTraceSingleByChannel(Hit, Origin, Origin + Direction * 16000.f, ECC_Visibility, Query))
		{
			if (auto* Pigeon = Cast<ABotanicusPigeon>(Hit.GetActor()))
				Pigeon->TryStartHuntingFall(Direction * 3000.f);
		}
		ClientPlaySlingshotRelease(.8f, Origin);
	}
	else if (Slot.ItemKey == TEXT("ThrowingStone"))
	{
		FActorSpawnParameters Spawn;
		Spawn.Owner = Hunter;
		Spawn.Instigator = Hunter;
		Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		auto* Stone = GetWorld()->SpawnActor<ABotanicusSlingshotStone>(
			ABotanicusSlingshotStone::StaticClass(), Origin, Direction.Rotation(), Spawn);
		if (!Stone)
			return;
		if (!Inventory->ConsumeSelectedItem())
		{
			Stone->Destroy();
			return;
		}
		NextHuntingShotAt = GetWorld()->GetTimeSeconds() + .44;
		Stone->Launch(Direction * 1000.f + FVector(0, 0, 110.f));
		if (auto* Mode = GetWorld()->GetAuthGameMode<ABotanicusGameMode>())
			Mode->ScheduleInventoryAutosave();
	}
}
