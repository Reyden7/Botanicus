#include "Growing/BotanicusWaterSource.h"
#include "Growing/BotanicusBucketSurface.h"
#include "ProceduralMeshComponent.h"

#include "BotanicusGameMode.h"
#include "BotanicusPlayerController.h"
#include "Components/AudioComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMeshActor.h"
#include "EngineUtils.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerState.h"
#include "Net/UnrealNetwork.h"
#include "Preparation/BotanicusComputerActor.h"
#include "QuickBar/BotanicusQuickBarComponent.h"
#include "Sound/SoundWave.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
const FName WellKey(TEXT("WaterWellKit"));
const FName BucketKey(TEXT("WaterBucket"));
constexpr float WellDepth = 500.f;
constexpr float CrankSpeed = 145.f;
constexpr float DrumRadius = 4.f;
const FVector Axle(-14.86, 0, 86.395);
const FVector RaisedHook(-14.86, 0, 39);
}

ABotanicusWaterSource::ABotanicusWaterSource()
{
	InteractionName = NSLOCTEXT("BotanicusWater", "WellName", "Puits");

	static ConstructorHelpers::FObjectFinderOptional<UStaticMesh> HandleMesh(
		TEXT("/Game/Botanicus/Items/itemsMesh/puits/SM_PuitsManivelle.SM_PuitsManivelle"));
	static ConstructorHelpers::FObjectFinderOptional<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinderOptional<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinderOptional<UStaticMesh> BucketMesh(
		TEXT("/Game/Botanicus/Items/itemsMesh/sceau/sceau1.sceau1"));
	static ConstructorHelpers::FObjectFinderOptional<UMaterialInterface> RopeMaterial(
		TEXT("/Game/Botanicus/Maps/QuartierBlockout/MI_Quartier_TerreCuite.MI_Quartier_TerreCuite"));
	static ConstructorHelpers::FObjectFinderOptional<UMaterialInterface> HookMaterial(
		TEXT("/Game/Botanicus/Maps/QuartierBlockout/MI_Quartier_Ardoise.MI_Quartier_Ardoise"));
	static ConstructorHelpers::FObjectFinderOptional<USoundWave> Splash(
		TEXT("/Game/Botanicus/Items/itemsMesh/puits/SW_PuitsSeauEau.SW_PuitsSeauEau"));
	static ConstructorHelpers::FObjectFinderOptional<USoundWave> CrankLoop(
		TEXT("/Game/Botanicus/Items/itemsMesh/puits/SW_PuitsManivelle.SW_PuitsManivelle"));

	const auto AddVisual = [this](FName Name, USceneComponent* Parent, UStaticMesh* Asset)
	{
		auto* Part = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Part->SetupAttachment(Parent);
		Part->SetStaticMesh(Asset);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetVisibility(false);
		return Part;
	};
	const auto AddTarget = [this](FName Name, float Radius)
	{
		auto* Target = CreateDefaultSubobject<USphereComponent>(Name);
		Target->SetupAttachment(GetRootComponent());
		Target->InitSphereRadius(Radius);
		Target->SetCollisionResponseToAllChannels(ECR_Ignore);
		Target->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
		Target->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Target->SetGenerateOverlapEvents(false);
		return Target;
	};

	Crank = AddVisual(TEXT("WellCrank"), GetRootComponent(), HandleMesh.Get());
	Crank->SetRelativeLocation(Axle);
	Crank->SetRelativeScale3D(FVector(.5));
	CrankTarget = AddTarget(TEXT("WellCrankTarget"), 24.f);
	CrankTarget->SetRelativeLocation(FVector(72, 0, 76));

	Rope = AddVisual(TEXT("WellRope"), GetRootComponent(), Cylinder.Get());
	Rope->SetMaterial(0, RopeMaterial.Get());
	HookTarget = AddTarget(TEXT("WellHookTarget"), 12.f);
	HookTarget->SetRelativeLocation(RaisedHook);

	for (int32 Index = 0; Index < 3; ++Index)
	{
		auto* Segment = AddVisual(*FString::Printf(TEXT("WellHook%d"), Index), HookTarget, Cube.Get());
		Segment->SetMaterial(0, HookMaterial.Get());
		HookParts.Add(Segment);
	}
	HookParts[0]->SetRelativeLocation(FVector(0, 0, -3));
	HookParts[0]->SetRelativeScale3D(FVector(.018, .020, .075));
	HookParts[1]->SetRelativeLocation(FVector(2.5, 0, -7));
	HookParts[1]->SetRelativeScale3D(FVector(.065, .020, .018));
	HookParts[2]->SetRelativeLocation(FVector(5, 0, -5));
	HookParts[2]->SetRelativeScale3D(FVector(.018, .020, .054));

	SuspendedBucket = AddVisual(TEXT("WellSuspendedBucket"), HookTarget, BucketMesh.Get());
	SuspendedBucket->SetRelativeLocation(FVector(2, 0, -41));
	SuspendedBucket->SetRelativeScale3D(FVector(.04));
	BucketWaterMaterial = BotanicusBucketSurface::LoadMaterial();

	SplashAudio = CreateDefaultSubobject<UAudioComponent>(TEXT("WellSplashAudio"));
	SplashAudio->SetupAttachment(GetRootComponent());
	SplashAudio->SetAutoActivate(false);
	SplashAudio->SetSound(Splash.Get());
	SplashAudio->bOverrideAttenuation = true;
	SplashAudio->AttenuationOverrides.AttenuationShapeExtents = FVector(150, 0, 0);
	SplashAudio->AttenuationOverrides.FalloffDistance = 1500.f;

	CrankAudio = CreateDefaultSubobject<UAudioComponent>(TEXT("WellCrankAudio"));
	CrankAudio->SetupAttachment(Crank);
	CrankAudio->SetAutoActivate(false);
	CrankAudio->SetSound(CrankLoop.Get());
	CrankAudio->SetVolumeMultiplier(.38f);
	CrankAudio->bOverrideAttenuation = true;
	CrankAudio->AttenuationOverrides.AttenuationShapeExtents = FVector(100, 0, 0);
	CrankAudio->AttenuationOverrides.FalloffDistance = 800.f;
}

bool ABotanicusWaterSource::CanPlaceWell(UWorld& World, const FVector& Position, const AActor* Ignore)
{
	bool bNearShop = false;
	for (TActorIterator<ABotanicusComputerActor> It(&World); It; ++It)
	{
		if (FVector::DistSquared2D(It->GetActorLocation(), Position) <= FMath::Square(2100.f))
		{
			bNearShop = true;
			break;
		}
	}
	FCollisionQueryParams Query(SCENE_QUERY_STAT(OutdoorWell), false, Ignore);
	return bNearShop && !World.LineTraceTestByChannel(Position + FVector(0,0,90),
		Position + FVector(0,0,1800), ECC_Visibility, Query);
}

bool ABotanicusWaterSource::CanInteract_Implementation(AActor* Interactor) const
{
	return !bLake && Super::CanInteract_Implementation(Interactor);
}

bool ABotanicusWaterSource::IsMechanicalWell() const
{
	return !bLake && GetItemKey() == WellKey;
}

bool ABotanicusWaterSource::IsHook(const UPrimitiveComponent* Component) const
{
	return IsMechanicalWell() && Component == HookTarget;
}

bool ABotanicusWaterSource::IsCrank(const UPrimitiveComponent* Component) const
{
	return IsMechanicalWell() && Component == CrankTarget;
}

void ABotanicusWaterSource::ApplyItemDefinition()
{
	Super::ApplyItemDefinition();
	const bool bWell = IsMechanicalWell();
	const auto Collision = bWell ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision;
	CrankTarget->SetCollisionEnabled(Collision);
	HookTarget->SetCollisionEnabled(Collision);
	Crank->SetVisibility(bWell);
	Rope->SetVisibility(bWell);
	for (const auto& Segment : HookParts)
		Segment->SetVisibility(bWell);
	OnRep_Winch();
}

void ABotanicusWaterSource::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ABotanicusWaterSource, Winch);
}

void ABotanicusWaterSource::RestoreBucket(FGuid BucketId, float WaterLevel)
{
	if (!HasAuthority() || !IsMechanicalWell() || !BucketId.IsValid())
		return;
	Winch = {};
	Winch.BucketId = BucketId;
	Winch.WaterLevel = FMath::Clamp(WaterLevel, 0.f, 1.f);
	OnRep_Winch();
	ForceNetUpdate();
}

bool ABotanicusWaterSource::UseHook(UBotanicusQuickBarComponent& Inventory)
{
	if (!HasAuthority() || !IsMechanicalWell() || !IsHookAvailable())
		return false;

	if (HasBucket())
	{
		FBotanicusCarriedItemState BucketState;
		BucketState.bHasWateringCanState = true;
		BucketState.WateringCanWaterLevel = Winch.WaterLevel;
		int32 SlotIndex = INDEX_NONE;
		if (!Inventory.AddUniqueItem(BucketKey, BucketState, SlotIndex, Winch.BucketId))
			return false;
		Winch = {};
		Inventory.SelectSlotAuthoritative(SlotIndex);
	}
	else
	{
		const auto Slot = Inventory.GetSelectedSlot();
		if (Slot.ItemKey != BucketKey || !Inventory.RemoveQuantity(Inventory.GetSelectedSlotIndex(), 1))
			return false;
		Winch.BucketId = Slot.InstanceId.IsValid() ? Slot.InstanceId : FGuid::NewGuid();
		Winch.WaterLevel = Slot.CarriedState.bHasWateringCanState ? Slot.CarriedState.WateringCanWaterLevel : 1.f;
	}
	PublishWinch();
	return true;
}

void ABotanicusWaterSource::SetCranking(ABotanicusPlayerController& Controller, bool bCranking)
{
	if (!HasAuthority() || !IsMechanicalWell() || !HasBucket())
		return;
	auto* Player = Controller.GetPlayerState<APlayerState>();
	if (!Player)
		return;
	const double Now = GetServerTime();
	if (!bCranking)
	{
		if (Winch.CrankPlayer != Player)
			return;
		Winch.Depth = GetRopeDepth(Now);
		Winch.Direction = 0;
		Winch.CrankPlayer = nullptr;
	}
	else
	{
		if (Winch.Direction != 0 || !Controller.CanOperateWellCrank(*this))
			return;
		Winch.CrankPlayer = Player;
		Winch.Direction = Winch.bReturning ? -1 : 1;
		Winch.StartedAt = Now;
		NextCrankValidationTime = Now + .12;
	}
	OnRep_Winch();
	ForceNetUpdate();
}

double ABotanicusWaterSource::GetServerTime() const
{
	const auto* State = GetWorld()->GetGameState();
	return State ? State->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
}

float ABotanicusWaterSource::GetRopeDepth(double Now) const
{
	const float Traveled = CrankSpeed * FMath::Max(0., Now - Winch.StartedAt);
	return FMath::Clamp(Winch.Depth + Winch.Direction * Traveled, 0.f, WellDepth);
}

void ABotanicusWaterSource::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (Winch.Direction == 0)
		return;

	const double Now = GetServerTime();
	const float Depth = GetRopeDepth(Now);
	UpdateWinchPose(Depth);
	if (!HasAuthority())
		return;

	if (Winch.Direction > 0 && Depth >= WellDepth)
	{
		Winch.Depth = WellDepth;
		Winch.WaterLevel = 1.f;
		Winch.bReturning = true;
		Winch.Direction = -1;
		Winch.StartedAt = Now;
		MulticastWaterSplash(HookTarget->GetComponentLocation());
		PublishWinch();
	}
	else if (Winch.Direction < 0 && Depth <= 0.f)
	{
		Winch.Depth = 0.f;
		Winch.Direction = 0;
		Winch.bReturning = false;
		Winch.CrankPlayer = nullptr;
		PublishWinch();
	}
	else if (Now >= NextCrankValidationTime)
	{
		NextCrankValidationTime = Now + .12;
		const auto* Operator = Winch.CrankPlayer
			? Cast<ABotanicusPlayerController>(Winch.CrankPlayer->GetPlayerController()) : nullptr;
		if (!Operator || !Operator->CanOperateWellCrank(*this))
		{
			Winch.Depth = Depth;
			Winch.Direction = 0;
			Winch.CrankPlayer = nullptr;
			OnRep_Winch();
			ForceNetUpdate();
		}
	}
}

void ABotanicusWaterSource::UpdateWinchPose(float Depth)
{
	const FVector Tip = RaisedHook - FVector(0, 0, Depth);
	HookTarget->SetRelativeLocation(Tip);
	Rope->SetRelativeLocation(FVector(RaisedHook.X, RaisedHook.Y, (Axle.Z + Tip.Z) * .5));
	Rope->SetRelativeScale3D(FVector(.016, .016, (Axle.Z - Tip.Z) * .01));
	Crank->SetRelativeRotation(FQuat(FVector::ForwardVector, Depth / DrumRadius));
}

void ABotanicusWaterSource::StopLocalCrankAudio()
{
	CrankAudio->Stop();
}

void ABotanicusWaterSource::UpdateCrankAudio()
{
	if (GetNetMode() == NM_DedicatedServer)
		return;

	const auto* Operator = Winch.CrankPlayer
		? Cast<ABotanicusPlayerController>(Winch.CrankPlayer->GetPlayerController()) : nullptr;
	// The operator stops hearing the loop as soon as they release, even before the server replies.
	const bool bReleasedLocally = Operator && Operator->IsLocalController()
		&& Operator->LocalCrankingWell.Get() != this;
	if (Winch.Direction == 0 || bReleasedLocally)
	{
		if (CrankAudio->IsPlaying())
			StopLocalCrankAudio();
	}
	else if (!CrankAudio->IsPlaying())
	{
		CrankAudio->Play();
	}
}

void ABotanicusWaterSource::OnRep_Winch()
{
	const bool bShowBucket = IsMechanicalWell() && HasBucket();
	SuspendedBucket->SetVisibility(bShowBucket);
	const bool bShowWater = bShowBucket && Winch.WaterLevel > KINDA_SMALL_NUMBER && GetNetMode() != NM_DedicatedServer;
	if (bShowWater && !BucketWaterSurface && BucketWaterMaterial && SuspendedBucket->GetStaticMesh())
		BucketWaterSurface = BotanicusBucketSurface::Create(*SuspendedBucket, *BucketWaterMaterial);
	if (BucketWaterSurface)
	{
		BucketWaterSurface->SetVisibility(bShowWater);
		if (bShowWater)
			BotanicusBucketSurface::SetFill(*BucketWaterSurface, Winch.WaterLevel);
	}
	UpdateWinchPose(Winch.Direction == 0 ? Winch.Depth : GetRopeDepth(GetServerTime()));
	UpdateCrankAudio();
}

void ABotanicusWaterSource::PublishWinch()
{
	OnRep_Winch();
	ForceNetUpdate();
	if (auto* Mode = GetWorld()->GetAuthGameMode<ABotanicusGameMode>())
		Mode->ScheduleInventoryAutosave();
}

void ABotanicusWaterSource::MulticastWaterSplash_Implementation(FVector_NetQuantize Location)
{
	if (GetNetMode() != NM_DedicatedServer)
	{
		SplashAudio->SetWorldLocation(Location);
		SplashAudio->Play();
	}
}

ABotanicusShopWell::ABotanicusShopWell()
{
	static ConstructorHelpers::FObjectFinderOptional<UStaticMesh> Structure(
		TEXT("/Game/Botanicus/Items/itemsMesh/puits/SM_PuitsStructure.SM_PuitsStructure"));
	bUseBlueprintAppearance = true;
	Mesh->SetStaticMesh(Structure.Get());
	Mesh->SetRelativeLocation(WellMeshOffset);
	Mesh->SetRelativeScale3D(WellMeshScale);
	// Level actors keep their authored transform. Replacements replicate their exact placement once.
	SetReplicateMovement(false);
}

void ABotanicusShopWell::AdoptLevelMesh(UWorld& World)
{
	static const FSoftObjectPath OriginalWell(TEXT("/Game/Botanicus/Items/itemsMesh/puits/puits.puits"));
	static const FSoftObjectPath WellStructure(TEXT("/Game/Botanicus/Items/itemsMesh/puits/SM_PuitsStructure.SM_PuitsStructure"));
	TOptional<FTransform> MeshPlacement;
	for (TActorIterator<AStaticMeshActor> It(&World); It; ++It)
	{
		const auto* Component = It->GetStaticMeshComponent();
		const UStaticMesh* Asset = Component ? Component->GetStaticMesh().Get() : nullptr;
		if (!Asset)
			continue;

		const FSoftObjectPath MeshPath(Asset);
		if (MeshPath != OriginalWell && MeshPath != WellStructure)
			continue;

		if (!MeshPlacement.IsSet())
			MeshPlacement = Component->GetComponentTransform();
		It->SetActorHiddenInGame(true);
		It->SetActorEnableCollision(false);
	}

	if (!MeshPlacement.IsSet() || World.GetNetMode() == NM_Client || TActorIterator<ABotanicusShopWell>(&World))
		return;

	const FTransform& Source = MeshPlacement.GetValue();
	// Cancel the gameplay well's component offset and scale so its body matches the imported mesh exactly.
	const FTransform Placement(Source.GetRotation(), Source.TransformPosition(-WellMeshOffset / WellMeshScale),
		Source.GetScale3D() / WellMeshScale);
	FActorSpawnParameters Spawn;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (auto* Well = World.SpawnActor<ABotanicusShopWell>(ABotanicusShopWell::StaticClass(), Placement, Spawn))
	{
		Well->ImportedPlacement = Placement;
		Well->ForceNetUpdate();
	}
}

void ABotanicusShopWell::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	InitializePlacedItem(WellKey);
}

void ABotanicusShopWell::BeginPlay()
{
	Super::BeginPlay();
	InitializePlacedItem(WellKey);
	OnRep_Unlocked();
}

void ABotanicusShopWell::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ABotanicusShopWell, bUnlocked);
	DOREPLIFETIME_CONDITION(ABotanicusShopWell, ImportedPlacement, COND_InitialOnly);
}

void ABotanicusShopWell::Unlock()
{
	if (HasAuthority() && !bUnlocked)
	{
		bUnlocked = true;
		OnRep_Unlocked();
		ForceNetUpdate();
	}
}

void ABotanicusShopWell::OnRep_ImportedPlacement()
{
	SetActorTransform(ImportedPlacement, false, nullptr, ETeleportType::TeleportPhysics);
}

void ABotanicusShopWell::OnRep_Unlocked()
{
	SetActorHiddenInGame(!bUnlocked);
	SetActorEnableCollision(bUnlocked);
}
