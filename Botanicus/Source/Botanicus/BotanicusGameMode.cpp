// Copyright Epic Games, Inc. All Rights Reserved.

#include "BotanicusGameMode.h"
#include "Components/CapsuleComponent.h"
#include "Engine/PlayerStartPIE.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerStart.h"
#include "Growing/BotanicusCarnivorePrototype.h"
#include "Growing/BotanicusPlantSubsystem.h"
#include "Hunting/BotanicusSlingshot.h"
#include "Hunting/BotanicusPigeon.h"
#include "Delivery/BotanicusBotanistBookActor.h"
#include "Growing/BotanicusPlanterSoil.h"
#include "Tools/BotanicusMultiToolComponent.h"
#include "Gardening/BotanicusGardeningRobotBase.h"

#include "Botanicus.h"
#include "BotanicusCharacter.h"
#include "BotanicusGameState.h"
#include "BotanicusPlayerController.h"
#include "Catalog/BotanicusItemCatalogSubsystem.h"
#include "Building/BotanicusCatalogBuildingActor.h"
#include "Building/BotanicusElementalGreenhouseActor.h"
#include "Delivery/BotanicusDeliveryParcelActor.h"
#include "Delivery/BotanicusDeliveryZoneActor.h"
#include "Delivery/BotanicusLargeEquipmentActor.h"
#include "Delivery/BotanicusPlaceableItemActor.h"
#include "Decoration/BotanicusBrokenFlowerPotActor.h"
#include "Environment/BotanicusClimateDeviceActor.h"
#include "Growing/BotanicusPlantPotActor.h"
#include "Growing/BotanicusMultiPlantPotActor.h"
#include "Growing/BotanicusWateringCanActor.h"
#include "Growing/BotanicusWaterSource.h"
#include "Growing/BotanicusWaterReserveActor.h"
#include "IllegalTrade/BotanicusIllegalPlanterActor.h"
#include "IllegalTrade/BotanicusIllegalTradeManager.h"
#include "Sales/BotanicusSalesDisplayActor.h"
#include "Sales/BotanicusSalesShelfActor.h"
#include "Growing/BotanicusPotStack.h"
#include "Sales/BotanicusSalePotActor.h"
#include "Sales/BotanicusCommercialCarnivore.h"
#include "Sales/BotanicusCashRegisterActor.h"
#include "Storage/BotanicusStorageShelfActor.h"
#include "Engine/LocalPlayer.h"
#include "EngineUtils.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Kismet/GameplayStatics.h"
#include "NavigationSystem.h"
#include "QuickBar/BotanicusQuickBarComponent.h"
#include "Save/BotanicusWorldSaveGame.h"
#include "Deliveroohrooh/BotanicusDeliveryOrderManager.h"
#include "Deliveroohrooh/BotanicusDeliveryOrderActors.h"
#include "TimerManager.h"
#include "Visitors/BotanicusVisitorManager.h"
#include "Preparation/BotanicusComputerActor.h"
#include "Preparation/BotanicusPreparationWorkbenchActor.h"

namespace
{
	const FName PurchasedBuildingTag(TEXT("BotanicusPurchasedBuilding"));
	const FName CarnivoreValidationContainerTag(TEXT("CarnivoreValidationContainer"));

	// Legacy saves contain the class and pose, but no tag identifying these
	// level props. Match only the untouched fixtures at either authored station.
	bool IsLegacyCarnivoreValidationFixture(const FBotanicusSavedWorldItem& Item)
	{
		if (Item.Quantity != 1 || !Item.Transform.GetScale3D().Equals(FVector::OneVector, .001))
			return false;

		const auto IsAtStation = [&Item](const FVector& Location, double Yaw)
		{
			return Item.Transform.GetLocation().Equals(Location, .02) &&
				Item.Transform.Rotator().Equals(FRotator(0., Yaw, 0.), .001);
		};
		const FString ClassPath = Item.ActorClass.ToString();
		if (Item.ItemKey == TEXT("PlantPot") &&
			ClassPath == TEXT("/Game/Botanicus/blueprints/BP_Item_PlantPot.BP_Item_PlantPot_C"))
		{
			return Item.bPlantPotHasSoil && Item.SoilFillLevels == TArray<float>{1.f} &&
				Item.PlantKey.IsNone() && !Item.PlantCarnivore.IsSet() &&
				Item.PlantWaterLevel == .5f && Item.PlantGrowthProgress == 0.f &&
				Item.PlantCareScore == 0.f && Item.PlantWateringCount == 0 &&
				(IsAtStation(FVector(-7881.721358, -4208.252506, 102.07), -8.335808) ||
				 IsAtStation(FVector(-7961.721358, -7238.252506, 172.07), -88.335808));
		}
		if (Item.ItemKey == TEXT("PreparationPlanter2") &&
			ClassPath == TEXT("/Game/Botanicus/blueprints/Planters/BP_Item_PreparationPlanter2.BP_Item_PreparationPlanter2_C"))
		{
			return Item.MultiPlanterSoilUnits == 2 &&
				Item.SoilFillLevels == TArray<float>{1.f, 1.f, 0.f, 0.f} &&
				Item.MultiPlanterWaterLevels == TArray<float>{.5f, .5f, 0.f, 0.f} &&
				Item.MultiPlanterCarnivores.IsEmpty() &&
				!Item.MultiPlanterPlantKeys.ContainsByPredicate([](FName Key) { return !Key.IsNone(); }) &&
				!Item.MultiPlanterGrowthProgress.ContainsByPredicate([](float Value) { return Value != 0.f; }) &&
				!Item.MultiPlanterWateringCounts.ContainsByPredicate([](int32 Count) { return Count != 0; }) &&
				!Item.MultiPlanterCareScores.ContainsByPredicate([](float Value) { return Value != 0.f; }) &&
				(IsAtStation(FVector(-7902.742673, -4351.720636, 102.07), -8.335808) ||
				 IsAtStation(FVector(-8106.660198, -7242.463532, 172.07), -88.335808));
		}
		return false;
	}

}

ABotanicusGameMode::ABotanicusGameMode()
{
	GameStateClass = ABotanicusGameState::StaticClass();
}

void ABotanicusGameMode::InitGame(
	const FString& MapName,
	const FString& Options,
	FString& ErrorMessage)
{
	// Existing Blueprint game modes may still serialize the former base
	// GameState class. Enforce the shared Botanicus state before it is spawned.
	GameStateClass = ABotanicusGameState::StaticClass();
	Super::InitGame(MapName, Options, ErrorMessage);
}

void ABotanicusGameMode::BeginPlay()
{
	Super::BeginPlay();

	if (HasAuthority())
	{
		WorldTeardownHandle = FWorldDelegates::OnWorldBeginTearDown.AddUObject(this, &ABotanicusGameMode::SaveBeforeWorldTeardown);
		const bool bLoadedAutosave = LoadAutosave();
		InitializeSharedEconomy();
		ABotanicusShopWell::AdoptLevelMesh(*GetWorld());
		RestoreWorldState();
		if (const auto* State = GetGameState<ABotanicusGameState>(); State && State->GetVendorProgression().Watering >= 1)
			EnsureShopWell();
		if (!bLoadedAutosave)
			SpawnStarterBucket();
		if (UWorld* World = GetWorld())
		{
			auto* DeliveryOrders = ABotanicusDeliveryOrderManager::Find(World);
			if (!DeliveryOrders)
				DeliveryOrders = World->SpawnActor<ABotanicusDeliveryOrderManager>();
			if (DeliveryOrders && CurrentSaveGame)
				DeliveryOrders->RestoreSnapshot(CurrentSaveGame->DeliveryOrderSnapshot);

			TActorIterator<ABotanicusVisitorManager> ManagerIt(World);
			if (!ManagerIt)
			{
				World->SpawnActor<ABotanicusVisitorManager>();
			}
			TActorIterator<ABotanicusIllegalTradeManager> IllegalManagerIt(World);
			if (!IllegalManagerIt)
			{
				World->SpawnActor<ABotanicusIllegalTradeManager>();
			}

			for (FConstPlayerControllerIterator ControllerIt =
					 World->GetPlayerControllerIterator();
				 ControllerIt;
				 ++ControllerIt)
			{
				// The listen-server pawn may have been restarted before
				// GameMode::BeginPlay loaded the autosave. Replay its
				// inventory/transform restoration now that data is ready.
				RestorePlayerInventory(ControllerIt->Get());
				if (DeliveryOrders)
					DeliveryOrders->RestorePaperHolder(ControllerIt->Get());
				RestorePlayerEconomy(ControllerIt->Get());
				EnsureStarterFixtures(ControllerIt->Get());
			}
			// At this point the listen-server pawn already exists on normal maps.
			// Populate immediately so the props are visible as soon as play starts.
			MaintainBrokenFlowerPots();

			World->GetTimerManager().SetTimer(
				BrokenFlowerPotSpawnTimer,
				this,
				&ABotanicusGameMode::MaintainBrokenFlowerPots,
				FMath::Max(10.0f, BrokenFlowerPotRespawnInterval),
				true,
				2.0f);
		}
		bAutosaveReady = true;
		for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
			TryGrantCarnivoreRifle(It->Get());
	}
}

void ABotanicusGameMode::SetTime(float Hour)
{
	if (ABotanicusGameState* State = GetGameState<ABotanicusGameState>())
	{
		State->SetDayTimeMinutesForDevelopment(FMath::Fmod(FMath::Max(0.0f, Hour), 24.0f) * 60.0f);
		ScheduleInventoryAutosave();
	}
}

void ABotanicusGameMode::SetSuspicion(int32 Value)
{
	if (ABotanicusGameState* State = GetGameState<ABotanicusGameState>())
	{
		State->SetSuspicionForDevelopment(Value);
		ScheduleInventoryAutosave();
	}
}

void ABotanicusGameMode::SpawnIllegalCustomer()
{
	if (!GetWorld()) return;
	for (TActorIterator<ABotanicusIllegalTradeManager> It(GetWorld()); It; ++It)
	{
		It->DebugSpawnCustomer();
		return;
	}
	ABotanicusIllegalTradeManager* Manager = GetWorld()->SpawnActor<ABotanicusIllegalTradeManager>();
	if (Manager) Manager->DebugSpawnCustomer();
}

void ABotanicusGameMode::SetIllegalPlantGrowth(float Percent)
{
	if (!GetWorld()) return;
	for (TActorIterator<ABotanicusIllegalPlanterActor> It(GetWorld()); It; ++It)
	{
		It->SetAllGrowthForDevelopment(Percent / 100.0f);
	}
}

void ABotanicusGameMode::FillIllegalPlanterWater()
{
	if (!GetWorld()) return;
	for (TActorIterator<ABotanicusIllegalPlanterActor> It(GetWorld()); It; ++It)
	{
		It->FillWaterForDevelopment();
	}
}

void ABotanicusGameMode::MaintainBrokenFlowerPots()
{
	UWorld* World = GetWorld();
	if (!HasAuthority() || !World)
	{
		return;
	}

	int32 ExistingCount = 0;
	TArray<ABotanicusBrokenFlowerPotActor*> PotsToRelocate;
	for (TActorIterator<ABotanicusBrokenFlowerPotActor> PotIt(World);
		 PotIt;
		 ++PotIt)
	{
		if (IsValid(*PotIt) &&
			!PotIt->IsActorBeingDestroyed() &&
			!PotIt->ActorHasTag(TEXT("BotanicusPlacementPreview")))
		{
			// Older saves may contain pots placed on a roof or sky collision.
			// Mark anything far above/below every current player for repair.
			float ClosestVerticalDistance = TNumericLimits<float>::Max();
			for (FConstPlayerControllerIterator ControllerIt =
					 World->GetPlayerControllerIterator();
				 ControllerIt;
				 ++ControllerIt)
			{
				if (const APlayerController* Controller = ControllerIt->Get())
				{
					if (const APawn* Pawn = Controller->GetPawn())
					{
						ClosestVerticalDistance = FMath::Min(
							ClosestVerticalDistance,
							FMath::Abs(PotIt->GetActorLocation().Z -
								Pawn->GetActorLocation().Z));
					}
				}
			}
			if (ClosestVerticalDistance > 1000.0f)
			{
				PotsToRelocate.Add(*PotIt);
			}
			++ExistingCount;
		}
	}

	for (ABotanicusBrokenFlowerPotActor* Pot : PotsToRelocate)
	{
		FTransform RepairedTransform;
		if (IsValid(Pot) &&
			FindBrokenFlowerPotSpawnTransform(RepairedTransform))
		{
			Pot->SetActorTransform(
				RepairedTransform,
				false,
				nullptr,
				ETeleportType::TeleportPhysics);
			Pot->ForceNetUpdate();
			UE_LOG(
				LogBotanicus,
				Display,
				TEXT("Repositioned sky pot '%s' at %s."),
				*Pot->GetName(),
				*Pot->GetActorLocation().ToCompactString());
		}
	}

	const int32 SpawnCount = FMath::Max(
		0,
		MinimumBrokenFlowerPots - ExistingCount);
	UE_LOG(
		LogBotanicus,
		Verbose,
		TEXT("Broken flower pots: %d active, %d requested."),
		ExistingCount,
		SpawnCount);
	int32 SpawnedCount = 0;
	for (int32 Index = 0; Index < SpawnCount; ++Index)
	{
		FTransform SpawnTransform;
		if (!FindBrokenFlowerPotSpawnTransform(SpawnTransform))
		{
			UE_LOG(
				LogBotanicus,
				Warning,
				TEXT("Broken flower pot spawn: no valid ground location found."));
			break;
		}

		FActorSpawnParameters SpawnParameters;
		SpawnParameters.SpawnCollisionHandlingOverride =
			ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
		if (ABotanicusBrokenFlowerPotActor* Pot =
				World->SpawnActor<ABotanicusBrokenFlowerPotActor>(
					ABotanicusBrokenFlowerPotActor::StaticClass(),
					SpawnTransform,
					SpawnParameters))
		{
			Pot->InitializePlacedItem(TEXT("BrokenFlowerPot"), 1);
			Pot->ForceNetUpdate();
			++SpawnedCount;
		}
	}
	if (SpawnedCount > 0)
	{
		UE_LOG(
			LogBotanicus,
			Display,
			TEXT("Spawned %d broken flower pot(s)."),
			SpawnedCount);
	}
}

bool ABotanicusGameMode::FindBrokenFlowerPotSpawnTransform(
	FTransform& OutTransform) const
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}

	TArray<APawn*> PlayerPawns;
	for (FConstPlayerControllerIterator ControllerIt =
			 World->GetPlayerControllerIterator();
		 ControllerIt;
		 ++ControllerIt)
	{
		if (APlayerController* Controller = ControllerIt->Get())
		{
			if (APawn* Pawn = Controller->GetPawn())
			{
				PlayerPawns.Add(Pawn);
			}
		}
	}
	if (PlayerPawns.IsEmpty())
	{
		return false;
	}

	UNavigationSystemV1* Navigation =
		FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);

	for (int32 Attempt = 0; Attempt < 20; ++Attempt)
	{
		APawn* CenterPawn =
			PlayerPawns[FMath::RandRange(0, PlayerPawns.Num() - 1)];
		FVector CandidateLocation = FVector::ZeroVector;
		FNavLocation RandomLocation;
		const bool bFoundNavigationPoint =
			Navigation &&
			Navigation->GetRandomReachablePointInRadius(
				CenterPawn->GetActorLocation(),
				BrokenFlowerPotSpawnRadius,
				RandomLocation);
		if (bFoundNavigationPoint)
		{
			CandidateLocation = RandomLocation.Location;
		}
		else
		{
			const float Angle = FMath::FRandRange(0.0f, 2.0f * PI);
			const float Distance = FMath::FRandRange(
				500.0f,
				BrokenFlowerPotSpawnRadius);
			CandidateLocation = CenterPawn->GetActorLocation() +
				FVector(
					FMath::Cos(Angle) * Distance,
					FMath::Sin(Angle) * Distance,
					0.0f);
		}

		bool bTooCloseToPlayer = false;
		for (const APawn* PlayerPawn : PlayerPawns)
		{
			if (IsValid(PlayerPawn) &&
				FVector::DistSquared2D(
					CandidateLocation,
					PlayerPawn->GetActorLocation()) <
					FMath::Square(700.0f))
			{
				bTooCloseToPlayer = true;
				break;
			}
		}
		if (bTooCloseToPlayer)
		{
			continue;
		}

		bool bTooCloseToAnotherPot = false;
		for (TActorIterator<ABotanicusBrokenFlowerPotActor> PotIt(World);
			 PotIt;
			 ++PotIt)
		{
			if (FVector::DistSquared2D(
					CandidateLocation,
					PotIt->GetActorLocation()) <
				FMath::Square(250.0f))
			{
				bTooCloseToAnotherPot = true;
				break;
			}
		}
		if (bTooCloseToAnotherPot)
		{
			continue;
		}

		FCollisionQueryParams QueryParams(
			SCENE_QUERY_STAT(BotanicusBrokenPotGround),
			false);
		for (const APawn* PlayerPawn : PlayerPawns)
		{
			QueryParams.AddIgnoredActor(PlayerPawn);
		}
		FHitResult GroundHit;
		// Start close to the navigation/player height. Starting thousands of
		// units overhead selected roofs and sky collision before the real floor.
		const FVector TraceStart = FVector(
			CandidateLocation.X,
			CandidateLocation.Y,
			CandidateLocation.Z + 150.0f);
		const FVector TraceEnd = FVector(
			CandidateLocation.X,
			CandidateLocation.Y,
			CandidateLocation.Z - 2000.0f);
		FCollisionObjectQueryParams GroundObjectTypes;
		GroundObjectTypes.AddObjectTypesToQuery(ECC_WorldStatic);
		const bool bFoundStaticGround =
			World->LineTraceSingleByObjectType(
				GroundHit,
				TraceStart,
				TraceEnd,
				GroundObjectTypes,
				QueryParams)
				&& GroundHit.ImpactNormal.Z >= 0.65f;
		float PawnCollisionRadius = 0.0f;
		float PawnCollisionHalfHeight = 0.0f;
		CenterPawn->GetSimpleCollisionCylinder(
			PawnCollisionRadius,
			PawnCollisionHalfHeight);
		const bool bGroundNearExpectedHeight =
			bFoundStaticGround &&
			FMath::Abs(GroundHit.ImpactPoint.Z - CandidateLocation.Z) <= 500.0f;
		const FVector GroundLocation = bGroundNearExpectedHeight
			? GroundHit.ImpactPoint
			: FVector(
				CandidateLocation.X,
				CandidateLocation.Y,
				CenterPawn->GetActorLocation().Z -
					FMath::Max(1.0f, PawnCollisionHalfHeight));

		const FRotator Rotation(
			FMath::FRandRange(-6.0f, 6.0f),
			FMath::FRandRange(0.0f, 360.0f),
			FMath::FRandRange(-6.0f, 6.0f));
		OutTransform = FTransform(
			Rotation,
			GroundLocation + FVector(0.0f, 0.0f, 4.0f));
		return true;
	}

	return false;
}

void ABotanicusGameMode::SaveBeforeWorldTeardown(UWorld* World)
{
	if (World == GetWorld() && bAutosaveReady && !bSavedBeforeWorldTeardown)
		bSavedBeforeWorldTeardown = BotanicusSaveNow();
}

void ABotanicusGameMode::EndPlay(
	const EEndPlayReason::Type EndPlayReason)
{
	FWorldDelegates::OnWorldBeginTearDown.Remove(WorldTeardownHandle);
	if (HasAuthority() && !bSavedBeforeWorldTeardown)
		BotanicusSaveNow();

	Super::EndPlay(EndPlayReason);
}

void ABotanicusGameMode::PostLogin(APlayerController* NewPlayer)
{
	Super::PostLogin(NewPlayer);

	if (HasAuthority())
	{
		RestorePlayerEconomy(NewPlayer);
		TryGrantCarnivoreRifle(NewPlayer);
	}
}

void ABotanicusGameMode::TryGrantCarnivoreRifle(APlayerController* EligiblePlayer)
{
	auto* Shop = GetGameState<ABotanicusGameState>();
	auto* Hunter = EligiblePlayer ? Cast<ABotanicusCharacter>(EligiblePlayer->GetPawn()) : nullptr;
	auto* Inventory = Hunter ? Hunter->GetQuickBarComponent() : nullptr;
	if (!HasAuthority() || !BotanicusCarnivorePrototype::IsValidationWorld(GetWorld()) ||
		!bAutosaveReady || !Shop || !Inventory || Shop->HasGrantedCarnivoreRifle() ||
		!UBotanicusPlantSubsystem::AreCarnivoresUnlocked(GetWorld(), false))
		return;

	const FName ItemKey = ABotanicusHuntingRifle::RifleKey();
	int32 Added = INDEX_NONE;
	if (!Inventory->AddItem(ItemKey, 1, Added))
	{
		auto* RifleClass = ABotanicusSlingshot::ResolveItemClass();
		FActorSpawnParameters Spawn;
		Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButDontSpawnIfColliding;
		const FVector At = Hunter->GetActorLocation() + Hunter->GetActorForwardVector() * 105.f - FVector(0., 0., 40.);
		auto* Rifle = GetWorld()->SpawnActor<ABotanicusHuntingRifle>(RifleClass, At, Hunter->GetActorRotation(), Spawn);
		if (!Rifle)
			return;
		Rifle->InitializePlacedItem(ItemKey);
	}
	Shop->SetCarnivoreRifleGranted(true);
	ScheduleInventoryAutosave();
	EligiblePlayer->ClientMessage(NSLOCTEXT("Carnivore", "SharedSlingshotReward", "Récompense du magasin : un lance-pierre offert à l’équipe.").ToString());
}

AActor* ABotanicusGameMode::ChoosePlayerStart_Implementation(AController* Player)
{
	if (UWorld* World = GetWorld())
		if (APlayerStart* Start = BotanicusCarnivorePrototype::FindValidationStart(*World))
			return Start;
	return Super::ChoosePlayerStart_Implementation(Player);
}

APawn* ABotanicusGameMode::SpawnDefaultPawnAtTransform_Implementation(AController* NewPlayer, const FTransform& SpawnTransform)
{
	if (!BotanicusCarnivorePrototype::IsValidationWorld(GetWorld()))
		return Super::SpawnDefaultPawnAtTransform_Implementation(NewPlayer, SpawnTransform);

	// The PIE start authored on this map can be inside the floor collision,
	// and several players may join before the first pawn has left the lane.
	const FVector Offsets[] = {{0., 0., 85.}, {0., 110., 85.}, {0., -110., 85.}, {-110., 0., 85.}};
	for (const FVector& Offset : Offsets)
	{
		FTransform Candidate = SpawnTransform;
		Candidate.AddToTranslation(SpawnTransform.GetRotation().RotateVector(Offset));
		if (APawn* Pawn = Super::SpawnDefaultPawnAtTransform_Implementation(NewPlayer, Candidate))
			return Pawn;
	}
	return Super::SpawnDefaultPawnAtTransform_Implementation(NewPlayer, SpawnTransform);
}

void ABotanicusGameMode::RestartPlayer(AController* NewPlayer)
{
	Super::RestartPlayer(NewPlayer);
	RestoreRestartedPlayer(NewPlayer, true);
}

void ABotanicusGameMode::RestoreRestartedPlayer(AController* NewPlayer, bool bRestorePosition)
{
	if (HasAuthority())
	{
		RestorePlayerInventory(NewPlayer, bRestorePosition);
		if (auto* Orders = ABotanicusDeliveryOrderManager::Find(GetWorld()))
			Orders->RestorePaperHolder(NewPlayer);
		RestorePlayerEconomy(NewPlayer);
		if (auto* Player = Cast<APlayerController>(NewPlayer))
			TryGrantCarnivoreRifle(Player);
		if (bAutosaveReady)
		{
			EnsureStarterFixtures(NewPlayer);
		}
	}
}

bool ABotanicusGameMode::ResetPlayerPosition(APlayerController& Player)
{
	UWorld* World = GetWorld();
	if (!HasAuthority() || !World)
		return false;

	APawn* Pawn = Player.GetPawn();
	ACharacter* Character = Cast<ACharacter>(Pawn);
	const UClass* PawnClass = GetDefaultPawnClassForController(&Player);
	const ACharacter* CharacterTemplate = Character;
	if (!Pawn && PawnClass)
		CharacterTemplate = Cast<ACharacter>(PawnClass->GetDefaultObject());
	if (!CharacterTemplate)
		return false;

	const UCapsuleComponent* Capsule = CharacterTemplate->GetCapsuleComponent();
	const UCharacterMovementComponent* Movement = CharacterTemplate->GetCharacterMovement();
	const float Radius = Capsule->GetScaledCapsuleRadius();
	const float HalfHeight = Capsule->GetScaledCapsuleHalfHeight();
	const float Spacing = 2.f * Radius + 35.f;
	const FCollisionShape Shape = FCollisionShape::MakeCapsule(Radius, HalfHeight);
	const FCollisionResponseParams Responses(Capsule->GetCollisionResponseToChannels());
	const FCollisionQueryParams Query(SCENE_QUERY_STAT(BotanicusResetPlayerPosition), false, Pawn);
	const FCollisionObjectQueryParams GroundObjects(ECC_WorldStatic);
	const FVector Offsets[] = {
		FVector::ZeroVector, FVector::ForwardVector, FVector::BackwardVector,
		FVector::RightVector, FVector::LeftVector, FVector(1, 1, 0), FVector(1, -1, 0),
		FVector(-1, 1, 0), FVector(-1, -1, 0)
	};
	const auto TryAroundStart = [&](const AActor& Start)
	{
		const FRotator Rotation(0.f, Start.GetActorRotation().Yaw, 0.f);
		for (const FVector& Offset : Offsets)
		{
			const FVector Point = Start.GetActorLocation() + Rotation.RotateVector(Offset * Spacing);
			FHitResult Floor;
			if (!World->LineTraceSingleByObjectType(Floor, Point + FVector(0, 0, 200),
				Point - FVector(0, 0, 350), GroundObjects, Query) || !Movement->IsWalkable(Floor))
			{
				continue;
			}

			const FVector Destination = Floor.ImpactPoint + FVector(0, 0, HalfHeight + 4.f);
			if (World->OverlapBlockingTestByChannel(Destination, FQuat::Identity,
				Capsule->GetCollisionObjectType(), Shape, Query, Responses))
			{
				continue;
			}

			if (Character)
			{
				if (!Character->TeleportTo(Destination, Rotation))
					continue;

				UCharacterMovementComponent* CharacterMovement = Character->GetCharacterMovement();
				Character->ConsumeMovementInputVector();
				CharacterMovement->StopMovementImmediately();
				CharacterMovement->ClearAccumulatedForces();
				CharacterMovement->SetMovementMode(MOVE_Falling);
				CharacterMovement->ForceClientAdjustment();
				Character->ForceNetUpdate();
				Player.SetControlRotation(Rotation);
				if (!Player.IsLocalPlayerController())
					Player.ClientSetLocation(Character->GetActorLocation(), Rotation);
			}
			else
			{
				RestartPlayerAtTransform(&Player, FTransform(Rotation, Destination));
				if (!IsValid(Player.GetPawn()))
					continue;

				RestoreRestartedPlayer(&Player, false);
			}

			ScheduleInventoryAutosave();
			return true;
		}
		return false;
	};

	// Prefer the map's start to the temporary "Play From Here" location.
	for (TActorIterator<APlayerStart> It(World); It; ++It)
	{
		if (!It->IsA<APlayerStartPIE>() && TryAroundStart(**It))
			return true;
	}

	const AActor* Start = FindPlayerStart(&Player);
	return Start && TryAroundStart(*Start);
}

void ABotanicusGameMode::Logout(AController* Exiting)
{
	if (HasAuthority() && GetWorld() && !GetWorld()->bIsTearingDown)
	{
		if (ABotanicusCharacter* Character =
			Cast<ABotanicusCharacter>(Exiting->GetPawn()))
		{
			if (ABotanicusWateringCanActor* WateringCan =
				Character->GetHeldWateringCan())
			{
				// A handheld tool remains in the shared world when its
				// carrier disconnects and is then captured by the save.
				WateringCan->Drop();
			}
		}
		ReturnBotanistBookFrom(Exiting);
		if (auto* Orders = ABotanicusDeliveryOrderManager::Find(GetWorld()))
			Orders->ReleasePaperHolder(Exiting);
		CapturePlayerInventory(Exiting);
		CapturePlayerEconomy(Exiting);
		BotanicusSaveNow();
	}

	Super::Logout(Exiting);
}

void ABotanicusGameMode::ScheduleInventoryAutosave()
{
	if (!HasAuthority() || !bAutosaveReady ||
		bInventoryAutosaveScheduled || !GetWorld())
	{
		return;
	}
	bInventoryAutosaveScheduled = true;
	GetWorld()->GetTimerManager().SetTimerForNextTick(
		this,
		&ABotanicusGameMode::FlushScheduledInventoryAutosave);
}

void ABotanicusGameMode::FlushScheduledInventoryAutosave()
{
	bInventoryAutosaveScheduled = false;
	BotanicusSaveNow();
}

bool ABotanicusGameMode::BotanicusSaveNow()
{
	UWorld* World = GetWorld();
	if (!HasAuthority() || !World)
	{
		return false;
	}
	if (bSavedBeforeWorldTeardown)
		return true;

	if (!CurrentSaveGame)
	{
		CurrentSaveGame =
			Cast<UBotanicusWorldSaveGame>(
				UGameplayStatics::CreateSaveGameObject(
					UBotanicusWorldSaveGame::StaticClass()));
	}
	if (!CurrentSaveGame)
	{
		return false;
	}

	CurrentSaveGame->MapName =
		UGameplayStatics::GetCurrentLevelName(this, true);
	CurrentSaveGame->SaveVersion = 39;
	if (const auto* DeliveryOrders = ABotanicusDeliveryOrderManager::Find(World))
		DeliveryOrders->CaptureSnapshot(CurrentSaveGame->DeliveryOrderSnapshot);
	if (const ABotanicusGameState* BotanicusGameState =
		World->GetGameState<ABotanicusGameState>())
	{
		CurrentSaveGame->bElectricWhipUnlocked=BotanicusGameState->IsElectricWhipUnlocked();
		CurrentSaveGame->bGrantedCarnivoreRifle = BotanicusGameState->HasGrantedCarnivoreRifle();
		CurrentSaveGame->SharedFunds =
			BotanicusGameState->GetSharedFunds();
		CurrentSaveGame->VendorProgression = BotanicusGameState->GetVendorProgression();
		CurrentSaveGame->MainShopLevel =
			BotanicusGameState->GetMainShopLevel();
		CurrentSaveGame->bMainShopOpen =
			BotanicusGameState->IsMainShopOpen();
		CurrentSaveGame->CurrentDayNumber =
			BotanicusGameState->GetCurrentDayNumber();
		CurrentSaveGame->bShopDayActive =
			BotanicusGameState->IsShopDayActive();
		CurrentSaveGame->DailyPlantsSold =
			BotanicusGameState->GetDailyPlantsSold();
		CurrentSaveGame->DailyRevenue =
			BotanicusGameState->GetDailyRevenue();
		CurrentSaveGame->DailySatisfactionTotal =
			BotanicusGameState->GetDailySatisfactionTotal();
		CurrentSaveGame->DailyReviewCount =
			BotanicusGameState->GetDailyReviewCount();
		CurrentSaveGame->DayStartReputation =
			BotanicusGameState->GetDayStartReputation();
		CurrentSaveGame->DayTimeMinutes =
			BotanicusGameState->GetDayTimeMinutes();
		CurrentSaveGame->Suspicion =
			BotanicusGameState->GetSuspicion();
		CurrentSaveGame->TotalPlantsSold =
			BotanicusGameState->GetTotalPlantsSold();
		CurrentSaveGame->TotalCatalogOrders =
			BotanicusGameState->GetTotalCatalogOrders();
		CurrentSaveGame->ShopReputationPoints =
			BotanicusGameState->GetShopReputationPoints();
		CurrentSaveGame->LastVisitorSatisfaction =
			BotanicusGameState->GetLastVisitorSatisfaction();
		CurrentSaveGame->TotalVisitorReviews =
			BotanicusGameState->GetTotalVisitorReviews();
		CurrentSaveGame->TrendColorTag =
			BotanicusGameState->GetTrendColorTag();
		CurrentSaveGame->TrendTypeTag =
			BotanicusGameState->GetTrendTypeTag();
		CurrentSaveGame->TrendQualityTag =
			BotanicusGameState->GetTrendQualityTag();
		CurrentSaveGame->TrendRemainingSeconds =
			BotanicusGameState->GetTrendRemainingSeconds();
		CurrentSaveGame->DiscoveredDiseaseKeys =
			BotanicusGameState->GetDiscoveredDiseaseKeys();
	}
	CurrentSaveGame->BuildingActors.Reset();
	CurrentSaveGame->Paths.Reset();
	CurrentSaveGame->VisitorZones.Reset();
	CurrentSaveGame->RefundZones.Reset();
	CurrentSaveGame->bHasDeliveryZone = false;
	CurrentSaveGame->DeliveryZoneTransform = FTransform::Identity;
	// EndPlay can save again after the level has already released its actors.
	const auto* PreviousBook = World->bIsTearingDown
		? CurrentSaveGame->WorldItems.FindByPredicate(IsSavedBotanistBook) : nullptr;
	TOptional<FBotanicusSavedWorldItem> BookBeforeTeardown;
	if (PreviousBook)
	{
		BookBeforeTeardown = *PreviousBook;
	}
	CurrentSaveGame->WorldItems.Reset();
	TMap<const ABotanicusPlaceableItemActor*, int32> SavedPotIndices;
	CurrentSaveGame->HuntedPigeons.Reset();
	for (TActorIterator<ABotanicusPigeon> Bird(World); Bird; ++Bird)
	{
		FBotanicusSavedHuntedPigeon HuntedPigeon;
		if (Bird->CaptureHuntingState(HuntedPigeon))
			CurrentSaveGame->HuntedPigeons.Add(MoveTemp(HuntedPigeon));
	}
    CurrentSaveGame->CashRegisters.Reset();
    for(TActorIterator<ABotanicusCashRegisterActor> It(World);It;++It) if(!It->ActorHasTag(TEXT("BotanicusPlacementPreview"))) CurrentSaveGame->CashRegisters.Add(It->CaptureCheckout());
	// Legacy construction fields stay in the save schema so old slots load,
	// but the authored level owns all structural actor locations.
	CurrentSaveGame->RemovedBuildingActorNames.Reset();
	CurrentSaveGame->CommunicationDoors.Reset();

	for (TActorIterator<ABotanicusGreenhouseActor> ActorIt(World); ActorIt; ++ActorIt)
	{
		ABotanicusGreenhouseActor* Actor = *ActorIt;
		if (!IsValid(Actor) || Actor->ActorHasTag(PurchasedBuildingTag))
		{
			continue;
		}

		FBotanicusSavedBuildingActor& SavedActor =
			CurrentSaveGame->BuildingActors.AddDefaulted_GetRef();
		SavedActor.ActorName = Actor->GetFName();
		SavedActor.ActorClass = FSoftClassPath(Actor->GetClass());
		SavedActor.Transform = FTransform::Identity;
		SavedActor.bRuntimeSpawned = false;
		if (const ABotanicusGreenhouseActor* Greenhouse =
			Cast<ABotanicusGreenhouseActor>(Actor))
		{
			SavedActor.ElementalGreenhouseLevel =
				Greenhouse->GetGreenhouseLevel();
			SavedActor.GreenhouseLevel =
				Greenhouse->GetGreenhouseLevel();
			SavedActor.GreenhouseTemperatureCelsius =
				Greenhouse->GetTemperatureCelsius();
			SavedActor.GreenhouseAirHumidityPercent =
				Greenhouse->GetAirHumidityPercent();
			SavedActor.GreenhouseLuminosityPercent =
				Greenhouse->GetLuminosityPercent();
		}
	}

	for (TActorIterator<ABotanicusDeliveryParcelActor> ParcelIt(World);
		 ParcelIt;
		 ++ParcelIt)
	{
		if (!IsValid(*ParcelIt) || ParcelIt->IsActorBeingDestroyed())
		{
			continue;
		}

		FBotanicusSavedWorldItem& SavedItem =
			CurrentSaveGame->WorldItems.AddDefaulted_GetRef();
		SavedItem.ActorClass = FSoftClassPath(ParcelIt->GetClass());
		SavedItem.Transform = ParcelIt->GetParcelSaveTransform();
		SavedItem.ItemKey = ParcelIt->GetItemKey();
		SavedItem.Quantity = ParcelIt->GetQuantity();
		SavedItem.ParcelCutCoverageMask =
			ParcelIt->GetCutCoverageMask();
		SavedItem.bParcelOpened = ParcelIt->IsOpened();
		SavedItem.ParcelPackaging = ParcelIt->GetPackaging();
	}

	for (TActorIterator<ABotanicusLargeEquipmentActor> EquipmentIt(World);
		 EquipmentIt;
		 ++EquipmentIt)
	{
		if (!IsValid(*EquipmentIt) ||
			EquipmentIt->IsActorBeingDestroyed())
		{
			continue;
		}

		FBotanicusSavedWorldItem& SavedItem =
			CurrentSaveGame->WorldItems.AddDefaulted_GetRef();
		SavedItem.ActorClass = FSoftClassPath(EquipmentIt->GetClass());
		SavedItem.Transform = EquipmentIt->GetActorTransform();
		SavedItem.ItemKey = EquipmentIt->GetItemKey();
        if(const auto* Station=Cast<ABotanicusGardeningRobotBase>(*EquipmentIt))SavedItem.GardeningRobot=Station->CaptureRobot();
		SavedItem.Quantity = 1;
		if (const auto* Table = Cast<ABotanicusIllegalPreparationTableActor>(*EquipmentIt))
		{
			SavedItem.IllegalPreparation = Table->GetPreparationStateForSave();
		}
		if (const ABotanicusPreparationWorkbenchActor* Workbench =
				Cast<ABotanicusPreparationWorkbenchActor>(
					*EquipmentIt))
		{
			SavedItem.PreparationWorkbenchLevel =
				Workbench->GetWorkbenchLevel();
		}
		if (const ABotanicusClimateDeviceActor* ClimateDevice =
				Cast<ABotanicusClimateDeviceActor>(*EquipmentIt))
		{
			SavedItem.bClimateDeviceEnabled =
				ClimateDevice->IsClimateDeviceEnabled();
			SavedItem.ClimateDeviceInfluenceRadius =
				ClimateDevice->GetInfluenceRadius();
			SavedItem.ClimateDeviceMaximumEffectStrength =
				ClimateDevice->GetMaximumEffectStrength();
			SavedItem.ClimateDevicePowerLevel =
				ClimateDevice->GetPowerLevel();
		}
	}

	for (TActorIterator<ABotanicusPlaceableItemActor> ItemIt(World);
		 ItemIt;
		 ++ItemIt)
	{
		// The level owns the lake and the scattered starter stones.
		if (ItemIt->ActorHasTag(TEXT("BotanicusUpgradeDistrict")))
			continue;
		if (const auto* ShopWell = Cast<ABotanicusShopWell>(*ItemIt); ShopWell && !ShopWell->IsUnlocked())
			continue;
		if ((ItemIt->IsA<ABotanicusHuntingRifle>() || ItemIt->IsA<ABotanicusMeatBlockout>()) && !ItemIt->GetIsReplicated())
			continue;
		if (const auto* Rifle = Cast<ABotanicusHuntingRifle>(*ItemIt); Rifle && Rifle->IsValidationPickup())
			continue;
		if (!IsValid(*ItemIt) ||
			ItemIt->IsActorBeingDestroyed() ||
			ItemIt->IsA<ABotanicusCashRegisterActor>() ||
			ItemIt->IsA<ABotanicusDeliveryOrderPaper>() ||
			ItemIt->IsA<ABotanicusCommercialCarnivore>() ||
			(ItemIt->IsA<ABotanicusBotanistBookActor>() && !ABotanicusStorageShelfActor::IsStoredWorldItem(*ItemIt)) ||
			ItemIt->GetItemKey() == ABotanicusComputerActor::LegacyItemKey() ||
            (ItemIt->GetDeliveryPlatform().IsNone() &&
              (ItemIt->GetItemKey() == TEXT("PottingSoil") ||
              ABotanicusStorageShelfActor::IsCatalogItemCompatible(this,ItemIt->GetItemKey())) &&
                !ABotanicusStorageShelfActor::IsStoredWorldItem(*ItemIt)) ||
            // Equipped and inspection models are cosmetic copies of existing inventory.
            ItemIt->ActorHasTag(TEXT("BotanicusEquippedPreview")) ||
            ItemIt->ActorHasTag(TEXT("BotanicusInspectionPreview")) ||
            ((ItemIt->IsA<ABotanicusSalePotActor>() || ItemIt->IsA<ABotanicusSalesDisplayActor>()) &&
                !ItemIt->GetIsReplicated()) ||
            (Cast<ABotanicusSalesDisplayActor>(*ItemIt) &&
                (Cast<ABotanicusSalesDisplayActor>(*ItemIt)->IsShelfSlot() ||
                 !Cast<ABotanicusSalesDisplayActor>(*ItemIt)->IsDurableSaleDestination())) ||
			ItemIt->ActorHasTag(TEXT("BotanicusPlacementPreview")) ||
			ItemIt->ActorHasTag(CarnivoreValidationContainerTag))
		{
			continue;
		}

		FBotanicusSavedWorldItem& SavedItem =
			CurrentSaveGame->WorldItems.AddDefaulted_GetRef();
		SavedItem.ActorClass = FSoftClassPath(ItemIt->GetClass());
		SavedItem.DeliveryObjectId = ItemIt->GetDeliveryObjectId();
		SavedItem.DeliveryPlatform = ItemIt->GetDeliveryPlatform();
		SavedItem.DeliverySlot = ItemIt->GetDeliverySlot();
		SavedItem.LooseCarnivore = ItemIt->GetLooseCarnivoreState();
		const auto* Meat = Cast<ABotanicusMeatBlockout>(*ItemIt);
		SavedItem.Transform = Meat ? Meat->GetHuntingSaveTransform() : ItemIt->GetDeliverySaveTransform();
		SavedItem.ItemKey = ItemIt->GetItemKey();
		SavedItem.Quantity = ItemIt->GetQuantity();
		if (BotanicusPotStack::SupportsItem(SavedItem.ItemKey))
			SavedPotIndices.Add(*ItemIt, CurrentSaveGame->WorldItems.Num() - 1);
		if (ItemIt->IsA<ABotanicusBotanistBookActor>())
		{
			SavedItem.BotanistBookInstanceId = ABotanicusBotanistBookActor::BookId();
		}
		if (const ABotanicusIllegalPlanterActor* IllegalPlanter =
			Cast<ABotanicusIllegalPlanterActor>(*ItemIt))
		{
			SavedItem.SoilFillLevels = IllegalPlanter->GetSoilLevels();
			SavedItem.IllegalPlanterLevel = IllegalPlanter->GetPlanterLevel();
			SavedItem.IllegalPlanterSoilUnits = IllegalPlanter->GetSoilUnits();
			SavedItem.IllegalPlanterWaterAmount = IllegalPlanter->GetWaterAmount();
			for (const FBotanicusIllegalPlantSlotState& Slot : IllegalPlanter->GetPlantSlots())
			{
				SavedItem.IllegalPlanterPlantIds.Add(Slot.PlantId);
                SavedItem.PlanterPlantPlacementVariations.Add(Slot.PlantPlacementVariation);
				SavedItem.IllegalPlanterGrowthProgress.Add(Slot.GrowthProgress);
				SavedItem.IllegalPlanterSlotWaterAmounts.Add(Slot.WaterAmount);
			}
		}
		else if (const ABotanicusMultiPlantPotActor* MultiPlanter =
			Cast<ABotanicusMultiPlantPotActor>(*ItemIt))
		{
			SavedItem.SoilFillLevels = MultiPlanter->GetSoilLevels();
			SavedItem.MultiPlanterSoilUnits =
				MultiPlanter->GetSoilUnits();
			for (const FBotanicusMultiPlantSlotState& Slot :
				MultiPlanter->GetPlantSlots())
			{
				SavedItem.MultiPlanterPlantKeys.Add(Slot.PlantKey);
				SavedItem.MultiPlanterPlantVisualSizes.Add(Slot.PlantVisualSize);
                SavedItem.PlanterPlantPlacementVariations.Add(Slot.PlantPlacementVariation);
				SavedItem.MultiPlanterWaterLevels.Add(
					Slot.WaterLevel);
				SavedItem.MultiPlanterGrowthProgress.Add(
					Slot.GrowthProgress);
				SavedItem.MultiPlanterCareScores.Add(
					Slot.CareScore);
				SavedItem.MultiPlanterWateringCounts.Add(
					Slot.WateringCount);
				SavedItem.MultiPlanterElementalDead.Add(
					Slot.bElementalDead);
				SavedItem.MultiPlanterDiseaseStates.Add(
					Slot.DiseaseState);
				if (Slot.Carnivore.IsSet())
				{
					SavedItem.MultiPlanterCarnivores.SetNum(SavedItem.MultiPlanterPlantKeys.Num());
					SavedItem.MultiPlanterCarnivores.Last() = MultiPlanter->GetSavedCarnivoreState(SavedItem.MultiPlanterPlantKeys.Num() - 1);
				}
			}
		}
		else if (const ABotanicusPlantPotActor* PlantPot =
			Cast<ABotanicusPlantPotActor>(*ItemIt))
		{
			SavedItem.SoilFillLevels = PlantPot->GetSoilLevels();
			SavedItem.bPlantPotHasSoil = PlantPot->HasSoil();
			SavedItem.PlantCarnivore = PlantPot->GetSavedCarnivoreState();
			SavedItem.PlantKey = PlantPot->GetPlantKey();
			SavedItem.PlantVisualSize = PlantPot->GetPlantVisualSize();
			SavedItem.PlantWaterLevel = PlantPot->GetWaterLevel();
			SavedItem.PlantGrowthProgress =
				PlantPot->GetGrowthProgress();
			SavedItem.PlantCareScore =
				PlantPot->GetCareScore();
			SavedItem.PlantWateringCount =
				PlantPot->GetWateringCount();
			SavedItem.bPlantElementalDead =
				PlantPot->IsElementalDead();
			SavedItem.PlantDiseaseState =
				PlantPot->GetDiseaseState();
		}
		else if (const ABotanicusSalesDisplayActor* SalesDisplay =
			Cast<ABotanicusSalesDisplayActor>(*ItemIt))
		{
            SavedItem.SaleLotId=SalesDisplay->GetSaleLotId();SavedItem.DisplayedPotInstanceId=SalesDisplay->GetDisplayedPotInstanceId();
			SavedItem.DisplayedPlantItemKey =
				SalesDisplay->GetDisplayedPlantItemKey();
			SavedItem.SaleCarnivore = SalesDisplay->GetSaleCarnivoreState();
			SavedItem.DisplayedSoilItemKey =
				SalesDisplay->GetDisplayedSoilItemKey();
			SavedItem.DisplayedPotItemKey =
				SalesDisplay->GetDisplayedPotItemKey();
		}
        else if(const auto* Shelf=Cast<ABotanicusSalesShelfActor>(*ItemIt))SavedItem.SalesShelfSlots=Shelf->CaptureSlots();
		else if (const auto* Reserve = Cast<ABotanicusWaterReserveActor>(*ItemIt))
		{
			SavedItem.ReserveStoredWater = Reserve->GetStoredWater();
			SavedItem.bReserveLakeHose = Reserve->HasLakeHose();
			SavedItem.ReserveHoseRoute = Reserve->GetSavedHoseRoute();
			if (!SavedItem.ReserveHoseRoute.IsEmpty())
				SavedItem.ReserveHoseEnd = SavedItem.ReserveHoseRoute.Last();
		}
		else if (const auto* Well = Cast<ABotanicusWaterSource>(*ItemIt))
		{
			SavedItem.WellBucketId = Well->GetBucketId();
			SavedItem.WellBucketWaterLevel = Well->GetBucketWaterLevel();
		}
		else if (const ABotanicusWateringCanActor* WateringCan =
			Cast<ABotanicusWateringCanActor>(*ItemIt))
		{
			SavedItem.WateringCanWaterLevel =
				WateringCan->GetWaterLevel();
		}
		else if (const ABotanicusSalePotActor* SalePot =
			Cast<ABotanicusSalePotActor>(*ItemIt))
		{
			SavedItem.SalePotSoilItemKey =
				SalePot->GetSoilItemKey();
			SavedItem.SalePotPlantItemKey =
				SalePot->GetPlantItemKey();
			SavedItem.SaleCarnivore = SalePot->GetSaleCarnivoreState();
			if (SalePot->ActorHasTag(ABotanicusDeliveryOrderManager::ShipmentLockedTag))
				SavedItem.SaleCarnivore.TransportStartMinute = -1.;
		}
	}

	for (FConstPlayerControllerIterator ControllerIt =
			 World->GetPlayerControllerIterator();
		 ControllerIt;
		 ++ControllerIt)
	{
		CapturePlayerInventory(ControllerIt->Get());
		CapturePlayerEconomy(ControllerIt->Get());
	}
	for (const auto& Entry : SavedPotIndices)
	{
		if (const int32* ParentIndex = SavedPotIndices.Find(BotanicusPotStack::GetSupport(Entry.Key)))
			CurrentSaveGame->WorldItems[Entry.Value].PotStackSupportIndex = *ParentIndex;
	}

	if (BookBeforeTeardown.IsSet() && !CurrentSaveGame->WorldItems.ContainsByPredicate(IsSavedBotanistBook) &&
		!HasSavedBotanistBookInInventory())
	{
		CurrentSaveGame->WorldItems.Add(MoveTemp(BookBeforeTeardown.GetValue()));
	}

	const FString SlotName = GetAutosaveSlotName();
	const bool bSaved =
		UGameplayStatics::SaveGameToSlot(CurrentSaveGame, SlotName, 0);
	if (bSaved)
	{
		UE_LOG(
			LogBotanicus,
			Display,
			TEXT("Botanicus autosave completed: slot '%s', %d building actors, %d player inventories, %d player economies, %d paths, %d world items."),
			*SlotName,
			CurrentSaveGame->BuildingActors.Num(),
			CurrentSaveGame->PlayerInventories.Num(),
			CurrentSaveGame->PlayerEconomies.Num(),
			CurrentSaveGame->Paths.Num(),
			CurrentSaveGame->WorldItems.Num());
	}
	else
	{
		UE_LOG(
			LogBotanicus,
			Error,
			TEXT("Botanicus autosave failed for slot '%s'."),
			*SlotName);
	}
	return bSaved;
}

FString ABotanicusGameMode::GetAutosaveSlotName() const
{
	const FString MapName =
		UGameplayStatics::GetCurrentLevelName(this, true);
	return FString::Printf(TEXT("Botanicus_Autosave_%s"), *MapName);
}

FString ABotanicusGameMode::GetPlayerSaveKey(
	const AController* Controller)
{
	if (!Controller)
	{
		return FString();
	}

	const APlayerState* PlayerState = Controller->PlayerState;
	if (PlayerState)
	{
		// OnlineSubsystemUtils creates a new synthetic Unique Net ID every
		// time a PIE session starts. It looks valid, but using it as a save
		// key creates a fresh wallet and inventory on every editor launch.
		// Player IDs also keep incrementing across PIE restarts. Use only
		// topology that is recreated deterministically for every test run.
		if (const UWorld* World = GetWorld();
			World && World->WorldType == EWorldType::PIE)
		{
			const APlayerController* PlayerController =
				Cast<APlayerController>(Controller);
			if (PlayerController &&
				PlayerController->IsLocalPlayerController())
			{
				const ULocalPlayer* LocalPlayer =
					PlayerController->GetLocalPlayer();
				return FString::Printf(
					TEXT("PIELocal_%d"),
					LocalPlayer ? LocalPlayer->GetControllerId() : 0);
			}

			AController* MutableController =
				const_cast<AController*>(Controller);
			if (const int32* ExistingSlot =
				PIERemotePlayerSlots.Find(MutableController))
			{
				return FString::Printf(
					TEXT("PIEClient_%d"),
					*ExistingSlot);
			}

			for (auto SlotIt = PIERemotePlayerSlots.CreateIterator();
				 SlotIt;
				 ++SlotIt)
			{
				if (!SlotIt.Key().IsValid())
				{
					SlotIt.RemoveCurrent();
				}
			}
			const int32 NewSlot = NextPIERemotePlayerSlot++;
			PIERemotePlayerSlots.Add(MutableController, NewSlot);
			return FString::Printf(
				TEXT("PIEClient_%d"),
				NewSlot);
		}

		const FUniqueNetIdRepl& UniqueId = PlayerState->GetUniqueId();
		if (UniqueId.IsValid())
		{
			return UniqueId.ToString();
		}

		return FString::Printf(
			TEXT("LocalPlayer_%d"),
			PlayerState->GetPlayerId());
	}

	return Controller->GetName();
}

bool ABotanicusGameMode::LoadAutosave()
{
	const FString SlotName = GetAutosaveSlotName();
	CurrentSaveGame =
		Cast<UBotanicusWorldSaveGame>(
			UGameplayStatics::LoadGameFromSlot(SlotName, 0));

	if (!CurrentSaveGame)
	{
		CurrentSaveGame =
			Cast<UBotanicusWorldSaveGame>(
				UGameplayStatics::CreateSaveGameObject(
					UBotanicusWorldSaveGame::StaticClass()));
		UE_LOG(
			LogBotanicus,
			Display,
			TEXT("No Botanicus autosave found for slot '%s'; starting fresh."),
			*SlotName);
		return false;
	}

	UE_LOG(
		LogBotanicus,
		Display,
		TEXT("Loaded Botanicus autosave '%s' (version %d): %d building actors, %d player inventories, %d player economies, %d paths, %d world items."),
		*SlotName,
		CurrentSaveGame->SaveVersion,
		CurrentSaveGame->BuildingActors.Num(),
		CurrentSaveGame->PlayerInventories.Num(),
		CurrentSaveGame->PlayerEconomies.Num(),
		CurrentSaveGame->Paths.Num(),
		CurrentSaveGame->WorldItems.Num());
	return true;
}

bool ABotanicusGameMode::EnsureShopWell()
{
	UWorld* World = GetWorld();
	if (!HasAuthority() || !World)
		return false;

	for (TActorIterator<ABotanicusShopWell> It(World); It; ++It)
	{
		It->Unlock();
		return true;
	}

	for (TActorIterator<ABotanicusWaterSource> It(World); It; ++It)
	{
		if (It->IsMechanicalWell() && It->GetIsReplicated() && !It->IsActorBeingDestroyed())
			return true;
	}

	const auto PlaceWell = [World](const FVector& Ground, const FRotator& Rotation)
	{
		FActorSpawnParameters Spawn;
		Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		auto* Well = World->SpawnActor<ABotanicusWaterSource>(Ground, Rotation, Spawn);
		if (!Well)
			return false;
		Well->InitializePlacedItem(TEXT("WaterWellKit"));
		Well->SetActorLocation(Ground + FVector(0, 0, Well->GetPlacementPivotToBottomOffset() + 3.f));
		return true;
	};

	for (TActorIterator<ABotanicusDeliveryZoneActor> Zone(World); Zone; ++Zone)
	{
		const FTransform Frame = Zone->GetDeliveryFrame();
		const FVector Across = Frame.GetUnitAxis(EAxis::X);
		const FVector Along = Frame.GetUnitAxis(EAxis::Y);
		FVector ZoneCenter, ZoneExtent;
		Zone->GetActorBounds(true, ZoneCenter, ZoneExtent);
		const double Clearance = FVector::DotProduct(ZoneExtent, Across.GetAbs()) + 150.0;
		const FCollisionQueryParams Query(SCENE_QUERY_STAT(ShopWellSite), false);
		// Try both sides of the platform and stay clear of its ramp and drop area.
		for (const float AlongOffset : {0.f, -180.f, 180.f})
		{
			for (const float Side : {1.f, -1.f})
			{
				const FVector Site = Frame.GetLocation() + Across * (Side * Clearance) + Along * AlongOffset;
				FHitResult Floor;
				if (!World->LineTraceSingleByChannel(Floor, Site + FVector(0,0,180), Site - FVector(0,0,500),
					ECC_Visibility, Query) || Floor.ImpactNormal.Z < .7f ||
					World->OverlapBlockingTestByChannel(Floor.ImpactPoint + FVector(0,0,100), Frame.GetRotation(),
						ECC_Pawn, FCollisionShape::MakeBox(FVector(80, 80, 96)), Query))
					continue;

				return PlaceWell(Floor.ImpactPoint, Frame.Rotator());
			}
		}
	}
	UE_LOG(LogBotanicus, Warning, TEXT("No clear site for the shop well beside a delivery platform."));
	return false;
}

void ABotanicusGameMode::SpawnStarterBucket()
{
	UWorld* World = GetWorld();
	for (TActorIterator<ABotanicusWaterSource> It(World); It; ++It)
	{
		if (!It->IsLake())
			continue;

		FVector Center, Extent;
		It->GetActorBounds(true, Center, Extent);
		// Use the approach from the nursery, outside the water and within reach of the shore.
		const FVector Shore = Center - FVector(Extent.X + 75.f, 0.f, 0.f);
		const FCollisionQueryParams Query(SCENE_QUERY_STAT(StarterBucketShore), false, *It);
		FHitResult Floor;
		if (!World->LineTraceSingleByChannel(Floor, Shore + FVector(0,0,100), Shore - FVector(0,0,150),
			ECC_Visibility, Query) || Floor.ImpactNormal.Z < .7f)
		{
			continue;
		}

		FActorSpawnParameters Spawn;
		Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		auto* Bucket = World->SpawnActor<ABotanicusWateringCanActor>(Floor.ImpactPoint, FRotator::ZeroRotator, Spawn);
		if (Bucket)
		{
			Bucket->InitializePlacedItem(TEXT("WaterBucket"));
			Bucket->RestoreWaterLevel(0.f);
			Bucket->SetActorLocation(Floor.ImpactPoint + FVector(0,0,Bucket->GetPlacementPivotToBottomOffset() + 1.f));
		}
		return;
	}
}

void ABotanicusGameMode::InitializeSharedEconomy()
{
	UWorld* World = GetWorld();
	ABotanicusGameState* BotanicusGameState =
		World ? World->GetGameState<ABotanicusGameState>() : nullptr;
	if (!BotanicusGameState || !CurrentSaveGame)
	{
		return;
	}

    bool bUnlockWhip=CurrentSaveGame->bElectricWhipUnlocked;
    // Old worlds lack the flag. Accepted pending orders, delivered cartons, owned stations
    // and installed robots are durable purchase evidence; no spawn/delivery is required.
    for(const auto& Item:CurrentSaveGame->WorldItems)
        bUnlockWhip|=Item.GardeningRobot.bInstalled || UBotanicusMultiToolComponent::IsRobotItem(this,Item.ItemKey);
    for(const auto& Economy:CurrentSaveGame->PlayerEconomies)
        for(const auto& Order:Economy.PendingOrders)bUnlockWhip|=UBotanicusMultiToolComponent::IsRobotItem(this,Order.ItemKey);
    for(const auto& Inventory:CurrentSaveGame->PlayerInventories)
        for(const auto& Slot:Inventory.Slots)if(!Slot.IsEmpty())bUnlockWhip|=UBotanicusMultiToolComponent::IsRobotItem(this,Slot.ItemKey);
    if(bUnlockWhip)BotanicusGameState->UnlockElectricWhip();
	BotanicusGameState->SetCarnivoreRifleGranted(CurrentSaveGame->bGrantedCarnivoreRifle);
	int32 RestoredSharedFunds = 2000;
	if (CurrentSaveGame->SaveVersion >= 10 &&
		CurrentSaveGame->SharedFunds >= 0)
	{
		RestoredSharedFunds = CurrentSaveGame->SharedFunds;
	}
	else if (CurrentSaveGame->PlayerEconomies.Num() > 0)
	{
		// One-time migration: the first legacy wallet becomes the nursery
		// wallet. We deliberately do not add all players' balances together.
		RestoredSharedFunds =
			CurrentSaveGame->PlayerEconomies[0].AvailableFunds;
	}
	else
	{
		for (FConstPlayerControllerIterator ControllerIt =
				 World->GetPlayerControllerIterator();
			 ControllerIt;
			 ++ControllerIt)
		{
			if (const ABotanicusPlayerController* Controller =
				Cast<ABotanicusPlayerController>(ControllerIt->Get()))
			{
				RestoredSharedFunds =
					Controller->GetDefaultStartingFunds();
				break;
			}
		}
	}

	BotanicusGameState->InitializeSharedFunds(RestoredSharedFunds);
	BotanicusGameState->RestoreVendorProgression(CurrentSaveGame->VendorProgression);
	BotanicusGameState->InitializeMainShopProgression(
		CurrentSaveGame->SaveVersion >= 12
			? CurrentSaveGame->MainShopLevel
			: 1,
		CurrentSaveGame->SaveVersion >= 12
			? CurrentSaveGame->TotalPlantsSold
			: 0,
		CurrentSaveGame->SaveVersion >= 12
			? CurrentSaveGame->TotalCatalogOrders
			: 0);
	BotanicusGameState->InitializeMainShopOpen(
		CurrentSaveGame->SaveVersion >= 17
			? CurrentSaveGame->bMainShopOpen
			: true);
	BotanicusGameState->InitializeShopReputation(
		CurrentSaveGame->SaveVersion >= 14
			? CurrentSaveGame->ShopReputationPoints
			: 300,
		CurrentSaveGame->SaveVersion >= 14
			? CurrentSaveGame->LastVisitorSatisfaction
			: 60,
		CurrentSaveGame->SaveVersion >= 14
			? CurrentSaveGame->TotalVisitorReviews
			: 0);
	BotanicusGameState->InitializeShopTrends(
		CurrentSaveGame->SaveVersion >= 15
			? CurrentSaveGame->TrendColorTag
			: NAME_None,
		CurrentSaveGame->SaveVersion >= 15
			? CurrentSaveGame->TrendTypeTag
			: NAME_None,
		CurrentSaveGame->SaveVersion >= 15
			? CurrentSaveGame->TrendQualityTag
			: NAME_None,
		CurrentSaveGame->SaveVersion >= 15
			? CurrentSaveGame->TrendRemainingSeconds
			: 600.0f);
	BotanicusGameState->InitializeDayCycle(
		CurrentSaveGame->SaveVersion >= 18
			? CurrentSaveGame->CurrentDayNumber
			: 1,
		CurrentSaveGame->SaveVersion >= 18
			? CurrentSaveGame->bShopDayActive
			: BotanicusGameState->IsMainShopOpen(),
		CurrentSaveGame->SaveVersion >= 18
			? CurrentSaveGame->DailyPlantsSold
			: 0,
		CurrentSaveGame->SaveVersion >= 18
			? CurrentSaveGame->DailyRevenue
			: 0,
		CurrentSaveGame->SaveVersion >= 18
			? CurrentSaveGame->DailySatisfactionTotal
			: 0,
		CurrentSaveGame->SaveVersion >= 18
			? CurrentSaveGame->DailyReviewCount
			: 0,
		CurrentSaveGame->SaveVersion >= 18
			? CurrentSaveGame->DayStartReputation
			: BotanicusGameState->GetShopReputationPoints(),
		CurrentSaveGame->SaveVersion >= 19
			? CurrentSaveGame->DayTimeMinutes
			: 420.0f);
	BotanicusGameState->InitializeDiscoveredDiseases(
		CurrentSaveGame->SaveVersion >= 31
			? CurrentSaveGame->DiscoveredDiseaseKeys
			: TArray<FName>());
	BotanicusGameState->InitializeIllegalTrade(
		CurrentSaveGame->SaveVersion >= 32
			? CurrentSaveGame->Suspicion
			: 0);
	UE_LOG(
		LogBotanicus,
		Display,
		TEXT("Shared nursery wallet initialized with %d credits."),
		FMath::Max(0, RestoredSharedFunds));
}

void ABotanicusGameMode::RestoreWorldState()
{
	UWorld* World = GetWorld();
	if (!World || !CurrentSaveGame)
	{
		return;
	}

	// Structural actors come from the level. Old construction records are
	// intentionally ignored; only a named greenhouse's gameplay state survives.
	for (const FBotanicusSavedBuildingActor& SavedActor :
		 CurrentSaveGame->BuildingActors)
	{
		for (TActorIterator<ABotanicusGreenhouseActor> It(World); It; ++It)
		{
			if (It->GetFName() != SavedActor.ActorName ||
				It->ActorHasTag(PurchasedBuildingTag))
			{
				continue;
			}
			It->RestoreGreenhouseState(
				CurrentSaveGame->SaveVersion >= 27
					? SavedActor.GreenhouseLevel
					: SavedActor.ElementalGreenhouseLevel,
				CurrentSaveGame->SaveVersion >= 27
					? SavedActor.GreenhouseTemperatureCelsius : 20.0f,
				CurrentSaveGame->SaveVersion >= 27
					? SavedActor.GreenhouseAirHumidityPercent : 50.0f,
				CurrentSaveGame->SaveVersion >= 27
					? SavedActor.GreenhouseLuminosityPercent : 50.0f);
			break;
		}
	}

    for(const auto& SavedCash:CurrentSaveGame->CashRegisters)
    {
        ABotanicusCashRegisterActor* Match=nullptr;
        for(TActorIterator<ABotanicusCashRegisterActor> It(World);It;++It) if(It->GetFName()==SavedCash.ActorName) {Match=*It;break;}
        if(!Match) for(TActorIterator<ABotanicusCashRegisterActor> It(World);It;++It) if(It->GetActorLocation().Equals(SavedCash.Transform.GetLocation(),1.f)) {Match=*It;break;}
        if(Match) Match->RestoreCheckout(SavedCash);
    }
	TArray<AActor*> ExistingWorldItems;
	for (TActorIterator<ABotanicusDeliveryParcelActor> ParcelIt(World);
		 ParcelIt;
		 ++ParcelIt)
	{
		ExistingWorldItems.Add(*ParcelIt);
	}
	for (TActorIterator<ABotanicusLargeEquipmentActor> EquipmentIt(World);
		 EquipmentIt;
		 ++EquipmentIt)
	{
		ExistingWorldItems.Add(*EquipmentIt);
	}
	for (TActorIterator<ABotanicusPlaceableItemActor> ItemIt(World);
		 ItemIt;
		 ++ItemIt)
	{
		if (const auto* Rifle = Cast<ABotanicusHuntingRifle>(*ItemIt); Rifle && Rifle->IsValidationPickup())
			continue;
		if (!ItemIt->ActorHasTag(TEXT("BotanicusUpgradeDistrict")) && !ItemIt->IsA<ABotanicusShopWell>())
			ExistingWorldItems.Add(*ItemIt);
	}
	for (AActor* ExistingWorldItem : ExistingWorldItems)
	{
		if (IsValid(ExistingWorldItem) &&
			!ExistingWorldItem->IsA<ABotanicusCashRegisterActor>() &&
			!ExistingWorldItem->IsA<ABotanicusBotanistBookActor>())
		{
			ExistingWorldItem->Destroy();
		}
	}

	const TActorIterator<ABotanicusShopWell> ShopWellIt(World);
	const FSoftClassPath ShopWellClass(ABotanicusShopWell::StaticClass());
	const FSoftClassPath LegacyWellClass(ABotanicusWaterSource::StaticClass());
	const FBotanicusSavedWorldItem* AuthoredWellState = nullptr;
	if (ShopWellIt)
	{
		AuthoredWellState = CurrentSaveGame->WorldItems.FindByPredicate([&](const FBotanicusSavedWorldItem& Item)
		{
			return Item.ActorClass == ShopWellClass;
		});
		if (!AuthoredWellState)
		{
			AuthoredWellState = CurrentSaveGame->WorldItems.FindByPredicate([&](const FBotanicusSavedWorldItem& Item)
			{
				return Item.ActorClass == LegacyWellClass && Item.ItemKey == TEXT("WaterWellKit");
			});
		}
	}

	const bool bBuildingTest = UGameplayStatics::GetCurrentLevelName(World) == TEXT("Lvl_BuildingTest");
	int32 RestoredWorldItemCount = 0;
	TMap<int32, ABotanicusPlaceableItemActor*> RestoredPots;
	for (const FBotanicusSavedWorldItem& SavedItem :
		 CurrentSaveGame->WorldItems)
	{
		if (IsSavedBotanistBook(SavedItem) || SavedItem.ActorClass.IsNull() ||
			(bBuildingTest && IsLegacyCarnivoreValidationFixture(SavedItem)))
		{
			continue;
		}

		if (&SavedItem == AuthoredWellState)
		{
			ShopWellIt->RestoreBucket(SavedItem.WellBucketId, SavedItem.WellBucketWaterLevel);
			continue;
		}

		// Consolidate the two retired shelf SKUs into the two canonical shelf
		// families while loading. The next save writes only the canonical key.
		const FName RestoredItemKey =
			SavedItem.ItemKey == TEXT("StorageShelfFloorLarge")
				? FName(TEXT("StorageShelfFloorSmall"))
				: SavedItem.ItemKey == TEXT("StorageShelfWallSmall")
					? FName(TEXT("StorageShelfWallLarge"))
					: SavedItem.ItemKey;

		UClass* ItemClass = SavedItem.ActorClass == ShopWellClass
			? ABotanicusWaterSource::StaticClass()
			: SavedItem.ActorClass.TryLoadClass<AActor>();
		if (SavedItem.ItemKey == ABotanicusHuntingRifle::RifleKey() &&
			(!ItemClass || !ItemClass->IsChildOf<ABotanicusDeliveryParcelActor>()))
			ItemClass = ABotanicusSlingshot::ResolveItemClass();
		// The key of a parcel describes its contents; migration of placed
		// furniture and planters must not replace the parcel class.
		const bool bIsParcel = ItemClass && ItemClass->IsChildOf(ABotanicusDeliveryParcelActor::StaticClass());
		if (!bIsParcel && SavedItem.ItemKey == TEXT("CashRegister"))
		{
			continue;
		}
		if (ItemClass &&
			(ItemClass->IsChildOf(ABotanicusCashRegisterActor::StaticClass()) ||
			 ItemClass->IsChildOf(ABotanicusComputerActor::StaticClass()) ||
			 (SavedItem.ItemKey == ABotanicusComputerActor::LegacyItemKey() &&
			  ItemClass->IsChildOf(ABotanicusPlaceableItemActor::StaticClass()))))
		{
			continue;
		}
		// The item catalogue is authoritative for every culture-pot variant.
		// This also migrates elemental pots saved before their individual
		// Blueprints existed, so their editable soil settings are applied.
		if (!bIsParcel && RestoredItemKey.ToString().StartsWith(TEXT("PlantPot")))
		{
			const UBotanicusItemCatalogSubsystem* Catalog =
				World->GetGameInstance()
					? World->GetGameInstance()->GetSubsystem<
						UBotanicusItemCatalogSubsystem>()
					: nullptr;
			const FBotanicusItemDefinition* Definition =
				Catalog ? Catalog->FindItem(RestoredItemKey) : nullptr;
			UClass* PlantPotBlueprintClass = Definition
				? Definition->WorldActorClass.LoadSynchronous()
				: nullptr;
			if (PlantPotBlueprintClass &&
				PlantPotBlueprintClass->IsChildOf(
					ABotanicusPlantPotActor::StaticClass()))
			{
				ItemClass = PlantPotBlueprintClass;
			}
		}
		// Migrate clandestine planters created before the editable Blueprint
		// existed so old saves receive the same authored appearance.
		else if (!bIsParcel && RestoredItemKey == TEXT("IllegalPlanter_L1"))
		{
			const UBotanicusItemCatalogSubsystem* Catalog =
				World->GetGameInstance()
					? World->GetGameInstance()->GetSubsystem<
						UBotanicusItemCatalogSubsystem>()
					: nullptr;
			const FBotanicusItemDefinition* Definition =
				Catalog ? Catalog->FindItem(RestoredItemKey) : nullptr;
			UClass* IllegalPlanterBlueprintClass = Definition
				? Definition->WorldActorClass.LoadSynchronous()
				: nullptr;
			if (IllegalPlanterBlueprintClass &&
				IllegalPlanterBlueprintClass->IsChildOf(
					ABotanicusIllegalPlanterActor::StaticClass()))
			{
				ItemClass = IllegalPlanterBlueprintClass;
			}
		}
		// SalePot used to be restored as its native fallback class, which
		// discarded the mesh authored in BP_Item_SalePot.
		else if (!bIsParcel && SavedItem.ItemKey == TEXT("SalePot"))
		{
			if (UClass* SalePotBlueprintClass =
					LoadClass<ABotanicusSalePotActor>(
						nullptr,
						TEXT(
							"/Game/Botanicus/blueprints/BP_Item_SalePot.BP_Item_SalePot_C")))
			{
				ItemClass = SalePotBlueprintClass;
			}
		}
		// The catalogue is authoritative for every shelf variant. This preserves
		// renamed base Blueprints and child classes with extra slots when loading
		// an existing save.
		else if (!bIsParcel && RestoredItemKey.ToString().StartsWith(TEXT("StorageShelf")))
		{
			const UBotanicusItemCatalogSubsystem* Catalog =
				World->GetGameInstance()
					? World->GetGameInstance()->GetSubsystem<
						UBotanicusItemCatalogSubsystem>()
					: nullptr;
			const FBotanicusItemDefinition* Definition =
				Catalog ? Catalog->FindItem(RestoredItemKey) : nullptr;
			UClass* ShelfBlueprintClass = Definition
				? Definition->WorldActorClass.LoadSynchronous()
				: nullptr;
			if (ShelfBlueprintClass &&
				ShelfBlueprintClass->IsChildOf(
					ABotanicusStorageShelfActor::StaticClass()))
			{
				ItemClass = ShelfBlueprintClass;
			}
		}
        // Older saves used the shared native class; select the editable variant without altering state.
        if(ItemClass==ABotanicusMultiPlantPotActor::StaticClass())
        {
            const auto* Catalog=World->GetGameInstance()->GetSubsystem<UBotanicusItemCatalogSubsystem>();
            const auto* Definition=Catalog?Catalog->FindItem(RestoredItemKey):nullptr;
            UClass* Variant=Definition?Definition->WorldActorClass.LoadSynchronous():nullptr;
            if(Variant && Variant->IsChildOf(ABotanicusMultiPlantPotActor::StaticClass()))ItemClass=Variant;
        }
		if (!ItemClass ||
			(!ItemClass->IsChildOf(
				 ABotanicusDeliveryParcelActor::StaticClass()) &&
			 !ItemClass->IsChildOf(
				 ABotanicusLargeEquipmentActor::StaticClass()) &&
			 !ItemClass->IsChildOf(
				 ABotanicusPlaceableItemActor::StaticClass())))
		{
			continue;
		}

		FActorSpawnParameters SpawnParameters;
		SpawnParameters.SpawnCollisionHandlingOverride =
			ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

		if (ItemClass == ABotanicusDeliveryParcelActor::StaticClass())
			ItemClass = ABotanicusDeliveryParcelActor::ResolveParcelClass(*World, SavedItem.ItemKey,
				SavedItem.Quantity, SavedItem.ParcelPackaging);
		AActor* RestoredItem = World->SpawnActor<AActor>(ItemClass, SavedItem.Transform, SpawnParameters);
		if (!RestoredItem)
		{
			continue;
		}

		if (ABotanicusDeliveryParcelActor* Parcel =
			Cast<ABotanicusDeliveryParcelActor>(RestoredItem))
		{
			Parcel->RestoreParcelState(
				SavedItem.ItemKey,
				SavedItem.Quantity,
				CurrentSaveGame->SaveVersion >= 16
					? SavedItem.ParcelCutCoverageMask
					: 0,
				CurrentSaveGame->SaveVersion >= 16
					? SavedItem.bParcelOpened
					: true,
				SavedItem.ParcelPackaging);
		}
		else if (ABotanicusPlaceableItemActor* PlacedItem =
			Cast<ABotanicusPlaceableItemActor>(RestoredItem))
		{
			PlacedItem->InitializePlacedItem(
				SavedItem.ItemKey,
				SavedItem.Quantity);
			if (ABotanicusIllegalPlanterActor* IllegalPlanter =
				Cast<ABotanicusIllegalPlanterActor>(PlacedItem))
			{
				TArray<FBotanicusIllegalPlantSlotState> Slots;
				for (int32 Index = 0; Index < SavedItem.IllegalPlanterPlantIds.Num(); ++Index)
				{
					FBotanicusIllegalPlantSlotState& Slot = Slots.AddDefaulted_GetRef();
					Slot.PlantId = SavedItem.IllegalPlanterPlantIds[Index];
                    Slot.PlantPlacementVariation = BotanicusPlanterSoil::ReadSavedPlantVariation(SavedItem.PlanterPlantPlacementVariations, Index);
					Slot.GrowthProgress = SavedItem.IllegalPlanterGrowthProgress.IsValidIndex(Index)
						? SavedItem.IllegalPlanterGrowthProgress[Index]
						: 0.0f;
					Slot.WaterAmount = SavedItem.IllegalPlanterSlotWaterAmounts.IsValidIndex(Index)
						? SavedItem.IllegalPlanterSlotWaterAmounts[Index]
						: 0.0f;
				}
				IllegalPlanter->RestoreIllegalPlanterState(
					SavedItem.IllegalPlanterLevel,
					SavedItem.IllegalPlanterSoilUnits,
					SavedItem.IllegalPlanterWaterAmount,
					Slots);
                IllegalPlanter->RestoreSoilLevels(SavedItem.SoilFillLevels);
			}
			else if (ABotanicusMultiPlantPotActor* MultiPlanter =
				Cast<ABotanicusMultiPlantPotActor>(PlacedItem))
			{
				TArray<FBotanicusMultiPlantSlotState> Slots;
				for (int32 Index = 0;
					 Index <
					 SavedItem.MultiPlanterPlantKeys.Num();
					 ++Index)
				{
					FBotanicusMultiPlantSlotState& Slot =
						Slots.AddDefaulted_GetRef();
					Slot.PlantKey =
						SavedItem.MultiPlanterPlantKeys[Index];
					Slot.PlantVisualSize = SavedItem.MultiPlanterPlantVisualSizes.IsValidIndex(Index)
						? SavedItem.MultiPlanterPlantVisualSizes[Index] : 0.0f;
                    Slot.PlantPlacementVariation = BotanicusPlanterSoil::ReadSavedPlantVariation(SavedItem.PlanterPlantPlacementVariations, Index);
					Slot.WaterLevel =
						SavedItem.MultiPlanterWaterLevels.
							IsValidIndex(Index)
							? SavedItem.
								MultiPlanterWaterLevels[Index]
							: 0.0f;
					Slot.GrowthProgress =
						SavedItem.MultiPlanterGrowthProgress.
							IsValidIndex(Index)
							? SavedItem.
								MultiPlanterGrowthProgress[Index]
							: 0.0f;
					Slot.CareScore =
						SavedItem.MultiPlanterCareScores.
							IsValidIndex(Index)
							? SavedItem.
								MultiPlanterCareScores[Index]
							: 0.0f;
					Slot.WateringCount =
						SavedItem.MultiPlanterWateringCounts.
							IsValidIndex(Index)
							? SavedItem.
								MultiPlanterWateringCounts[Index]
							: 0;
					Slot.bElementalDead =
						SavedItem.MultiPlanterElementalDead.
							IsValidIndex(Index)
							? SavedItem.
								MultiPlanterElementalDead[Index]
							: false;
					if (SavedItem.MultiPlanterCarnivores.IsValidIndex(Index))
						Slot.Carnivore = SavedItem.MultiPlanterCarnivores[Index];
					Slot.DiseaseState =
						CurrentSaveGame->SaveVersion >= 31 &&
						SavedItem.MultiPlanterDiseaseStates.IsValidIndex(Index)
							? SavedItem.MultiPlanterDiseaseStates[Index]
							: FBotanicusPlantDiseaseState();
				}
				MultiPlanter->RestoreMultiPlantState(
					SavedItem.MultiPlanterSoilUnits,
					Slots);
                MultiPlanter->RestoreSoilLevels(SavedItem.SoilFillLevels);
			}
			else if (ABotanicusPlantPotActor* PlantPot =
				Cast<ABotanicusPlantPotActor>(PlacedItem))
			{
				PlantPot->RestoreGrowingState(
					SavedItem.bPlantPotHasSoil,
					SavedItem.PlantKey,
					SavedItem.PlantWaterLevel,
					SavedItem.PlantGrowthProgress,
					SavedItem.PlantCareScore,
					SavedItem.bPlantElementalDead,
					CurrentSaveGame->SaveVersion >= 31
						? SavedItem.PlantDiseaseState
						: FBotanicusPlantDiseaseState(),
					SavedItem.PlantCarnivore,
					SavedItem.PlantVisualSize);
                PlantPot->RestoreSoilLevels(SavedItem.SoilFillLevels);
				PlantPot->RestoreWateringCount(
					SavedItem.PlantWateringCount);
			}
			else if (ABotanicusSalesDisplayActor* SalesDisplay =
				Cast<ABotanicusSalesDisplayActor>(PlacedItem))
			{
				SalesDisplay->RestoreDisplayedPlant(
					SavedItem.DisplayedPlantItemKey,
					CurrentSaveGame->SaveVersion >= 24
						? SavedItem.DisplayedSoilItemKey
						: FName(TEXT("PottingSoil")),
					CurrentSaveGame->SaveVersion >= 26
						? SavedItem.DisplayedPotItemKey
						: FName(TEXT("SalePot")), SavedItem.SaleCarnivore);
                SalesDisplay->RestoreSaleLotId(SavedItem.SaleLotId);SalesDisplay->RestoreDisplayedPotInstanceId(SavedItem.DisplayedPotInstanceId);
			}
            else if(auto* Shelf=Cast<ABotanicusSalesShelfActor>(PlacedItem))Shelf->RestoreSlots(SavedItem.SalesShelfSlots);
			else if (auto* Reserve = Cast<ABotanicusWaterReserveActor>(PlacedItem))
			{
				Reserve->RestoreSupply(SavedItem.ReserveStoredWater, SavedItem.bReserveLakeHose,
					SavedItem.ReserveHoseEnd, SavedItem.ReserveHoseRoute);
			}
			else if (auto* Well = Cast<ABotanicusWaterSource>(PlacedItem))
			{
				Well->RestoreBucket(SavedItem.WellBucketId, SavedItem.WellBucketWaterLevel);
			}
			else if (ABotanicusWateringCanActor* WateringCan =
				Cast<ABotanicusWateringCanActor>(PlacedItem))
			{
				WateringCan->RestoreWaterLevel(
					SavedItem.WateringCanWaterLevel);
			}
			else if (ABotanicusSalePotActor* SalePot =
				Cast<ABotanicusSalePotActor>(PlacedItem))
			{
				SalePot->RestoreSalePotState(
					SavedItem.SalePotSoilItemKey,
					SavedItem.SalePotPlantItemKey, SavedItem.SaleCarnivore);
			}
		}
		else if (ABotanicusLargeEquipmentActor* Equipment =
			Cast<ABotanicusLargeEquipmentActor>(RestoredItem))
		{
			Equipment->InitializeEquipment(RestoredItemKey);
			if (auto* Table = Cast<ABotanicusIllegalPreparationTableActor>(Equipment))
			{
				Table->RestorePreparationState(SavedItem.IllegalPreparation);
			}
            if(auto* Station=Cast<ABotanicusGardeningRobotBase>(Equipment))Station->RestoreRobot(SavedItem.GardeningRobot);
			if (ABotanicusPreparationWorkbenchActor* Workbench =
					Cast<
						ABotanicusPreparationWorkbenchActor>(
						Equipment))
			{
				Workbench->RestoreWorkbenchLevel(
					SavedItem.PreparationWorkbenchLevel);
			}
			if (ABotanicusClimateDeviceActor* ClimateDevice =
					Cast<ABotanicusClimateDeviceActor>(Equipment))
			{
				ClimateDevice->RestoreClimateDeviceState(
					CurrentSaveGame->SaveVersion >= 28
						? SavedItem.bClimateDeviceEnabled
						: true,
					CurrentSaveGame->SaveVersion >= 28
						? SavedItem.ClimateDeviceInfluenceRadius
						: ClimateDevice->GetInfluenceRadius(),
					CurrentSaveGame->SaveVersion >= 30
						? SavedItem.ClimateDeviceMaximumEffectStrength
						: ClimateDevice->GetMaximumEffectStrength(),
					CurrentSaveGame->SaveVersion >= 29
						? SavedItem.ClimateDevicePowerLevel
						: 1.0f);
			}
		}

		if (auto* Item = Cast<ABotanicusPlaceableItemActor>(RestoredItem))
		{
			Item->SetDeliveryLocation(SavedItem.DeliveryPlatform, SavedItem.DeliverySlot, SavedItem.DeliveryObjectId);
			Item->SetLooseCarnivoreState(SavedItem.LooseCarnivore);
			if (BotanicusPotStack::SupportsItem(SavedItem.ItemKey))
				RestoredPots.Add(static_cast<int32>(&SavedItem - CurrentSaveGame->WorldItems.GetData()), Item);
		}
		RestoredItem->SetOwner(nullptr);
		RestoredItem->SetNetDormancy(DORM_Awake);
		RestoredItem->FlushNetDormancy();
		RestoredItem->ForceNetUpdate();
		++RestoredWorldItemCount;
	}
	for (const auto& Entry : RestoredPots)
	{
		auto* Pot = Entry.Value;
		auto* Support = RestoredPots.FindRef(CurrentSaveGame->WorldItems[Entry.Key].PotStackSupportIndex);
		if (IsValid(Support) && Pot->GetItemKey() == Support->GetItemKey() &&
			Pot->GetActorLocation().Z > Support->GetActorLocation().Z &&
			BotanicusPotStack::IsEmpty(Pot) && BotanicusPotStack::IsEmpty(Support) &&
			!BotanicusPotStack::HasPotAbove(Support))
		{
			Pot->AttachToActor(Support, FAttachmentTransformRules::KeepWorldTransform);
			Pot->ForceNetUpdate();
		}
	}
	for (const FBotanicusSavedHuntedPigeon& Saved : CurrentSaveGame->HuntedPigeons)
	{
		if (Saved.State != EBotanicusPigeonState::Falling && Saved.State != EBotanicusPigeonState::Landed &&
			Saved.State != EBotanicusPigeonState::Transforming)
			continue;

		UClass* PigeonClass = Saved.ActorClass.TryLoadClass<ABotanicusPigeon>();
		if (!PigeonClass)
			PigeonClass = ABotanicusPigeon::StaticClass();
		FActorSpawnParameters Spawn;
		Spawn.ObjectFlags |= RF_Transient;
		Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (auto* Bird = World->SpawnActor<ABotanicusPigeon>(PigeonClass, Saved.Transform, Spawn))
			Bird->RestoreHuntingState(Saved);
	}

	RestoredWorldItemCount += RestoreBotanistBook();

	UE_LOG(
		LogBotanicus,
		Display,
		TEXT("Restored %d/%d saved world items."),
		RestoredWorldItemCount,
		CurrentSaveGame->WorldItems.Num());
}

void ABotanicusGameMode::EnsureStarterFixtures(
	AController* Controller)
{
	UWorld* World = GetWorld();
	APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
	if (!HasAuthority() || !World || !Pawn)
	{
		return;
	}

	FVector Forward = Pawn->GetActorForwardVector();
	Forward.Z = 0.0f;
	Forward.Normalize();
	const FVector Right(-Forward.Y, Forward.X, 0.0f);
	const auto ResolveFloorLocation =
		[World, Pawn](
			FVector Candidate,
			float RootHeight)
		{
			FCollisionQueryParams FloorQuery(
				SCENE_QUERY_STAT(BotanicusStarterFixtureFloor),
				false,
				Pawn);
			FHitResult FloorHit;
			if (World->LineTraceSingleByChannel(
					FloorHit,
					Candidate + FVector(0.0f, 0.0f, 220.0f),
					Candidate - FVector(0.0f, 0.0f, 500.0f),
					ECC_Visibility,
					FloorQuery))
			{
				Candidate.Z = FloorHit.ImpactPoint.Z + RootHeight;
			}
			return Candidate;
		};
	FActorSpawnParameters SpawnParameters;
	SpawnParameters.SpawnCollisionHandlingOverride =
		ESpawnActorCollisionHandlingMethod::
			AdjustIfPossibleButAlwaysSpawn;
	bool bCreatedFixture = false;

	bool bHasWorkbench = false;
	for (TActorIterator<ABotanicusPreparationWorkbenchActor> It(World);
		 It;
		 ++It)
	{
		bHasWorkbench |= !It->ActorHasTag(
			TEXT("BotanicusPlacementPreview"));
	}
	if (!bHasWorkbench)
	{
		const FVector Location = ResolveFloorLocation(
			Pawn->GetActorLocation() +
				Forward * 320.0f -
				Right * 170.0f,
			0.0f);
		UClass* WorkbenchClass = LoadClass<
			ABotanicusPreparationWorkbenchActor>(
				nullptr,
				TEXT(
					"/Game/Botanicus/blueprints/BP_WorkBench.BP_WorkBench_C"));
		if (!WorkbenchClass)
		{
			WorkbenchClass =
				ABotanicusPreparationWorkbenchActor::StaticClass();
		}
		if (ABotanicusPreparationWorkbenchActor* Workbench =
				World->SpawnActor<
					ABotanicusPreparationWorkbenchActor>(
					WorkbenchClass,
					Location,
					Pawn->GetActorRotation(),
					SpawnParameters))
		{
			Workbench->InitializeEquipment(
				TEXT("PreparationWorkbench"));
			Workbench->ForceNetUpdate();
			bCreatedFixture = true;
		}
	}

	if (bCreatedFixture)
	{
		UE_LOG(
			LogBotanicus,
			Display,
			TEXT("Created missing starter shop fixtures."));
		ScheduleInventoryAutosave();
	}
}

void ABotanicusGameMode::CapturePlayerInventory(
	const AController* Controller)
{
	if (!CurrentSaveGame || !Controller)
	{
		return;
	}

	const ABotanicusCharacter* Character =
		Cast<ABotanicusCharacter>(Controller->GetPawn());
	const UBotanicusQuickBarComponent* QuickBar =
		Character ? Character->GetQuickBarComponent() : nullptr;
	const FString PlayerKey = GetPlayerSaveKey(Controller);
	if (!QuickBar || PlayerKey.IsEmpty())
	{
		return;
	}
	FBotanicusSavedPlayerInventory* SavedInventory =
		CurrentSaveGame->PlayerInventories.FindByPredicate(
			[&PlayerKey](const FBotanicusSavedPlayerInventory& Entry)
			{
				return Entry.PlayerKey == PlayerKey;
			});
	if (!SavedInventory)
	{
		SavedInventory =
			&CurrentSaveGame->PlayerInventories.AddDefaulted_GetRef();
		SavedInventory->PlayerKey = PlayerKey;
	}

	SavedInventory->Slots = QuickBar->GetSlots();
	SavedInventory->SelectedSlotIndex =
		QuickBar->GetSelectedSlotIndex();
	if (const ABotanicusPlayerController* BotanicusController =
			Cast<ABotanicusPlayerController>(Controller))
	{
		SavedInventory->CarriedTransplantPlantKey =
			BotanicusController->GetCarriedTransplantPlantKey();
		SavedInventory->CarriedTransplantItemKey =
			BotanicusController->GetCarriedTransplantItemKey();
		SavedInventory->CarriedTransplantGrowth =
			BotanicusController->GetCarriedTransplantGrowth();
		SavedInventory->CarriedTransplantVisualSize = BotanicusController->GetCarriedTransplantVisualSize();
		SavedInventory->CarriedTransplantCare =
			BotanicusController->GetCarriedTransplantCare();
		SavedInventory->CarriedTransplantWateringCount =
			BotanicusController->GetCarriedTransplantWateringCount();
		SavedInventory->bCarriedTransplantElementalDead =
			BotanicusController->IsCarriedTransplantElementalDead();
		SavedInventory->CarriedTransplantCarnivore = BotanicusController->GetCarriedTransplantCarnivore();
		SavedInventory->CarriedTransplantDisease = BotanicusController->GetCarriedTransplantDisease();
	}
	if (const APawn* Pawn = Controller->GetPawn())
	{
		SavedInventory->bHasPawnTransform = true;
		SavedInventory->PawnTransform = Pawn->GetActorTransform();
	}

	int32 NonEmptySlotCount = 0;
	int32 TotalItemQuantity = 0;
	for (const FBotanicusQuickBarSlot& Slot : SavedInventory->Slots)
	{
		if (!Slot.IsEmpty())
		{
			++NonEmptySlotCount;
			TotalItemQuantity += Slot.Quantity;
		}
	}
	UE_LOG(
		LogBotanicus,
		Display,
		TEXT(
			"Captured inventory for '%s': %d occupied slot(s), %d total item(s), position=%s."),
		*PlayerKey,
		NonEmptySlotCount,
		TotalItemQuantity,
		SavedInventory->bHasPawnTransform
			? *SavedInventory->PawnTransform.GetLocation().ToCompactString()
			: TEXT("none"));
}

void ABotanicusGameMode::RestorePlayerInventory(AController* Controller, bool bRestorePosition)
{
	if (!CurrentSaveGame || !Controller)
	{
		return;
	}

	ABotanicusCharacter* Character =
		Cast<ABotanicusCharacter>(Controller->GetPawn());
	UBotanicusQuickBarComponent* QuickBar =
		Character ? Character->GetQuickBarComponent() : nullptr;
	const FString PlayerKey = GetPlayerSaveKey(Controller);
	if (!QuickBar || PlayerKey.IsEmpty())
	{
		return;
	}
    const auto GrantStarterMultiTool=[QuickBar](){QuickBar->NormalizeMultiToolSlots();};
	FBotanicusSavedPlayerInventory* SavedInventory =
		CurrentSaveGame->PlayerInventories.FindByPredicate(
			[&PlayerKey](const FBotanicusSavedPlayerInventory& Entry)
			{
				return Entry.PlayerKey == PlayerKey;
			});
	if (!SavedInventory)
	{
		GrantStarterMultiTool();
		return;
	}
	if (bRestorePosition && SavedInventory->bHasPawnTransform)
	{
		Character->SetActorTransform(
			SavedInventory->PawnTransform,
			false,
			nullptr,
			ETeleportType::TeleportPhysics);
	}

	// The editor-authored terminal replaces the old inventory item. Keep other slots in place.
	for (FBotanicusQuickBarSlot& Slot : SavedInventory->Slots)
	{
		if (Slot.ItemKey == ABotanicusComputerActor::LegacyItemKey())
		{
			Slot = FBotanicusQuickBarSlot();
		}
	}
	QuickBar->ApplySavedState(
		SavedInventory->Slots,
		SavedInventory->SelectedSlotIndex);
	if (ABotanicusPlayerController* BotanicusController =
			Cast<ABotanicusPlayerController>(Controller))
	{
		BotanicusController->RestoreCarriedTransplantState(
			SavedInventory->CarriedTransplantPlantKey,
			SavedInventory->CarriedTransplantItemKey,
			SavedInventory->CarriedTransplantGrowth,
			SavedInventory->CarriedTransplantCare,
			SavedInventory->CarriedTransplantWateringCount,
			SavedInventory->bCarriedTransplantElementalDead,
			SavedInventory->CarriedTransplantCarnivore,
			SavedInventory->CarriedTransplantVisualSize,
			SavedInventory->CarriedTransplantDisease);
	}
	// Always ensure that every player owns the cutter required to open
	// delivery cartons. This also repairs version-16 saves made before the
	// cutter could be inserted into an available quickbar slot.
	GrantStarterMultiTool();

	int32 RestoredSlotCount = 0;
	int32 RestoredItemQuantity = 0;
	for (const FBotanicusQuickBarSlot& Slot : QuickBar->GetSlots())
	{
		if (!Slot.IsEmpty())
		{
			++RestoredSlotCount;
			RestoredItemQuantity += Slot.Quantity;
		}
	}
	UE_LOG(
		LogBotanicus,
		Display,
		TEXT(
			"Restored inventory for '%s': %d occupied slot(s), %d total item(s), position=%s."),
		*PlayerKey,
		RestoredSlotCount,
		RestoredItemQuantity,
		SavedInventory->bHasPawnTransform
			? *SavedInventory->PawnTransform.GetLocation().ToCompactString()
			: TEXT("none"));
}

void ABotanicusGameMode::CapturePlayerEconomy(
	const AController* Controller)
{
	if (!CurrentSaveGame || !Controller || !GetWorld())
	{
		return;
	}

	const ABotanicusPlayerController* BotanicusController =
		Cast<ABotanicusPlayerController>(Controller);
	const FString PlayerKey = GetPlayerSaveKey(Controller);
	if (!BotanicusController || PlayerKey.IsEmpty())
	{
		return;
	}

	FBotanicusSavedPlayerEconomy* SavedEconomy =
		CurrentSaveGame->PlayerEconomies.FindByPredicate(
			[&PlayerKey](const FBotanicusSavedPlayerEconomy& Entry)
			{
				return Entry.PlayerKey == PlayerKey;
			});
	if (!SavedEconomy)
	{
		SavedEconomy =
			&CurrentSaveGame->PlayerEconomies.AddDefaulted_GetRef();
		SavedEconomy->PlayerKey = PlayerKey;
	}

	SavedEconomy->AvailableFunds =
		BotanicusController->GetAvailableFunds();
	SavedEconomy->BuildingProgressionLevel =
		BotanicusController->GetBuildingProgressionLevel();
	SavedEconomy->PendingOrders.Reset();

	const AGameStateBase* CurrentGameState = GetWorld()->GetGameState();
	const float ServerTime = CurrentGameState
		? CurrentGameState->GetServerWorldTimeSeconds()
		: GetWorld()->GetTimeSeconds();
	for (const FBotanicusPendingOrder& PendingOrder :
		 BotanicusController->GetPendingOrders())
	{
		if (PendingOrder.ItemKey.IsNone())
		{
			continue;
		}

		FBotanicusSavedPendingOrder& SavedOrder =
			SavedEconomy->PendingOrders.AddDefaulted_GetRef();
		SavedOrder.OrderId = PendingOrder.OrderId;
		SavedOrder.ItemKey = PendingOrder.ItemKey;
		SavedOrder.DeliveryTier = PendingOrder.DeliveryTier;
		SavedOrder.Quantity = FMath::Max(1, PendingOrder.Quantity);
		SavedOrder.ChargedPrice =
			FMath::Max(0, PendingOrder.ChargedPrice);
		SavedOrder.RemainingDeliverySeconds =
			FMath::Max(
				0.1f,
				PendingOrder.DeliveryServerTime - ServerTime);
	}
}

void ABotanicusGameMode::RestorePlayerEconomy(
	AController* Controller)
{
	if (!CurrentSaveGame || !Controller)
	{
		return;
	}

	ABotanicusPlayerController* BotanicusController =
		Cast<ABotanicusPlayerController>(Controller);
	const FString PlayerKey = GetPlayerSaveKey(Controller);
	if (!BotanicusController || PlayerKey.IsEmpty())
	{
		return;
	}

	const FBotanicusSavedPlayerEconomy* SavedEconomy =
		CurrentSaveGame->SaveVersion >= 4
			? CurrentSaveGame->PlayerEconomies.FindByPredicate(
				[&PlayerKey](
					const FBotanicusSavedPlayerEconomy& Entry)
				{
					return Entry.PlayerKey == PlayerKey;
				})
			: nullptr;

	UE_LOG(
		LogBotanicus,
		Display,
		TEXT(
			"Economy lookup for %s uses save key '%s' (%s)."),
		Controller->PlayerState
			? *Controller->PlayerState->GetPlayerName()
			: TEXT("UnknownPlayer"),
		*PlayerKey,
		SavedEconomy ? TEXT("found") : TEXT("new"));

	TArray<FBotanicusPendingOrder> RestoredOrders;
	int32 RestoredFunds =
		BotanicusController->GetDefaultStartingFunds();
	int32 RestoredBuildingProgressionLevel = 1;
	if (SavedEconomy)
	{
		RestoredFunds = FMath::Max(0, SavedEconomy->AvailableFunds);
		if (CurrentSaveGame->SaveVersion >= 5)
		{
			RestoredBuildingProgressionLevel =
				FMath::Max(
					1,
					SavedEconomy->BuildingProgressionLevel);
		}
		RestoredOrders.Reserve(SavedEconomy->PendingOrders.Num());
		for (const FBotanicusSavedPendingOrder& SavedOrder :
			 SavedEconomy->PendingOrders)
		{
			FBotanicusPendingOrder& RestoredOrder =
				RestoredOrders.AddDefaulted_GetRef();
			RestoredOrder.OrderId = SavedOrder.OrderId;
			RestoredOrder.ItemKey = SavedOrder.ItemKey;
			RestoredOrder.DeliveryTier = SavedOrder.DeliveryTier;
			RestoredOrder.Quantity = SavedOrder.Quantity;
			RestoredOrder.ChargedPrice = SavedOrder.ChargedPrice;
			// RestoreCatalogOrderState interprets this field as duration.
			RestoredOrder.DeliveryServerTime =
				SavedOrder.RemainingDeliverySeconds;
		}
	}

	// Version-4 saves can already contain a confirmed compact greenhouse even
	// though player progression did not exist yet. Preserve that achievement
	// during the one-time migration and grant the same level-up reward.
	if (CurrentSaveGame->SaveVersion == 4)
	{
		bool bHasLegacyCompactGreenhouse = false;
		for (const FBotanicusSavedBuildingActor& SavedActor :
			 CurrentSaveGame->BuildingActors)
		{
			UClass* SavedClass =
				SavedActor.ActorClass.TryLoadClass<AActor>();
			if (SavedActor.bRuntimeSpawned && SavedClass &&
				SavedClass->IsChildOf(
					ABotanicusCompactGreenhouseActor::StaticClass()))
			{
				bHasLegacyCompactGreenhouse = true;
				break;
			}
		}
		if (bHasLegacyCompactGreenhouse)
		{
			RestoredBuildingProgressionLevel = 2;
			RestoredFunds += 500;
			UE_LOG(
				LogBotanicus,
				Display,
				TEXT(
					"Migrated legacy compact greenhouse achievement to development level 2 with a 500-credit grant."));
		}
	}

	// Calling this even without a version-4 entry locks in the default starting
	// balance and prevents a later pawn restart from replaying stale save data.
	BotanicusController->RestoreCatalogOrderState(
		RestoredFunds,
		RestoredOrders,
		RestoredBuildingProgressionLevel);
}

bool ABotanicusGameMode::IsCatalogDeliveryPending(FGuid OrderId) const
{
    if (!HasAuthority() || !OrderId.IsValid()) return false;
    for (auto It=GetWorld()->GetPlayerControllerIterator();It;++It)
        if (auto* PC=Cast<ABotanicusPlayerController>(It->Get()))
            if (PC->GetPendingOrders().ContainsByPredicate([&](const auto& O){return O.OrderId==OrderId;})) return true;
    if (CurrentSaveGame)
        for (const auto& Economy:CurrentSaveGame->PlayerEconomies)
            if (Economy.PendingOrders.ContainsByPredicate([&](const auto& O){return O.OrderId==OrderId;})) return true;
    return false;
}

void ABotanicusGameMode::FinishCatalogDelivery(FGuid OrderId, bool bDelivered)
{
    if (!HasAuthority()) return;
    bool bOnline=false;
    for (auto It=GetWorld()->GetPlayerControllerIterator();It;++It)
        if (auto* PC=Cast<ABotanicusPlayerController>(It->Get()))
            if (PC->GetPendingOrders().ContainsByPredicate([&](const auto& O){return O.OrderId==OrderId;}))
            { PC->FinishCatalogDelivery(OrderId,bDelivered); bOnline=true; break; }
    // Logout caches the same pending order. Remove it there too, so reconnecting
    // cannot redeliver a carton that the zone dropped while its owner was away.
    int32 OfflineRefund=0;
    if (CurrentSaveGame)
        for (auto& Economy:CurrentSaveGame->PlayerEconomies)
            Economy.PendingOrders.RemoveAll([&](const auto& O)
            { if(O.OrderId!=OrderId)return false; OfflineRefund=FMath::Max(OfflineRefund,O.ChargedPrice); return true; });
    if (!bOnline && !bDelivered)
        if (auto* State=GetGameState<ABotanicusGameState>()) State->AddSharedFunds(OfflineRefund);
    ScheduleInventoryAutosave();
}
