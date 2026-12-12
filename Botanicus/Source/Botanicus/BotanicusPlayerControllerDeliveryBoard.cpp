#include "BotanicusPlayerController.h"

#include "Blueprint/GameViewportSubsystem.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "BotanicusCharacter.h"
#include "Components/BoxComponent.h"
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
	if (!Board || (bPlacement
		? !Board->CanReach(Eye, Hit.ImpactPoint, true)
		: Hit.GetComponent() != Board->DisplaySurface ||
		  Board->DisplaySurface->GetComponentTransform().InverseTransformPosition(Eye).X >= 0.))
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
	const bool bPressed = Params.Event == IE_Pressed;
	if (Params.Key == EKeys::E && Params.Event == IE_Released && bDeliveryNoteConsumesE)
	{
		if (bDeliveryNoteHolding)
			UpdateDeliveryBoardReading();
		CancelDeliveryNoteHold();
		bDeliveryNoteConsumesE = false;
		return true;
	}
	if (Params.Key == EKeys::E && bDeliveryNoteConsumesE && !bPressed)
		return true;
	if (DeliveryBoardDetails)
	{
		if (bPressed && (Params.Key == EKeys::E || Params.Key == EKeys::Escape))
		{
			bDeliveryNoteConsumesE = Params.Key == EKeys::E;
			ClearDeliveryBoardDetails();
			return true;
		}
		if (bPressed && (Params.Key == EKeys::MouseScrollUp || Params.Key == EKeys::MouseScrollDown))
			return DeliveryBoardDetails->ScrollNote(Params.Key == EKeys::MouseScrollDown);
	}
	if (!bDeliveryBoardPlacement)
	{
		if (Params.Key != EKeys::E || !bPressed || bCheckoutContextBlocked || bShowMouseCursor ||
			bQuickBarReorganizationMode || AreRobotEmoteControlsLocked() || !GetPawn())
			return false;
		int32 Slot;
		auto* Board = TraceDeliveryBoard(false, Slot);
		auto* Paper = FindDeliveryBoardNote(Board, Slot);
		if (!Paper || !Board->DetailsWidgetClass)
			return false;
		const double DistanceSquared = FVector::DistSquared(GetPawn()->GetPawnViewLocation(), Paper->GetActorLocation());
		if (DistanceSquared > FMath::Square(Board->NoteOpenDistance))
			return false;
		DeliveryNoteBoard = Board;
		DeliveryNotePaper = Paper;
		DeliveryNoteSlot = Slot;
		DeliveryNoteHoldStarted = GetWorld()->GetTimeSeconds();
		bDeliveryNoteHolding = true;
		bDeliveryNoteConsumesE = true;
		return true;
	}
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
	if (DeliveryBoardDetails)
	{
		DeliveryBoardDetails->BindDeliveryOrder(nullptr, {});
		DeliveryBoardDetails->RemoveFromParent();
		DeliveryBoardDetails = nullptr;
	}
	bDeliveryNoteHolding = false;
	DeliveryNoteBoard.Reset();
	DeliveryNotePaper.Reset();
	DeliveryNoteSlot = INDEX_NONE;
}

void ABotanicusPlayerController::CancelDeliveryNoteHold()
{
	if (bDeliveryNoteHolding)
		ClearDeliveryBoardDetails();
}

ABotanicusDeliveryOrderPaper* ABotanicusPlayerController::FindDeliveryBoardNote(
	ABotanicusDeliveryOrderBoard* Board, int32 Slot) const
{
	FBotanicusDeliveryOrder Order;
	if (!Board || !Board->GetDisplayedOrder(Slot, Order) ||
		(Order.State < EBotanicusDeliveryOrderState::Loading && Order.DeadlineServerSeconds > 0. &&
		 Board->GetOrderManager()->GetRemainingSeconds(Order.Id) <= 0.))
		return nullptr;
	TArray<AActor*> Attached;
	Board->GetAttachedActors(Attached);
	for (AActor* Actor : Attached)
	{
		auto* Paper = Cast<ABotanicusDeliveryOrderPaper>(Actor);
		if (IsValid(Paper) && Paper->OrderId == Order.Id && Paper->Presentation == EBotanicusDeliveryPaperState::OnBoard)
			return Paper;
	}
	return nullptr;
}

void ABotanicusPlayerController::UpdateDeliveryBoardReading()
{
	if (!bDeliveryNoteHolding && !DeliveryBoardDetails)
		return;
	auto* Board = DeliveryNoteBoard.Get();
	auto* Paper = DeliveryNotePaper.Get();
	const APawn* ControlledPawn = GetPawn();
	if (!ControlledPawn || !Paper || FindDeliveryBoardNote(Board, DeliveryNoteSlot) != Paper)
	{
		ClearDeliveryBoardDetails();
		return;
	}

	const auto NoteDistanceSquared = FVector::DistSquared(ControlledPawn->GetPawnViewLocation(), Paper->GetActorLocation());
	if (DeliveryBoardDetails)
	{
		if (!DeliveryBoardDetails->IsInViewport() ||
			NoteDistanceSquared > FMath::Square(FMath::Max(Board->NoteCloseDistance, Board->NoteOpenDistance + 1.f)))
			ClearDeliveryBoardDetails();
		return;
	}

	int32 AimedSlot;
	if (bCheckoutContextBlocked || bShowMouseCursor || bDeliveryBoardPlacement ||
		AreRobotEmoteControlsLocked() || NoteDistanceSquared > FMath::Square(Board->NoteOpenDistance) ||
		TraceDeliveryBoard(false, AimedSlot) != Board || AimedSlot != DeliveryNoteSlot)
	{
		CancelDeliveryNoteHold();
		return;
	}
	if (GetWorld()->GetTimeSeconds() - DeliveryNoteHoldStarted < FMath::Max(.1f, Board->NoteHoldDuration))
		return;

	auto* Details = CreateWidget<UBotanicusDeliveryOrderPaperWidget>(this, Board->DetailsWidgetClass);
	if (!Details)
	{
		CancelDeliveryNoteHold();
		return;
	}
	Details->SetExpandedMode();
	Details->BindDeliveryOrder(Board->GetOrderManager(), Paper->OrderId);
	Details->SetRenderTransformPivot(FVector2D(.5));
	Details->SetVisibility(ESlateVisibility::HitTestInvisible);
	const FVector2D Requested(FMath::Max(1., Board->DetailSize.X), FMath::Max(1., Board->DetailSize.Y));
	const FVector2D PageSize = Requested * (Details->GetExpandedWidth() / Requested.X);
	const FVector2D View = UWidgetLayoutLibrary::GetPlayerScreenWidgetGeometry(this).GetLocalSize();
	const double Fit = View.X > 16. && View.Y > 16.
		? FMath::Min3((View.X - 16.) / Requested.X, (View.Y - 16.) / Requested.Y, 1.)
		: 1.;
	Details->SetRenderScale(FVector2D(Requested.X / PageSize.X * Fit));
	FGameViewportWidgetSlot ViewportSlot;
	ViewportSlot.Anchors = FAnchors(.5f, .5f);
	ViewportSlot.Alignment = FVector2D(.5);
	ViewportSlot.Offsets = FMargin(0.f, 0.f, PageSize.X, PageSize.Y);
	ViewportSlot.ZOrder = 45;
	auto* Viewport = UGameViewportSubsystem::Get();
	if (!Viewport || !Viewport->AddWidgetForPlayer(Details, GetLocalPlayer(), ViewportSlot))
	{
		Details->BindDeliveryOrder(nullptr, {});
		CancelDeliveryNoteHold();
		return;
	}
	DeliveryBoardDetails = Details;
	bDeliveryNoteHolding = false;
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

bool ABotanicusPlayerController::UpdateDeliveryBoardContext(AActor* TargetActor, AActor*& OutlineTarget)
{
	const bool bTargetsBoard = TargetActor && TargetActor->IsA<ABotanicusDeliveryOrderBoard>();
	auto* HeldPaper = bTargetsBoard || bDeliveryBoardPlacement ? FindHeldDeliveryPaper() : nullptr;
	if (bDeliveryBoardPlacement && (!HeldPaper || AreRobotEmoteControlsLocked()))
		CancelDeliveryBoardPlacement();

	if (!bTargetsBoard)
	{
		SetDeliveryBoardPreview(nullptr);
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
		if (bOccupied)
			InteractionTargetWidget->SetContextStatus(LOCTEXT("Occupied", "Emplacement occupé"));
		else if (Slot != INDEX_NONE && bCanDisplay)
			InteractionTargetWidget->SetLeftMousePrompt(LOCTEXT("Confirm", "Afficher la commande"), BoardName, false);
		else
			InteractionTargetWidget->SetContextStatus(LOCTEXT("SelectSlot", "Visez un emplacement libre"));
		return true;
	}

	auto* Note = bOccupied ? FindDeliveryBoardNote(Board, Slot) : nullptr;
	if (DeliveryBoardDetails)
	{
		InteractionTargetWidget->ClearTarget();
		return true;
	}
	if (Note && Board->DetailsWidgetClass && GetPawn() &&
		FVector::DistSquared(GetPawn()->GetPawnViewLocation(), Note->GetActorLocation()) <= FMath::Square(Board->NotePromptDistance))
	{
		OutlineTarget = Note;
		InteractionTargetWidget->SetKeyboardPrompt(LOCTEXT("HoldRead", "Maintenir E pour lire la note"), BoardName);
		if (bDeliveryNoteHolding && DeliveryNotePaper.Get() == Note)
			InteractionTargetWidget->SetHoldProgress((GetWorld()->GetTimeSeconds() - DeliveryNoteHoldStarted) /
				FMath::Max(.1f, Board->NoteHoldDuration));
	}
	else if (Board && bHasOrder)
		InteractionTargetWidget->SetContextStatus(LOCTEXT("Start", "A pour afficher la commande sur le tableau"));
	else
		InteractionTargetWidget->ClearTarget();
	return true;
}

#undef LOCTEXT_NAMESPACE

