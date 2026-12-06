#include "Deliveroohrooh/BotanicusDeliveryOrderActors.h"

#include "BotanicusCharacter.h"
#include "BotanicusGameMode.h"
#include "BotanicusPlayerController.h"
#include "Components/BoxComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/WidgetComponent.h"
#include "Deliveroohrooh/BotanicusDeliveryOrderManager.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/GameStateBase.h"
#include "Net/UnrealNetwork.h"
#include "UI/BotanicusDeliveryOrderPaperWidget.h"
#include "UObject/ConstructorHelpers.h"

using EPaperState = EBotanicusDeliveryPaperState;

ABotanicusDeliveryOrderPaper::ABotanicusDeliveryOrderPaper()
{
	bUseBlueprintAppearance = true;
	bAlwaysRelevant = true;
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;

	PaperVisual = CreateDefaultSubobject<USceneComponent>(TEXT("PaperVisual"));
	PaperVisual->SetupAttachment(SceneRoot);
	Mesh->SetupAttachment(PaperVisual);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	Mesh->SetStaticMesh(Cylinder.Object);
	Mesh->SetRelativeRotation(FRotator(90., 0., 0.));
	Mesh->SetRelativeScale3D(FVector(.047, .047, .25));
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GroundPickupVolume = CreateDefaultSubobject<UBoxComponent>(TEXT("GroundPickupVolume"));
	GroundPickupVolume->SetupAttachment(SceneRoot);
	GroundPickupVolume->SetBoxExtent(FVector(17., 12., 10.));
	GroundPickupVolume->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GroundPickupVolume->SetCollisionResponseToAllChannels(ECR_Ignore);
	GroundPickupVolume->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);

	UnrolledMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PapierDeroule"));
	UnrolledMesh->SetupAttachment(PaperVisual);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	UnrolledMesh->SetStaticMesh(Cube.Object);
	UnrolledMesh->SetRelativeScale3D(FVector(.003, .27, .35));
	UnrolledMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	UnrolledMesh->SetVisibility(false);

	LeftHandGrip->SetupAttachment(PaperVisual);
	RightHandGrip->SetupAttachment(PaperVisual);
	LeftHandGrip->SetRelativeLocationAndRotation(FVector(0., -13., -9.), FRotator(60.05, 46.32, -79.23));
	RightHandGrip->SetRelativeLocationAndRotation(FVector(0., 13., -9.), FRotator(-56.43, 148.97, -58.95));

	ContentSurface = CreateDefaultSubobject<UWidgetComponent>(TEXT("ContentSurface"));
	ContentSurface->SetupAttachment(PaperVisual);
	ContentSurface->SetWidgetSpace(EWidgetSpace::World);
	ContentSurface->SetWidgetClass(UBotanicusDeliveryOrderPaperWidget::StaticClass());
	ContentSurface->SetDrawSize(FVector2D(640, 820));
	ContentSurface->SetRelativeLocationAndRotation(FVector(-.19, 0., 0.), FRotator(0., 180., 0.));
	ContentSurface->SetRelativeScale3D(FVector(.041));
	ContentSurface->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ContentSurface->SetGenerateOverlapEvents(false);
	ContentSurface->SetWindowFocusable(false);
	ContentSurface->SetTickWhenOffscreen(true);
	ContentSurface->SetRedrawTime(.05f);
	ContentSurface->SetVisibility(false);
}

void ABotanicusDeliveryOrderPaper::BeginPlay()
{
	Super::BeginPlay();
	UnrolledMeshScale = UnrolledMesh->GetRelativeScale3D();
	OnRep_OnGround();
	OnRep_Presentation();
}

void ABotanicusDeliveryOrderPaper::EndPlay(const EEndPlayReason::Type Reason)
{
	SetPoseReader(nullptr);
	Super::EndPlay(Reason);
}

void ABotanicusDeliveryOrderPaper::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ABotanicusDeliveryOrderPaper, OrderId);
	DOREPLIFETIME(ABotanicusDeliveryOrderPaper, PaperId);
	DOREPLIFETIME(ABotanicusDeliveryOrderPaper, Reading);
	DOREPLIFETIME(ABotanicusDeliveryOrderPaper, bOnGround);
}

bool ABotanicusDeliveryOrderPaper::CarryWithPigeon(ABotanicusDeliveryOrderPigeon& Pigeon)
{
	if (!HasAuthority())
		return false;
	auto* PreviousReader = Cast<ABotanicusCharacter>(GetAttachParentActor());
	if (!AttachToComponent(Pigeon.PaperSocket, FAttachmentTransformRules::SnapToTargetNotIncludingScale))
		return false;
	if (PreviousReader)
		PreviousReader->OnDestroyed.RemoveDynamic(this, &ABotanicusDeliveryOrderPaper::OnCarrierDestroyed);
	PendingPlacement.Reset();
	SetOwner(nullptr);
	SetActorRelativeTransform(OnPigeonTransform);
	bOnGround = false;
	OnRep_OnGround();
	ChangePresentation(EPaperState::Rolled, false);
	return true;
}

bool ABotanicusDeliveryOrderPaper::GiveTo(ABotanicusCharacter& Character)
{
	if (!HasAuthority() || !AttachToComponent(Character.GetMesh(),
		FAttachmentTransformRules::SnapToTargetNotIncludingScale, TEXT("hand_r")))
		return false;
	SetOwner(&Character);
	SetActorRelativeTransform(InHandTransform);
	Character.OnDestroyed.AddUniqueDynamic(this, &ABotanicusDeliveryOrderPaper::OnCarrierDestroyed);
	bOnGround = false;
	OnRep_OnGround();
	ChangePresentation(EPaperState::Rolled, false);
	return true;
}

void ABotanicusDeliveryOrderPaper::PutDown(ABotanicusCharacter& Character)
{
	if (!HasAuthority() || GetAttachParentActor() != &Character || PendingPlacement.IsValid())
		return;

	if (Reading.State == EPaperState::Unrolled || GetUnrollAlpha() > 0.f)
	{
		PendingPlacement = &Character;
		if (Reading.State != EPaperState::Rolled)
			ChangePresentation(EPaperState::Rolled, true);
		return;
	}
	FinishPutDown(Character);
}

void ABotanicusDeliveryOrderPaper::FinishPutDown(ABotanicusCharacter& Character)
{
	if (GetAttachParentActor() != &Character)
		return;
	const FVector Near = Character.GetActorLocation() + Character.GetActorForwardVector() * 55.;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(DeliveryOrderPaperGround), false, &Character);
	FHitResult Hit;
	if (!GetWorld()->LineTraceSingleByChannel(Hit, Near, Near - FVector(0., 0., 200.), ECC_Visibility, Query)
		|| Hit.ImpactNormal.Z < .6)
		return;

	Character.OnDestroyed.RemoveDynamic(this, &ABotanicusDeliveryOrderPaper::OnCarrierDestroyed);
	DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	SetOwner(nullptr);
	SetActorLocationAndRotation(Hit.ImpactPoint + FVector(0., 0., 4.),
		FRotator(0., Character.GetActorRotation().Yaw, 0.));
	bOnGround = true;
	OnRep_OnGround();
	ChangePresentation(EPaperState::Rolled, false);
}

FTransform ABotanicusDeliveryOrderPaper::GetRecoveryTransform(const AActor& Carrier) const
{
	const FVector Start = Carrier.GetActorLocation();
	FCollisionQueryParams Query(SCENE_QUERY_STAT(DeliveryOrderPaperGround), false, &Carrier);
	Query.AddIgnoredActor(this);
	FHitResult Hit;
	if (GetWorld()->LineTraceSingleByChannel(Hit, Start, Start - FVector(0., 0., 350.), ECC_Visibility, Query))
		return FTransform(FRotator::ZeroRotator, Hit.ImpactPoint + FVector(0., 0., 4.));
	return FTransform(FRotator::ZeroRotator, Start);
}

void ABotanicusDeliveryOrderPaper::RestoreOnGround(const FTransform& Transform)
{
	if (!HasAuthority())
		return;
	if (auto* Reader = Cast<ABotanicusCharacter>(GetAttachParentActor()))
		Reader->OnDestroyed.RemoveDynamic(this, &ABotanicusDeliveryOrderPaper::OnCarrierDestroyed);
	PendingPlacement.Reset();
	DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	SetOwner(nullptr);
	SetActorTransform(Transform, false, nullptr, ETeleportType::TeleportPhysics);
	bOnGround = true;
	OnRep_OnGround();
	ChangePresentation(EPaperState::Rolled, false);
}

void ABotanicusDeliveryOrderPaper::OnCarrierDestroyed(AActor* FormerCarrier)
{
	if (HasAuthority() && FormerCarrier)
		RestoreOnGround(GetRecoveryTransform(*FormerCarrier));
}

void ABotanicusDeliveryOrderPaper::ReleaseForDisconnect(ABotanicusCharacter& Character)
{
	if (GetAttachParentActor() == &Character)
		OnCarrierDestroyed(&Character);
}

bool ABotanicusDeliveryOrderPaper::RestoreToHand(ABotanicusCharacter& Character, bool bUnrolled)
{
	if (!GiveTo(Character))
		return false;
	if (bUnrolled)
		ChangePresentation(EPaperState::Unrolled, false);
	return true;
}

void ABotanicusDeliveryOrderPaper::OnRep_OnGround()
{
	Mesh->SetSimulatePhysics(false);
	GroundPickupVolume->SetCollisionEnabled(bOnGround ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
}

void ABotanicusDeliveryOrderPaper::OnRep_AttachmentReplication()
{
	Super::OnRep_AttachmentReplication();
	if (HasActorBegunPlay())
		ApplyReadingVisuals();
}

bool ABotanicusDeliveryOrderPaper::CanInteract_Implementation(AActor* Interactor) const
{
	const auto* Pawn = Cast<ABotanicusCharacter>(Interactor);
	return bOnGround && Pawn && FVector::DistSquared(Pawn->GetPawnViewLocation(), GetActorLocation())
		<= FMath::Square(InteractionDistance);
}

void ABotanicusDeliveryOrderPaper::Interact_Implementation(AActor* Interactor)
{
	auto* Pawn = Cast<ABotanicusCharacter>(Interactor);
	auto* Controller = Pawn ? Pawn->GetController<ABotanicusPlayerController>() : nullptr;
	if (HasAuthority() && Controller && CanInteract_Implementation(Interactor) && Controller->CanReceiveDeliveryPaper())
		GiveTo(*Pawn);
}

bool ABotanicusDeliveryOrderPaper::BindOrder(FGuid Id)
{
	if (!HasAuthority() || (OrderId.IsValid() && OrderId != Id))
		return false;
	auto* Manager = ABotanicusDeliveryOrderManager::Find(GetWorld());
	FBotanicusDeliveryOrder Order;
	if (!Manager || !Manager->GetOrder(Id, Order) || !Manager->RegisterPaper(Id, this))
		return false;
	OrderId = Id;
	PaperId = Order.PaperId;
	ForceNetUpdate();
	return true;
}

bool ABotanicusDeliveryOrderPaper::ReadOrder(FBotanicusDeliveryOrder& OutOrder) const
{
	const auto* Manager = ABotanicusDeliveryOrderManager::Find(GetWorld());
	return Manager && Manager->GetOrder(OrderId, OutOrder);
}

FText ABotanicusDeliveryOrderPaper::GetTimer(FLinearColor& Color) const
{
	const auto* Manager = ABotanicusDeliveryOrderManager::Find(GetWorld());
	return Manager ? Manager->GetTimerText(OrderId, Color) : FText::GetEmpty();
}

double ABotanicusDeliveryOrderPaper::GetPaperServerTime() const
{
	const auto* State = GetWorld()->GetGameState<AGameStateBase>();
	return State ? State->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
}

float ABotanicusDeliveryOrderPaper::GetTransitionDuration() const
{
	return FMath::Max(.05f, Reading.State == EPaperState::Rolled ? CloseSeconds : OpenSeconds);
}

float ABotanicusDeliveryOrderPaper::GetUnrollAlpha() const
{
	const float Target = Reading.State == EPaperState::Rolled ? 0.f : 1.f;
	if (!Reading.bAnimated)
		return Target;
	const float Elapsed = static_cast<float>(GetPaperServerTime() - Reading.StartedAt);
	const float Progress = FMath::SmoothStep(0.f, 1.f, Elapsed / GetTransitionDuration());
	return FMath::Lerp(Reading.StartAlpha, Target, Progress);
}

void ABotanicusDeliveryOrderPaper::ToggleReading(const ABotanicusCharacter& Reader)
{
	if (!HasAuthority() || GetAttachParentActor() != &Reader || PendingPlacement.IsValid() ||
		Reading.State == EPaperState::OnBoard ||
		(Reading.bAnimated && GetPaperServerTime() < Reading.StartedAt + GetTransitionDuration()))
		return;

	SetPresentation(Reading.State == EPaperState::Rolled ? EPaperState::Unrolled : EPaperState::Rolled);
}

void ABotanicusDeliveryOrderPaper::PrepareForBoard(const ABotanicusCharacter& Reader)
{
	if (HasAuthority() && GetAttachParentActor() == &Reader && Reading.State == EPaperState::Unrolled &&
		!PendingPlacement.IsValid())
		ChangePresentation(EPaperState::Rolled, true);
}

bool ABotanicusDeliveryOrderPaper::IsReadyForBoard() const
{
	return Reading.State == EPaperState::Rolled && !PendingPlacement.IsValid() &&
		GetUnrollAlpha() <= UE_KINDA_SMALL_NUMBER;
}

bool ABotanicusDeliveryOrderPaper::MountOnBoard(ABotanicusDeliveryOrderBoard& Board, int32 Slot)
{
	if (!HasAuthority())
		return false;
	auto* Previous = Cast<ABotanicusCharacter>(GetAttachParentActor());
	if (!AttachToComponent(Board.PaperAnchors, FAttachmentTransformRules::KeepWorldTransform))
		return false;
	if (Previous)
		Previous->OnDestroyed.RemoveDynamic(this, &ABotanicusDeliveryOrderPaper::OnCarrierDestroyed);
	SetOwner(nullptr);
	SetActorRelativeTransform(Board.GetSlotTransform(Slot).GetRelativeTransform(Board.PaperAnchors->GetComponentTransform()));
	bOnGround = false;
	OnRep_OnGround();
	ChangePresentation(EPaperState::OnBoard, false);
	return true;
}

void ABotanicusDeliveryOrderPaper::SetPresentation(EPaperState State)
{
	if (!HasAuthority() || Reading.State == State || State == EPaperState::OnBoard || Reading.State == EPaperState::OnBoard)
		return;
	if (State == EPaperState::Unrolled)
	{
		FBotanicusDeliveryOrder Order;
		if (!Cast<ABotanicusCharacter>(GetAttachParentActor()) || !ReadOrder(Order)
			|| Order.PaperId != PaperId || Order.State < EBotanicusDeliveryOrderState::Collected
			|| Order.State >= EBotanicusDeliveryOrderState::Completed
			|| (Order.State < EBotanicusDeliveryOrderState::Loading && Order.DeadlineServerSeconds <= GetPaperServerTime()))
			return;
	}
	ChangePresentation(State, true);
}

void ABotanicusDeliveryOrderPaper::ChangePresentation(EPaperState State, bool bAnimate)
{
	const float StartAlpha = GetUnrollAlpha();
	Reading.State = State;
	Reading.StartAlpha = StartAlpha;
	Reading.StartedAt = GetPaperServerTime();
	Reading.bAnimated = bAnimate;
	OnRep_Presentation();
	ForceNetUpdate();
	if (OrderId.IsValid())
		if (auto* Mode = GetWorld()->GetAuthGameMode<ABotanicusGameMode>())
			Mode->ScheduleInventoryAutosave();
}

void ABotanicusDeliveryOrderPaper::OnRep_Presentation()
{
	const bool bChanged = Presentation != Reading.State;
	Presentation = Reading.State;
	if (!HasActorBegunPlay())
		return;
	ApplyReadingVisuals();
	SetActorTickEnabled(Reading.State != EPaperState::Rolled || Reading.bAnimated);
	if (bChanged)
		OnPaperPresentationChanged(Presentation);
}

void ABotanicusDeliveryOrderPaper::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	ApplyReadingVisuals();
	if (Reading.State == EPaperState::Rolled && GetUnrollAlpha() <= UE_KINDA_SMALL_NUMBER)
	{
		if (auto* Character = PendingPlacement.Get())
		{
			PendingPlacement.Reset();
			FinishPutDown(*Character);
		}
		SetActorTickEnabled(false);
	}
}

void ABotanicusDeliveryOrderPaper::SetPoseReader(ABotanicusCharacter* Reader)
{
	if (PoseReader.Get() == Reader)
		return;
	if (auto* Old = PoseReader.Get())
		Old->UpdateDeliveryPaperGrip(this, false);
	PoseReader = Reader;
	if (Reader)
		Reader->UpdateDeliveryPaperGrip(this, true);
}

FBotanicusHeldItemPose ABotanicusDeliveryOrderPaper::GetReadingGrip() const
{
	FBotanicusHeldItemPose Pose;
	const float Alpha = GetUnrollAlpha();
	if (Alpha > UE_KINDA_SMALL_NUMBER && PoseReader.IsValid())
	{
		Pose.Left = LeftHandGrip->GetComponentTransform();
		Pose.Right = RightHandGrip->GetComponentTransform();
		Pose.LeftInfluence = Alpha;
		Pose.RightInfluence = Alpha;
		Pose.LeftLayerInfluence = Alpha;
		Pose.RightLayerInfluence = Alpha;
		Pose.FingerGrip = EBotanicusFingerGrip::Flat;
	}
	return Pose;
}

void ABotanicusDeliveryOrderPaper::ApplyReadingVisuals()
{
	const float Alpha = GetUnrollAlpha();
	auto* Reader = Cast<ABotanicusCharacter>(GetAttachParentActor());
	const bool bHolding = Reader && Reading.State != EPaperState::OnBoard;
	const bool bLocal = bHolding && Reader->IsLocallyControlled();
	const bool bSuppressed = bHolding && (Reader->IsUsingOrderComputer() || Reader->IsRobotEmotePlaying());
	SetPoseReader(bHolding && !bSuppressed && Alpha > UE_KINDA_SMALL_NUMBER ? Reader : nullptr);

	if (bHolding && Alpha > UE_KINDA_SMALL_NUMBER)
	{
		FTransform Reference(FRotator(0., Reader->GetActorRotation().Yaw, 0.), Reader->GetActorLocation());
		FTransform Unfold = UnrolledWorldTransform;
		if (bLocal)
		{
			if (auto* PC = Reader->GetController<APlayerController>())
			{
				FVector Eye;
				FRotator View;
				PC->GetPlayerViewPoint(Eye, View);
				Reference = FTransform(View, Eye);
				Unfold = UnrolledFirstPersonTransform;
			}
		}

		FTransform Blend;
		Blend.Blend(GetActorTransform(), Unfold * Reference, Alpha);
		PaperVisual->SetWorldTransform(Blend);
	}
	else
		PaperVisual->SetRelativeTransform(FTransform::Identity);

	Mesh->SetVisibility(!bSuppressed && Alpha < .54f);
	UnrolledMesh->SetRelativeScale3D(UnrolledMeshScale * FVector(1., FMath::Lerp(.08f, 1.f, Alpha), 1.));
	UnrolledMesh->SetVisibility(!bSuppressed && Alpha > .12f);
	const bool bShowContent = GetNetMode() != NM_DedicatedServer && !bSuppressed && Alpha > .80f
		&& (bLocal || Reading.State == EPaperState::OnBoard);
	ContentSurface->SetVisibility(bShowContent);
	if (bShowContent)
	{
		if (!ContentManager.IsValid())
			ContentManager = ABotanicusDeliveryOrderManager::Find(GetWorld());
		ContentSurface->InitWidget();
		if (auto* Widget = Cast<UBotanicusDeliveryOrderPaperWidget>(ContentSurface->GetUserWidgetObject()))
		{
			Widget->SetCompactMode(Reading.State == EPaperState::OnBoard);
			Widget->BindDeliveryOrder(ContentManager.Get(), OrderId);
			Widget->RefreshCountdown();
			Widget->SetRenderOpacity(FMath::SmoothStep(.80f, 1.f, Alpha));
		}
	}
}
