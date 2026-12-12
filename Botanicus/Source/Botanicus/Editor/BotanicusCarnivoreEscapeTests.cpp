#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "ActorFactories/ActorFactory.h"
#include "AI/NavigationSystemBase.h"
#include "BotanicusCharacter.h"
#include "Builders/CubeBuilder.h"
#include "Catalog/BotanicusItemCatalogSubsystem.h"
#include "Components/StaticMeshComponent.h"
#include "Editor.h"
#include "Components/CapsuleComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerStart.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "Growing/BotanicusCarnivoreMobile.h"
#include "Growing/BotanicusCarnivorePrototype.h"
#include "Growing/BotanicusPlantPotActor.h"
#include "Growing/BotanicusPlantSubsystem.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "NavMesh/NavMeshBoundsVolume.h"
#include "NavigationData.h"
#include "NavigationSystem.h"
#include "QuickBar/BotanicusQuickBarComponent.h"
#include "Sales/BotanicusCommercialCarnivore.h"
#include "Sales/BotanicusSalePotActor.h"
#include "Save/BotanicusWorldSaveGame.h"
#include "Settings/LevelEditorPlaySettings.h"
#include "Storage/BotanicusStorageShelfActor.h"
#include "Tests/AutomationEditorCommon.h"

namespace
{
	AStaticMeshActor* SpawnFixtureBox(UWorld& World, FVector Location, FVector HalfExtent,
		FRotator Rotation = FRotator::ZeroRotator)
	{
		auto* Box = World.SpawnActor<AStaticMeshActor>(Location, Rotation);
		auto* Mesh = Box->GetStaticMeshComponent();
		Mesh->SetMobility(EComponentMobility::Movable);
		Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
		Mesh->SetCollisionProfileName(TEXT("BlockAll"));
		Box->SetActorScale3D(HalfExtent / 50.);
		Mesh->SetMobility(EComponentMobility::Static);
		return Box;
	}

	bool BuildFixtureNavMesh(UWorld& World)
	{
		auto* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(&World);
		if (!Nav)
			return false;
		auto* Volume = World.SpawnActor<ANavMeshBoundsVolume>();
		auto* Builder = NewObject<UCubeBuilder>();
		Builder->X = 1200;
		Builder->Y = 1200;
		Builder->Z = 800;
		UActorFactory::CreateBrushForVolumeActor(Volume, Builder);
		Nav->OnNavigationBoundsUpdated(Volume);
		Nav->RemoveNavigationBuildLock(ENavigationBuildLock::AsyncLoadLock, UNavigationSystemV1::ELockRemovalRebuildAction::NoRebuild);
		Nav->Tick(.1f);
		Nav->ProcessPendingOctreeUpdates();
		Nav->Build();
		auto* Data = Nav->GetDefaultNavDataInstance(FNavigationSystem::Create);
		if (!Data)
			return false;
		Data->EnsureBuildCompletion();
		return true;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBotanicusCarnivoreSalePotMeshTest,
	"Botanicus.Growing.Carnivore.EscapeAndSalePot.Mesh",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBotanicusCarnivoreSalePotMeshTest::RunTest(const FString& Parameters)
{
	auto* Instance = NewObject<UGameInstance>(GEngine);
	Instance->InitializeStandalone();
	auto* World = Instance->GetWorld();
	World->InitializeActorsForPlay(FURL());
	World->GetWorldSettings()->NotifyBeginPlay();
	ON_SCOPE_EXIT
	{
		World->EndPlay(EEndPlayReason::Quit);
		Instance->Shutdown();
		World->DestroyWorld(false);
		GEngine->DestroyWorldContext(World);
	};

	const auto* Items = Instance->GetSubsystem<UBotanicusItemCatalogSubsystem>();
	const auto* Plants = Instance->GetSubsystem<UBotanicusPlantSubsystem>();
	const auto* Dionea = Plants->FindPlant(TEXT("Dionea"));
	const auto* Aurelia = Plants->FindPlant(TEXT("AureliaSweet"));
	if (!TestNotNull(TEXT("DionÃƒÆ’Ã‚Â©e"), Dionea) || !TestNotNull(TEXT("AurÃƒÆ’Ã‚Â©lia"), Aurelia))
		return false;

	FActorSpawnParameters Spawn;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	for (const FName Key : { FName(TEXT("SalePot")), FName(TEXT("SalePotSquare")) })
	{
		const auto* Definition = Items->FindItem(Key);
		if (!TestNotNull(TEXT("Selected sale pot definition"), Definition))
			return false;
		auto* PotClass = Definition->WorldActorClass.LoadSynchronous();
		auto* Pot = World->SpawnActor<ABotanicusSalePotActor>(PotClass, FVector::ZeroVector, FRotator::ZeroRotator, Spawn);
		if (!TestNotNull(TEXT("Authored sale pot"), Pot))
			return false;
		Pot->InitializePlacedItem(Key);
		const UStaticMesh* Mesh = Pot->Mesh->GetStaticMesh().Get();
		const auto Materials = Pot->Mesh->GetMaterials();
		TestNotNull(TEXT("Empty pot's authored mesh"), Mesh);
		TestTrue(TEXT("Catalogue fallback matches authored mesh"), Mesh == Definition->WorldMesh.LoadSynchronous());
		const auto VerifyAppearance = [&]()
		{
			TestTrue(TEXT("Same pot component mesh and materials"), Pot->Mesh->GetStaticMesh().Get() == Mesh &&
				Pot->Mesh->GetMaterials() == Materials && Pot->GetItemKey() == Key);
		};

		Pot->RestoreSalePotState(TEXT("PottingSoil"), Aurelia->HarvestItemKey);
		VerifyAppearance();
		FBotanicusCarnivoreState Plant;
		Plant.Restore(Dionea->Carnivorous, 1.f, 0.);
		Pot->RestoreSalePotState(TEXT("PottingSoil"), Dionea->HarvestItemKey, Plant);
		auto* Proxy = Pot->GetCommercialCarnivore();
		if (!TestNotNull(TEXT("Commercial plant actor"), Proxy))
			return false;
		TestNull(TEXT("Constructed commercial actor has no inherited pot mesh"), Proxy->Mesh->GetStaticMesh().Get());
		VerifyAppearance();

		Plant.bOutside = true;
		Plant.SavedActivity = EBotanicusCarnivoreActivity::EnteringPot;
		Plant.SavedMobileLocation = FVector(170., 110., 35.);
		auto* Save = NewObject<UBotanicusWorldSaveGame>();
		auto& Entry = Save->WorldItems.AddDefaulted_GetRef();
		Entry.ItemKey = Key;
		Entry.SaleCarnivore = Plant;
		TArray<uint8> Bytes;
		if (!TestTrue(TEXT("Write returning plant to a memory save"), UGameplayStatics::SaveGameToMemory(Save, Bytes)))
			return false;
		const auto* Reloaded = Cast<UBotanicusWorldSaveGame>(UGameplayStatics::LoadGameFromMemory(Bytes));
		if (!TestNotNull(TEXT("Read memory save"), Reloaded) || !Reloaded->WorldItems.IsValidIndex(0))
			return false;
		const auto& Restored = Reloaded->WorldItems[0];
		TestEqual(TEXT("Saved pot variant"), Restored.ItemKey, Key);
		Pot->RestoreSalePotState(TEXT("PottingSoil"), Dionea->HarvestItemKey, Restored.SaleCarnivore);
		TestTrue(TEXT("Restored pot still reserves the same plant"), Pot->HasEscapedSaleCarnivore() &&
			Pot->GetSaleCarnivoreState().PlantId == Plant.PlantId);
		VerifyAppearance();
		Pot->Destroy();
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBotanicusCarnivoreShelfRouteTest,
	"Botanicus.Growing.Carnivore.EscapeAndSalePot.Route",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBotanicusCarnivoreShelfRouteTest::RunTest(const FString& Parameters)
{
	auto* World = FAutomationEditorCommonUtils::CreateNewMap();
	auto* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
	if (!TestNotNull(TEXT("Fixture navigation system"), Nav))
		return false;

	SpawnFixtureBox(*World, FVector(0, 0, -20), FVector(600, 600, 20));
	if (!TestTrue(TEXT("Fixture NavMesh"), BuildFixtureNavMesh(*World)))
		return false;

	FActorSpawnParameters Spawn;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	const auto* Defaults = GetDefault<ABotanicusCarnivoreMobile>();
	const auto& Capsule = *Defaults->GetCapsuleComponent();
	FBotanicusCarnivoreAISettings Profile;
	FBotanicusCarnivoreRoute Route;
	auto* FloorPot = World->SpawnActor<ABotanicusPlantPotActor>(ABotanicusPlantPotActor::StaticClass(),
		FVector(-350, 0, 16), FRotator::ZeroRotator, Spawn);
	TestTrue(TEXT("Floor pot has an escape route"), ABotanicusCarnivoreMobile::FindExit(*FloorPot, 0, Capsule, Profile, Route));
	FloorPot->Destroy();

	for (const double Yaw : {0., 90.})
	{
		const FRotator Rotation(0., Yaw, 0.);
		const FVector Forward = Rotation.Vector();
		auto* Shelf = SpawnFixtureBox(*World, FVector(0, 0, 140), FVector(108, 155, 6), Rotation);
		auto* Wall = SpawnFixtureBox(*World, FVector(0, 0, 160) - Forward * 57., FVector(5, 190, 160), Rotation);
		auto* Pot = World->SpawnActor<ABotanicusPlantPotActor>(ABotanicusPlantPotActor::StaticClass(),
			FVector(0, 0, 163), Rotation, Spawn);
		Pot->AttachToActor(Shelf, FAttachmentTransformRules::KeepWorldTransform);
		const bool bRoute = ABotanicusCarnivoreMobile::FindExit(*Pot, 0, Capsule, Profile, Route);
		if (TestTrue(TEXT("Wall shelf escape route exists"), bRoute))
		{
			TestTrue(TEXT("Escape faces away from the wall and clears the shelf"),
				FVector::DotProduct(Route.Edge - Route.AboveSoil, Forward) > 108.);
			TestTrue(TEXT("Ground is below the shelf"), Route.Ground.Z < 50. && Route.Edge.Z > 165.);
			FVector Restored;
			TestTrue(TEXT("Landing can be revalidated during restoration"),
				ABotanicusCarnivoreMobile::FindGroundSpot(*Pot, Capsule, Route.Ground, Restored));
			TestFalse(TEXT("Reject a saved position inside the wall"),
				ABotanicusCarnivoreMobile::FindGroundSpot(*Pot, Capsule, FVector(0, 0, 35) - Forward * 57., Restored));
		}

		auto* SideObstacle = SpawnFixtureBox(*World, FVector(0, 0, 200) + Forward * 52., FVector(5, 13, 30), Rotation);
		if (TestTrue(TEXT("Plant can choose another direction around one obstacle"),
			ABotanicusCarnivoreMobile::FindExit(*Pot, 0, Capsule, Profile, Route)))
		{
			TestTrue(TEXT("Capsule avoids the nearby blocker"),
				FMath::Abs(FVector::DotProduct(Route.Edge - Route.AboveSoil, Rotation.RotateVector(FVector::RightVector))) > 25.);
		}
		auto* Left = SpawnFixtureBox(*World, FVector(0, 0, 220) + Rotation.RotateVector(FVector(-40, 0, 0)), FVector(4, 240, 160), Rotation);
		auto* Right = SpawnFixtureBox(*World, FVector(0, 0, 220) + Rotation.RotateVector(FVector(40, 0, 0)), FVector(4, 240, 160), Rotation);
		auto* Front = SpawnFixtureBox(*World, FVector(0, 0, 220) + Rotation.RotateVector(FVector(0, 40, 0)), FVector(240, 4, 160), Rotation);
		auto* Back = SpawnFixtureBox(*World, FVector(0, 0, 220) + Rotation.RotateVector(FVector(0, -40, 0)), FVector(240, 4, 160), Rotation);
		TestFalse(TEXT("A boxed-in pot has no route"), ABotanicusCarnivoreMobile::FindExit(*Pot, 0, Capsule, Profile, Route));
		for (auto* Fixture : {Left, Right, Front, Back, SideObstacle, Wall, Shelf})
			Fixture->Destroy();
		Pot->Destroy();
	}
	return true;
}

namespace
{
	const FName TestShelfTag(TEXT("CarnivoreShelfFixture"));

	ABotanicusStorageShelfActor* SpawnShelfFixture(UWorld& World)
	{
		SpawnFixtureBox(World, FVector(0, 0, -20), FVector(600, 600, 20));
		SpawnFixtureBox(World, FVector(-5, 0, 160), FVector(5, 190, 160));
		auto* ShelfClass = LoadClass<ABotanicusStorageShelfActor>(nullptr,
			TEXT("/Game/Botanicus/blueprints/BP_Item_StorageShelfWallSmall.BP_Item_StorageShelfWallSmall_C"));
		auto* Shelf = ShelfClass ? World.SpawnActor<ABotanicusStorageShelfActor>(ShelfClass,
			FVector(50, 0, 140), FRotator::ZeroRotator) : nullptr;
		if (Shelf)
		{
			Shelf->InitializeEquipment(TEXT("StorageShelfWallSmall"));
			// Matches the wall offset used when placing the actual shelf against a wall at X = 0.
			Shelf->SetActorLocation(FVector(Shelf->GetPlacementBoxExtent().X + 3., 0, 140));
			Shelf->Tags.Add(TestShelfTag);
		}
		return Shelf;
	}

	class FStartCarnivoreShelfNetwork : public IAutomationLatentCommand
	{
	public:
		explicit FStartCarnivoreShelfNetwork(FAutomationTestBase& InTest) : Test(InTest) {}

		bool Update() override
		{
			auto* Map = FAutomationEditorCommonUtils::CreateNewMap();
			Map->GetWorldSettings()->DefaultGameMode = AGameModeBase::StaticClass();
			if (!Test.TestNotNull(TEXT("Small wall shelf Blueprint"), SpawnShelfFixture(*Map)))
				return true;
			Map->SpawnActor<APlayerStart>(FVector(400, 240, 100), FRotator::ZeroRotator);
			Map->SpawnActor<APlayerStart>(FVector(400, -240, 100), FRotator::ZeroRotator);
			if (!Test.TestTrue(TEXT("Network fixture NavMesh"), BuildFixtureNavMesh(*Map)))
				return true;

			auto* Settings = DuplicateObject(GetDefault<ULevelEditorPlaySettings>(), GetTransientPackage());
			Settings->SetPlayNetMode(PIE_ListenServer);
			Settings->SetRunUnderOneProcess(true);
			Settings->SetPlayNumberOfClients(2);
			Settings->EnableGameSound = false;
			FRequestPlaySessionParams Request;
			Request.EditorPlaySettings = Settings;
			Request.bAllowOnlineSubsystem = false;
			GEditor->RequestPlaySession(Request);
			return true;
		}

	private:
		FAutomationTestBase& Test;
	};

	class FCheckCarnivoreShelfLifecycle : public IAutomationLatentCommand
	{
	public:
		explicit FCheckCarnivoreShelfLifecycle(FAutomationTestBase& InTest, bool bInNetwork = false)
			: Test(InTest), bNetwork(bInNetwork) {}

		~FCheckCarnivoreShelfLifecycle() override
		{
			if (World && !bNetwork)
			{
				World->EndPlay(EEndPlayReason::Quit);
				Instance->Shutdown();
				World->DestroyWorld(false);
				GEngine->DestroyWorldContext(World);
			}
		}

		bool Update() override
		{
			if (!World)
				return bNetwork ? WaitForNetwork() : !SetUpStandalone();

			if (!bNetwork)
			{
				// Tick functions and timers each advance once per engine frame.
				World->Tick(LEVELTICK_All, .05f);
			}
			auto* Mobile = FindMobile(*World);
			auto* ClientMobile = bNetwork ? FindMobile(*ClientWorld) : nullptr;
			if (bNetwork && !bClientSawEscape && Mobile && ClientMobile && ClientMobile->GetActivity() == EActivity::Escaping &&
				ClientMobile->GetActorLocation().X > 30. && ClientMobile->GetActorLocation().Z > 50.)
			{
				Test.TestEqual(TEXT("Client sees the plant's original slot"), ClientMobile->GetOriginSlot(), Mobile->GetOriginSlot());
				Test.TestTrue(TEXT("Client has a replicated sale pot for the escaped plant"),
					IsValid(Cast<ABotanicusSalePotActor>(ClientMobile->GetOriginPot()->GetOwner())));
				bClientSawEscape = true;
			}
			if (++FramesInStage > (bNetwork ? 1800 : 240))
			{
				Test.AddError(FString::Printf(TEXT("Shelf lifecycle timed out at stage %d (activity %d, position %s)"),
					static_cast<int32>(Stage), Mobile ? static_cast<int32>(Mobile->GetActivity()) : INDEX_NONE,
					Mobile ? *Mobile->GetActorLocation().ToCompactString() : TEXT("No mobile plant")));
				return true;
			}

			switch (Stage)
			{
			case EStage::Escape:
				if (Mobile)
				{
					Test.TestEqual(TEXT("Plant is escaping above the shelf"), Mobile->GetActivity(), EActivity::Escaping);
					Test.TestFalse(TEXT("No walking during shelf exit"), Mobile->GetCharacterMovement()->IsMovingOnGround());
					Test.TestTrue(TEXT("Capsule fits at the authored slot beside the wall"),
						Mobile->GetCapsuleComponent()->GetScaledCapsuleRadius() < Mobile->GetActorLocation().X);
					Advance(EStage::Chase);
				}
				break;
			case EStage::Chase:
				if (Mobile && Mobile->GetActivity() == EActivity::Chasing)
				{
					Test.TestTrue(TEXT("Chasing plant has reached the floor"), Mobile->GetActorLocation().Z < 50.);
					const auto* Defaults = Mobile->GetClass()->GetDefaultObject<ABotanicusCarnivoreMobile>();
					Test.TestEqual(TEXT("Walking uses the full capsule radius"),
						Mobile->GetCapsuleComponent()->GetUnscaledCapsuleRadius(),
						Defaults->GetCapsuleComponent()->GetUnscaledCapsuleRadius());
					int32 FoodSlot = INDEX_NONE;
					auto* Inventory = Feeder->GetQuickBarComponent();
					if (!Test.TestTrue(TEXT("Player can equip food"), Inventory &&
						Inventory->AddItem(BotanicusCarnivorePrototype::MeatKey(), 4, FoodSlot)))
						return true;
					Inventory->SelectSlotAuthoritative(FoodSlot);
					Advance(EStage::Feed);
				}
				break;
			case EStage::Feed:
				if (Mobile && Mobile->GetActivity() != EActivity::Feeding)
				{
					if (Pot->GetCommercialCarnivore()->GetSatietyRatio(0) >= Species->CarnivoreAI.ReturnToPotSatietyThreshold)
						Advance(EStage::Climb);
					else if (!Test.TestTrue(TEXT("Mobile plant accepts food"), Mobile->TryFeed(*Feeder)))
						return true;
				}
				break;
			case EStage::Climb:
				if (Mobile && Mobile->GetActivity() == EActivity::EnteringPot &&
					(!bNetwork || (ClientMobile && ClientMobile->GetActivity() == EActivity::EnteringPot &&
						ClientMobile->GetActorLocation().Z > 65.)))
				{
					if (bNetwork)
						Test.TestTrue(TEXT("Client saw the escaped plant before the climb"), bClientSawEscape);
					const auto Saved = Pot->GetSaleCarnivoreState();
					Test.TestTrue(TEXT("Save during return records the floor approach and plant identity"), Saved.bOutside &&
						Saved.PlantId == PlantId && Saved.SavedActivity == EActivity::EnteringPot && Saved.SavedMobileLocation.Z < 50.);
					Pot->RestoreSalePotState(TEXT("PottingSoil"), Species->HarvestItemKey, Saved);
					Advance(EStage::Reload);
				}
				break;
			case EStage::Reload:
				if (Mobile)
				{
					Test.TestTrue(TEXT("Loaded plant is still on the ground"), Mobile->GetActorLocation().Z < 50.);
					int32 Count = 0;
					for (TActorIterator<ABotanicusCarnivoreMobile> It(World); It; ++It)
						++Count;
					Test.TestEqual(TEXT("Restoration creates one mobile plant"), Count, 1);
					Advance(EStage::Return);
				}
				break;
			case EStage::Return:
				if (!Pot->HasEscapedSaleCarnivore() && (!bNetwork || HasClientFinishedReturn()))
				{
					Test.TestTrue(TEXT("Original plant returns to its elevated sale pot"),
						Pot->GetSaleCarnivoreState().PlantId == PlantId && !Mobile);
					return true;
				}
				break;
			}
			return false;
		}

	private:
		using EActivity = EBotanicusCarnivoreActivity;
		enum class EStage { Escape, Chase, Feed, Climb, Reload, Return };

		bool SetUpStandalone()
		{
			Instance = NewObject<UGameInstance>(GEngine);
			Instance->InitializeStandalone();
			World = Instance->GetWorld();
			if (!World->GetNavigationSystem())
				FNavigationSystem::AddNavigationSystemToWorld(*World, FNavigationSystemRunMode::GameMode);
			auto* Shelf = SpawnShelfFixture(*World);
			if (!Test.TestNotNull(TEXT("Small wall shelf Blueprint"), Shelf))
				return false;
			if (!Test.TestTrue(TEXT("Lifecycle fixture NavMesh"), BuildFixtureNavMesh(*World)))
				return false;

			World->InitializeActorsForPlay(FURL());
			World->GetWorldSettings()->NotifyBeginPlay();
			return SetUpPlant(*Shelf, World->SpawnActor<APlayerController>());
		}

		bool WaitForNetwork()
		{
			UWorld* Host = nullptr;
			UWorld* Client = nullptr;
			for (const auto& Context : GEngine->GetWorldContexts())
			{
				if (Context.WorldType != EWorldType::PIE || !Context.World())
					continue;
				if (Context.World()->GetNetMode() == NM_ListenServer)
					Host = Context.World();
				else if (Context.World()->GetNetMode() == NM_Client)
					Client = Context.World();
			}
			auto* Player = Host ? Host->GetFirstPlayerController() : nullptr;
			if (Host && Client && Player && Player->GetPawn() && Client->GetFirstPlayerController() &&
				Client->GetFirstPlayerController()->GetPawn())
			{
				World = Host;
				ClientWorld = Client;
				for (TActorIterator<ABotanicusStorageShelfActor> It(World); It; ++It)
				{
					if (It->ActorHasTag(TestShelfTag))
						return !SetUpPlant(**It, Player);
				}
				Test.AddError(TEXT("PIE did not load the shelf fixture"));
				return true;
			}
			if (FPlatformTime::Seconds() > NetworkStartDeadline)
			{
				Test.AddError(TEXT("PIE listen server and local client did not connect"));
				return true;
			}
			return false;
		}

		bool SetUpPlant(ABotanicusStorageShelfActor& Shelf, APlayerController* Player)
		{
			const auto* Items = World->GetGameInstance()->GetSubsystem<UBotanicusItemCatalogSubsystem>();
			const auto* Plants = World->GetGameInstance()->GetSubsystem<UBotanicusPlantSubsystem>();
			Species = Plants->FindPlant(TEXT("Dionea"));
			const auto* PotDefinition = Items->FindItem(TEXT("SalePot"));
			if (!Test.TestNotNull(TEXT("DionÃƒÂ©e"), Species) || !Test.TestNotNull(TEXT("Round sale pot definition"), PotDefinition))
				return false;

			FActorSpawnParameters Spawn;
			Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			Pot = World->SpawnActor<ABotanicusSalePotActor>(PotDefinition->WorldActorClass.LoadSynchronous(),
				FVector(0, 0, 147), FRotator::ZeroRotator, Spawn);
			auto* CharacterClass = LoadClass<ABotanicusCharacter>(nullptr,
				TEXT("/Game/FirstPerson/Blueprints/BP_FirstPersonCharacter.BP_FirstPersonCharacter_C"));
			Feeder = World->SpawnActor<ABotanicusCharacter>(CharacterClass, FVector(400, 0, 100), FRotator::ZeroRotator, Spawn);
			if (!Test.TestNotNull(TEXT("Round sale pot"), Pot) || !Test.TestNotNull(TEXT("Feeding pawn"), Feeder) ||
				!Test.TestNotNull(TEXT("Feeding player controller"), Player))
				return false;
			Pot->InitializePlacedItem(TEXT("SalePot"));
			Pot->SetActorTransform(Shelf.GetStorageItemTransform(0, Pot));
			APawn* PreviousPawn = Player->GetPawn();
			Player->Possess(Feeder);
			if (PreviousPawn)
				PreviousPawn->Destroy();

			FBotanicusCarnivoreState Plant;
			Plant.Restore(Species->Carnivorous, 1.f, 0.);
			Plant.Satiety = 0.f;
			Plant.Behavior = EBotanicusCarnivoreBehavior::Escaped;
			Plant.EscapeHours = Species->Carnivorous.EscapeGracePeriod;
			PlantId = Plant.PlantId;
			Pot->RestoreSalePotState(TEXT("PottingSoil"), Species->HarvestItemKey, Plant);
			const auto* Commercial = Pot->GetCommercialCarnivore();
			const auto* MobileClass = Species->MobileCarnivore.LoadSynchronous();
			if (!Test.TestNotNull(TEXT("Commercial plant actor"), Commercial) ||
				!Test.TestNotNull(TEXT("Mobile carnivore Blueprint"), MobileClass))
				return false;
			const auto* Defaults = MobileClass->GetDefaultObject<ABotanicusCarnivoreMobile>();
			return Test.TestTrue(TEXT("Authored slot places soil within the walking capsule's radius of the wall"),
				Commercial->GetActorLocation().X < Defaults->GetCapsuleComponent()->GetScaledCapsuleRadius());
		}

		static ABotanicusCarnivoreMobile* FindMobile(UWorld& InWorld)
		{
			for (TActorIterator<ABotanicusCarnivoreMobile> It(&InWorld); It; ++It)
			{
				const auto* Origin = It->GetOriginPot();
				if (Origin && Origin->GetOwner() && Origin->GetOwner()->IsA<ABotanicusSalePotActor>())
					return *It;
			}
			return nullptr;
		}

		bool HasClientFinishedReturn() const
		{
			if (TActorIterator<ABotanicusCarnivoreMobile>(ClientWorld))
				return false;
			int32 PotCount = 0;
			const ABotanicusSalePotActor* SeenPot = nullptr;
			for (TActorIterator<ABotanicusSalePotActor> It(ClientWorld); It; ++It)
			{
				++PotCount;
				SeenPot = *It;
			}
			if (!SeenPot || !SeenPot->GetCommercialCarnivore() || SeenPot->HasEscapedSaleCarnivore())
				return false;
			Test.TestEqual(TEXT("Client still sees one sale pot"), PotCount, 1);
			Test.TestEqual(TEXT("Client sees the original plant ID after the return"), SeenPot->GetSaleCarnivoreState().PlantId, PlantId);
			return true;
		}

		void Advance(EStage Next)
		{
			Stage = Next;
			FramesInStage = 0;
		}

		FAutomationTestBase& Test;
		UGameInstance* Instance = nullptr;
		UWorld* World = nullptr;
		UWorld* ClientWorld = nullptr;
		ABotanicusSalePotActor* Pot = nullptr;
		ABotanicusCharacter* Feeder = nullptr;
		const FBotanicusPlantDefinition* Species = nullptr;
		FGuid PlantId;
		EStage Stage = EStage::Escape;
		int32 FramesInStage = 0;
		bool bNetwork = false;
		bool bClientSawEscape = false;
		double NetworkStartDeadline = FPlatformTime::Seconds() + 60.;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBotanicusCarnivoreShelfLifecycleTest,
	"Botanicus.Growing.Carnivore.EscapeAndSalePot.Lifecycle",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBotanicusCarnivoreShelfLifecycleTest::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(FCheckCarnivoreShelfLifecycle(*this));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBotanicusCarnivoreShelfNetworkTest,
	"Botanicus.Growing.Carnivore.EscapeAndSalePot.Network",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBotanicusCarnivoreShelfNetworkTest::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(FStartCarnivoreShelfNetwork(*this));
	ADD_LATENT_AUTOMATION_COMMAND(FCheckCarnivoreShelfLifecycle(*this, true));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	return true;
}

#endif

