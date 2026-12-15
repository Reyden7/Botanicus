#include "BotanicusPlayerController.h"
#include "BotanicusGameState.h"

#include "BotanicusCharacter.h"
#include "Camera/CameraTypes.h"
#include "Delivery/BotanicusLargeEquipmentActor.h"
#include "Hunting/BotanicusSlingshot.h"
#include "Hunting/BotanicusSlingshotStone.h"
#include "QuickBar/BotanicusQuickBarComponent.h"

void ABotanicusPlayerController::EquipHuntingRifleView(ABotanicusCharacter& Hunter)
{
	if (IsValid(HuntingRifleView) && HuntingRifleView->GetOwner() != &Hunter)
		ClearHuntingRifleView();

	if (!IsValid(HuntingRifleView))
	{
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
		HuntingRifleView = GetWorld()->SpawnActor<ABotanicusSlingshot>(ABotanicusSlingshot::ResolveItemClass(),
			Hunter.GetActorTransform(), Spawn);
		if (!IsValid(HuntingRifleView))
			return;
		HuntingRifleView->InitializeFirstPersonView();
	}
	HuntingRifleView->SetFirstPersonEquipping(true);
}

void ABotanicusPlayerController::ClearHuntingRifleView()
{
	if (LocalSlingshotStartedAt >= 0.)
		FinishLocalSlingshotCharge(false);
	if (IsValid(HuntingRifleView))
		HuntingRifleView->Destroy();
	HuntingRifleView = nullptr;
}

void ABotanicusPlayerController::UpdateHuntingRifleView(const FMinimalViewInfo& View, float DeltaSeconds, bool bFirstPerson)
{
	if (!IsValid(HuntingRifleView))
		return;
	const auto* Hunter = Cast<ABotanicusCharacter>(GetPawn());
	if (!bFirstPerson || !Hunter || HuntingRifleView->GetOwner() != Hunter)
	{
		ClearHuntingRifleView();
		return;
	}

	const double Now = GetWorld()->GetTimeSeconds();
	const bool bCharging = LocalSlingshotStartedAt >= 0.;
	const float Charge = bCharging ? HuntingRifleView->GetChargeFraction(Now - LocalSlingshotStartedAt) : 0.f;
	HuntingRifleView->UpdateBand(Charge, DeltaSeconds);
	if (!HuntingRifleView->UpdateFirstPersonView(View, DeltaSeconds, *Hunter))
	{
		ClearHuntingRifleView();
		return;
	}

	const auto* State = GetWorld()->GetGameState<ABotanicusGameState>();
	const bool bHasSight = State && State->GetVendorProgression().GetLevel(EBotanicusUpgradeTrack::Hunting) >= 2;
	if (!bHasSight)
		HuntingRifleView->HideTrajectory();

	if (bHasSight && bCharging && Now >= NextSlingshotPredictionAt)
	{
		HuntingRifleView->ShowTrajectory(View.Location, View.Rotation, *Hunter, Charge);
		NextSlingshotPredictionAt = Now + HuntingRifleView->GetPredictionInterval();
	}
}

bool ABotanicusPlayerController::CanChargeSlingshot(const FGuid& SlotId) const
{
	const auto* Hunter = Cast<ABotanicusCharacter>(GetPawn());
	const auto* Bar = Hunter ? Hunter->GetQuickBarComponent() : nullptr;
	if (!Bar || IsQuickBarInputBlocked() || IsFurnitureMoveModeActiveForGameplay() || bLocalBookSessionActive || bCheckoutContextBlocked ||
		IsLookInputIgnored() || Hunter->IsUsingOrderComputer() || Hunter->IsCarryingEquipment() ||
		IsValid(LocalLargeEquipmentPlacement) || IsValid(LocalStorageCollectionItem) ||
		GetWorld()->GetTimeSeconds() < CarnivoreActionBlockedUntil ||
		(IsLocalPlayerController() && (bShowMouseCursor || GetViewTarget() != Hunter)))
		return false;
	const auto Slot = Bar->GetSelectedSlot();
	return !Slot.IsEmpty() && Slot.ItemKey == ABotanicusHuntingRifle::RifleKey() && Slot.InstanceId == SlotId;
}

void ABotanicusPlayerController::TryBeginLocalSlingshotCharge(const FGuid& SlotId)
{
	if (LocalSlingshotStartedAt >= 0. || !CanChargeSlingshot(SlotId))
		return;
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now < NextLocalSlingshotChargeAt)
		return;
	LocalSlingshotStartedAt = Now;
	LocalSlingshotSlot = SlotId;
	NextSlingshotPredictionAt = 0.;
	if (IsValid(HuntingRifleView))
		HuntingRifleView->UpdateStretchSound(LocalSlingshotStartedAt, Now);
	ServerBeginSlingshotCharge(SlotId);
}

void ABotanicusPlayerController::FinishLocalSlingshotCharge(bool bFire)
{
	if (LocalSlingshotStartedAt < 0.)
		return;

	const bool bCanFire = bFire && CanChargeSlingshot(LocalSlingshotSlot);
	LocalSlingshotStartedAt = -1.;
	LocalSlingshotSlot.Invalidate();
	if (IsValid(HuntingRifleView))
	{
		HuntingRifleView->HideTrajectory();
		HuntingRifleView->StopStretchSound();
		if (bCanFire)
			NextLocalSlingshotChargeAt = GetWorld()->GetTimeSeconds() + HuntingRifleView->GetShotCooldown();
	}
	if (HasAuthority() || GetNetMode() == NM_Client)
	{
		FVector Eye = FVector::ZeroVector;
		FRotator Aim = FRotator::ZeroRotator;
		if (bCanFire)
			GetPlayerViewPoint(Eye, Aim);
		ServerEndSlingshotCharge(bCanFire, Eye, Aim);
	}
}

void ABotanicusPlayerController::UpdateSlingshotCharge()
{
	if (LocalSlingshotStartedAt >= 0. && !CanChargeSlingshot(LocalSlingshotSlot))
		FinishLocalSlingshotCharge(false);
	if (LocalSlingshotStartedAt >= 0. && IsValid(HuntingRifleView))
		HuntingRifleView->UpdateStretchSound(LocalSlingshotStartedAt, GetWorld()->GetTimeSeconds());
	if (HasAuthority() && ServerSlingshotStartedAt >= 0. && !CanChargeSlingshot(ServerSlingshotSlot))
		ServerEndSlingshotCharge_Implementation(false, FVector::ZeroVector, FRotator::ZeroRotator);
}

void ABotanicusPlayerController::ServerBeginSlingshotCharge_Implementation(FGuid SlotId)
{
	const double Now = GetWorld()->GetTimeSeconds();
	if (ServerSlingshotStartedAt >= 0. || Now < NextHuntingShotAt || !CanChargeSlingshot(SlotId))
		return;

	ServerSlingshotStartedAt = Now;
	ServerSlingshotSlot = SlotId;
	CastChecked<ABotanicusCharacter>(GetPawn())->SetSlingshotCharge(Now);
}

void ABotanicusPlayerController::ServerEndSlingshotCharge_Implementation(bool bFire,
	FVector_NetQuantize10 ClientEye, FRotator ClientAim)
{
	if (ServerSlingshotStartedAt < 0.)
		return;

	auto* Hunter = Cast<ABotanicusCharacter>(GetPawn());
	const bool bCanFire = bFire && CanChargeSlingshot(ServerSlingshotSlot);
	const double StartedAt = ServerSlingshotStartedAt;
	ServerSlingshotStartedAt = -1.;
	ServerSlingshotSlot.Invalidate();
	if (!Hunter)
		return;
	Hunter->SetSlingshotCharge(-1.);
	if (!bCanFire)
		return;

	const auto* Tool = ABotanicusSlingshot::ResolveItemClass()->GetDefaultObject<ABotanicusSlingshot>();
	const double Now = GetWorld()->GetTimeSeconds();
	NextHuntingShotAt = Now + FMath::Max(.1f, Tool->GetShotCooldown());

	FVector Eye = Hunter->GetPawnViewLocation();
	FRotator View = GetControlRotation();
	if (IsLocalPlayerController())
		GetPlayerViewPoint(Eye, View);
	else if (!ClientEye.ContainsNaN() && !ClientAim.ContainsNaN() &&
		FVector::DistSquared(Eye, ClientEye) <= FMath::Square(48.) &&
		FVector::DotProduct(View.Vector(), ClientAim.Vector()) >= .985)
	{
		// The rendered head may be offset from the server's capsule viewpoint.
		// Only use a nearby camera sample that does not start across a wall.
		FHitResult CameraClearance;
		if (!Tool->GetProjectileDefaults()->Sweep(*GetWorld(), Eye, ClientEye, Hunter, CameraClearance))
		{
			Eye = ClientEye;
			View = ClientAim;
		}
	}
	FVector Start, Velocity;
	const float Charge = Tool->GetChargeFraction(Now - StartedAt);
	if (!Tool->BuildLaunch(Eye, View, *Hunter, Charge, Start, Velocity))
		return;

	FActorSpawnParameters Spawn;
	Spawn.Owner = Hunter;
	Spawn.Instigator = Hunter;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	auto* Stone = GetWorld()->SpawnActor<ABotanicusSlingshotStone>(Tool->GetProjectileClass(), Start, Velocity.Rotation(), Spawn);
	if (!Stone)
		return;
	Stone->Launch(Velocity);
	const float Power = Tool->GetShotPower(Charge);
	Hunter->NotifySlingshotRelease(Power, Start);
	ClientPlaySlingshotRelease(Power, Start);
}

void ABotanicusPlayerController::ClientPlaySlingshotRelease_Implementation(float Power, FVector_NetQuantize Origin)
{
	if (IsValid(HuntingRifleView) && LocalSlingshotStartedAt < 0.)
	{
		HuntingRifleView->PlayFirstPersonShot();
		HuntingRifleView->UpdateBand(0.f, 0.f, true);
		HuntingRifleView->PlayReleaseSounds(*GetWorld(), HuntingRifleView->GetSoundLocation(), Power);
	}
	else
	{
		const auto* Tool = ABotanicusSlingshot::ResolveItemClass()->GetDefaultObject<ABotanicusSlingshot>();
		Tool->PlayReleaseSounds(*GetWorld(), Origin, Power);
	}
}
