// Copyright Epic Games, Inc. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS

#include "Algo/Count.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "BotanicusCharacter.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/StaticMesh.h"
#include "StaticMeshResources.h"
#include "IllegalTrade/BotanicusIllegalPreparationTableActor.h"
#include "QuickBar/BotanicusQuickBarComponent.h"
#include "Components/AudioComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "ProceduralMeshComponent.h"
#include "Materials/MaterialInterface.h"
#include "Sound/SoundBase.h"
#include "IllegalTrade/BotanicusIllegalCustomerCharacter.h"
#include "IllegalTrade/BotanicusIllegalPlanterActor.h"
#include "IllegalTrade/BotanicusIllegalTradeSettings.h"
#include "UI/BotanicusIllegalOrderWidget.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FBotanicusIllegalTradeScheduleTest,
	"Botanicus.IllegalTrade.Schedule.OvernightWindow",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBotanicusIllegalTradeScheduleTest::RunTest(const FString& Parameters)
{
	const UBotanicusIllegalTradeSettings* Settings =
		GetDefault<UBotanicusIllegalTradeSettings>();
	TestTrue(TEXT("The illegal trade starts at 21:00"), Settings->IsIllegalTradeMinute(21.0f * 60.0f));
	TestTrue(TEXT("The overnight window includes 04:59"), Settings->IsIllegalTradeMinute(4.0f * 60.0f + 59.0f));
	TestFalse(TEXT("The illegal trade ends at 05:00"), Settings->IsIllegalTradeMinute(5.0f * 60.0f));
	TestFalse(TEXT("The illegal trade is inactive at 20:00"), Settings->IsIllegalTradeMinute(20.0f * 60.0f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FBotanicusIllegalTradeDefaultsTest,
	"Botanicus.IllegalTrade.Data.DefaultNoctiflore",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBotanicusIllegalTradeDefaultsTest::RunTest(const FString& Parameters)
{
	const UBotanicusIllegalTradeSettings* Settings =
		GetDefault<UBotanicusIllegalTradeSettings>();
	const FBotanicusIllegalPlantDefinition* Plant = Settings->FindPlant(TEXT("Noctiflore"));
	TestNotNull(TEXT("Noctiflore is configured"), Plant);
	if (Plant)
	{
		TestEqual(TEXT("Noctiflore seed key"), Plant->SeedItemKey, FName(TEXT("SeedPacket_Noctiflore")));
		TestEqual(TEXT("Noctiflore product key"), Plant->ProductItemKey, FName(TEXT("IllegalPlantProduct_Noctiflore")));
		TestTrue(TEXT("Growth duration is positive"), Plant->GrowthDurationSeconds > 0.0f);
		TestTrue(TEXT("Noctiflore uses less than the former 0.0025/s water rate"),
			Plant->WaterConsumptionPerSecond > 0.0f &&
			Plant->WaterConsumptionPerSecond < 0.0025f);
		const TSet<FSoftObjectPath> GrowthSkins = {
			Plant->SeedlingMesh.ToSoftObjectPath(), Plant->YoungMesh.ToSoftObjectPath(),
			Plant->LargeMesh.ToSoftObjectPath(), Plant->MatureMesh.ToSoftObjectPath()};
		TestEqual(TEXT("Four distinct growth skins are configured"), GrowthSkins.Num(), 4);
		TestNotNull(TEXT("Seedling skin loads"), Plant->SeedlingMesh.LoadSynchronous());
		TestNotNull(TEXT("Young skin loads"), Plant->YoungMesh.LoadSynchronous());
		TestNotNull(TEXT("Large skin loads"), Plant->LargeMesh.LoadSynchronous());
		TestNotNull(TEXT("Mature skin loads"), Plant->MatureMesh.LoadSynchronous());
		TestTrue(TEXT("Harvest gives at least one product"), Plant->HarvestQuantity > 0);
		TestEqual(TEXT("Noctiflore unit sale value"), Plant->UnitSaleValue, 150);
	}
	const FBotanicusIllegalPlanterLevelDefinition& Level = Settings->GetPlanterLevel(1);
	TestEqual(TEXT("MVP planter has four slots"), Level.SlotCount, 4);
	TestEqual(TEXT("MVP planter requires four soil units"), Level.RequiredSoilUnits, 4);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FBotanicusIllegalTradeAssetsTest,
	"Botanicus.IllegalTrade.Assets.BlueprintsLoad",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBotanicusIllegalTradeAssetsTest::RunTest(const FString& Parameters)
{
	UClass* PlanterClass = LoadClass<ABotanicusIllegalPlanterActor>(nullptr,
		TEXT("/Game/Botanicus/blueprints/BP_Item_IllegalPlanter.BP_Item_IllegalPlanter_C"));
	UClass* OrderWidgetClass = LoadClass<UBotanicusIllegalOrderWidget>(nullptr,
		TEXT("/Game/Botanicus/UI/IllegalTrade/WBP_IllegalCustomerOrder.WBP_IllegalCustomerOrder_C"));
	UClass* CustomerClass = LoadClass<ABotanicusIllegalCustomerCharacter>(nullptr,
		TEXT("/Game/Botanicus/blueprints/BP_IllegalCustomer.BP_IllegalCustomer_C"));
	TestNotNull(TEXT("Editable clandestine planter Blueprint loads"), PlanterClass);
	TestNotNull(TEXT("Customer order widget Blueprint loads"), OrderWidgetClass);
	TestNotNull(TEXT("Editable clandestine customer Blueprint loads"), CustomerClass);
	const ABotanicusIllegalCustomerCharacter* CustomerDefaults =
		GetDefault<ABotanicusIllegalCustomerCharacter>();
	TestEqual(TEXT("Customer can be aimed at with visibility traces"),
		CustomerDefaults->GetCapsuleComponent()->GetCollisionResponseToChannel(
			ECC_Visibility), ECR_Block);
	if (CustomerClass)
	{
		const ABotanicusIllegalCustomerCharacter* BlueprintDefaults =
			CustomerClass->GetDefaultObject<ABotanicusIllegalCustomerCharacter>();
		TestEqual(TEXT("Customer Blueprint keeps visibility targeting"),
			BlueprintDefaults->GetCapsuleComponent()->GetCollisionResponseToChannel(
				ECC_Visibility), ECR_Block);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBotanicusIllegalPreparationTest,
	"Botanicus.IllegalTrade.Preparation.FlowerToPouch",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBotanicusIllegalPreparationTest::RunTest(const FString& Parameters)
{
	auto* Instance = NewObject<UGameInstance>(GEngine);
	Instance->InitializeStandalone();
	UWorld* World = Instance->GetWorld();
	World->InitializeActorsForPlay(FURL());
	ON_SCOPE_EXIT
	{
		World->BeginTearingDown();
		Instance->Shutdown();
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
	};

	const auto* Trade = GetDefault<UBotanicusIllegalTradeSettings>();
	const auto* Plant = Trade->FindPlant(TEXT("Noctiflore"));
	UClass* TableClass = LoadClass<ABotanicusIllegalPreparationTableActor>(nullptr,
		TEXT("/Game/Botanicus/blueprints/BP_IllegalPreparationTable.BP_IllegalPreparationTable_C"));
	if (!TestNotNull(TEXT("The editable preparation Blueprint loads"), TableClass) ||
		!TestTrue(TEXT("Noctiflore is configured"), Plant != nullptr))
	{
		return false;
	}
	FActorSpawnParameters Spawn;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	auto* Table = World->SpawnActor<ABotanicusIllegalPreparationTableActor>(TableClass,
		FVector::ZeroVector, FRotator::ZeroRotator, Spawn);
	UClass* CharacterClass = LoadClass<ABotanicusCharacter>(nullptr,
		TEXT("/Game/Botanicus/Building/BP_BotanicusBuilderCharacter.BP_BotanicusBuilderCharacter_C"));
	if (!TestNotNull(TEXT("Playable character Blueprint loads"), CharacterClass))
	{
		return false;
	}
	auto* Character = World->SpawnActor<ABotanicusCharacter>(CharacterClass,
		FVector(120, 0, 0), FRotator::ZeroRotator, Spawn);
	if (!TestNotNull(TEXT("Table spawns"), Table) || !TestNotNull(TEXT("Player spawns"), Character))
	{
		return false;
	}
	Table->InitializeEquipment(ABotanicusIllegalPreparationTableActor::TableItemKey());
	auto* Bar = Character->GetQuickBarComponent();
	int32 FlowerSlot = INDEX_NONE;
	int32 PouchSlot = INDEX_NONE;
	const FName EmptyPouch = ABotanicusIllegalPreparationTableActor::EmptyPouchItemKey();
	if (!TestTrue(TEXT("Raw flower exists in the catalogue"), Bar->AddItem(Plant->ProductItemKey, 1, FlowerSlot)) ||
		!TestTrue(TEXT("Empty pouch exists in the catalogue"), Bar->AddItem(EmptyPouch, 1, PouchSlot)))
	{
		return false;
	}

	Bar->SelectSlotAuthoritative(FlowerSlot);
	Table->AdvancePreparation(Character, EBotanicusIllegalPreparationStage::Empty);
	TestEqual(TEXT("Place the flower"), Table->GetPreparationState().Stage, EBotanicusIllegalPreparationStage::Flower);
	TestEqual(TEXT("The table takes one flower"), Bar->GetTotalQuantity(Plant->ProductItemKey), 0);
	TestTrue(TEXT("The placed branch begins falling"), Table->IsFlowerFalling());
	Table->AdvancePreparation(Character, EBotanicusIllegalPreparationStage::Flower);
	TestEqual(TEXT("Cutting waits until the branch lands"), Table->GetPreparationState().Stage, EBotanicusIllegalPreparationStage::Flower);
	Table->Tick(1.0f);
	TestFalse(TEXT("The branch has landed"), Table->IsFlowerFalling());
	Table->Interact_Implementation(Character);
	TestEqual(TEXT("Generic interaction does not cut the flower"), Table->GetPreparationState().Stage, EBotanicusIllegalPreparationStage::Flower);
	const auto* Workpiece = FindObjectFast<UStaticMeshComponent>(Table, TEXT("Workpiece"));
	const UStaticMesh* PreparationMesh = Workpiece ? Workpiece->GetStaticMesh() : nullptr;
	const FStaticMeshRenderData* RenderData = PreparationMesh ? PreparationMesh->GetRenderData() : nullptr;
	if (!TestNotNull(TEXT("Preparation mesh render data exists"), RenderData))
	{
		return false;
	}
	TestFalse(TEXT("Preparation render bounds are finite"), RenderData->Bounds.ContainsNaN());
	TestTrue(TEXT("Preparation render bounds have volume"), RenderData->Bounds.BoxExtent.GetMin() > 0.0);
	if (TestEqual(TEXT("Branch and six leaf groups render separately"), PreparationMesh->GetNumSections(0), 7))
	{
		for (int32 Section = 0; Section < 7; ++Section)
		{
			TestEqual(TEXT("Each section uses its own material slot"), RenderData->LODResources[0].Sections[Section].MaterialIndex, Section);
		}
	}

	const auto CountHiddenLeafGroups = [Workpiece]()
	{
		int32 Count = 0;
		for (int32 Slot = 0; Slot < Workpiece->GetNumMaterials(); ++Slot)
		{
			const UMaterialInterface* Material = Workpiece->GetMaterial(Slot);
			Count += Material && Material->GetFName() == TEXT("M_NoctifloreCutHidden") ? 1 : 0;
		}
		return Count;
	};
	const auto CountVisibleCuttings = [Table]()
	{
		TInlineComponentArray<UStaticMeshComponent*> Meshes(Table);
		return static_cast<int32>(Algo::CountIf(Meshes, [](const UStaticMeshComponent* Mesh)
		{
			return Mesh->IsVisible() && Mesh->GetAttachParent() && Mesh->GetAttachParent()->GetFName() == TEXT("LeavesTop");
		}));
	};
	const auto* Blade = FindObjectFast<UStaticMeshComponent>(Table, TEXT("ScissorBladeLeft"));
	auto* Audio = FindObjectFast<UAudioComponent>(Table, TEXT("CuttingAudio"));
	if (!TestNotNull(TEXT("Scissor blade component exists"), Blade) ||
		!TestNotNull(TEXT("Cutting audio component exists"), Audio))
	{
		return false;
	}
	TestFalse(TEXT("Scissors are hidden before the cut starts"), Blade->IsVisible());
	TestTrue(TEXT("Begin cutting the landed branch"), Table->BeginCutting(Character));
	TestTrue(TEXT("Scissors appear when the cut starts"), Blade->IsVisible());
	TestTrue(TEXT("The cut uses the imported scissors sound"), Audio->GetSound() &&
		Audio->GetSound()->GetFName() == TEXT("S_CiseauxNoctiflore"));
	const FVector StartPosition = Blade->GetComponentLocation();
	Table->Tick(1.0f);
	TestFalse(TEXT("The scissor blades follow the cut across the branch"), Blade->GetComponentLocation().Equals(StartPosition));
	TestEqual(TEXT("Halfway through the cut"), Table->GetCutProgress(), 0.5f);
	TInlineComponentArray<UStaticMeshComponent*> CutMeshes(Table);
	const bool bUsesImportedLeaf = Algo::CountIf(CutMeshes, [](const UStaticMeshComponent* Mesh)
	{
		return Mesh->IsVisible() && Mesh->GetAttachParent() && Mesh->GetAttachParent()->GetFName() == TEXT("LeavesTop") &&
			Mesh->GetStaticMesh() && Mesh->GetStaticMesh()->GetFName() == TEXT("feuille");
	}) > 0;
	TestTrue(TEXT("Falling cuttings use the imported leaf mesh"), bUsesImportedLeaf);
	const int32 HalfwayCuttings = CountVisibleCuttings();
	TestTrue(TEXT("Leaves are already falling at the halfway point"), HalfwayCuttings > 0);
	TestEqual(TEXT("Each falling group leaves a gap on the branch"), CountHiddenLeafGroups(), HalfwayCuttings);
	TestEqual(TEXT("The cut takes two seconds"), Table->GetPreparationState().Stage, EBotanicusIllegalPreparationStage::Flower);
	Table->CancelCutting(Character);
	TestFalse(TEXT("Scissors disappear on release"), Blade->IsVisible());
	TestFalse(TEXT("The scissors sound stops on release"), Audio->IsPlaying());
	Table->Tick(0.5f);
	TestEqual(TEXT("Releasing pauses the cut"), Table->GetCutProgress(), 0.5f);
	TestEqual(TEXT("Released leaves stay on the work surface"), CountVisibleCuttings(), HalfwayCuttings);
	const auto PausedCut = Table->GetPreparationStateForSave();
	Table->RestorePreparationState({});
	Table->RestorePreparationState(PausedCut);
	TestEqual(TEXT("Partial cutting survives a state restore"), Table->GetCutProgress(), 0.5f);
	TestEqual(TEXT("The restored branch keeps its missing leaf groups"), CountHiddenLeafGroups(), HalfwayCuttings);
	TestTrue(TEXT("Resume the same cut"), Table->BeginCutting(Character));
	Table->Tick(1.0f);
	TestEqual(TEXT("Cut the leaves"), Table->GetPreparationState().Stage, EBotanicusIllegalPreparationStage::Leaves);
	TestFalse(TEXT("Scissors disappear once the cut is complete"), Blade->IsVisible());
	TestTrue(TEXT("The complete pile stays on the bagging spot"), CountVisibleCuttings() > HalfwayCuttings);
	Table->AdvancePreparation(Character, EBotanicusIllegalPreparationStage::Leaves);
	TestEqual(TEXT("Packaging requires a selected empty pouch"), Table->GetPreparationState().Stage, EBotanicusIllegalPreparationStage::Leaves);
	const auto Saved = Table->GetPreparationState();
	Table->RestorePreparationState({});
	Table->RestorePreparationState(Saved);
	TestEqual(TEXT("Cut leaves survive a state restore"), Table->GetPreparationState().Stage, EBotanicusIllegalPreparationStage::Leaves);
	Bar->SelectSlotAuthoritative(PouchSlot);
	Table->AdvancePreparation(Character, EBotanicusIllegalPreparationStage::Leaves);
	TestEqual(TEXT("The empty pouch starts the transfer"), Table->GetPreparationState().Stage, EBotanicusIllegalPreparationStage::Bagging);
	TestEqual(TEXT("One pouch is consumed"), Bar->GetTotalQuantity(EmptyPouch), 0);
	TestTrue(TEXT("The empty pouch is shown on the table"), Workpiece->GetStaticMesh() &&
		Workpiece->GetStaticMesh()->GetFName() == TEXT("pochonVide"));
	TestEqual(TEXT("Saving a consumed pouch preserves the completed product"), Table->GetPreparationStateForSave().Stage,
		EBotanicusIllegalPreparationStage::Packed);
	Table->AdvancePreparation(Character, EBotanicusIllegalPreparationStage::Packed);
	TestEqual(TEXT("The pouch cannot be collected while leaves transfer"), Bar->GetTotalQuantity(Plant->PackagedItemKey), 0);

	UStaticMeshComponent* FirstLeaf = nullptr;
	for (UStaticMeshComponent* Mesh : CutMeshes)
	{
		if (Mesh->IsVisible() && Mesh->GetAttachParent() && Mesh->GetAttachParent()->GetFName() == TEXT("LeavesTop"))
		{
			FirstLeaf = Mesh;
			break;
		}
	}
	if (!TestNotNull(TEXT("The cuttings remain visible at the start of packing"), FirstLeaf))
	{
		return false;
	}
	const FVector CuttingsPosition = FirstLeaf->GetComponentLocation();
	auto* PouchFilm = FindObjectFast<UProceduralMeshComponent>(Table, TEXT("PouchFilm"));
	if (!TestNotNull(TEXT("The deformable pouch component exists"), PouchFilm))
	{
		return false;
	}
	Table->Tick(0.53f);
	TestTrue(TEXT("The empty pouch has turned a half turn"), Workpiece->GetRelativeRotation().Vector().Equals(-FVector::RightVector));
	TestTrue(TEXT("The posed pouch shows the animated plastic"), PouchFilm->IsVisible());
	const FProcMeshSection* Plastic = PouchFilm->GetProcMeshSection(1);
	if (!TestNotNull(TEXT("The original transparent material has a deformable mesh section"), Plastic))
	{
		return false;
	}
	const double OpenHeight = Plastic->SectionLocalBox.Max.Z;
	TestTrue(TEXT("The upper lip lifts above the resting pouch"),
		OpenHeight > Workpiece->GetStaticMesh()->GetBoundingBox().Max.Z + 10.0);

	Table->Tick(0.62f);
	TestEqual(TEXT("The transfer is still running"), Table->GetPreparationState().Stage, EBotanicusIllegalPreparationStage::Bagging);
	TestFalse(TEXT("Leaves move towards the pouch"), FirstLeaf->GetComponentLocation().Equals(CuttingsPosition));
	Table->Tick(0.48f);
	TestEqual(TEXT("The pouch is not collectible while closing"),
		Table->GetPreparationState().Stage, EBotanicusIllegalPreparationStage::Bagging);
	TestTrue(TEXT("The lip closes after the last leaf"), Plastic->SectionLocalBox.Max.Z < OpenHeight);
	Table->Tick(0.30f);
	TestEqual(TEXT("Leaves are packed"), Table->GetPreparationState().Stage, EBotanicusIllegalPreparationStage::Packed);
	TestTrue(TEXT("The filled pouch replaces the empty pouch"), Workpiece->GetStaticMesh() &&
		Workpiece->GetStaticMesh()->GetFName() == TEXT("pochon"));
	TestTrue(TEXT("The filled pouch also has turned a half turn"), Workpiece->GetRelativeRotation().Vector().Equals(-FVector::RightVector));
	TestFalse(TEXT("The deformable pouch is hidden after closure"), PouchFilm->IsVisible());
	TestFalse(TEXT("The loose leaves are removed after the swap"), FirstLeaf->IsVisible());
	Table->AdvancePreparation(Character, EBotanicusIllegalPreparationStage::Packed);
	TestEqual(TEXT("The player receives one prepared pouch"), Bar->GetTotalQuantity(Plant->PackagedItemKey), 1);
	TestEqual(TEXT("The table is available again"), Table->GetPreparationState().Stage, EBotanicusIllegalPreparationStage::Empty);
	TestTrue(TEXT("Night customers only recognize the packed item"),
		Trade->FindPlantByPackagedProduct(Plant->PackagedItemKey) == Plant &&
		Trade->FindPlantByPackagedProduct(Plant->ProductItemKey) == nullptr);
	return true;
}

#endif
