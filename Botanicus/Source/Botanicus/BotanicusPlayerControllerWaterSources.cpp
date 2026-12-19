#include "BotanicusPlayerController.h"

#include "BotanicusCharacter.h"
#include "BotanicusGameMode.h"
#include "Growing/BotanicusWaterReserveActor.h"
#include "Growing/BotanicusWaterSource.h"
#include "EngineUtils.h"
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

AActor* ABotanicusPlayerController::TraceWaterFixture(FHitResult* OutHit) const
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
	{
		if (OutHit)
			*OutHit = Hit;
		return Reserve;
	}

	auto* Source = Cast<ABotanicusWaterSource>(Hit.GetActor());
	if (Source && (Source->IsLake() || Source->IsMechanicalWell())
		&& Source->GetIsReplicated() && !Source->ActorHasTag(TEXT("BotanicusPlacementPreview")))
	{
		if (OutHit)
			*OutHit = Hit;
		return Source;
	}

	if (TraceRefillStationAim(Hit))
	{
		if (OutHit)
			*OutHit = Hit;
		return Cast<ABotanicusWaterReserveActor>(Hit.GetActor());
	}
	return nullptr;
}

ABotanicusWaterReserveActor* ABotanicusPlayerController::GetHeldLakeHose() const
{
	const APawn* PlayerPawn = GetPawn();
	if (!PlayerPawn || !GetWorld())
		return nullptr;

	for (TActorIterator<ABotanicusWaterReserveActor> It(GetWorld()); It; ++It)
	{
		if (It->IsLakeHoseHeldBy(*PlayerPawn))
			return *It;
	}
	return nullptr;
}

ABotanicusWaterReserveActor* ABotanicusPlayerController::TraceLakeHoseOutlet() const
{
	if (!GetPawn() || !GetWorld())
		return nullptr;

	FVector Eye;
	FRotator View;
	GetPlayerViewPoint(Eye, View);
	const FVector Direction = View.Vector();
	const float Range = GetWorldInteractionDistance();
	FHitResult Hit;
	const bool bHit = UBotanicusInteractionComponent::TracePastEquippedPreviews(
		*GetWorld(), *GetPawn(), ECC_Visibility, Eye, Eye + Direction * Range, Hit);
	float Nearest = bHit ? Hit.Distance : Range;
	ABotanicusWaterReserveActor* Outlet = nullptr;
	constexpr float Radius = 16.0f;
	for (TActorIterator<ABotanicusWaterReserveActor> It(GetWorld()); It; ++It)
	{
		if (!It->IsRealStation() || !It->UsesLakeWater())
			continue;

		const FVector Delta = It->GetLakeHosePickupLocation() - Eye;
		const float Along = FVector::DotProduct(Delta, Direction);
		const float SideSquared = (Delta - Direction * Along).SizeSquared();
		if (Along < 0 || Along > Range || SideSquared > FMath::Square(Radius))
			continue;

		const float Entry = Along - FMath::Sqrt(FMath::Square(Radius) - SideSquared);
		if (Entry <= Nearest)
		{
			Nearest = Entry;
			Outlet = *It;
		}
	}
	return Outlet;
}

bool ABotanicusPlayerController::ReleaseWellCrank(const FInputKeyEventArgs& Params)
{
	auto* Well = LocalCrankingWell.Get();
	if (!Well || Params.Key != EKeys::LeftMouseButton || Params.Event != IE_Released)
		return false;
	LocalCrankingWell.Reset();
	Well->StopLocalCrankAudio();
	ServerSetWellCranking(Well, false);
	return true;
}

bool ABotanicusPlayerController::CanOperateWellCrank(const ABotanicusWaterSource& Well) const
{
	if (AreRobotEmoteControlsLocked() || IsQuickBarInputBlocked() || ActiveComputerView.IsValid())
		return false;

	FHitResult Hit;
	return TraceWaterFixture(&Hit) == &Well && Well.IsCrank(Hit.GetComponent());
}

void ABotanicusPlayerController::ServerSetWellCranking_Implementation(ABotanicusWaterSource* Well, bool bCranking)
{
	if (IsValid(Well))
		Well->SetCranking(*this, bCranking);
}

void ABotanicusPlayerController::ServerUseWellHook_Implementation(ABotanicusWaterSource* Well)
{
	auto* Inventory = WaterInventory(*this);
	FHitResult Hit;
	if (!Inventory || !IsValid(Well) || AreRobotEmoteControlsLocked() || IsQuickBarInputBlocked()
		|| ActiveComputerView.IsValid() || TraceWaterFixture(&Hit) != Well || !Well->IsHook(Hit.GetComponent()))
		return;
	if (!Well->UseHook(*Inventory) && Well->HasBucket() && Well->IsHookAvailable())
		ClientMessage(NSLOCTEXT("BotanicusWater", "WellInventoryFull", "Libérez un emplacement pour reprendre le seau.").ToString());
}

bool ABotanicusPlayerController::TryWaterSourceInput(const FInputKeyEventArgs& Params)
{
	if (Params.Event != IE_Pressed ||
		(Params.Key != EKeys::E && Params.Key != EKeys::LeftMouseButton && Params.Key != EKeys::RightMouseButton)
		|| IsQuickBarInputBlocked() || ActiveComputerView.IsValid())
		return false;

	if (Params.Key == EKeys::RightMouseButton)
	{
		if (GetHeldLakeHose())
		{
			AActor* Target = TraceWaterFixture();
			const auto* Lake = Cast<ABotanicusWaterSource>(Target);
			ServerConnectWaterHose(Lake && Lake->IsLake() ? Target : nullptr);
			return true;
		}
		if (auto* Outlet = TraceLakeHoseOutlet(); Outlet && !Outlet->IsLakeHoseHeld())
		{
			ServerConnectWaterHose(Outlet);
			return true;
		}
		return false;
	}

	FHitResult Hit;
	AActor* Target = TraceWaterFixture(&Hit);
	if (!Target)
		return false;

	const auto* Inventory = WaterInventory(*this);
	if (auto* Well = Cast<ABotanicusWaterSource>(Target); Well && Well->IsMechanicalWell())
	{
		if (Params.Key == EKeys::E && Well->IsHook(Hit.GetComponent()) && Well->IsHookAvailable()
			&& (Well->HasBucket() || (Inventory && Inventory->GetSelectedSlot().ItemKey == TEXT("WaterBucket"))))
		{
			ServerUseWellHook(Well);
			return true;
		}
		if (Params.Key == EKeys::LeftMouseButton && Well->IsCrank(Hit.GetComponent()) && Well->HasBucket())
		{
			LocalCrankingWell = Well;
			ServerSetWellCranking(Well, true);
			return true;
		}
		if (Params.Key == EKeys::LeftMouseButton && Inventory && Inventory->GetSelectedSlot().ItemKey == TEXT("WaterBucket"))
			return true;
	}
	if (Params.Key == EKeys::LeftMouseButton && Inventory && Inventory->HasSelectedWateringCan())
	{
		ServerFillContainerFromWaterSource(Target);
		return true;
	}

	return false;
}

bool ABotanicusPlayerController::ShowWaterSourcePrompt(AActor* AimActor) const
{
	const auto* Inventory = WaterInventory(*this);
	const bool bHoldingContainer = Inventory && Inventory->HasSelectedWateringCan();
	if (const auto* HeldHose = GetHeldLakeHose())
	{
		const auto* Lake = Cast<ABotanicusWaterSource>(TraceWaterFixture());
		if (Lake && Lake->IsLake())
			InteractionTargetWidget->SetContextStatus(NSLOCTEXT("BotanicusWater", "ConnectLake", "Clic droit pour raccorder le tuyau au lac"));
		else if (HeldHose->IsLakeHoseBlocked())
			InteractionTargetWidget->SetContextStatus(NSLOCTEXT("BotanicusWater", "HoseBlocked", "Tuyau bloqué : revenez sur vos pas ou lâchez avec un clic droit"));
		else
			InteractionTargetWidget->SetContextStatus(NSLOCTEXT("BotanicusWater", "LayHose", "Déroulez le tuyau jusqu’au lac • Clic droit pour lâcher"));
		return true;
	}
	if (const auto* Outlet = TraceLakeHoseOutlet())
	{
		InteractionTargetWidget->SetContextStatus(Outlet->IsLakeHoseHeld()
			? NSLOCTEXT("BotanicusWater", "HoseAlreadyHeld", "Un autre joueur tient le tuyau")
			: (Outlet->HasLakeHose() || Outlet->HasLooseLakeHose())
				? NSLOCTEXT("BotanicusWater", "RerouteHose", "Clic droit pour reprendre l’embout")
				: NSLOCTEXT("BotanicusWater", "TakeHose", "Clic droit pour prendre le tuyau"));
		return true;
	}
	if (!bHoldingContainer && !Cast<ABotanicusWaterSource>(AimActor) && !Cast<ABotanicusWaterReserveActor>(AimActor))
		return false;

	FHitResult Hit;
	const AActor* Fixture = TraceWaterFixture(&Hit);
	const auto* LakeOrWell = Cast<ABotanicusWaterSource>(Fixture);
	const auto* Reserve = Cast<ABotanicusWaterReserveActor>(Fixture);
	if (!LakeOrWell && !Reserve)
		return false;

	const FText Name = LakeOrWell
		? (LakeOrWell->IsLake() ? NSLOCTEXT("BotanicusWater", "Lake", "Lac") : NSLOCTEXT("BotanicusWater", "WellName", "Puits"))
		: NSLOCTEXT("BotanicusWater", "Tank", "Réserve d’eau");
	const bool bBucket = bHoldingContainer && Inventory->GetSelectedSlot().ItemKey == TEXT("WaterBucket");
	if (LakeOrWell && LakeOrWell->IsMechanicalWell())
	{
		if (LakeOrWell->IsHook(Hit.GetComponent()) && LakeOrWell->IsHookAvailable()
			&& (bBucket || LakeOrWell->HasBucket()))
		{
			InteractionTargetWidget->SetKeyboardPrompt(LakeOrWell->HasBucket()
				? NSLOCTEXT("BotanicusWater", "UnhookBucket", "REPRENDRE LE SEAU")
				: NSLOCTEXT("BotanicusWater", "HookBucket", "ACCROCHER LE SEAU"), Name);
			return true;
		}
		if (LakeOrWell->IsCrank(Hit.GetComponent()) && LakeOrWell->HasBucket())
		{
			InteractionTargetWidget->SetLeftMousePrompt(
				NSLOCTEXT("BotanicusWater", "TurnCrank", "POUR TOURNER LA MANIVELLE"), Name, true);
			return true;
		}
		if (bBucket)
		{
			InteractionTargetWidget->SetContextStatus(
				NSLOCTEXT("BotanicusWater", "FindWellHook", "Visez le crochet et appuyez sur E pour accrocher le seau"));
			return true;
		}
	}
	if (bHoldingContainer)
	{
		InteractionTargetWidget->SetLeftMousePrompt(bBucket
			? NSLOCTEXT("BotanicusWater", "FillBucket", "POUR REMPLIR LE SEAU")
			: NSLOCTEXT("BotanicusWater", "FillCan", "POUR REMPLIR L’ARROSOIR"), Name, false);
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
	if (const auto* Well = Cast<ABotanicusWaterSource>(Source); Well && Well->IsMechanicalWell()
		&& Inventory->GetSelectedSlot().ItemKey == TEXT("WaterBucket"))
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
	APawn* PlayerPawn = GetPawn();
	if (!PlayerPawn || AreRobotEmoteControlsLocked() || IsQuickBarInputBlocked() || ActiveComputerView.IsValid())
		return;

	if (auto* Held = GetHeldLakeHose())
	{
		if (!Source)
		{
			Held->ReleaseLakeHose(*PlayerPawn);
			if (auto* Mode = GetWorld()->GetAuthGameMode<ABotanicusGameMode>())
				Mode->ScheduleInventoryAutosave();
			return;
		}

		const auto* Lake = Cast<ABotanicusWaterSource>(Source);
		FHitResult Hit;
		if (!Lake || !Lake->IsLake() || TraceWaterFixture(&Hit) != Lake)
			return;
		if (!Held->ConnectToLake(*Lake, *PlayerPawn, Hit.ImpactPoint))
		{
			ClientMessage(NSLOCTEXT("BotanicusWater", "HoseCannotConnect", "Approchez-vous de la rive en gardant le tuyau dégagé.").ToString());
			return;
		}
		ClientMessage(NSLOCTEXT("BotanicusWater", "HoseConnected", "La réserve est maintenant alimentée par le lac.").ToString());
	}
	else if (auto* Reserve = Cast<ABotanicusWaterReserveActor>(Source); Reserve && TraceLakeHoseOutlet() == Reserve)
	{
		if (!Reserve->TakeLakeHose(*PlayerPawn))
			return;
	}
	else
	{
		return;
	}

	if (auto* Mode = GetWorld()->GetAuthGameMode<ABotanicusGameMode>())
		Mode->ScheduleInventoryAutosave();
}
