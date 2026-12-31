// Copyright Epic Games, Inc. All Rights Reserved.

#include "IllegalTrade/BotanicusIllegalPreparationTableActor.h"

#include "Audio/BotanicusAudioWorldSubsystem.h"
#include "BotanicusCharacter.h"
#include "BotanicusPlayerController.h"
#include "BotanicusGameMode.h"
#include "Catalog/BotanicusItemCatalogSubsystem.h"
#include "Components/AudioComponent.h"
#include "Components/BoxComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "IllegalTrade/BotanicusIllegalTradeSettings.h"
#include "Net/UnrealNetwork.h"
#include "QuickBar/BotanicusQuickBarComponent.h"
#include "KismetProceduralMeshLibrary.h"
#include "ProceduralMeshComponent.h"
#include "StaticMeshResources.h"
#include "Sound/SoundBase.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Visuals/BotanicusPlacementJuiceSettings.h"
#include "UObject/ConstructorHelpers.h"

#define LOCTEXT_NAMESPACE "BotanicusIllegalPreparation"

namespace
{
constexpr float FlowerDropHeight = 38.0f;
const FVector2D LeafLandings[] = {{-6.0, -2.0}, {3.0, 3.0}, {-2.0, 5.0}, {6.0, -3.0}, {0.0, -4.0}, {0.0, 0.0}};
constexpr float LeafFlightFraction = 0.22f;
constexpr float FirstLeafRelease = 0.08f;
constexpr float LeafReleaseInterval = 0.135f;
constexpr float PouchSetDownTime = 0.24f;
constexpr float PouchOpeningTime = 0.26f;
constexpr float PouchClosingTime = 0.30f;
constexpr float LeafPackingInterval = 0.115f;
constexpr float LeafPackingTravel = 0.40f;
constexpr float LeafMouthFraction = 0.72f;
constexpr float LeafPackingStart = PouchSetDownTime + PouchOpeningTime;
constexpr float LeafPackingEnd = LeafPackingStart + LeafPackingInterval * (UE_ARRAY_COUNT(LeafLandings) - 1) + LeafPackingTravel;
constexpr float BaggingDuration = LeafPackingEnd + PouchClosingTime;
constexpr float PouchYaw = 270.0f;

float LeafReleaseProgress(int32 Index)
{
	return FirstLeafRelease + LeafReleaseInterval * Index;
}

FName CutLeafSlot(int32 Index)
{
	return FName(*FString::Printf(TEXT("CutLeaves_%d"), Index + 1));
}

FTransform WorkpieceTransform(const UStaticMesh& Mesh, const FRotator& Rotation, const FVector& Scale)
{
	const FBox Bounds = Mesh.GetBoundingBox().TransformBy(FTransform(Rotation, FVector::ZeroVector, Scale));
	const FVector Centre = Bounds.GetCenter();
	return FTransform(Rotation, FVector(-Centre.X, -Centre.Y, -Bounds.Min.Z + 0.35), Scale);
}
}

ABotanicusIllegalPreparationTableActor::ABotanicusIllegalPreparationTableActor()
{
	InteractionName = LOCTEXT("TableName", "Table de préparation clandestine");
	WorkTop = CreateDefaultSubobject<USceneComponent>(TEXT("WorkTop"));
	WorkTop->SetupAttachment(SceneRoot);
	WorkTop->SetRelativeLocation(FVector(7.0, 0.0, 5.85));
	LeavesTop = CreateDefaultSubobject<USceneComponent>(TEXT("LeavesTop"));
	LeavesTop->SetupAttachment(SceneRoot);
	LeavesTop->SetRelativeLocation(FVector(54.0, 0.0, 5.85));

	PouchTop = CreateDefaultSubobject<USceneComponent>(TEXT("PouchTop"));
	PouchTop->SetupAttachment(LeavesTop);
	PouchTop->SetRelativeLocation(FVector(24.0, 0.0, 0.0));

	PlacementAim = CreateDefaultSubobject<UBoxComponent>(TEXT("PlacementAim"));
	PlacementAim->SetupAttachment(WorkTop);
	PlacementAim->SetRelativeLocation(FVector(0, 0, FlowerDropHeight * 0.5f));
	PlacementAim->InitBoxExtent(FVector(20, 13, FlowerDropHeight * 0.5f));
	PlacementAim->SetCollisionResponseToAllChannels(ECR_Ignore);
	PlacementAim->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	PlacementAim->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PlacementAim->SetGenerateOverlapEvents(false);

	PlacementZone = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PlacementZone"));
	PlacementZone->SetupAttachment(WorkTop);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Tile(TEXT("/Engine/BasicShapes/Plane.Plane"));
	PlacementZone->SetStaticMesh(Tile.Object);
	PlacementZone->SetRelativeLocation(FVector(0.0, 0.0, 0.25));
	PlacementZone->SetRelativeScale3D(FVector(0.40, 0.26, 1.0));
	PlacementZone->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PlacementZone->SetCastShadow(false);
	PlacementZone->SetVisibility(false);

	FlowerHologram = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FlowerHologram"));
	FlowerHologram->SetupAttachment(WorkTop);
	FlowerHologram->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FlowerHologram->SetCastShadow(false);
	FlowerHologram->SetForceDisableNanite(true);
	FlowerHologram->SetVisibility(false);
	Workpiece = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Workpiece"));
	Workpiece->SetupAttachment(WorkTop);
	Workpiece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Workpiece->SetVisibility(false);

	PouchFilm = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("PouchFilm"));
	PouchFilm->SetupAttachment(Workpiece);
	PouchFilm->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PouchFilm->SetCastShadow(false);
	PouchFilm->SetVisibility(false);

	ScissorPivot = CreateDefaultSubobject<USceneComponent>(TEXT("ScissorPivot"));
	ScissorPivot->SetupAttachment(WorkTop);
	ScissorPivot->SetRelativeScale3D(FVector(0.76));
	ScissorBladeLeft = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ScissorBladeLeft"));
	ScissorBladeRight = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ScissorBladeRight"));
	for (UStaticMeshComponent* Blade : {ScissorBladeLeft.Get(), ScissorBladeRight.Get()})
	{
		Blade->SetupAttachment(ScissorPivot);
		Blade->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Blade->SetVisibility(false);
	}
	ScissorBladeLeft->SetRelativeLocation(FVector(0, 0, 0.24));
	ScissorBladeRight->SetRelativeLocation(FVector(0, 0, -0.24));
	ScissorBladeRight->SetRelativeScale3D(FVector(1, -1, 1));

	CuttingAudio = CreateDefaultSubobject<UAudioComponent>(TEXT("CuttingAudio"));
	CuttingAudio->SetupAttachment(ScissorPivot);
	CuttingAudio->bAutoActivate = false;
	CuttingAudio->bOverrideAttenuation = true;
	CuttingAudio->AttenuationOverrides.AttenuationShapeExtents = FVector(90, 0, 0);
	CuttingAudio->AttenuationOverrides.FalloffDistance = 400.0f;
}

void ABotanicusIllegalPreparationTableActor::BeginPlay()
{
	Super::BeginPlay();
	if (HasAuthority() && GetItemKey() == TEXT("LargeEquipment_Test"))
	{
		InitializeEquipment(TableItemKey());
	}
	RefreshWorkpiece();
}

void ABotanicusIllegalPreparationTableActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (PreparationState.Stage == EBotanicusIllegalPreparationStage::Flower)
	{
		if (HasAuthority() && CuttingStartedAt >= 0.0)
		{
			auto* Character = CuttingCharacter.Get();
			const auto* Controller = Cast<ABotanicusPlayerController>(CuttingController.Get());
			if (!Character || GetCarrier() || CuttingController.IsStale() || CuttingController.Get() != Character->GetController() ||
				(Controller && !Controller->CanContinueIllegalPreparationCut(this)))
			{
				PauseCutting();
			}
			else
			{
				CuttingElapsed += DeltaSeconds;
				if (PreparationState.CutSeconds + CuttingElapsed >= CutHoldSeconds)
				{
					AdvancePreparation(Character, EBotanicusIllegalPreparationStage::Flower);
					if (CuttingStartedAt >= 0.0)
					{
						PauseCutting();
					}
				}
			}
		}
		if (PreparationState.Stage == EBotanicusIllegalPreparationStage::Flower)
		{
			const float Progress = GetCutProgress();
			UpdateAttachedLeaves(Progress);
			UpdateCutLeaves(Progress);
		}
	}

	UpdateCutPresentation(GetCutProgress());
	if (PreparationState.Stage == EBotanicusIllegalPreparationStage::Bagging)
	{
		if (HasAuthority())
		{
			BaggingElapsed += DeltaSeconds;
			if (BaggingElapsed >= BaggingDuration)
			{
				PreparationState.Stage = EBotanicusIllegalPreparationStage::Packed;
				BaggingStartedAt = -1.0;
				RefreshWorkpiece();
				ForceNetUpdate();
			}
		}
		if (PreparationState.Stage == EBotanicusIllegalPreparationStage::Bagging)
		{
			UpdateBaggingPresentation(GetBaggingElapsed());
		}
	}

	if (!IsFlowerFalling())
	{
		return;
	}

	FlowerFallElapsed += DeltaSeconds;
	const float Progress = FMath::Min(FlowerFallElapsed / FlowerFallDuration, 1.0f);
	Workpiece->SetRelativeLocation(FlowerRestLocation + FVector(0, 0, FlowerDropHeight * (1.0f - FMath::Square(Progress))));
	if (Progress >= 1.0f)
	{
		FlowerFallDuration = 0.0f;
		PlacementZone->SetVisibility(false);
	}
}

double ABotanicusIllegalPreparationTableActor::GetPreparationTime() const
{
	const UWorld* World = GetWorld();
	const AGameStateBase* GameState = World->GetGameState();
	return GameState ? GameState->GetServerWorldTimeSeconds() : World->GetTimeSeconds();
}

float ABotanicusIllegalPreparationTableActor::GetCutProgress() const
{
	if (PreparationState.Stage != EBotanicusIllegalPreparationStage::Flower)
	{
		return 0.0f;
	}
	const double ActiveElapsed = CuttingStartedAt < 0.0 ? 0.0 :
		HasAuthority() ? CuttingElapsed : FMath::Max(0.0, GetPreparationTime() - CuttingStartedAt);
	return FMath::Clamp(static_cast<float>(PreparationState.CutSeconds + ActiveElapsed) / CutHoldSeconds, 0.0f, 1.0f);
}

bool ABotanicusIllegalPreparationTableActor::BeginCutting(ABotanicusCharacter* Character)
{
	if (!HasAuthority() || CuttingStartedAt >= 0.0 || IsFlowerFalling() || GetCarrier() ||
		PreparationState.Stage != EBotanicusIllegalPreparationStage::Flower || !CanInteract_Implementation(Character))
	{
		return false;
	}
	CuttingCharacter = Character;
	CuttingController = Character->GetController();
	ActiveCuttingPlayer = CuttingController.IsValid() ? CuttingController->GetPlayerState<APlayerState>() : nullptr;
	CuttingElapsed = 0.0f;
	CuttingStartedAt = GetPreparationTime();
	UpdateCutPresentation(GetCutProgress());
	ForceNetUpdate();
	return true;
}

void ABotanicusIllegalPreparationTableActor::CancelCutting(const ABotanicusCharacter* Character)
{
	if (HasAuthority() && CuttingCharacter.Get() == Character && CuttingStartedAt >= 0.0)
	{
		PauseCutting();
	}
}

void ABotanicusIllegalPreparationTableActor::PauseCutting()
{
	PreparationState.CutSeconds = GetCutProgress() * CutHoldSeconds;
	ClearCuttingHold();
	if (auto* GameMode = GetWorld()->GetAuthGameMode<ABotanicusGameMode>())
	{
		GameMode->ScheduleInventoryAutosave();
	}
	ForceNetUpdate();
}

void ABotanicusIllegalPreparationTableActor::ClearCuttingHold()
{
	CuttingStartedAt = -1.0;
	CuttingElapsed = 0.0f;
	CuttingCharacter.Reset();
	CuttingController.Reset();
	ActiveCuttingPlayer = nullptr;
	StopLocalCutPresentation();
}

void ABotanicusIllegalPreparationTableActor::StopLocalCutPresentation()
{
	if (!bCutPresentationActive)
	{
		return;
	}
	bCutPresentationActive = false;
	CuttingAudio->Stop();
	ScissorBladeLeft->SetVisibility(false);
	ScissorBladeRight->SetVisibility(false);
}

FVector ABotanicusIllegalPreparationTableActor::GetLeafCutPoint(float Progress, FVector* OutRadial) const
{
	const float LastRelease = LeafReleaseProgress(UE_ARRAY_COUNT(LeafLandings) - 1);
	const double Sweep = FMath::GetMappedRangeValueClamped(FVector2f(FirstLeafRelease, LastRelease),
		FVector2f(0.0f, 1.0f), Progress);
	const double Orbit = FMath::Lerp(-1.1, 4.9, Sweep);
	const FVector Radial(0.0, FMath::Cos(Orbit), FMath::Sin(Orbit));
	if (OutRadial)
	{
		*OutRadial = Radial;
	}
	const FVector Stem(FMath::Lerp(-15.0, 15.0, Sweep), Workpiece->GetRelativeLocation().Y, Workpiece->GetRelativeLocation().Z);
	return Stem + Radial * 2.2;
}

void ABotanicusIllegalPreparationTableActor::UpdateCutPresentation(float Progress)
{
	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	const auto* Controller = ActiveCuttingPlayer
		? Cast<ABotanicusPlayerController>(ActiveCuttingPlayer->GetPlayerController()) : nullptr;
	if (PreparationState.Stage != EBotanicusIllegalPreparationStage::Flower || CuttingStartedAt < 0.0 ||
		(Controller && Controller->IsLocalController() && !Controller->IsHoldingIllegalPreparationCut(this)))
	{
		StopLocalCutPresentation();
		return;
	}

	const float LastRelease = LeafReleaseProgress(UE_ARRAY_COUNT(LeafLandings) - 1);
	FVector Radial;
	const FVector Contact = GetLeafCutPoint(Progress, &Radial);
	const FVector Approach = (Radial + FVector(-0.25, 0.0, 0.28)).GetSafeNormal();
	const FVector Pivot = Contact + Approach * 5.1;
	FRotator Facing = (-Approach).Rotation();
	Facing.Roll = 12.0 * Radial.Y;
	ScissorPivot->SetRelativeLocationAndRotation(Pivot, Facing);
	const double Cycle = (Progress - FirstLeafRelease) / LeafReleaseInterval;
	const double Opening = Progress <= LastRelease ? 0.6 + 9.0 * (1.0 - FMath::Cos(2.0 * PI * Cycle)) : 0.6;
	ScissorBladeLeft->SetRelativeRotation(FRotator(0.0, Opening, 0.0));
	ScissorBladeRight->SetRelativeRotation(FRotator(0.0, -Opening, 0.0));

	if (!bCutPresentationActive)
	{
		bCutPresentationActive = true;
		UStaticMesh* BladeMesh = ScissorHalfMesh.LoadSynchronous();
		for (UStaticMeshComponent* Blade : {ScissorBladeLeft.Get(), ScissorBladeRight.Get()})
		{
			Blade->SetStaticMesh(BladeMesh);
			Blade->SetVisibility(BladeMesh != nullptr);
		}
		if (USoundBase* Sound = CuttingSound.LoadSynchronous())
		{
			CuttingAudio->SetSound(Sound);
			CuttingAudio->Play(Progress * CutHoldSeconds);
		}
	}
}

void ABotanicusIllegalPreparationTableActor::UpdateAttachedLeaves(float Progress)
{
	if (!Workpiece->GetStaticMesh() || Workpiece->GetStaticMesh() != NoctiflorePreparationMesh.Get())
	{
		return;
	}

	int32 ReleasedGroups = 0;
	while (ReleasedGroups < UE_ARRAY_COUNT(LeafLandings) && Progress >= LeafReleaseProgress(ReleasedGroups))
	{
		++ReleasedGroups;
	}
	if (ReleasedGroups == HiddenLeafGroups)
	{
		return;
	}

	UMaterialInterface* Hidden = ReleasedGroups > HiddenLeafGroups ? HiddenLeafMaterial.LoadSynchronous() : nullptr;
	if (ReleasedGroups > HiddenLeafGroups && !Hidden)
	{
		return;
	}
	for (int32 Index = FMath::Min(ReleasedGroups, HiddenLeafGroups); Index < FMath::Max(ReleasedGroups, HiddenLeafGroups); ++Index)
	{
		const int32 Slot = Workpiece->GetMaterialIndex(CutLeafSlot(Index));
		if (Slot != INDEX_NONE)
		{
			Workpiece->SetMaterial(Slot, Index < ReleasedGroups ? Hidden : nullptr);
		}
	}
	HiddenLeafGroups = ReleasedGroups;
}

void ABotanicusIllegalPreparationTableActor::UpdateCutLeaves(float Progress, bool bSettleLeaves)
{
	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	if (Progress > 0.0f && FallingLeaves.IsEmpty())
	{
		UStaticMesh* LeafMesh = CutLeavesMesh.LoadSynchronous();
		if (!LeafMesh || LeafMesh->GetBounds().ContainsNaN())
		{
			return;
		}
		const double MeshLength = 2.0 * LeafMesh->GetBounds().BoxExtent.GetMax();
		CutLeafVisualScale = FVector(CutLeafLength * WorkpieceScale / FMath::Max(MeshLength, 1.0));

		for (int32 Index = 0; Index < UE_ARRAY_COUNT(LeafLandings); ++Index)
		{
			auto* Leaves = NewObject<UStaticMeshComponent>(this);
			Leaves->SetupAttachment(LeavesTop);
			Leaves->SetForceDisableNanite(true);
			Leaves->SetStaticMesh(LeafMesh);
			Leaves->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Leaves->SetRelativeTransform(WorkpieceTransform(*LeafMesh, FRotator(0, 67.0 * Index, 0),
				CutLeafVisualScale));
			Leaves->SetVisibility(false);
			Leaves->RegisterComponent();
			FallingLeaves.Add(Leaves);
			LeafReleaseTimes.Add(-1.0);
		}
	}

	const FTransform& LandingFrame = LeavesTop->GetComponentTransform();
	const double Now = GetWorld()->GetTimeSeconds();
	for (int32 Index = 0; Index < FallingLeaves.Num(); ++Index)
	{
		UStaticMeshComponent* Leaves = FallingLeaves[Index];
		const float Release = LeafReleaseProgress(Index);
		if (Progress < Release)
		{
			LeafReleaseTimes[Index] = -1.0;
			Leaves->SetVisibility(false);
			continue;
		}

		double& ReleasedAt = LeafReleaseTimes[Index];
		if (ReleasedAt < 0.0)
		{
			ReleasedAt = Now - (Progress - Release) * CutHoldSeconds;
		}
		if (bSettleLeaves)
		{
			ReleasedAt = Now - LeafFlightFraction * CutHoldSeconds;
		}
		const double Travel = FMath::Clamp(FMath::Max<double>(Progress - Release, (Now - ReleasedAt) / CutHoldSeconds)
			/ LeafFlightFraction, 0.0, 1.0);
		const FRotator LandingRotation(0, 67.0 * Index, 0);
		const FRotator Rotation = LandingRotation + FRotator(23.0, 55.0, 37.0) * FMath::Sin(PI * Travel);
		FTransform Pose = WorkpieceTransform(*Leaves->GetStaticMesh(), Rotation, CutLeafVisualScale);
		const FVector Source = LandingFrame.InverseTransformPosition(WorkTop->GetComponentTransform().TransformPosition(
			GetLeafCutPoint(Release)));
		const FVector Landing(LeafLandings[Index].X, LeafLandings[Index].Y, Index * 0.18);
		FVector Position = FMath::Lerp(Source, Landing, Travel);
		Position.Z += 24.0 * Travel * (1.0 - Travel);
		Pose.AddToTranslation(Position);
		Leaves->SetRelativeTransform(Pose);
		Leaves->SetVisibility(true);
	}
}

float ABotanicusIllegalPreparationTableActor::GetBaggingElapsed() const
{
	if (HasAuthority())
	{
		return BaggingElapsed;
	}
	return BaggingStartedAt >= 0.0 ? static_cast<float>(GetPreparationTime() - BaggingStartedAt) : 0.0f;
}

void ABotanicusIllegalPreparationTableActor::UpdatePouchOpening(float Opening)
{
	UStaticMesh* PouchMesh = Workpiece->GetStaticMesh();
	if (!PouchMesh || !PouchMesh->bAllowCPUAccess || Opening <= KINDA_SMALL_NUMBER)
	{
		PouchFilm->SetVisibility(false);
		Workpiece->SetVisibility(PouchMesh != nullptr);
		return;
	}

	const FBox Bounds = PouchMesh->GetBoundingBox();
	const FVector Center = Bounds.GetCenter();
	const FVector Extent = Bounds.GetExtent();
	if (PouchFilmSource.Get() != PouchMesh)
	{
		PouchFilmSource = PouchMesh;
		PouchFilmOpening = -1.0f;
		PouchFilm->ClearAllMeshSections();
		UKismetProceduralMeshLibrary::CopyProceduralMeshFromStaticMeshComponent(Workpiece, 0, PouchFilm, false);
		PouchFilmSections.Reset(PouchFilm->GetNumSections());
		for (int32 Index = 0; Index < PouchFilm->GetNumSections(); ++Index)
		{
			const FProcMeshSection* Section = PouchFilm->GetProcMeshSection(Index);
			FPouchFilmSection& Cached = PouchFilmSections.AddDefaulted_GetRef();
			for (const FProcMeshVertex& Vertex : Section->ProcVertexBuffer)
			{
				const FVector& Position = Vertex.Position;
				Cached.RestPositions.Add(Position);
				const double NearMouth = FMath::SmoothStep(0.0, 1.0, (Center.Y - Position.Y) / FMath::Max(Extent.Y, 1.0));
				const double UpperFilm = FMath::SmoothStep(Center.Z - Extent.Z * 0.32, Center.Z + Extent.Z * 0.30, Position.Z);
				const double AcrossMouth = (Position.X - Center.X) / FMath::Max(Extent.X, 1.0);
				Cached.LipWeights.Add(NearMouth * UpperFilm * (1.0 - 0.50 * FMath::Square(AcrossMouth)));
			}
		}
	}

	if (!FMath::IsNearlyEqual(PouchFilmOpening, Opening))
	{
		PouchFilmOpening = Opening;
		const double Lift = Extent.Y * 0.48 * Opening;
		for (int32 SectionIndex = 0; SectionIndex < PouchFilmSections.Num(); ++SectionIndex)
		{
			const FPouchFilmSection& Cached = PouchFilmSections[SectionIndex];
			PouchFilmVertices = Cached.RestPositions;
			for (int32 Index = 0; Index < PouchFilmVertices.Num(); ++Index)
			{
				PouchFilmVertices[Index].Z += Lift * Cached.LipWeights[Index];
			}
			PouchFilm->UpdateMeshSection(SectionIndex, PouchFilmVertices, {}, {}, {}, {});
		}
	}

	PouchFilm->SetVisibility(!PouchFilmSections.IsEmpty());
	Workpiece->SetVisibility(PouchFilmSections.IsEmpty());
}

void ABotanicusIllegalPreparationTableActor::UpdateBaggingPresentation(float Elapsed)
{
	if (GetNetMode() == NM_DedicatedServer || !Workpiece->GetStaticMesh())
	{
		return;
	}

	const float SetDown = FMath::Clamp(Elapsed / PouchSetDownTime, 0.0f, 1.0f);
	const double Lift = 1.0 - FMath::Square(SetDown);
	FTransform PouchPose = PouchRestTransform;
	PouchPose.AddToTranslation(FVector(0.0, 0.0, 8.0 * Lift));
	PouchPose.ConcatenateRotation(FRotator(-14.0 * Lift, 0.0, 0.0).Quaternion());
	Workpiece->SetRelativeTransform(PouchPose);
	const float Opening = FMath::SmoothStep(PouchSetDownTime, LeafPackingStart, Elapsed)
		* (1.0f - FMath::SmoothStep(LeafPackingEnd, BaggingDuration, Elapsed));
	UpdatePouchOpening(Opening);

	const FVector PouchExtent = Workpiece->GetStaticMesh()->GetBoundingBox().GetExtent() * PouchRestTransform.GetScale3D();
	const FTransform& PouchFrame = PouchTop->GetComponentTransform();
	const FTransform& LeafFrame = LeavesTop->GetComponentTransform();
	const FVector MouthPosition = PouchFrame.TransformPosition(FVector(-PouchExtent.Y * 0.88, 0.0, 2.6));
	const FVector Entry = LeafFrame.InverseTransformPosition(MouthPosition);
	const double Fit = FMath::Clamp(PouchExtent.X * 1.3 / CutLeafLength, 0.40, 0.86);
	for (int32 Index = 0; Index < FallingLeaves.Num(); ++Index)
	{
		const float LeafStart = LeafPackingStart + Index * LeafPackingInterval;
		const float CrossedMouthAt = LeafStart + LeafPackingTravel * LeafMouthFraction;
		if (Index >= NextLeafPackingSound && Elapsed >= CrossedMouthAt)
		{
			NextLeafPackingSound = Index + 1;
			const float SoundOffset = Elapsed - CrossedMouthAt;
			if (SoundOffset < LeafPackingInterval)
			{
				if (auto* Audio = GetWorld()->GetSubsystem<UBotanicusAudioWorldSubsystem>())
				{
					Audio->PlaySpatialTransition(this, LeafPackingSound.LoadSynchronous(), MouthPosition, 0.66f, SoundOffset, nullptr, 650.0f);
				}
			}
		}
		const float Travel = FMath::Clamp((Elapsed - LeafStart) / LeafPackingTravel, 0.0f, 1.0f);
		const double ToMouth = FMath::Min(Travel / LeafMouthFraction, 1.0f);
		const double IntoPouch = FMath::Max((Travel - LeafMouthFraction) / (1.0f - LeafMouthFraction), 0.0f);
		const FVector Start(LeafLandings[Index].X, LeafLandings[Index].Y, Index * 0.18);
		const FVector Inside = LeafFrame.InverseTransformPosition(PouchFrame.TransformPosition(
			FVector(LeafLandings[Index].X * 0.25, LeafLandings[Index].Y * 0.22, 0.35 + Index * 0.10)));
		FVector Position = FMath::Lerp(Start, Entry, ToMouth);
		Position.Z += 34.0 * ToMouth * (1.0 - ToMouth);
		Position = FMath::Lerp(Position, Inside, IntoPouch);

		UStaticMeshComponent* Leaf = FallingLeaves[Index];
		const FRotator Rotation(-30.0 * FMath::Sin(PI * Travel), 67.0 * Index - 30.0 * Travel, 8.0 * FMath::Sin(PI * Travel));
		FTransform Pose = WorkpieceTransform(*Leaf->GetStaticMesh(), Rotation, CutLeafVisualScale * FMath::Lerp(1.0, Fit, IntoPouch));
		Pose.AddToTranslation(Position);
		Leaf->SetRelativeTransform(Pose);
	}
}

void ABotanicusIllegalPreparationTableActor::StartFlowerDrop()
{
	FlowerRestLocation = Workpiece->GetRelativeLocation();
	FlowerFallElapsed = 0.0f;
	const float Gravity = FMath::Max(FMath::Abs(GetWorld()->GetGravityZ()), 1.0f);
	FlowerFallDuration = FMath::Sqrt(2.0f * FlowerDropHeight / Gravity);
	Workpiece->SetRelativeLocation(FlowerRestLocation + FVector(0, 0, FlowerDropHeight));
	PlacementZone->SetVisibility(GetNetMode() != NM_DedicatedServer);
}

void ABotanicusIllegalPreparationTableActor::OnRep_PreparationState(FBotanicusIllegalPreparationState Previous)
{
	FlowerFallDuration = 0.0f;
	RefreshWorkpiece();
	if (Previous.Stage == EBotanicusIllegalPreparationStage::Empty && PreparationState.Stage == EBotanicusIllegalPreparationStage::Flower)
	{
		StartFlowerDrop();
	}
}

void ABotanicusIllegalPreparationTableActor::GetLifetimeReplicatedProps(
	TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ABotanicusIllegalPreparationTableActor, PreparationState);
	DOREPLIFETIME(ABotanicusIllegalPreparationTableActor, CuttingStartedAt);
	DOREPLIFETIME(ABotanicusIllegalPreparationTableActor, ActiveCuttingPlayer);
	DOREPLIFETIME(ABotanicusIllegalPreparationTableActor, BaggingStartedAt);
}

FBotanicusInteractionPrompt ABotanicusIllegalPreparationTableActor::GetInteractionPrompt_Implementation(
	AActor* Interactor) const
{
	if (GetCarrier())
	{
		return Super::GetInteractionPrompt_Implementation(Interactor);
	}

	FBotanicusInteractionPrompt Prompt;
	Prompt.TargetName = FText::Format(LOCTEXT("PreparationStep", "{0} · Étape {1}/4"), InteractionName,
		FText::AsNumber(PreparationState.Stage == EBotanicusIllegalPreparationStage::Bagging ? 3 : static_cast<int32>(PreparationState.Stage) + 1));
	Prompt.bCanInteract = CanInteract_Implementation(Interactor);
	switch (PreparationState.Stage)
	{
	case EBotanicusIllegalPreparationStage::Flower:
		Prompt.ActionText = LOCTEXT("CutLeaves", "Maintenir sur la branche pour couper les feuilles (2 s)");
		break;
	case EBotanicusIllegalPreparationStage::Leaves:
		Prompt.ActionText = LOCTEXT("BagLeaves", "Sélectionner un pochon vide, puis viser les feuilles coupées");
		break;
	case EBotanicusIllegalPreparationStage::Bagging:
	{
		const float Elapsed = GetBaggingElapsed();
		if (Elapsed < LeafPackingStart)
		{
			Prompt.ActionText = LOCTEXT("OpeningPouch", "Le pochon s’ouvre…");
		}
		else if (Elapsed < LeafPackingEnd)
		{
			Prompt.ActionText = LOCTEXT("BaggingLeaves", "Les feuilles entrent dans le pochon…");
		}
		else
		{
			Prompt.ActionText = LOCTEXT("ClosingPouch", "Le pochon se referme…");
		}
		Prompt.bCanInteract = false;
		break;
	}
	case EBotanicusIllegalPreparationStage::Packed:
		Prompt.ActionText = LOCTEXT("CollectPouch", "Maintenir E pour récupérer le pochon rempli");
		break;
	default:
		Prompt.ActionText = LOCTEXT("PlaceFlower", "Sélectionner la Noctiflore récoltée, puis viser au-dessus de la zone verte");
		break;
	}
	return Prompt;
}

void ABotanicusIllegalPreparationTableActor::Interact_Implementation(AActor* Interactor)
{
	if (GetCarrier())
	{
		Super::Interact_Implementation(Interactor);
	}
}

bool ABotanicusIllegalPreparationTableActor::IsActiveSpotAimedAt(
	const FVector& ViewLocation, const FVector& ViewDirection, float Range) const
{
	if (PreparationState.Stage == EBotanicusIllegalPreparationStage::Empty)
	{
		const FTransform& AimTransform = PlacementAim->GetComponentTransform();
		const FVector Start = AimTransform.InverseTransformPosition(ViewLocation);
		const FVector Direction = AimTransform.InverseTransformVector(ViewDirection) * Range;
		const FVector Extent = PlacementAim->GetUnscaledBoxExtent();
		return FMath::LineBoxIntersection(FBox(-Extent, Extent), Start, Start + Direction, Direction);
	}
	const bool bPouch = PreparationState.Stage == EBotanicusIllegalPreparationStage::Packed ||
		PreparationState.Stage == EBotanicusIllegalPreparationStage::Bagging;
	const USceneComponent* Spot = bPouch ? PouchTop.Get() :
		PreparationState.Stage == EBotanicusIllegalPreparationStage::Leaves ? LeavesTop.Get() : WorkTop.Get();
	const FTransform& Transform = Spot->GetComponentTransform();
	const FVector Origin = Transform.InverseTransformPosition(ViewLocation);
	const FVector Direction = Transform.InverseTransformVector(ViewDirection);
	if (Direction.Z >= -KINDA_SMALL_NUMBER)
	{
		return false;
	}
	const double Distance = -Origin.Z / Direction.Z;
	const FVector Hit = Origin + Distance * Direction;
	return Distance >= 0.0 && Distance <= Range && FMath::Abs(Hit.X) <= 21.0 && FMath::Abs(Hit.Y) <= 16.0;
}

void ABotanicusIllegalPreparationTableActor::AdvancePreparation(
	AActor* Interactor, EBotanicusIllegalPreparationStage ExpectedStage)
{
	if (!HasAuthority() || GetCarrier() || IsFlowerFalling() || PreparationState.Stage != ExpectedStage || !CanInteract_Implementation(Interactor))
	{
		return;
	}

	auto* Character = Cast<ABotanicusCharacter>(Interactor);
	auto* Bar = Character ? Character->GetQuickBarComponent() : nullptr;
	if (!Bar)
	{
		return;
	}

	const auto* Settings = GetDefault<UBotanicusIllegalTradeSettings>();
	const int32 SelectedIndex = Bar->GetSelectedSlotIndex();
	const auto Selected = Bar->GetSlot(SelectedIndex);
	const auto Notify = [Character](const FText& Message)
	{
		if (auto* Player = Cast<APlayerController>(Character->GetController()))
		{
			Player->ClientMessage(Message.ToString());
		}
	};

	switch (PreparationState.Stage)
	{
	case EBotanicusIllegalPreparationStage::Empty:
		if (Selected.IsEmpty() || !Settings->FindPlantByProduct(Selected.ItemKey))
		{
			Notify(LOCTEXT("SelectFlower", "Sélectionnez une fleur clandestine récoltée."));
			return;
		}
		if (!Bar->RemoveQuantity(SelectedIndex, 1))
		{
			return;
		}
		PreparationState.FlowerItemKey = Selected.ItemKey;
		PreparationState.Stage = EBotanicusIllegalPreparationStage::Flower;
		break;

	case EBotanicusIllegalPreparationStage::Flower:
		if (CuttingCharacter.Get() != Character || PreparationState.CutSeconds + CuttingElapsed < CutHoldSeconds)
		{
			return;
		}
		PreparationState.Stage = EBotanicusIllegalPreparationStage::Leaves;
		PreparationState.CutSeconds = 0.0f;
		ClearCuttingHold();
		break;

	case EBotanicusIllegalPreparationStage::Leaves:
		if (Selected.ItemKey != EmptyPouchItemKey())
		{
			Notify(LOCTEXT("SelectPouch", "Sélectionnez un pochon vide pour emballer les feuilles."));
			return;
		}
		if (!Bar->RemoveQuantity(SelectedIndex, 1))
		{
			return;
		}
		BaggingElapsed = 0.0f;
		BaggingStartedAt = GetPreparationTime();
		PreparationState.Stage = EBotanicusIllegalPreparationStage::Bagging;
		break;

	case EBotanicusIllegalPreparationStage::Bagging:
		return;

	case EBotanicusIllegalPreparationStage::Packed:
	{
		const auto* Plant = Settings->FindPlantByProduct(PreparationState.FlowerItemKey);
		int32 AddedIndex = INDEX_NONE;
		if (!Plant || !Bar->AddItem(Plant->PackagedItemKey, 1, AddedIndex))
		{
			Notify(LOCTEXT("InventoryFull", "Libérez une place pour récupérer le pochon."));
			return;
		}
		PreparationState = {};
		MulticastPouchPickup();
		break;
	}
	}

	RefreshWorkpiece();
	if (ExpectedStage == EBotanicusIllegalPreparationStage::Empty)
	{
		StartFlowerDrop();
	}
	ForceNetUpdate();
	if (auto* GameMode = GetWorld()->GetAuthGameMode<ABotanicusGameMode>())
	{
		GameMode->ScheduleInventoryAutosave();
	}
}

void ABotanicusIllegalPreparationTableActor::MulticastPouchPickup_Implementation()
{
	if (GetNetMode() != NM_DedicatedServer)
	{
		if (auto* Audio = GetWorld()->GetSubsystem<UBotanicusAudioWorldSubsystem>())
		{
			Audio->PlaySpatialTransition(this, PouchPickupSound.LoadSynchronous(), PouchTop->GetComponentLocation(),
				0.75f, 0.0f, nullptr, 650.0f);
		}
	}
}

FBotanicusIllegalPreparationState ABotanicusIllegalPreparationTableActor::GetPreparationStateForSave() const
{
	FBotanicusIllegalPreparationState Saved = PreparationState;
	if (Saved.Stage == EBotanicusIllegalPreparationStage::Bagging)
	{
		Saved.Stage = EBotanicusIllegalPreparationStage::Packed;
	}
	Saved.CutSeconds = GetCutProgress() * CutHoldSeconds;
	return Saved;
}

void ABotanicusIllegalPreparationTableActor::RestorePreparationState(const FBotanicusIllegalPreparationState& State)
{
	if (HasAuthority())
	{
		const bool bValidStage = State.Stage >= EBotanicusIllegalPreparationStage::Flower &&
			State.Stage <= EBotanicusIllegalPreparationStage::Packed;
		PreparationState = bValidStage && GetDefault<UBotanicusIllegalTradeSettings>()->FindPlantByProduct(State.FlowerItemKey)
			? State : FBotanicusIllegalPreparationState{};
		PreparationState.CutSeconds = PreparationState.Stage == EBotanicusIllegalPreparationStage::Flower
			&& FMath::IsFinite(PreparationState.CutSeconds)
			? FMath::Clamp(PreparationState.CutSeconds, 0.0f, CutHoldSeconds) : 0.0f;
		FlowerFallDuration = 0.0f;
		BaggingStartedAt = -1.0;
		BaggingElapsed = 0.0f;
		ClearCuttingHold();
		RefreshWorkpiece();
		if (PreparationState.Stage == EBotanicusIllegalPreparationStage::Flower)
		{
			UpdateCutLeaves(GetCutProgress(), true);
		}
		ForceNetUpdate();
	}
}

void ABotanicusIllegalPreparationTableActor::RefreshWorkpiece()
{
	PlacementAim->SetCollisionEnabled(PreparationState.Stage == EBotanicusIllegalPreparationStage::Empty
		? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
	if (GetNetMode() != NM_DedicatedServer)
	{
		const auto* Plant = GetDefault<UBotanicusIllegalTradeSettings>()->FindPlantByProduct(PreparationState.FlowerItemKey);
		const auto* Catalog = GetGameInstance() ? GetGameInstance()->GetSubsystem<UBotanicusItemCatalogSubsystem>() : nullptr;
		const bool bFlower = PreparationState.Stage == EBotanicusIllegalPreparationStage::Flower;
		const bool bLeaves = PreparationState.Stage == EBotanicusIllegalPreparationStage::Leaves;
		const bool bBagging = PreparationState.Stage == EBotanicusIllegalPreparationStage::Bagging;
		if (!bBagging)
		{
			NextLeafPackingSound = 0;
		}
		const auto* Item = Plant && Catalog && !bLeaves
			? Catalog->FindItem(bFlower ? Plant->ProductItemKey : bBagging ? EmptyPouchItemKey() : Plant->PackagedItemKey)
			: nullptr;
		UStaticMesh* Display = Item ? Item->WorldMesh.LoadSynchronous() : nullptr;
		if (bFlower && Plant && Plant == GetDefault<UBotanicusIllegalTradeSettings>()->FindPlant(TEXT("Noctiflore")))
		{
			if (auto* PreparationMesh = NoctiflorePreparationMesh.LoadSynchronous())
			{
				const FStaticMeshRenderData* RenderData = PreparationMesh->GetRenderData();
				if (RenderData && !RenderData->Bounds.ContainsNaN() && RenderData->Bounds.BoxExtent.GetMin() > 0.0 &&
					!PreparationMesh->GetBounds().ContainsNaN())
				{
					Display = PreparationMesh;
				}
			}
		}

		if (Workpiece->GetStaticMesh() != Display)
		{
			UpdateAttachedLeaves(0.0f);
			Workpiece->SetForceDisableNanite(!bFlower);
			Workpiece->SetStaticMesh(Display);
		}
		PouchFilm->SetVisibility(false);
		Workpiece->SetVisibility(Display != nullptr);
		if (Display && Item)
		{
			USceneComponent* Spot = bFlower ? WorkTop.Get() : PouchTop.Get();
			if (Workpiece->GetAttachParent() != Spot)
			{
				Workpiece->AttachToComponent(Spot, FAttachmentTransformRules::KeepRelativeTransform);
			}
			const FRotator Rotation = bFlower ? FRotator(90.0, 0.0, 0.0) : FRotator(0.0, PouchYaw, 0.0);
			const FVector Scale = Item->WorldScale * WorkpieceScale;
			const FTransform RestTransform = WorkpieceTransform(*Display, Rotation, Scale);
			Workpiece->SetRelativeTransform(RestTransform);
			if (bBagging)
			{
				PouchRestTransform = RestTransform;
			}
		}
		RefreshPlacementGuide();
		const float Progress = GetCutProgress();
		UpdateAttachedLeaves(Progress);
		const bool bCuttingsOnTable = bLeaves || bBagging;
		UpdateCutLeaves(bCuttingsOnTable ? 1.0f : Progress, bCuttingsOnTable);
		if (bBagging)
		{
			UpdateBaggingPresentation(GetBaggingElapsed());
		}
	}
	OnPreparationStageChanged(PreparationState.Stage);
}

void ABotanicusIllegalPreparationTableActor::RefreshPlacementGuide()
{
	PlacementZone->SetVisibility(false);
	FlowerHologram->SetVisibility(false);
	if (PreparationState.Stage != EBotanicusIllegalPreparationStage::Empty)
	{
		return;
	}

	const auto* Catalog = GetGameInstance() ? GetGameInstance()->GetSubsystem<UBotanicusItemCatalogSubsystem>() : nullptr;
	const auto* Noctiflore = GetDefault<UBotanicusIllegalTradeSettings>()->FindPlant(TEXT("Noctiflore"));
	const auto* Flower = Catalog && Noctiflore ? Catalog->FindItem(Noctiflore->ProductItemKey) : nullptr;
	UStaticMesh* FlowerMesh = Flower ? Flower->WorldMesh.LoadSynchronous() : nullptr;
	if (!FlowerMesh)
	{
		return;
	}

	if (FlowerHologram->GetStaticMesh() != FlowerMesh)
	{
		const auto* Settings = GetDefault<UBotanicusPlacementJuiceSettings>();
		auto* Material = Settings->HologramMaterial.LoadSynchronous();
		if (!Material)
		{
			return;
		}
		auto* Ghost = UMaterialInstanceDynamic::Create(Material, this);
		Ghost->SetVectorParameterValue(TEXT("BodyTint"), Settings->ValidColor);
		Ghost->SetVectorParameterValue(TEXT("RimTint"), Settings->ValidRim);
		Ghost->SetScalarParameterValue(TEXT("Opacity"), 0.32f);
		Ghost->SetScalarParameterValue(TEXT("Emission"), 0.8f);
		FlowerHologram->SetStaticMesh(FlowerMesh);
		for (int32 Slot = 0; Slot < FlowerHologram->GetNumMaterials(); ++Slot)
		{
			FlowerHologram->SetMaterial(Slot, Ghost);
		}

		auto* Zone = UMaterialInstanceDynamic::Create(Material, this);
		Zone->SetVectorParameterValue(TEXT("BodyTint"), Settings->ValidColor);
		Zone->SetVectorParameterValue(TEXT("RimTint"), Settings->ValidRim);
		Zone->SetScalarParameterValue(TEXT("Opacity"), 0.42f);
		Zone->SetScalarParameterValue(TEXT("Emission"), 0.55f);
		PlacementZone->SetMaterial(0, Zone);
	}
	FlowerHologram->SetRelativeTransform(WorkpieceTransform(*FlowerMesh, FRotator(90.0, 0.0, 0.0),
		Flower->WorldScale * WorkpieceScale));
	PlacementZone->SetVisibility(true);
	FlowerHologram->SetVisibility(true);
}

#undef LOCTEXT_NAMESPACE
