#include "BotanicusPlayerController.h"

#include "Blueprint/WidgetLayoutLibrary.h"
#include "BotanicusCharacter.h"
#include "Components/StaticMeshComponent.h"
#include "Deliveroohrooh/BotanicusDeliveryOrderActors.h"
#include "Deliveroohrooh/BotanicusDeliveryOrderManager.h"
#include "Engine/StaticMeshActor.h"
#include "InputKeyEventArgs.h"
#include "UI/BotanicusDeliveryOrderPaperWidget.h"
#include "UI/BotanicusInteractionTargetWidget.h"
#include "Visuals/BotanicusJuiceWorldSubsystem.h"

#define LOCTEXT_NAMESPACE "DeliveroohroohBoard"

ABotanicusDeliveryOrderBoard* ABotanicusPlayerController::TraceDeliveryBoard(bool bPlacement, int32& Slot) const
{
	Slot = INDEX_NONE;
	const APawn* ControlledPawn = GetPawn();
	if (!ControlledPawn)
		return nullptr;

	FVector Eye;
	FRotator View;
	GetPlayerViewPoint(Eye, View);
	FCollisionQueryParams Query(SCENE_QUERY_STAT(DeliveryOrderBoardAim), false, ControlledPawn);
	FHitResult Hit;
	if (!GetWorld()->LineTraceSingleByChannel(Hit, Eye, Eye + View.Vector() * 1000., ECC_Visibility, Query))
		return nullptr;
	auto* Board = Cast<ABotanicusDeliveryOrderBoard>(Hit.GetActor());
	if (!Board || !Board->CanReach(Eye, Hit.ImpactPoint, bPlacement))
		return nullptr;
	Slot = Board->ResolveSlot(Hit.ImpactPoint);
	return Board;
}

bool ABotanicusPlayerController::TryBeginDeliveryBoardPlacement()
{
	if (bDeliveryBoardPlacement)
	{
		CancelDeliveryBoardPlacement();
		return true;
	}

	int32 Slot;
	auto* Board = TraceDeliveryBoard(true, Slot);
	if (!Board)
		return false;

	bDeliveryBoardPlacement = true;
	ServerSetDeliveryBoardPlacement(Board);
	return true;
}

bool ABotanicusPlayerController::HandleDeliveryBoardInput(const FInputKeyEventArgs& Params)
{
	if (!bDeliveryBoardPlacement)
		return false;
	if (Params.Key == EKeys::RightMouseButton || Params.Key == EKeys::Escape)
	{
		if (Params.Event == IE_Pressed)
			CancelDeliveryBoardPlacement();
		return true;
	}
	if (Params.Key != EKeys::LeftMouseButton)
		return false;
	if (Params.Event == IE_Pressed)
	{
		int32 Slot;
		if (auto* Board = TraceDeliveryBoard(true, Slot); Board && Slot != INDEX_NONE)
			ServerDisplayDeliveryPaper(Board, Slot);
	}
	return true;
}

void ABotanicusPlayerController::CancelDeliveryBoardPlacement()
{
	bDeliveryBoardPlacement = false;
	ServerSetDeliveryBoardPlacement(nullptr);
	SetDeliveryBoardPreview(nullptr);
}

void ABotanicusPlayerController::ServerSetDeliveryBoardPlacement_Implementation(ABotanicusDeliveryOrderBoard* Board)
{
	ServerBoardPlacementPaper.Reset();
	if (!Board || AreRobotEmoteControlsLocked() || bFurnitureMoveModeActive || bQuickBarReorganizationMode)
		return;
	auto* Holder = Cast<ABotanicusCharacter>(GetPawn());
	auto* Paper = FindHeldDeliveryPaper();
	int32 Slot;
	if (Holder && !Holder->IsUsingOrderComputer() && Paper && TraceDeliveryBoard(true, Slot) == Board)
	{
		ServerBoardPlacementPaper = Paper;
		Paper->PrepareForBoard(*Holder);
	}
}

void ABotanicusPlayerController::ServerDisplayDeliveryPaper_Implementation(ABotanicusDeliveryOrderBoard* Board, int32 Slot)
{
	auto* Holder = Cast<ABotanicusCharacter>(GetPawn());
	auto* Paper = ServerBoardPlacementPaper.Get();
	int32 AimedSlot;
	if (!IsValid(Board) || !Holder || Holder->IsUsingOrderComputer() || AreRobotEmoteControlsLocked() ||
		bFurnitureMoveModeActive || !Paper || Paper != FindHeldDeliveryPaper() ||
		TraceDeliveryBoard(true, AimedSlot) != Board || AimedSlot != Slot || !Paper->IsReadyForBoard())
		return;

	auto* Orders = Board->GetOrderManager();
	if (Orders && Orders->TryDisplayOrder(*Board, *Paper, *Holder, Slot))
	{
		ServerBoardPlacementPaper.Reset();
		ClientMessage(LOCTEXT("Activated", "Commande Deliveroohrooh activée").ToString());
	}
	else if (FBotanicusDeliveryOrder Existing; Board->GetDisplayedOrder(Slot, Existing))
		ClientMessage(LOCTEXT("SlotOccupied", "Cet emplacement est déjà occupé.").ToString());
}

void ABotanicusPlayerController::SetDeliveryBoardPreview(ABotanicusDeliveryOrderBoard* Board, int32 Slot, bool bValid)
{
	if (!Board || Slot < 0 || !Board->PreviewMesh)
	{
		if (DeliveryBoardPreview)
			DeliveryBoardPreview->SetActorHiddenInGame(true);
		return;
	}

	if (!DeliveryBoardPreview)
	{
		FActorSpawnParameters Spawn;
		Spawn.Owner = this;
		Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		DeliveryBoardPreview = GetWorld()->SpawnActor<AStaticMeshActor>(Spawn);
		if (!DeliveryBoardPreview)
			return;
		DeliveryBoardPreview->SetReplicates(false);
		DeliveryBoardPreview->SetActorEnableCollision(false);
		DeliveryBoardPreview->Tags.AddUnique(TEXT("BotanicusPlacementPreview"));
		DeliveryBoardPreview->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
		DeliveryBoardPreview->GetStaticMeshComponent()->SetCastShadow(false);
	}

	auto* Mesh = DeliveryBoardPreview->GetStaticMeshComponent();
	Mesh->SetStaticMesh(Board->PreviewMesh);
	FTransform Transform = Board->GetSlotTransform(Slot);
	Transform.AddToTranslation(Board->GetActorForwardVector() * -1.5);
	Transform.SetScale3D(Transform.GetScale3D() * FVector(.004, Board->SlotSize.X / 100., Board->SlotSize.Y / 100.));
	DeliveryBoardPreview->SetActorTransform(Transform);
	DeliveryBoardPreview->SetActorHiddenInGame(false);

	auto* Juice = GetWorld()->GetSubsystem<UBotanicusJuiceWorldSubsystem>();
	auto* Material = bValid ? Board->ValidPreviewMaterial.Get() : Board->InvalidPreviewMaterial.Get();
	if (Material)
	{
		if (Juice)
			Juice->ClearPlacementHologram(DeliveryBoardPreview);
		Mesh->SetMaterial(0, Material);
	}
	else if (!Juice || !Juice->SetPlacementHologram(DeliveryBoardPreview, bValid))
		Mesh->SetMaterial(0, nullptr);
}

void ABotanicusPlayerController::ClearDeliveryBoardDetails()
{
	if (!DeliveryBoardDetails || !DeliveryBoardDetails->IsInViewport())
		return;
	DeliveryBoardDetails->BindDeliveryOrder(nullptr, {});
	DeliveryBoardDetails->RemoveFromParent();
}

void ABotanicusPlayerController::ClearDeliveryBoardContext()
{
	ClearDeliveryBoardDetails();
	if (IsValid(DeliveryBoardPreview))
	{
		if (auto* Juice = GetWorld()->GetSubsystem<UBotanicusJuiceWorldSubsystem>())
			Juice->ClearPlacementHologram(DeliveryBoardPreview);
		DeliveryBoardPreview->Destroy();
		DeliveryBoardPreview = nullptr;
	}
}

bool ABotanicusPlayerController::UpdateDeliveryBoardContext(AActor* TargetActor)
{
	const bool bTargetsBoard = TargetActor && TargetActor->IsA<ABotanicusDeliveryOrderBoard>();
	auto* HeldPaper = bTargetsBoard || bDeliveryBoardPlacement ? FindHeldDeliveryPaper() : nullptr;
	if (bDeliveryBoardPlacement && (!HeldPaper || AreRobotEmoteControlsLocked()))
		CancelDeliveryBoardPlacement();

	if (!bTargetsBoard)
	{
		SetDeliveryBoardPreview(nullptr);
		ClearDeliveryBoardDetails();
		return false;
	}

	int32 Slot;
	auto* Board = TraceDeliveryBoard(bDeliveryBoardPlacement, Slot);
	FBotanicusDeliveryOrder Displayed;
	const bool bOccupied = Board && Slot != INDEX_NONE && Board->GetDisplayedOrder(Slot, Displayed);
	FBotanicusDeliveryOrder HeldOrder;
	const bool bHasOrder = HeldPaper && HeldPaper->ReadOrder(HeldOrder) &&
		HeldOrder.State == EBotanicusDeliveryOrderState::Collected;
	const bool bShowPreview = Board && Slot != INDEX_NONE && bHasOrder && (bDeliveryBoardPlacement || !bOccupied);
	const bool bCanDisplay = !bOccupied && (!bDeliveryBoardPlacement || (HeldPaper && HeldPaper->IsReadyForBoard()));
	SetDeliveryBoardPreview(bShowPreview ? Board : nullptr, Slot, bCanDisplay);

	const auto BoardName = LOCTEXT("BoardName", "Tableau Deliveroohrooh");
	if (bDeliveryBoardPlacement && Board && bHasOrder)
	{
		ClearDeliveryBoardDetails();
		if (bOccupied)
			InteractionTargetWidget->SetContextStatus(LOCTEXT("Occupied", "Emplacement occupé"));
		else if (Slot != INDEX_NONE && bCanDisplay)
			InteractionTargetWidget->SetLeftMousePrompt(LOCTEXT("Confirm", "Afficher la commande"), BoardName, false);
		else
			InteractionTargetWidget->SetContextStatus(LOCTEXT("SelectSlot", "Visez un emplacement libre"));
		return true;
	}

	if (Board && bOccupied && Board->DetailsWidgetClass)
	{
		if (!DeliveryBoardDetails || DeliveryBoardDetails->GetClass() != Board->DetailsWidgetClass)
		{
			ClearDeliveryBoardDetails();
			DeliveryBoardDetails = CreateWidget<UBotanicusDeliveryOrderPaperWidget>(this, Board->DetailsWidgetClass);
		}
		if (DeliveryBoardDetails)
		{
			int32 Width = 0, Height = 0;
			GetViewportSize(Width, Height);
			const float DPI = FMath::Max(.01f, UWidgetLayoutLibrary::GetViewportScale(this));
			const FVector2D ViewSize(Width / DPI, Height / DPI);
			FVector2D Screen;
			const bool bHasProjection = ProjectWorldLocationToScreen(Board->GetDetailLocation(Slot), Screen, true);
			if (!bHasProjection)
				Screen = FVector2D(Width * .56, Height * .5);
			const FVector2D Requested(FMath::Max(1., Board->DetailSize.X), FMath::Max(1., Board->DetailSize.Y));
			const double Scale = FMath::Clamp(FMath::Min((ViewSize.X - 16.) / Requested.X, (ViewSize.Y - 16.) / Requested.Y), .1, 1.);
			const auto Fit = Requested * Scale;
			const FVector2D Position(
				FMath::Clamp(Screen.X / DPI, 8., FMath::Max(8., ViewSize.X - Fit.X - 8.)),
				FMath::Clamp(Screen.Y / DPI - Fit.Y * .5, 8., FMath::Max(8., ViewSize.Y - Fit.Y - 8.)));
			if (!DeliveryBoardDetails->IsInViewport())
			{
				DeliveryBoardDetails->AddToPlayerScreen(45);
				DeliveryBoardDetails->SetRenderTransformPivot(FVector2D::ZeroVector);
				DeliveryBoardDetails->SetVisibility(ESlateVisibility::HitTestInvisible);
			}
			DeliveryBoardDetails->SetDesiredSizeInViewport(Requested);
			DeliveryBoardDetails->SetRenderScale(FVector2D(Scale));
			DeliveryBoardDetails->SetPositionInViewport(Position, false);
			DeliveryBoardDetails->BindDeliveryOrder(Board->GetOrderManager(), Displayed.Id);
			InteractionTargetWidget->ClearTarget();
			return true;
		}
	}

	ClearDeliveryBoardDetails();
	if (Board && bHasOrder)
		InteractionTargetWidget->SetContextStatus(LOCTEXT("Start", "A pour afficher la commande sur le tableau"));
	else
		InteractionTargetWidget->ClearTarget();
	return true;
}

#undef LOCTEXT_NAMESPACE

