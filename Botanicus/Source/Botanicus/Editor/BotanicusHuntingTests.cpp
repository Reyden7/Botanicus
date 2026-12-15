#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "AudioDevice.h"
#include "AudioDeviceManager.h"
#include "BotanicusCharacter.h"
#include "Components/AudioComponent.h"
#include "Catalog/BotanicusItemCatalog.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "InputKeyEventArgs.h"
#include "QuickBar/BotanicusQuickBarComponent.h"
#include "Settings/LevelEditorPlaySettings.h"
#include "Tests/AutomationEditorCommon.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "BotanicusGameState.h"
#include "Deliveroohrooh/BotanicusDeliveryOrderActors.h"
#include "Deliveroohrooh/BotanicusDeliveryOrderManager.h"
#include "Deliveroohrooh/BotanicusDeliveryOrderSettings.h"
#include "Editor.h"
#include "Engine/Engine.h"
#include "PhysicsEngine/BodySetup.h"
#include "PlayInEditorDataTypes.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/WorldSettings.h"
#include "Growing/BotanicusCarnivorePrototype.h"
#include "Hunting/BotanicusPigeon.h"
#include "Hunting/BotanicusPigeonHitFeedback.h"
#include "Components/WidgetComponent.h"
#include "NiagaraComponent.h"
#include "NiagaraParameterStore.h"
#include "Hunting/BotanicusSlingshot.h"
#include "Hunting/BotanicusSlingshotStone.h"
#include "Misc/AutomationTest.h"
#include "NiagaraEmitterHandle.h"
#include "NiagaraSystem.h"
#include "Sound/SoundWave.h"
#include "UObject/UObjectIterator.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBotanicusHuntingAssetsTest, "Botanicus.Hunting.AssetsAndCharge",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBotanicusHuntingAssetsTest::RunTest(const FString& Parameters)
{
	const auto* Tool = ABotanicusSlingshot::ResolveItemClass()->GetDefaultObject<ABotanicusSlingshot>();
	TestTrue(TEXT("Slingshot Blueprint"), Tool->GetClass()->GetPathName().EndsWith(TEXT("BP_Item_Slingshot_C")));
	TestTrue(TEXT("Projectile Blueprint"), Tool->GetProjectileClass()->GetPathName().EndsWith(TEXT("BP_Slingshot_StoneProjectile_C")));
	const auto* LegacyTool = ABotanicusHuntingRifle::FindItem(FName(TEXT("HuntingRifle")));
	TestTrue(TEXT("Old hotbar key loads the slingshot"), LegacyTool && LegacyTool->WorldActorClass.LoadSynchronous() == Tool->GetClass());
	TestEqual(TEXT("An immediate release has minimum charge"), Tool->GetChargeFraction(0.), 0.f);
	TestEqual(TEXT("Half charge"), Tool->GetChargeFraction(.75), .5f);
	TestEqual(TEXT("Maximum charge at 1.5 s"), Tool->GetChargeFraction(1.5), 1.f);
	TestEqual(TEXT("Holding stays capped"), Tool->GetChargeFraction(30.), 1.f);

	const auto* Food = BotanicusCarnivorePrototype::FindItem(nullptr, FName(TEXT("Meat")));
	TestTrue(TEXT("Old food key uses the imported roast"), Food && Food->WorldMesh.LoadSynchronous() &&
		Food->WorldMesh.Get()->GetPathName().EndsWith(TEXT("pigeon_dead/poulet_Roti.poulet_Roti")));

	for (const TCHAR* Effect : {
		TEXT("/Game/Botanicus/Carnivores/Hunting/NS_Hunting_PigeonFeathers.NS_Hunting_PigeonFeathers"),
		TEXT("/Game/Botanicus/Carnivores/Hunting/NS_Hunting_RoastedPigeonTransform.NS_Hunting_RoastedPigeonTransform")})
	{
		auto* System = LoadObject<UNiagaraSystem>(nullptr, Effect);
		TestTrue(Effect, System && System->GetEmitterHandles().Num() > 0);
	}

	const auto* Roast = Food ? Food->WorldMesh.Get() : nullptr;
	const auto* RoastBody = Roast ? Roast->GetBodySetup() : nullptr;
	TestTrue(TEXT("Roast has a simple collision shape"), RoastBody && RoastBody->AggGeom.GetElementCount() > 0);
	const UStaticMesh* WoodenBody = Tool->Mesh->GetStaticMesh();
	const auto* WoodenCollision = WoodenBody ? WoodenBody->GetBodySetup() : nullptr;
	TestTrue(TEXT("Slingshot has a simple collision shape"), WoodenCollision && WoodenCollision->AggGeom.GetElementCount() > 0);

	const auto* Delivery = LoadObject<UBotanicusDeliveryOrderSettings>(nullptr,
		TEXT("/Game/Botanicus/Deliveroohrooh/Data/DA_Deliveroohrooh_Settings.DA_Deliveroohrooh_Settings"));
	TestTrue(TEXT("Project courier settings produce no meat"), Delivery && !Delivery->bCourierDropsMeat);
	return true;
}

namespace
{
struct FHuntingAudioVoices
{
	TSet<uint64> Stretch;
	TSet<uint64> Release;
	TSet<uint64> Impact;
	TSet<uint64> Cries;
	TSet<uint64> Falling;
	TSet<uint64> Ground;
	TSet<uint64> Transform;
	uint64 LastCryId = 0;
	FName LastCry;
	FVector LastCryLocation = FVector::ZeroVector;
	double FirstGroundAt = -1.;
	double FirstTransformAt = -1.;
	FVector FirstPlayingFallLocation = FVector::ZeroVector;
	FVector GroundLocation = FVector::ZeroVector;
	bool bFallingAttached = false;
	bool bFallingMoved = false;
	bool bHasFallLocation = false;
	int32 ActiveCry = 0;
	int32 ActiveFalling = 0;
	int32 ActiveStretch = 0;
	int32 ActiveImpact = 0;
	FVector ImpactLocation = FVector::ZeroVector;

	void Observe(UWorld& World)
	{
		ActiveStretch = 0;
		ActiveImpact = 0;
		ActiveCry = 0;
		ActiveFalling = 0;
		for (TObjectIterator<UAudioComponent> Voice; Voice; ++Voice)
		{
			if (!IsValid(*Voice) || Voice->GetWorld() != &World || !Voice->GetSound())
				continue;
			const FName Sound = Voice->GetSound()->GetFName();
			const uint64 Id = Voice->GetAudioComponentID();
			if (Sound == TEXT("SFX_Slingshot_Stretch"))
			{
				Stretch.Add(Id);
				ActiveStretch += Voice->IsPlaying() ? 1 : 0;
			}
			else if (Sound == TEXT("SFX_Slingshot_Release"))
			{
				Release.Add(Id);
			}
			else if (Sound == TEXT("SFX_Pigeon_Hit_01") || Sound == TEXT("SFX_Pigeon_Hit_02") ||
				Sound == TEXT("SFX_Pigeon_Hit_03"))
			{
				Cries.Add(Id);
				if (Id >= LastCryId)
				{
					LastCryId = Id;
					LastCry = Sound;
					LastCryLocation = Voice->GetComponentLocation();
				}
				ActiveCry += Voice->IsPlaying() ? 1 : 0;
			}
			else if (Sound == TEXT("SFX_Pigeon_Falling"))
			{
				Falling.Add(Id);
				if (Voice->IsPlaying())
				{
					++ActiveFalling;
					const FVector Position = Voice->GetComponentLocation();
					const auto* Parent = Voice->GetAttachParent();
					bFallingAttached |= Parent && Parent->GetOwner() && Parent->GetOwner()->IsA<ABotanicusPigeon>() &&
						FVector::Dist(Position, Parent->GetComponentLocation()) < 2.;
					if (!bHasFallLocation)
					{
						FirstPlayingFallLocation = Position;
						bHasFallLocation = true;
					}
					bFallingMoved |= FVector::Dist(Position, FirstPlayingFallLocation) > 40.;
				}
			}
			else if (Sound == TEXT("SFX_Pigeon_GroundImpact"))
			{
				Ground.Add(Id);
				GroundLocation = Voice->GetComponentLocation();
				if (FirstGroundAt < 0.)
					FirstGroundAt = World.GetTimeSeconds();
			}
			else if (Sound == TEXT("SFX_Pigeon_TransformPouf"))
			{
				Transform.Add(Id);
				if (FirstTransformAt < 0.)
					FirstTransformAt = World.GetTimeSeconds();
			}
			else if (Sound == TEXT("SFX_Slingshot_PigeonHit"))
			{
				Impact.Add(Id);
				if (Voice->IsPlaying())
				{
					++ActiveImpact;
					ImpactLocation = Voice->GetComponentLocation();
				}
			}
		}
	}
};

class FCheckHuntingFlight : public IAutomationLatentCommand
{
public:
	explicit FCheckHuntingFlight(FAutomationTestBase& InTest, bool bInAudioOnly = false, bool bInPigeonAudio = false)
		: Test(InTest), bAudioOnly(bInAudioOnly), bPigeonAudio(bInPigeonAudio) {}

	virtual ~FCheckHuntingFlight() override
	{
		if (World)
		{
			if (bAudioOnly && World->GetAudioDeviceRaw())
				World->GetAudioDeviceRaw()->SetDeviceMuted(false);
			World->EndPlay(EEndPlayReason::Quit);
			World->DestroyWorld(false);
			GEngine->DestroyWorldContext(World);
		}
	}

	virtual bool Update() override
	{
		if (!World)
			return !SetUp();

		// Unreal's tick functions and timers each advance once per engine frame.
		World->Tick(LEVELTICK_All, 1.f / 60.f);
		++Frames;
		if (bAudioOnly)
			AudioVoices.Observe(*World);
		if (bPigeonAudio)
		{
			for (TActorIterator<ABotanicusPigeonHitFeedback> It(World); It; ++It)
			{
				if (It->FindComponentByClass<UStaticMeshComponent>() && It->FindComponentByClass<UWidgetComponent>())
					FlashedCouriers.Add(It->GetUniqueID());
			}
		}
		switch (Stage)
		{
		case EStage::Wall:
			if (Frames >= 19)
			{
				if (bAudioOnly)
					Test.TestEqual(TEXT("A wall does not play the pigeon sound"), AudioVoices.Impact.Num(), 0);
				else
					Test.TestTrue(TEXT("A real stone cannot reach the pigeon through the wall"), Bird->IsHuntingTarget());
				Wall->Destroy();
				Advance(EStage::Open);
			}
			break;
		case EStage::Open:
			{
				FHitResult Hit;
				const FVector End = Start + ABotanicusSlingshotStone::Travel(Velocity, Stone->GetAcceleration(*World), .12);
				Test.TestTrue(TEXT("Prediction's sweep now finds the pigeon"),
					Stone->Sweep(*World, Start, End, Shooter, Hit) && Hit.GetActor() == Bird);
				LaunchStone();
				Advance(EStage::Projectile);
			}
			break;
		case EStage::Projectile:
			if (Bird->GetPigeonState() == EBotanicusPigeonState::Falling || Frames >= 18)
			{
				if (!Test.TestEqual(TEXT("One real stone begins the fall"), Bird->GetPigeonState(), EBotanicusPigeonState::Falling))
					return true;
				if (bAudioOnly)
				{
					Test.TestEqual(TEXT("A wild pigeon has one impact voice"), AudioVoices.Impact.Num(), 1);
					Test.TestTrue(TEXT("The impact is at the pigeon"),
						AudioVoices.ActiveImpact == 1 && FVector::Dist(Bird->GetActorLocation(), AudioVoices.ImpactLocation) < 70.);
					Bird->Destroy();
					Advance(EStage::ImpactTail);
					break;
				}
				Test.TestFalse(TEXT("Additional impacts cannot claim the pigeon"), Bird->TryStartHuntingFall(Velocity));
				if (!ReloadBird())
					return true;
				Advance(EStage::Falling);
			}
			break;
		case EStage::Falling:
			if (Bird->GetPigeonState() == EBotanicusPigeonState::Landed || Frames >= 140)
			{
				if (!Test.TestEqual(TEXT("The restored pigeon actually reaches the floor"), Bird->GetPigeonState(),
					EBotanicusPigeonState::Landed))
					return true;
				Test.TestEqual(TEXT("The transformation timer starts at landing"), CountMeat(), 0);
				Advance(EStage::Landed);
			}
			break;
		case EStage::Landed:
			if (Frames >= 170)
			{
				Test.TestEqual(TEXT("The pigeon stays on the floor for three seconds"), Bird->GetPigeonState(),
					EBotanicusPigeonState::Landed);
				Test.TestEqual(TEXT("Nothing is collectible early"), CountMeat(), 0);
				if (!ReloadBird())
					return true;
				Advance(EStage::Finish);
			}
			break;
		case EStage::Finish:
			if (Frames >= 48)
			{
				Test.TestFalse(TEXT("The living pigeon was cleaned up"), IsValid(Bird));
				Test.TestEqual(TEXT("One food item remains after reload"), CountMeat(), 1);
				for (TActorIterator<ABotanicusMeatBlockout> Item(World); Item; ++Item)
				{
					Test.TestEqual(TEXT("Food retains its identifier"), Item->GetItemKey(), FName(TEXT("Meat")));
					Test.TestTrue(TEXT("Roast is grounded"), FMath::Abs(Item->GetActorLocation().Z -
						Item->GetPlacementPivotToBottomOffset()) < 1.f);
					Test.TestTrue(TEXT("Roast uses the imported mesh"), Item->Mesh->GetStaticMesh() &&
						Item->Mesh->GetStaticMesh()->GetPathName().EndsWith(TEXT("pigeon_dead/poulet_Roti.poulet_Roti")));
				}
				if (!SetUpCouriers())
					return true;
				Advance(EStage::BeforeHandoff);
			}
			break;
		case EStage::ImpactTail:
			if (Frames >= 6)
			{
				Test.TestEqual(TEXT("The wild impact keeps playing after the pigeon is destroyed"), AudioVoices.ActiveImpact, 1);
				if (!SetUpCouriers())
					return true;
				Advance(EStage::BeforeHandoff);
			}
			break;
		case EStage::BeforeHandoff:
			if (Frames >= 17)
			{
				FBotanicusDeliveryOrder Order;
				if (bAudioOnly)
				{
					Test.TestEqual(TEXT("The incoming courier adds one impact voice"), AudioVoices.Impact.Num(), 2);
					if (bPigeonAudio)
					{
						Test.TestEqual(TEXT("The incoming courier adds one cry layer"), AudioVoices.Cries.Num(), 2);
						Test.TestEqual(TEXT("The incoming courier leaves one temporary flash and score"), FlashedCouriers.Num(), 1);
					}
					if (!LaunchAtDepartingCourier())
						return true;
					Advance(EStage::AfterHandoff);
					break;
				}
				Test.TestTrue(TEXT("A stone destroys the incoming order and releases its slot"),
					Orders->GetOrder(IncomingOrder, Order) && Order.State == EBotanicusDeliveryOrderState::Destroyed &&
					Order.BoardSlot == INDEX_NONE);
				Test.TestFalse(TEXT("The incoming paper is destroyed"), IncomingPaper.IsValid());
				Test.TestEqual(TEXT("Incoming impact subtracts 0.2 reputation"), Shop->GetShopReputationPoints(), Reputation - 20);
				Test.TestEqual(TEXT("An incoming courier does not become food"), CountMeat(), 1);
				if (!LaunchAtDepartingCourier())
					return true;
				Advance(EStage::AfterHandoff);
			}
			break;
		case EStage::AfterHandoff:
			if (Frames >= 17)
			{
				FBotanicusDeliveryOrder Order;
				if (bAudioOnly)
				{
					Test.TestEqual(TEXT("The departing courier adds one impact voice"), AudioVoices.Impact.Num(), 3);
					if (bPigeonAudio)
					{
						Test.TestEqual(TEXT("The departing courier adds one cry layer"), AudioVoices.Cries.Num(), 3);
						Test.TestEqual(TEXT("The departing courier leaves one more flash and score"), FlashedCouriers.Num(), 2);
						Test.TestTrue(TEXT("Couriers do not play fall or ground audio"),
							AudioVoices.Falling.Num() == 1 && AudioVoices.Ground.IsEmpty());
					}
					return true;
				}
				Test.TestTrue(TEXT("A stone preserves the collected order"), Orders->GetOrder(CollectedOrder, Order) &&
					Order.State == EBotanicusDeliveryOrderState::Collected && !Order.CarrierId.IsValid());
				Test.TestTrue(TEXT("The collected paper is preserved"), CollectedPaper.IsValid());
				Test.TestEqual(TEXT("Departing impact also subtracts 0.2 reputation"), Shop->GetShopReputationPoints(), Reputation - 40);
				Test.TestEqual(TEXT("Neither courier becomes food"), CountMeat(), 1);
				return true;
			}
			break;
		}
		return false;
	}

private:
	enum class EStage { Wall, Open, Projectile, Falling, Landed, Finish, ImpactTail, BeforeHandoff, AfterHandoff };

	bool SetUp()
	{
		World = UWorld::CreateWorld(EWorldType::Game, false);
		if (!Test.TestNotNull(TEXT("Isolated game world"), World))
			return false;
		GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
		World->InitializeActorsForPlay(FURL());
		World->GetWorldSettings()->NotifyBeginPlay();
		if (bAudioOnly)
		{
			World->bAllowAudioPlayback = true;
			FAudioDeviceParams AudioParams;
			AudioParams.AssociatedWorld = World;
			AudioParams.Scope = EAudioDeviceScope::Unique;
			AudioParams.bIsNonRealtime = true;
			World->SetAudioDevice(FAudioDeviceManager::Get()->RequestAudioDevice(AudioParams));
			if (!Test.TestNotNull(TEXT("An audio device is available"), World->GetAudioDeviceRaw()))
				return false;
			auto* Device = World->GetAudioDeviceRaw();
			Device->SetDeviceMuted(true);
			Device->SetListener(World, 0, FTransform::Identity, 0.f);
		}
		SpawnBox(FVector(0, 0, -20), FVector(2200, 2200, 20));
		Wall = SpawnBox(FVector(200, 0, 250), FVector(15, 150, 210));
		Shooter = World->SpawnActor<APawn>();

		Tool = ABotanicusSlingshot::ResolveItemClass()->GetDefaultObject<ABotanicusSlingshot>();
		Stone = Tool->GetProjectileDefaults();
		const FVector Eye(0, 0, 300);
		if (!bAudioOnly)
		{
			if (!Test.TestTrue(TEXT("Launch clears the shooter"),
				Tool->BuildLaunch(Eye, FRotator::ZeroRotator, *Shooter, 0.f, Start, Velocity)))
				return false;
			Test.TestEqual(TEXT("Minimum speed"), Velocity.Size(), 800., .01);
		}
		if (!Test.TestTrue(TEXT("Maximum launch"),
			Tool->BuildLaunch(Eye, FRotator::ZeroRotator, *Shooter, 1.f, Start, Velocity)))
			return false;
		if (!bAudioOnly)
		{
			Test.TestEqual(TEXT("Maximum speed"), Velocity.Size(), 3500., .01);
			const FVector Acceleration = Stone->GetAcceleration(*World);
			Test.TestTrue(TEXT("Gravity bends the ballistic path"), ABotanicusSlingshotStone::Travel(Velocity, Acceleration, .2).Z <
				(Velocity * .2).Z);
			FHitResult Hit;
			Test.TestTrue(TEXT("Prediction stops at the wall"),
				Stone->Sweep(*World, Start, Start + ABotanicusSlingshotStone::Travel(Velocity, Acceleration, .1), Shooter, Hit)
				&& Hit.GetActor() == Wall);
		}

		auto* Flock = World->SpawnActor<ABotanicusPigeonManager>();
		const FVector BirdLocation(370, 0, 294);
		UClass* BirdClass = bAudioOnly ? LoadClass<ABotanicusPigeon>(nullptr,
			TEXT("/Game/Botanicus/Carnivores/Hunting/BP_Pigeon_Blockout.BP_Pigeon_Blockout_C")) : ABotanicusPigeon::StaticClass();
		if (!Test.TestNotNull(TEXT("Wild pigeon class"), BirdClass))
			return false;
		Bird = World->SpawnActor<ABotanicusPigeon>(BirdClass, BirdLocation, FRotator::ZeroRotator);
		FBotanicusPigeonRoute Route;
		Route.Center = BirdLocation - FVector(1000, 0, 0);
		Route.Radius = 1000.f;
		Bird->SetFlight(*Flock, Route);

		LaunchStone();
		return true;
	}

	bool SetUpCouriers()
	{
		Shop = World->SpawnActor<ABotanicusGameState>();
		World->SetGameState(Shop);
		Shop->AdjustDeliveryOrderReputation(200);
		Reputation = Shop->GetShopReputationPoints();
		Orders = World->SpawnActor<ABotanicusDeliveryOrderManager>();
		if (!Test.TestNotNull(TEXT("Courier settings"), Orders->Settings.Get()))
			return false;

		IncomingOrder = FGuid::NewGuid();
		CollectedOrder = FGuid::NewGuid();
		FBotanicusDeliveryOrderSnapshot Snapshot;
		auto& Incoming = Snapshot.Orders.AddDefaulted_GetRef().Order;
		Incoming.Id = IncomingOrder;
		Incoming.PaperId = FGuid::NewGuid();
		Incoming.BoardSlot = 1;
		Incoming.State = EBotanicusDeliveryOrderState::AwaitingPickup;
		auto& Collected = Snapshot.Orders.AddDefaulted_GetRef();
		Collected.Order.Id = CollectedOrder;
		Collected.Order.CarrierId = FGuid::NewGuid();
		Collected.Order.PaperId = FGuid::NewGuid();
		Collected.Order.State = EBotanicusDeliveryOrderState::Collected;
		Collected.RemainingSeconds = 120.;
		Snapshot.DepartingCourierOrder = CollectedOrder;
		Orders->RestoreSnapshot(Snapshot);

		CourierRoute = World->SpawnActor<ABotanicusDeliveryOrderFlightRoute>();
		CourierRoute->HoverGround->SetWorldLocation(FVector(370., 17., 127.));
		CourierRoute->Exit->SetWorldLocation(FVector(1250., 17., 287.));
		auto* Pigeon = World->SpawnActor<ABotanicusDeliveryOrderPigeon>(FVector(370., 17., 265.), FRotator::ZeroRotator);
		Pigeon->HoverAmplitude = 0.f;
		auto* CourierPaper = World->SpawnActor<ABotanicusDeliveryOrderPaper>();
		IncomingPaper = CourierPaper;
		if (!Test.TestTrue(TEXT("Incoming courier is carrying a registered paper"),
			Pigeon->BeginCourierFlight(*Orders, IncomingOrder, *CourierRoute, *CourierPaper)))
			return false;
		LaunchStone();
		return true;
	}

	bool LaunchAtDepartingCourier()
	{
		auto* CourierPaper = World->SpawnActor<ABotanicusDeliveryOrderPaper>();
		CollectedPaper = CourierPaper;
		FBotanicusDeliveryOrder Order;
		if (!Test.TestTrue(TEXT("A paper is present after handoff"),
			CourierPaper->BindOrder(CollectedOrder) && Orders->GetOrder(CollectedOrder, Order)))
			return false;
		auto* Pigeon = World->SpawnActor<ABotanicusDeliveryOrderPigeon>(FVector(370., 17., 287.), FRotator::ZeroRotator);
		Pigeon->DepartureSpeed = 40.f;
		if (!Test.TestTrue(TEXT("The second courier has departed after handoff"),
			Pigeon->ResumeCourierDeparture(*Orders, Order, *CourierRoute)))
			return false;
		LaunchStone();
		return true;
	}

	AActor* SpawnBox(const FVector& Position, const FVector& Extent) const
	{
		auto* Actor = World->SpawnActor<AActor>();
		auto* Box = NewObject<UBoxComponent>(Actor);
		Actor->SetRootComponent(Box);
		Box->SetBoxExtent(Extent);
		Box->SetCollisionProfileName(TEXT("BlockAll"));
		Box->RegisterComponent();
		Actor->SetActorLocation(Position);
		return Actor;
	}

	void LaunchStone() const
	{
		FActorSpawnParameters Launch;
		Launch.Instigator = Shooter;
		auto* Actor = World->SpawnActor<ABotanicusSlingshotStone>(Tool->GetProjectileClass(), Start, Velocity.Rotation(), Launch);
		Actor->Launch(Velocity);
	}

	bool ReloadBird()
	{
		FBotanicusSavedHuntedPigeon Saved;
		if (!Test.TestTrue(TEXT("In-progress hunt captures a restore record"), Bird->CaptureHuntingState(Saved)))
			return false;
		Bird->Destroy();
		Bird = World->SpawnActor<ABotanicusPigeon>(ABotanicusPigeon::StaticClass(), Saved.Transform);
		Bird->RestoreHuntingState(Saved);
		return true;
	}

	int32 CountMeat() const
	{
		int32 Count = 0;
		for (TActorIterator<ABotanicusMeatBlockout> Item(World); Item; ++Item)
			Count += Item->GetQuantity();
		return Count;
	}

	void Advance(EStage Next)
	{
		Stage = Next;
		Frames = 0;
	}

	FAutomationTestBase& Test;
	bool bAudioOnly = false;
	bool bPigeonAudio = false;
	TSet<uint32> FlashedCouriers;
	FHuntingAudioVoices AudioVoices;
	UWorld* World = nullptr;
	AActor* Wall = nullptr;
	APawn* Shooter = nullptr;
	ABotanicusPigeon* Bird = nullptr;
	ABotanicusGameState* Shop = nullptr;
	ABotanicusDeliveryOrderManager* Orders = nullptr;
	ABotanicusDeliveryOrderFlightRoute* CourierRoute = nullptr;
	FGuid IncomingOrder;
	FGuid CollectedOrder;
	TWeakObjectPtr<ABotanicusDeliveryOrderPaper> IncomingPaper;
	TWeakObjectPtr<ABotanicusDeliveryOrderPaper> CollectedPaper;
	int32 Reputation = 0;
	const ABotanicusSlingshot* Tool = nullptr;
	const ABotanicusSlingshotStone* Stone = nullptr;
	FVector Start = FVector::ZeroVector;
	FVector Velocity = FVector::ZeroVector;
	int32 Frames = 0;
	EStage Stage = EStage::Wall;
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBotanicusHuntingFlightTest, "Botanicus.Hunting.ProjectileFallAndRestore",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBotanicusHuntingFlightTest::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(FCheckHuntingFlight(*this));
	return true;
}


namespace
{
class FStartHuntingNetwork : public IAutomationLatentCommand
{
public:
	explicit FStartHuntingNetwork(bool bInAudio = false) : bAudio(bInAudio) {}
	virtual bool Update() override
	{
		auto* Settings = DuplicateObject(GetDefault<ULevelEditorPlaySettings>(), GetTransientPackage());
		Settings->SetPlayNetMode(PIE_ListenServer);
		Settings->SetRunUnderOneProcess(true);
		Settings->SetPlayNumberOfClients(2);
		if (bAudio)
		{
			Settings->EnableGameSound = true;
			Settings->SoloAudioInFirstPIEClient = false;
		}
		FRequestPlaySessionParams Request;
		Request.EditorPlaySettings = Settings;
		GEditor->RequestPlaySession(Request);
		return true;
	}
private:
	bool bAudio;
};

class FCheckHuntingNetwork : public IAutomationLatentCommand
{
public:
	explicit FCheckHuntingNetwork(FAutomationTestBase& InTest, bool bInAudioOnly = false) : Test(InTest), bAudioOnly(bInAudioOnly) {}

	virtual bool Update() override
	{
		if (FPlatformTime::Seconds() > Deadline)
		{
			Test.AddError(FString::Printf(TEXT("PIE did not reach hunting stage %d"), Stage));
			return true;
		}

		UWorld* Host = nullptr;
		UWorld* Client = nullptr;
		for (const FWorldContext& Context : GEngine->GetWorldContexts())
		{
			UWorld* World = Context.World();
			if (Context.WorldType != EWorldType::PIE || !World)
				continue;
			if (World->GetNetMode() == NM_ListenServer)
				Host = World;
			if (World->GetNetMode() == NM_Client)
				Client = World;
		}
		if (!Host || !Client)
			return false;

		APlayerController* Owner = Client->GetFirstPlayerController();
		auto* LocalHunter = Owner ? Cast<ABotanicusCharacter>(Owner->GetPawn()) : nullptr;
		auto* LocalBar = LocalHunter ? LocalHunter->GetQuickBarComponent() : nullptr;
		ABotanicusCharacter* RemoteHunter = nullptr;
		for (FConstPlayerControllerIterator It = Host->GetPlayerControllerIterator(); It; ++It)
			if (auto* Player = It->Get(); Player && !Player->IsLocalPlayerController())
				RemoteHunter = Cast<ABotanicusCharacter>(Player->GetPawn());
		if (!LocalBar || !RemoteHunter)
			return false;

		const FRotator Aim(10., 0., 0.);
		const double Now = Client->GetTimeSeconds();
		if (Stage == 0)
		{
			if (bAudioOnly)
			{
				auto* HostHunter = Cast<ABotanicusCharacter>(Host->GetFirstPlayerController()->GetPawn());
				if (!HostHunter)
					return false;
				HostHunter->SetActorLocation(FVector(-180., 0., 4200.), false, nullptr, ETeleportType::TeleportPhysics);
				HostHunter->GetCharacterMovement()->SetMovementMode(MOVE_Flying);
				for (UWorld* World : {Host, Client})
				{
					if (!Test.TestNotNull(TEXT("PIE audio device"), World->GetAudioDeviceRaw()))
						return true;
					World->GetAudioDeviceRaw()->SetDeviceMuted(true);
				}
			}
			auto* Bar = RemoteHunter->GetQuickBarComponent();
			int32 Index = INDEX_NONE;
			if (!Test.TestTrue(TEXT("Server grants the canonical hunting item"), Bar->AddItem(ABotanicusHuntingRifle::RifleKey(), 1, Index)))
				return true;
			Bar->SelectSlotAuthoritative(Index);
			auto* RemoteController = CastChecked<APlayerController>(RemoteHunter->GetController());
			RemoteController->SetControlRotation(Aim);
			RemoteHunter->SetActorLocation(FVector(0., 0., 4200.), false, nullptr, ETeleportType::TeleportPhysics);
			RemoteHunter->GetCharacterMovement()->SetMovementMode(MOVE_Flying);
			++Stage;
			return false;
		}

		Owner->SetControlRotation(Aim);
		auto* View = FindSlingshot(*Client, *LocalHunter, TEXT("BotanicusHuntingFirstPerson"));
		auto* Seen = FindSlingshot(*Host, *RemoteHunter, TEXT("BotanicusObservedHeldItem"));
		if (bAudioOnly)
			return View && Seen && CheckAudio(*Host, *Client, *Owner, Now);
		if (Stage == 1)
		{
			if (!View || !Seen || LocalBar->GetSelectedSlot().ItemKey != ABotanicusHuntingRifle::RifleKey())
				return false;
			Rest = PullX(*View);
			ObservedRest = PullX(*Seen);
			SendMouse(*Owner, IE_Pressed);
			++Stage;
			At = Now;
			return false;
		}

		if (!View || !Seen)
			return false;

		if (Stage == 2 && Now - At >= 1.8)
		{
			Test.TestTrue(TEXT("Owner sees a charged band"), PullX(*View) < Rest - 12.);
			Test.TestTrue(TEXT("Host sees the remote player's charged band"), PullX(*Seen) < Rest - 10.);
			Test.TestTrue(TEXT("Trajectory is local"), HasTrajectory(*View) && !HasTrajectory(*Seen));
			Test.TestTrue(TEXT("Holding at maximum doesn't spawn a projectile"), !HasStone(*Host) && !HasStone(*Client));
			Owner->FlushPressedKeys();
			++Stage;
			At = Now;
		}
		else if (Stage == 3 && Now - At >= .55)
		{
			Test.TestEqual(TEXT("Cancellation restores the owner band"), PullX(*View), Rest, .5);
			Test.TestEqual(TEXT("Cancellation restores the observed band"), PullX(*Seen), ObservedRest, .5);
			Test.TestFalse(TEXT("Cancellation hides the trajectory"), HasTrajectory(*View));
			Test.TestTrue(TEXT("Cancellation creates no projectile"), !HasStone(*Host));
			SendMouse(*Owner, IE_Pressed);
			++Stage;
			At = Now;
		}
		else if (Stage == 4 && Now - At >= .85)
		{
			SendMouse(*Owner, IE_Released);
			++Stage;
			At = Now;
		}
		else if (Stage == 5 && HasStone(*Host) && HasStone(*Client))
		{
			Test.TestEqual(TEXT("Exactly one authoritative stone"), CountStones(*Host), 1);
			Test.TestFalse(TEXT("Release hides prediction"), HasTrajectory(*View));
			return true;
		}
		else if (Stage == 5 && Now - At >= 1.3)
		{
			Test.AddError(TEXT("The released stone was not visible in both worlds"));
			return true;
		}
		return false;
	}

private:
	bool CheckAudio(UWorld& Host, UWorld& Client, APlayerController& Owner, double Now)
	{
		HeardByHost.Observe(Host);
		HeardByOwner.Observe(Client);
		if (Stage == 1)
		{
			if (At == 0.)
				At = Now;
			if (Now - At < .7)
				return false;
			SendMouse(Owner, IE_Pressed);
			++Stage;
			At = Now;
		}
		else if (Stage == 2 && Now - At >= .35)
		{
			Test.TestEqual(TEXT("One stretch starts for the owner"), HeardByOwner.Stretch.Num(), 1);
			Test.TestEqual(TEXT("One stretch starts for the observer"), HeardByHost.Stretch.Num(), 1);
			Test.TestEqual(TEXT("Early release interrupts the owner's active stretch"), HeardByOwner.ActiveStretch, 1);
			Test.TestEqual(TEXT("Early release interrupts the observed active stretch"), HeardByHost.ActiveStretch, 1);
			SendMouse(Owner, IE_Released);
			++Stage;
			At = Now;
		}
		else if (Stage == 3 && Now - At >= .55)
		{
			Test.TestTrue(TEXT("Early release fades the stretch and plays one snap per listener"),
				HeardByOwner.ActiveStretch == 0 && HeardByHost.ActiveStretch == 0 &&
				HeardByOwner.Release.Num() == 1 && HeardByHost.Release.Num() == 1);
			SendMouse(Owner, IE_Pressed);
			++Stage;
			At = Now;
		}
		else if (Stage == 4 && Now - At >= 2.25)
		{
			Test.TestTrue(TEXT("Holding maximum charge neither loops the stretch nor plays a snap"),
				HeardByOwner.Stretch.Num() == 2 && HeardByHost.Stretch.Num() == 2 &&
				HeardByOwner.ActiveStretch == 0 && HeardByHost.ActiveStretch == 0 &&
				HeardByOwner.Release.Num() == 1 && HeardByHost.Release.Num() == 1);
			SendMouse(Owner, IE_Released);
			++Stage;
			At = Now;
		}
		else if (Stage == 5 && Now - At >= .6)
		{
			Test.TestTrue(TEXT("Full release plays one more snap per listener"),
				HeardByOwner.Release.Num() == 2 && HeardByHost.Release.Num() == 2);
			SendMouse(Owner, IE_Pressed);
			++Stage;
			At = Now;
		}
		else if (Stage == 6 && Now - At >= .45)
		{
			Test.TestTrue(TEXT("Third stretch was playing when cancelled"),
				HeardByOwner.ActiveStretch == 1 && HeardByHost.ActiveStretch == 1);
			Owner.FlushPressedKeys();
			++Stage;
			At = Now;
		}
		else if (Stage == 7 && Now - At >= .25)
		{
			Test.TestTrue(TEXT("Cancellation fades out without a snap or duplicated voices"),
				HeardByOwner.Stretch.Num() == 3 && HeardByHost.Stretch.Num() == 3 &&
				HeardByOwner.ActiveStretch == 0 && HeardByHost.ActiveStretch == 0 &&
				HeardByOwner.Release.Num() == 2 && HeardByHost.Release.Num() == 2);
			return true;
		}
		return false;
	}

	static ABotanicusSlingshot* FindSlingshot(UWorld& World, const ABotanicusCharacter& Hunter, FName Tag)
	{
		for (TActorIterator<ABotanicusSlingshot> Item(&World); Item; ++Item)
			if (Item->GetOwner() == &Hunter && Item->ActorHasTag(Tag) && !Item->IsHidden())
				return *Item;
		return nullptr;
	}

	static double PullX(ABotanicusSlingshot& Tool)
	{
		const auto* Point = FindObjectFast<USceneComponent>(&Tool, TEXT("BandPullPoint"));
		return Point ? Point->GetRelativeLocation().X : 0.;
	}

	static bool HasTrajectory(ABotanicusSlingshot& Tool)
	{
		const auto* Dots = FindObjectFast<USceneComponent>(&Tool, TEXT("TrajectoryDots"));
		return Dots && Dots->IsVisible();
	}

	static int32 CountStones(UWorld& World)
	{
		int32 Number = 0;
		for (TActorIterator<ABotanicusSlingshotStone> Stone(&World); Stone; ++Stone)
			Number += Stone->IsHidden() ? 0 : 1;
		return Number;
	}

	static bool HasStone(UWorld& World) { return CountStones(World) > 0; }

	static void SendMouse(APlayerController& Controller, EInputEvent Event)
	{
		FInputKeyEventArgs Args;
		Args.Key = EKeys::LeftMouseButton;
		Args.Event = Event;
		Args.AmountDepressed = Event == IE_Pressed ? 1.f : 0.f;
		Controller.InputKey(Args);
	}

	FAutomationTestBase& Test;
	bool bAudioOnly = false;
	FHuntingAudioVoices HeardByHost;
	FHuntingAudioVoices HeardByOwner;
	const double Deadline = FPlatformTime::Seconds() + 60.;
	int32 Stage = 0;
	double At = 0.;
	double Rest = 0.;
	double ObservedRest = 0.;
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBotanicusHuntingNetworkTest, "Botanicus.Hunting.NetworkPIE",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBotanicusHuntingNetworkTest::RunTest(const FString& Parameters)
{

	ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/Botanicus/Maps/Lvl_BuildingTest")));
	ADD_LATENT_AUTOMATION_COMMAND(FStartHuntingNetwork());
	ADD_LATENT_AUTOMATION_COMMAND(FCheckHuntingNetwork(*this));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBotanicusHuntingAudioNetworkTest, "Botanicus.HuntingAudio.ChargeReleaseAndCancellation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBotanicusHuntingAudioNetworkTest::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/Botanicus/Maps/Lvl_BuildingTest")));
	ADD_LATENT_AUTOMATION_COMMAND(FStartHuntingNetwork(true));
	ADD_LATENT_AUTOMATION_COMMAND(FCheckHuntingNetwork(*this, true));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBotanicusHuntingAudioImpactTest, "Botanicus.HuntingAudio.PigeonImpacts",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBotanicusHuntingAudioImpactTest::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(FCheckHuntingFlight(*this, true));
	return true;
}


namespace
{
class FCheckPigeonAudioNetwork : public IAutomationLatentCommand
{
public:
	explicit FCheckPigeonAudioNetwork(FAutomationTestBase& InTest, bool bInVisualOnly = false)
		: Test(InTest), bVisualOnly(bInVisualOnly) {}

	virtual bool Update() override
	{
		if (FPlatformTime::Seconds() > Deadline)
		{
			Test.AddError(FString::Printf(TEXT("Pigeon audio PIE timed out in stage %d"), Stage));
			return true;
		}

		UWorld* Host = nullptr;
		UWorld* Client = nullptr;
		for (const FWorldContext& Context : GEngine->GetWorldContexts())
		{
			UWorld* World = Context.World();
			if (Context.WorldType != EWorldType::PIE || !World)
				continue;
			if (World->GetNetMode() == NM_ListenServer)
				Host = World;
			if (World->GetNetMode() == NM_Client)
				Client = World;
		}
		if (!Host || !Client || !Client->GetFirstPlayerController() || !Client->GetFirstPlayerController()->GetPawn())
			return false;

		const double Now = Host->GetTimeSeconds();
		if (Stage == 0)
			return !SetUp(*Host, *Client, Now);

		if (bVisualOnly)
			return CheckPresentation(*Host, *Client, Now);

		HostAudio.Observe(*Host);
		ClientAudio.Observe(*Client);
		switch (Stage)
		{
		case 1:
			if (Now - StartedAt >= .75)
			{
				Test.TestTrue(TEXT("A server-authorized wild impact starts the sound sequence"),
					Bird.IsValid() && Bird->TryStartHuntingFall(FVector::ZeroVector));
				StartedAt = Now;
				Stage = 2;
			}
			break;
		case 2:
			if (Now - StartedAt >= .22)
			{
				Test.TestTrue(TEXT("The host hears the cartoon and one cry together"),
					HostAudio.ActiveImpact == 1 && HostAudio.ActiveCry == 1 && HostAudio.Cries.Num() == 1);
				Test.TestTrue(TEXT("The client hears the cartoon and one cry together"),
					ClientAudio.ActiveImpact == 1 && ClientAudio.ActiveCry == 1 && ClientAudio.Cries.Num() == 1);
				Test.TestTrue(TEXT("The server selects the same cry for both listeners"),
					!HostAudio.LastCry.IsNone() && HostAudio.LastCry == ClientAudio.LastCry);
				Test.TestTrue(TEXT("Both listeners have one attached falling sound"),
					HostAudio.Falling.Num() == 1 && ClientAudio.Falling.Num() == 1 &&
					HostAudio.bFallingAttached && ClientAudio.bFallingAttached);
				Test.TestEqual(TEXT("No ground sound during flight"), HostAudio.Ground.Num() + ClientAudio.Ground.Num(), 0);
				ImpactCry = HostAudio.LastCry;
				Stage = 3;
			}
			break;
		case 3:
			if (Now - StartedAt >= .98)
			{
				Test.TestTrue(TEXT("The playing fall sound moves with the pigeon for both listeners"),
					HostAudio.bFallingMoved && ClientAudio.bFallingMoved);
				Test.TestTrue(TEXT("Contact plays once at the floor on host and client"),
					HostAudio.Ground.Num() == 1 && ClientAudio.Ground.Num() == 1 &&
					FMath::IsNearlyEqual(HostAudio.GroundLocation.Z, FloorTop, 2.) &&
					FMath::IsNearlyEqual(ClientAudio.GroundLocation.Z, FloorTop, 2.));
				Test.TestTrue(TEXT("Landing draws one new shared cry at the ground contact"),
					HostAudio.Cries.Num() == 2 && ClientAudio.Cries.Num() == 2 &&
					HostAudio.LastCry == ClientAudio.LastCry && HostAudio.LastCry != ImpactCry &&
					FVector::Dist(HostAudio.LastCryLocation, HostAudio.GroundLocation) < 2. &&
					FVector::Dist(ClientAudio.LastCryLocation, ClientAudio.GroundLocation) < 2.);
				Stage = 4;
			}
			break;
		case 4:
			if (Now - StartedAt >= 1.2)
			{
				Test.TestTrue(TEXT("The three-second fall clip stops early at landing"),
					HostAudio.ActiveFalling == 0 && ClientAudio.ActiveFalling == 0 && Bird.IsValid() &&
					Bird->GetPigeonState() == EBotanicusPigeonState::Landed);
				Test.TestTrue(TEXT("The puff is silent during the three-second wait"),
					HostAudio.Transform.IsEmpty() && ClientAudio.Transform.IsEmpty());
				Stage = 5;
			}
			break;
		case 5:
			if (Now - StartedAt >= 4.3)
			{
				Test.TestFalse(TEXT("The transformed pigeon was removed"), Bird.IsValid());
				Test.TestTrue(TEXT("Transformation leaves no attached sound or duplicate event"),
					HostAudio.ActiveFalling == 0 && ClientAudio.ActiveFalling == 0 &&
					HostAudio.Ground.Num() == 1 && ClientAudio.Ground.Num() == 1 &&
					HostAudio.Impact.Num() == 1 && ClientAudio.Impact.Num() == 1 &&
					HostAudio.Cries.Num() == 2 && ClientAudio.Cries.Num() == 2);
				Test.TestTrue(TEXT("One puff accompanies the smoke three seconds after contact for both listeners"),
					HostAudio.Transform.Num() == 1 && ClientAudio.Transform.Num() == 1 &&
					FMath::IsNearlyEqual(HostAudio.FirstTransformAt - HostAudio.FirstGroundAt, 3., .15) &&
					FMath::IsNearlyEqual(ClientAudio.FirstTransformAt - ClientAudio.FirstGroundAt, 3., .15));
				FBotanicusSavedHuntedPigeon Saved;
				Saved.State = EBotanicusPigeonState::Landed;
				Saved.SecondsRemaining = 12.f;
				Saved.GroundPoint = FVector(850., 0., FloorTop);
				if (auto* Restored = Host->SpawnActor<ABotanicusPigeon>(PigeonClass, Saved.GroundPoint + FVector(0, 0, 16),
					FRotator::ZeroRotator))
					Restored->RestoreHuntingState(Saved);
				Stage = 6;
			}
			break;
		case 6:
			if (Now - StartedAt >= 4.65)
			{
				Test.TestTrue(TEXT("Restoring a landed pigeon does not replay its cry or landing"),
					HostAudio.Ground.Num() == 1 && ClientAudio.Ground.Num() == 1 &&
					HostAudio.Cries.Num() == 2 && ClientAudio.Cries.Num() == 2);
				return true;
			}
			break;
		}
		return false;
	}

private:
	struct FPresentationSample
	{
		bool bDisplayed = false;
		bool bFlashed = false;
		bool bDenseFeathers = false;
		bool bNoDuplicate = true;
		double FirstHeight = 0.;
		double Rise = 0.;

		void Observe(UWorld& World)
		{
			int32 ScoreCount = 0;
			for (TActorIterator<ABotanicusPigeonHitFeedback> It(&World); It; ++It)
			{
				++ScoreCount;
				const auto* Widget = It->FindComponentByClass<UWidgetComponent>();
				if (Widget && Widget->GetSlateWidget().IsValid())
				{
					const double Height = Widget->GetComponentLocation().Z;
					if (!bDisplayed)
						FirstHeight = Height;
					bDisplayed = true;
					Rise = FMath::Max(Rise, Height - FirstHeight);
				}
			}
			bNoDuplicate &= ScoreCount <= 1;
			bFlashed |= HasOverlay(World);
			if (!bDenseFeathers)
			{
				const FNiagaraVariable Count(FNiagaraTypeDefinition::GetIntDef(), TEXT("User.BurstCount"));
				for (TObjectIterator<UNiagaraComponent> Effect; Effect; ++Effect)
				{
					if (Effect->GetWorld() == &World && Effect->IsActive() && Effect->GetAsset() &&
						Effect->GetAsset()->GetFName() == TEXT("NS_Hunting_PigeonFeathers") &&
						Effect->GetOverrideParameters().GetParameterValue<int32>(Count) == 104)
					{
						bDenseFeathers = true;
						break;
					}
				}
			}
		}

		static bool HasOverlay(UWorld& World)
		{
			for (TActorIterator<ABotanicusPigeon> BirdIt(&World); BirdIt; ++BirdIt)
			{
				TInlineComponentArray<UStaticMeshComponent*> Meshes(*BirdIt);
				for (const auto* Mesh : Meshes)
					if (Mesh && Mesh->GetOverlayMaterial())
						return true;
			}
			return false;
		}
	};

	bool CheckPresentation(UWorld& Host, UWorld& Client, double Now)
	{
		if (Stage == 1)
		{
			if (Now - StartedAt < .75)
				return false;
			if (!Test.TestTrue(TEXT("A confirmed hit starts the feedback"), Bird.IsValid() && Bird->TryStartHuntingFall(FVector::ZeroVector)))
				return true;
			Test.TestFalse(TEXT("A second shot cannot replay the same hit"), Bird->TryStartHuntingFall(FVector::ZeroVector));
			StartedAt = Now;
			Stage = 2;
			return false;
		}

		HostPresentation.Observe(Host);
		ClientPresentation.Observe(Client);
		if (Now - StartedAt < 1.04)
			return false;

		Test.TestTrue(TEXT("A single score rises above the impact on host and client"),
			HostPresentation.bDisplayed && ClientPresentation.bDisplayed && HostPresentation.bNoDuplicate &&
			ClientPresentation.bNoDuplicate && HostPresentation.Rise > 25. && ClientPresentation.Rise > 25.);
		Test.TestTrue(TEXT("The red overlay is applied and cleared on host and client"),
			HostPresentation.bFlashed && ClientPresentation.bFlashed &&
			!FPresentationSample::HasOverlay(Host) && !FPresentationSample::HasOverlay(Client));
		Test.TestTrue(TEXT("Both worlds play the wider burst of 104 feathers"),
			HostPresentation.bDenseFeathers && ClientPresentation.bDenseFeathers);
		Test.TestFalse(TEXT("The host score expired"), static_cast<bool>(TActorIterator<ABotanicusPigeonHitFeedback>(&Host)));
		Test.TestFalse(TEXT("The client score expired"), static_cast<bool>(TActorIterator<ABotanicusPigeonHitFeedback>(&Client)));
		return true;
	}

	bool SetUp(UWorld& Host, UWorld& Client, double Now)
	{
		for (UWorld* World : {&Host, &Client})
		{
			if (bVisualOnly)
				continue;
			if (!Test.TestNotNull(TEXT("PIE audio device"), World->GetAudioDeviceRaw()))
				return false;
			World->GetAudioDeviceRaw()->SetDeviceMuted(true);
		}
		int32 Listeners = 0;
		for (FConstPlayerControllerIterator It = Host.GetPlayerControllerIterator(); It; ++It)
		{
			auto* Controller = It->Get();
			if (auto* Pawn = Controller ? Cast<ABotanicusCharacter>(Controller->GetPawn()) : nullptr)
			{
				Pawn->SetActorLocation(FVector(0, 130. * Listeners, 7910), false, nullptr, ETeleportType::TeleportPhysics);
				Pawn->GetCharacterMovement()->SetMovementMode(MOVE_Flying);
				++Listeners;
			}
		}
		if (!Test.TestEqual(TEXT("Two network listeners"), Listeners, 2))
			return false;

		if (!bVisualOnly)
		{
			int32 Counts[3]{};
			int32 Previous = INDEX_NONE;
			bool bNoRepeat = true;
			for (int32 Sample = 0; Sample < 900; ++Sample)
			{
				const int32 Pick = ABotanicusPigeon::SelectCourierHitCry(Host);
				if (!Test.TestTrue(TEXT("The server picks a configured variant"), Pick >= 0 && Pick < 3))
					return false;
				bNoRepeat &= Previous != Pick;
				Previous = Pick;
				++Counts[Pick];
			}
			Test.TestTrue(TEXT("Three variants have balanced draws and no immediate repetition"),
				bNoRepeat && Counts[0] > 220 && Counts[0] < 380 && Counts[1] > 220 && Counts[1] < 380 &&
				Counts[2] > 220 && Counts[2] < 380);
		}

		auto* Floor = Host.SpawnActor<AActor>();
		auto* Box = NewObject<UBoxComponent>(Floor);
		Floor->SetRootComponent(Box);
		Box->SetBoxExtent(FVector(470., 420., 20.));
		Box->SetCollisionProfileName(TEXT("BlockAll"));
		Box->RegisterComponent();
		Floor->SetActorLocation(FVector(850., 0., FloorTop - 20.));

		PigeonClass = LoadClass<ABotanicusPigeon>(nullptr,
			TEXT("/Game/Botanicus/Carnivores/Hunting/BP_Pigeon_Blockout.BP_Pigeon_Blockout_C"));
		if (!Test.TestNotNull(TEXT("The audio-configured pigeon Blueprint"), PigeonClass))
			return false;

		const FVector SpawnAt(800., 0., 7980.);
		auto* Pigeon = Host.SpawnActor<ABotanicusPigeon>(PigeonClass, SpawnAt, FRotator::ZeroRotator);
		auto* Flock = Host.SpawnActor<ABotanicusPigeonManager>(FVector(800., 0., FloorTop), FRotator::ZeroRotator);
		FBotanicusPigeonRoute Route;
		Route.Radius = 1000.f;
		Route.Center = SpawnAt - FVector(1000., 0., 0.);
		Pigeon->SetFlight(*Flock, Route);
		Bird = Pigeon;
		StartedAt = Now;
		Stage = 1;
		return true;
	}

	FAutomationTestBase& Test;
	bool bVisualOnly = false;
	FPresentationSample HostPresentation;
	FPresentationSample ClientPresentation;
	FHuntingAudioVoices HostAudio;
	FHuntingAudioVoices ClientAudio;
	FName ImpactCry;
	TWeakObjectPtr<ABotanicusPigeon> Bird;
	UClass* PigeonClass = nullptr;
	const double Deadline = FPlatformTime::Seconds() + 55.;
	static constexpr double FloorTop = 7600.;
	double StartedAt = 0.;
	int32 Stage = 0;
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBotanicusPigeonAudioNetworkTest, "Botanicus.PigeonAudio.NetworkLifecycle",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBotanicusPigeonAudioNetworkTest::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/Botanicus/Maps/Lvl_BuildingTest")));
	ADD_LATENT_AUTOMATION_COMMAND(FStartHuntingNetwork(true));
	ADD_LATENT_AUTOMATION_COMMAND(FCheckPigeonAudioNetwork(*this));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBotanicusPigeonAudioCourierTest, "Botanicus.PigeonAudio.CourierLayers",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBotanicusPigeonAudioCourierTest::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(FCheckHuntingFlight(*this, true, true));
	return true;
}


IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBotanicusPigeonImpactVisualTest, "Botanicus.PigeonImpact.Visuals",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBotanicusPigeonImpactVisualTest::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/Botanicus/Maps/Lvl_BuildingTest")));
	ADD_LATENT_AUTOMATION_COMMAND(FStartHuntingNetwork());
	ADD_LATENT_AUTOMATION_COMMAND(FCheckPigeonAudioNetwork(*this, true));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	return true;
}


IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBotanicusPigeonExteriorRoutesTest, "Botanicus.PigeonRoutes.ExteriorBand",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBotanicusPigeonExteriorRoutesTest::RunTest(const FString& Parameters)
{
	const FTransform Frame(FRotator(0., -90., 0.), FVector(-8260., -8135., 170.));
	const FVector2D HalfExtent(1550., 1775.);
	for (int32 Side = 0; Side < 4; ++Side)
	{
		for (const bool bCrossing : {false, true})
		{
			for (int32 RouteIndex = 0; RouteIndex < 16; ++RouteIndex)
			{
				FBotanicusPigeonRoute Route;
				Route.bCrossing = bCrossing;
				Route.Center.Z = 1410.;
				Route.Speed = 340.f;
				Route.Phase = RouteIndex * .51f;
				if (!TestTrue(TEXT("A route fits on each side"), Route.PlaceOutsideShop(Frame, HalfExtent, 2000.f, Side)))
					return false;
				for (double Time = -45.; Time <= 45.; Time += .075)
				{
					const FVector P = Frame.InverseTransformPositionNoScale(Route.PointAt(Time));
					const FVector2D Outside(FMath::Max(0., FMath::Abs(P.X) - HalfExtent.X),
						FMath::Max(0., FMath::Abs(P.Y) - HalfExtent.Y));
					const double Distance = Outside.Size();
					if (Distance < 399. || Distance > 2001.)
					{
						AddError(FString::Printf(TEXT("Route left the exterior band on side %d at %.1f cm"), Side, Distance));
						return false;
					}
				}
			}
		}
	}
	return true;
}

namespace
{
class FCheckShopRoofRecovery : public IAutomationLatentCommand
{
public:
	explicit FCheckShopRoofRecovery(FAutomationTestBase& InTest) : Test(InTest) {}

	virtual bool Update() override
	{
		UWorld* Host = nullptr;
		UWorld* Client = nullptr;
		for (const FWorldContext& Context : GEngine->GetWorldContexts())
		{
			UWorld* World = Context.World();
			if (Context.WorldType != EWorldType::PIE || !World)
				continue;
			if (World->GetNetMode() == NM_ListenServer)
				Host = World;
			if (World->GetNetMode() == NM_Client)
				Client = World;
		}

		if (FPlatformTime::Seconds() > Deadline)
		{
			Test.AddError(TEXT("Roof recovery PIE did not finish in time"));
			return true;
		}
		if (!Host || !Client || !Client->GetFirstPlayerController() || !Client->GetFirstPlayerController()->GetPawn())
			return false;

		if (!Manager.IsValid())
		{
			TActorIterator<ABotanicusPigeonManager> It(Host);
			if (!Test.TestTrue(TEXT("The shop level contains a pigeon manager"), static_cast<bool>(It)))
				return true;
			Manager = *It;
			if (!Test.TestTrue(TEXT("The placed Blueprint owns an authored shop footprint"),
				Manager->IsInShopFootprint(Manager->GetShopFlightFrame().GetLocation())))
				return true;

			FHitResult Roof;
			const FCollisionObjectQueryParams Objects(ECC_TO_BITFIELD(ECC_WorldStatic) | ECC_TO_BITFIELD(ECC_WorldDynamic));
			if (!Test.TestTrue(TEXT("The actual preparation roof blocks a trace above the shop"),
				Host->LineTraceSingleByObjectType(Roof, FVector(-8097., -8574., 1400.), FVector(-8097., -8574., 800.), Objects)))
				return true;
			RoofPoint = Roof.ImpactPoint;
			if (!Test.TestTrue(TEXT("The roof is inside the configured footprint"), Manager->IsInShopFootprint(RoofPoint)))
				return true;

			for (UWorld* World : {Host, Client})
			{
				for (TActorIterator<ABotanicusMeatBlockout> Meat(World); Meat; ++Meat)
					OriginalLoot.Add(Meat->GetUniqueID());
			}

			const FVector Start = RoofPoint + FVector::UpVector * 220.;
			Bird = Host->SpawnActor<ABotanicusPigeon>(Start, FRotator::ZeroRotator);
			FBotanicusPigeonRoute Route;
			Route.Radius = 1000.f;
			Route.Center = Start - FVector(1000., 0., 0.);
			Bird->SetFlight(*Manager, Route);
			if (!Test.TestTrue(TEXT("The roof fixture starts the normal fall"), Bird->TryStartHuntingFall(FVector::ZeroVector)))
				return true;
			StartedAt = Host->GetTimeSeconds();
			return false;
		}

		if (Bird.IsValid() && Bird->GetPigeonState() == EBotanicusPigeonState::Landed)
		{
			const FVector LandedAt = Bird->GetActorLocation();
			bLandedOnRoof |= LandedAt.Z > RoofPoint.Z - 75. && Manager->IsInShopFootprint(LandedAt);
		}
		if (Host->GetTimeSeconds() - StartedAt < 5.)
			return false;

		Test.TestTrue(TEXT("The fixture really landed on the roof"), bLandedOnRoof);
		const auto* HostLoot = FindLoot(*Host);
		const auto* ClientLoot = FindLoot(*Client);
		if (!Test.TestNotNull(TEXT("The roasted pigeon is present on the server"), HostLoot) ||
			!Test.TestNotNull(TEXT("The recovered pickup replicates to the client"), ClientLoot))
			return true;
		const FVector Ground = HostLoot->GetActorLocation();
		Test.TestTrue(TEXT("The pickup is on the accessible lower level outside the shop"),
			Ground.Z < RoofPoint.Z - 200. && !Manager->IsInShopFootprint(Ground));
		Test.TestTrue(TEXT("The client sees the same accessible pickup location"),
			Ground.Equals(ClientLoot->GetActorLocation(), 5.));
		return true;
	}

private:
	const ABotanicusMeatBlockout* FindLoot(UWorld& World) const
	{
		for (TActorIterator<ABotanicusMeatBlockout> It(&World); It; ++It)
		{
			if (!OriginalLoot.Contains(It->GetUniqueID()) && It->GetItemKey() == BotanicusCarnivorePrototype::MeatKey() &&
				FVector::DistSquared2D(It->GetActorLocation(), RoofPoint) < FMath::Square(3500.))
				return *It;
		}
		return nullptr;
	}

	FAutomationTestBase& Test;
	TWeakObjectPtr<ABotanicusPigeonManager> Manager;
	TWeakObjectPtr<ABotanicusPigeon> Bird;
	TSet<uint32> OriginalLoot;
	FVector RoofPoint = FVector::ZeroVector;
	const double Deadline = FPlatformTime::Seconds() + 55.;
	double StartedAt = 0.;
	bool bLandedOnRoof = false;
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBotanicusPigeonRoofRecoveryTest, "Botanicus.PigeonRoutes.ActualShopRoof",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBotanicusPigeonRoofRecoveryTest::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/Botanicus/Maps/Lvl_BuildingTest")));
	ADD_LATENT_AUTOMATION_COMMAND(FStartHuntingNetwork());
	ADD_LATENT_AUTOMATION_COMMAND(FCheckShopRoofRecovery(*this));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	return true;
}

namespace
{
class FCheckPersistentFlock : public IAutomationLatentCommand
{
public:
	explicit FCheckPersistentFlock(FAutomationTestBase& InTest) : Test(InTest) {}

	virtual bool Update() override
	{
		if (FPlatformTime::Seconds() > Deadline)
		{
			Test.AddError(TEXT("The flock did not complete its landing, takeoff and respawn cycle"));
			return true;
		}

		UWorld* Host = nullptr;
		UWorld* Client = nullptr;
		for (const FWorldContext& Context : GEngine->GetWorldContexts())
		{
			if (Context.WorldType != EWorldType::PIE || !Context.World())
				continue;
			if (Context.World()->GetNetMode() == NM_ListenServer)
				Host = Context.World();
			if (Context.World()->GetNetMode() == NM_Client)
				Client = Context.World();
		}
		if (!Host || !Client || !Client->GetFirstPlayerController() || !Client->GetFirstPlayerController()->GetPawn())
			return false;

		const double Now = Host->GetTimeSeconds();
		if (UnlockedAt < 0.)
		{
			auto* Shop = Host->GetGameState<ABotanicusGameState>();
			if (!Shop)
				return false;
			Shop->SetMainShopLevelForDevelopment(99);
			Host->GetWorldSettings()->SetTimeDilation(4.f);
			UnlockedAt = Now;
			return false;
		}

		const auto Live = FindLivePigeons(*Host);
		if (Originals.IsEmpty())
		{
			if (Now - UnlockedAt < 2.)
				return false;
			if (!Test.TestTrue(TEXT("The shop supports 9 to 18 simultaneous pigeons"), Live.Num() >= 9 && Live.Num() <= 18))
				return true;
			Originals.Append(Live);
			Survivors = Originals;
			FlockReadyAt = Now;
			return false;
		}

		for (const auto& Bird : Survivors)
		{
			if (!Bird.IsValid() || !Bird->IsHuntingTarget())
			{
				Test.AddError(TEXT("An unhit resident disappeared or stopped being a hunting target"));
				return true;
			}
		}

		if (!bCompletedStopover && !CheckStopover(*Host, *Client, Live, Now))
			return true;

		if (FirstKilledAt < 0. && bCompletedStopover && Now - FlockReadyAt >= 24.)
		{
			const auto* Grounded = Live.FindByPredicate([](const TWeakObjectPtr<ABotanicusPigeon>& Bird)
			{
				return Bird->GetPigeonState() == EBotanicusPigeonState::Grounded;
			});
			if (Grounded)
			{
				FirstKilledAt = Now;
				auto* Bird = Grounded->Get();
				const FVector Start = Bird->GetActorLocation() + FVector::UpVector * 140.;
				auto* Stone = Host->SpawnActor<ABotanicusSlingshotStone>(Start, FRotator::ZeroRotator);
				FHitResult Hit;
				const bool bHittable = Stone && Stone->Sweep(*Host, Start, Bird->GetActorLocation(), nullptr, Hit) && Hit.GetActor() == Bird;
				if (Stone)
					Stone->Destroy();
				return !Test.TestTrue(TEXT("A real stone sweep can hit a resting pigeon"), bHittable) || !KillOne(*Bird);
			}
		}
		if (FirstKilledAt >= 0. && SecondKilledAt < 0. && Now - FirstKilledAt >= 4.)
		{
			SecondKilledAt = Now;
			return !KillOne(**Survivors.CreateConstIterator());
		}

		int32 Replacements = 0;
		for (const auto& Bird : Live)
			Replacements += Originals.Contains(Bird) ? 0 : 1;
		const int32 Ready = (FirstKilledAt >= 0. && Now - FirstKilledAt >= 30. ? 1 : 0) +
			(SecondKilledAt >= 0. && Now - SecondKilledAt >= 30. ? 1 : 0);
		const int32 ExpectedByNow = (FirstKilledAt >= 0. && Now - FirstKilledAt >= 31.5 ? 1 : 0) +
			(SecondKilledAt >= 0. && Now - SecondKilledAt >= 31.5 ? 1 : 0);
		if (Replacements > Ready || Replacements < ExpectedByNow)
		{
			Test.AddError(FString::Printf(TEXT("Expected %d to %d replacements after their respective cooldowns, found %d"),
				ExpectedByNow, Ready, Replacements));
			return true;
		}

		if (SecondKilledAt < 0. || Now - SecondKilledAt < 31.5)
			return false;
		return FindLivePigeons(*Client).Num() == Originals.Num();
	}

private:
	static TArray<TWeakObjectPtr<ABotanicusPigeon>> FindLivePigeons(UWorld& World)
	{
		TArray<TWeakObjectPtr<ABotanicusPigeon>> Live;
		for (TActorIterator<ABotanicusPigeon> It(&World); It; ++It)
		{
			if (It->IsHuntingTarget())
				Live.Add(*It);
		}
		return Live;
	}

	bool CheckStopover(UWorld& Host, UWorld& Client, const TArray<TWeakObjectPtr<ABotanicusPigeon>>& Live, double Now)
	{
		if (!RestingBird.IsValid())
		{
			const auto* Candidate = Live.FindByPredicate([](const TWeakObjectPtr<ABotanicusPigeon>& Bird)
			{
				return Bird->GetPigeonState() == EBotanicusPigeonState::Grounded;
			});
			if (!Candidate)
				return true;
			RestingBird = *Candidate;
			RestPosition = RestingBird->GetActorLocation();
			RestStartedAt = Now;

			const FCollisionObjectQueryParams Surfaces(ECC_TO_BITFIELD(ECC_WorldStatic) | ECC_TO_BITFIELD(ECC_WorldDynamic));
			FHitResult Floor;
			TActorIterator<ABotanicusPigeonManager> Manager(&Host);
			return Test.TestTrue(TEXT("The pigeon rests just above solid ground outside the shop"),
				Manager && !Manager->IsInShopFootprint(RestPosition) &&
				Host.LineTraceSingleByObjectType(Floor, RestPosition, RestPosition - FVector::UpVector * 55., Surfaces) &&
				Floor.ImpactNormal.Z >= .85);
		}

		const auto State = RestingBird->GetPigeonState();
		if (State == EBotanicusPigeonState::Grounded)
		{
			for (TActorIterator<ABotanicusPigeon> It(&Client); It; ++It)
				bClientSawRest |= It->GetPigeonState() == EBotanicusPigeonState::Grounded &&
					RestPosition.Equals(It->GetActorLocation(), 15.);
			return Test.TestTrue(TEXT("The resting pigeon stays in place"), RestPosition.Equals(RestingBird->GetActorLocation(), 2.));
		}
		if (State == EBotanicusPigeonState::TakingOff && !bSawTakeoff)
		{
			bSawTakeoff = true;
			return Test.TestTrue(TEXT("The bird rests for a few seconds and the client sees it"),
				Now - RestStartedAt >= 2.8 && Now - RestStartedAt <= 6.2 && bClientSawRest);
		}
		if (State == EBotanicusPigeonState::Flying && bSawTakeoff)
		{
			bCompletedStopover = true;
			return Test.TestTrue(TEXT("The same pigeon takes off and rejoins the flight path"),
				RestingBird->GetActorLocation().Z > RestPosition.Z + 300.);
		}
		return true;
	}

	bool KillOne(ABotanicusPigeon& Bird)
	{
		Survivors.Remove(TWeakObjectPtr<ABotanicusPigeon>(&Bird));
		return Test.TestTrue(TEXT("The selected resident takes the normal hunting hit"), Bird.TryStartHuntingFall(FVector::ZeroVector));
	}

	FAutomationTestBase& Test;
	TSet<TWeakObjectPtr<ABotanicusPigeon>> Originals;
	TSet<TWeakObjectPtr<ABotanicusPigeon>> Survivors;
	const double Deadline = FPlatformTime::Seconds() + 55.;
	double UnlockedAt = -1.;
	double FlockReadyAt = -1.;
	double FirstKilledAt = -1.;
	double SecondKilledAt = -1.;
	TWeakObjectPtr<ABotanicusPigeon> RestingBird;
	FVector RestPosition = FVector::ZeroVector;
	double RestStartedAt = 0.;
	bool bClientSawRest = false;
	bool bSawTakeoff = false;
	bool bCompletedStopover = false;
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBotanicusPersistentFlockTest, "Botanicus.PigeonRoutes.PersistentFlock",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBotanicusPersistentFlockTest::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/Botanicus/Maps/Lvl_BuildingTest")));
	ADD_LATENT_AUTOMATION_COMMAND(FStartHuntingNetwork());
	ADD_LATENT_AUTOMATION_COMMAND(FCheckPersistentFlock(*this));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	return true;
}


#endif
