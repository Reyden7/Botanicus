// Copyright Epic Games, Inc. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS

#include "BotanicusGameState.h"
#include "BotanicusPlayerController.h"
#include "Blueprint/WidgetTree.h"
#include "Catalog/BotanicusItemCatalogSubsystem.h"
#include "Components/Button.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/ExpandableArea.h"
#include "Components/TextBlock.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Framework/Application/SlateApplication.h"
#include "Growing/BotanicusPlantSubsystem.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "UI/BotanicusOrderCatalogWidget.h"
#include "UObject/UObjectHash.h"
#include "UObject/UnrealType.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SMenuAnchor.h"
#include "Widgets/SVirtualWindow.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBotanicusOrderCatalogTest, "Botanicus.UI.OrderCatalog",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBotanicusOrderCatalogTest::RunTest(const FString& Parameters)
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

	const auto* Items = Instance->GetSubsystem<UBotanicusItemCatalogSubsystem>();
	const auto* Plants = Instance->GetSubsystem<UBotanicusPlantSubsystem>();
	if (!TestNotNull(TEXT("Item catalogue"), Items) || !TestNotNull(TEXT("Plant catalogue"), Plants))
	{
		return false;
	}

	FBotanicusOrderCatalogIndex Index;
	auto* Settings = NewObject<UBotanicusCommandPanelSettings>();
	Settings->ItemPresentation.FindOrAdd(TEXT("PottingSoil")).SearchKeywords.Add(FText::FromString(TEXT("substrat")));
	Index.Build(*Items, *Plants, *Settings);
	const auto FindItem = [&Index](FName Key)
	{
		return Index.Items.FindByPredicate([Key](const auto& Entry) { return Entry.Definition.ItemKey == Key; });
	};
	const auto CheckSection = [&](FName Key, FName Section)
	{
		const auto* Item = FindItem(Key);
		if (TestNotNull(Key.ToString(), Item))
		{
			TestEqual(Key.ToString(), Item->Section, Section);
		}
	};
	CheckSection(TEXT("SeedPacket_AureliaSweet"), TEXT("SeedNormal"));
	CheckSection(TEXT("SeedPacket_HydreaLagunaire"), TEXT("SeedWater"));
	CheckSection(TEXT("SeedPacket_MagmoraSpiral"), TEXT("SeedFire"));
	CheckSection(TEXT("SeedPacket_GivrelanceAzure"), TEXT("SeedIce"));
	CheckSection(TEXT("SeedPacket_Noctepine"), TEXT("SeedShadow"));
	CheckSection(TEXT("SeedPacket_Dionea"), TEXT("SeedCarnivores"));
	CheckSection(TEXT("WateringCan"), TEXT("Tools"));
	CheckSection(TEXT("MultiTool_L1"), TEXT("Tools"));
	CheckSection(TEXT("GardeningRobot_L1"), TEXT("Companions"));
	CheckSection(TEXT("PreparationPlanter4"), TEXT("PreparationPots"));
	CheckSection(TEXT("PottingSoil"), TEXT("Soil"));
	CheckSection(TEXT("StorageShelfWallLarge"), TEXT("PreparationFurniture"));
	CheckSection(TEXT("IllegalPreparationTable"), TEXT("Packaging"));
	CheckSection(TEXT("IllegalPlantPouchEmpty"), TEXT("Packaging"));
	CheckSection(TEXT("SalePotSquare"), TEXT("SalesPots"));
	CheckSection(TEXT("SalesShelfS4"), TEXT("SalesFurniture"));
	CheckSection(TEXT("SelfCheckout"), TEXT("Automation"));
	TestNull(TEXT("Retired shelves are absent"), FindItem(TEXT("StorageShelfFloorLarge")));

	const auto SearchFinds = [&](const TCHAR* Query, FName Key, bool bUnlocked, bool bFirst = false)
	{
		const TArray<int32> Results = Index.Search(FText::FromString(Query), bUnlocked);
		return bFirst
			? !Results.IsEmpty() && Index.Items[Results[0]].Definition.ItemKey == Key
			: Results.ContainsByPredicate([&](int32 Result) { return Index.Items[Result].Definition.ItemKey == Key; });
	};
	TestTrue(TEXT("Name word prefix ranks before category hits"), SearchFinds(TEXT("ter"), TEXT("PottingSoil"), false, true));
	TestTrue(TEXT("Case and accents are ignored"), SearchFinds(TEXT("TENEBRES"), TEXT("SeedPacket_Noctepine"), false));
	TestTrue(TEXT("Short typo"), SearchFinds(TEXT("aro"), TEXT("WateringCan"), false));
	TestTrue(TEXT("Extra letter"), SearchFinds(TEXT("arrosoire"), TEXT("WateringCan"), false, true));
	TestTrue(TEXT("Configured keyword"), SearchFinds(TEXT("substrat"), TEXT("PottingSoil"), false, true));
	TestTrue(TEXT("Single-character prefix"), SearchFinds(TEXT("r"), TEXT("GardeningRobot_L1"), false));
	TestFalse(TEXT("Dionée hidden from search while locked"), SearchFinds(TEXT("dio"), TEXT("SeedPacket_Dionea"), false));
	TestTrue(TEXT("Dionée searchable after unlock"), SearchFinds(TEXT("dio"), TEXT("SeedPacket_Dionea"), true));
	TestTrue(TEXT("No matches"), Index.Search(FText::FromString(TEXT("zzzxzzzxzz")), true).IsEmpty());

	auto* Shop = World->SpawnActor<ABotanicusGameState>();
	const auto ControllerClass = LoadClass<ABotanicusPlayerController>(nullptr,
		TEXT("/Game/Botanicus/Building/BP_BotanicusPlayerController.BP_BotanicusPlayerController_C"));
	if (!TestNotNull(TEXT("Shop game state"), Shop) ||
		!TestNotNull(TEXT("Playable controller class"), ControllerClass))
	{
		return false;
	}
	World->SetGameState(Shop);
	Shop->InitializeSharedFunds(9999);
	auto* Controller = World->SpawnActor<ABotanicusPlayerController>(ControllerClass);
	if (!TestNotNull(TEXT("Player controller"), Controller))
	{
		return false;
	}
	auto* LocalPlayer = NewObject<ULocalPlayer>(GEngine);
	Controller->SetPlayer(LocalPlayer);
	auto* Pawn = World->SpawnActor<APawn>();
	Controller->Possess(Pawn);
	Controller->ClientOpenOrderCatalogFromComputer(nullptr);
	UBotanicusOrderCatalogWidget* Widget = nullptr;
	ForEachObjectWithOuter(Instance, [&Widget](UObject* Object)
	{
		if (auto* Catalog = Cast<UBotanicusOrderCatalogWidget>(Object))
		{
			Widget = Catalog;
		}
	}, EGetObjectsFlags::None);
	if (!TestNotNull(TEXT("Command widget"), Widget))
	{
		return false;
	}
	TestEqual(TEXT("Normal command Blueprint"), Widget->GetClass()->GetFName(), FName(TEXT("WBP_CommandComputer_C")));
	TestTrue(TEXT("The terminal suspends gameplay movement and look"),
		Controller->IsMoveInputIgnored() && Controller->IsLookInputIgnored());
	if (!TestTrue(TEXT("Search and tabs are bound in the actual Blueprint"),
		Widget->SearchInput.IsValid() && Widget->TabButtons.Num() == 6 &&
		!Widget->TabButtons.Contains(nullptr)))
	{
		return false;
	}
	const TSharedRef<SVirtualWindow> Window = SNew(SVirtualWindow).Size(FVector2D(1920.0, 1080.0));
	Window->SetContent(Widget->TakeWidget());
	FSlateApplication::Get().RegisterVirtualWindow(Window);
	ON_SCOPE_EXIT { FSlateApplication::Get().UnregisterVirtualWindow(Window); };
	// The controller opened the terminal without a game viewport. Display
	// its reconstructed Slate widget in the virtual window for interaction.
	Widget->SetVisibility(ESlateVisibility::Visible);
	Window->SlatePrepass(1.0f);
	TestEqual(TEXT("Shop level"), Widget->LevelLabel->GetText().ToString(), FString(TEXT("NIVEAU 1")));
	TestNull(TEXT("Old shop status is removed from the widget tree"),
		Widget->WidgetTree->FindWidget(TEXT("Designer_ShopStateBackground")));
	const auto* LevelCard = Widget->WidgetTree->FindWidget(TEXT("LevelCard"));
	const auto* SearchBox = Widget->WidgetTree->FindWidget(TEXT("CatalogSearch"));
	if (TestNotNull(TEXT("Level card"), LevelCard) && TestNotNull(TEXT("Search host"), SearchBox))
	{
		const auto* LevelSlot = CastChecked<UCanvasPanelSlot>(LevelCard->Slot);
		const auto* SearchSlot = CastChecked<UCanvasPanelSlot>(SearchBox->Slot);
		TestTrue(TEXT("Search before the relocated level"),
			SearchSlot->GetPosition().X + SearchSlot->GetSize().X < LevelSlot->GetPosition().X &&
			LevelSlot->GetPosition().X > 1336.0);
	}

	const auto& SeedSections = Widget->VisibleSections;
	TestEqual(TEXT("Locked seeds excluded from browsing"), SeedSections.Num(), 5);
	TestFalse(TEXT("Dionée row hidden while locked"), Widget->RowsByItem.Contains(TEXT("SeedPacket_Dionea")));
	const auto SetSectionExpanded = [&](FName Section, bool bExpanded)
	{
		for (const auto& Pair : Widget->VisibleSections)
		{
			if (Pair.Value == Section)
			{
				Pair.Key->SetIsExpanded(bExpanded);
				Pair.Key->OnExpansionChanged.Broadcast(Pair.Key, bExpanded);
				return;
			}
		}
		AddError(FString::Printf(TEXT("Section missing: %s"), *Section.ToString()));
	};
	SetSectionExpanded(TEXT("SeedNormal"), true);
	SetSectionExpanded(TEXT("SeedWater"), true);
	TestTrue(TEXT("Several sections can stay open"), Widget->ExpandedSections.Contains(TEXT("SeedNormal")) &&
		Widget->ExpandedSections.Contains(TEXT("SeedWater")));
	SetSectionExpanded(TEXT("SeedNormal"), false);
	TestFalse(TEXT("A section can close independently"), Widget->ExpandedSections.Contains(TEXT("SeedNormal")));
	const auto* Species = Plants->FindPlantBySeed(TEXT("SeedPacket_Dionea"));
	if (Species && Species->CarnivoreUnlockShopLevel > 0)
	{
		Shop->SetMainShopLevelForDevelopment(Species->CarnivoreUnlockShopLevel);
		Widget->Refresh();
		TestEqual(TEXT("Unlocked carnivore section"), SeedSections.Num(), 6);
		TestTrue(TEXT("Dionée row unlocked in browsing"), Widget->RowsByItem.Contains(TEXT("SeedPacket_Dionea")));
	}
	Widget->SelectTab(EBotanicusCommandPanelTab::Sales);
	TestEqual(TEXT("Three sales sections"), Widget->VisibleSections.Num(), 3);
	auto* CheckoutRow = Widget->RowsByItem.FindRef(TEXT("SelfCheckout")).Get();
	TestNotNull(TEXT("Visible self checkout"), CheckoutRow);
	Widget->ShowBuildingTab();
	TestNotNull(TEXT("Shop management still exposes the upgrade panel"), Widget->MainShopUpgradeRow.Get());
	Shop->SetMainShopLevelForDevelopment(1);
	Widget->Refresh();
	TestFalse(TEXT("Self checkout still locked at shop level 1"), Controller->CanOrderCatalogItem(TEXT("SelfCheckout")));
	Widget->SelectTab(EBotanicusCommandPanelTab::Seeds);
	TestTrue(TEXT("Section state survives tab switches"), Widget->ExpandedSections.Contains(TEXT("SeedWater")));
	Widget->SearchInput->SetText(FText::FromString(TEXT("ter")));
	if (!TestTrue(TEXT("Suggestions available from Graines"), !Widget->SearchMatches.IsEmpty() && Widget->SearchAnchor->IsOpen()))
	{
		AddInfo(FString::Printf(TEXT("Visibility=%d matches=%d menu=%d"),
			static_cast<int32>(Widget->GetVisibility()), Widget->SearchMatches.Num(), Widget->SearchAnchor->IsOpen()));
		return false;
	}
	const auto PressSearchKey = [&](FKey Key)
	{
		return Widget->HandleSearchKeyDown(FGeometry(), FKeyEvent(Key, FModifierKeysState(), 0, false, 0, 0));
	};
	PressSearchKey(EKeys::Escape);
	TestFalse(TEXT("Escape dismisses suggestions"), Widget->SearchAnchor->IsOpen());
	TestTrue(TEXT("Escape retains the query"), Widget->SearchInput->GetText().ToString() == TEXT("ter"));
	PressSearchKey(EKeys::Enter);
	TestTrue(TEXT("Enter without selection displays all results"),
		Widget->SearchAnchor->IsOpen() && Widget->bShowingAllSearchResults);
	PressSearchKey(EKeys::Down);
	TestEqual(TEXT("Down selects the first result"), Widget->SelectedSearchResult, 0);
	const int32 PreviousFunds = Controller->GetAvailableFunds();
	PressSearchKey(EKeys::Enter);
	TestEqual(TEXT("Search navigation switches tab"), Widget->ActiveTab, EBotanicusCommandPanelTab::Preparation);
	TestEqual(TEXT("Four preparation sections"), Widget->VisibleSections.Num(), 4);
	TestTrue(TEXT("Search navigation expands Terreau"), Widget->ExpandedSections.Contains(TEXT("Soil")));
	TestEqual(TEXT("Selection alone does not charge funds"), Controller->GetAvailableFunds(), PreviousFunds);
	TestTrue(TEXT("Selection alone does not create an order"), Controller->GetPendingOrders().IsEmpty());
	auto* SoilRow = Widget->RowsByItem.FindRef(TEXT("PottingSoil")).Get();
	if (TestNotNull(TEXT("Soil row"), SoilRow))
	{
		TestTrue(TEXT("Target row is temporarily highlighted"), Widget->HighlightedRow.Get() == SoilRow);
		TArray<UWidget*> RowWidgets;
		SoilRow->WidgetTree->GetAllWidgets(RowWidgets);
		if (UWidget** OrderButton = RowWidgets.FindByPredicate([](UWidget* Child) { return Child->IsA<UButton>(); }))
		{
			CastChecked<UButton>(*OrderButton)->OnClicked.Broadcast();
			TestEqual(TEXT("Order accepted through existing button"), Controller->GetPendingOrders().Num(), 1);
			if (!Controller->GetPendingOrders().IsEmpty())
			{
				TestEqual(TEXT("Requested product ordered"), Controller->GetPendingOrders()[0].ItemKey, FName(TEXT("PottingSoil")));
				TestEqual(TEXT("Existing lot quantity"), Controller->GetPendingOrders()[0].Quantity,
					Items->FindItem(TEXT("PottingSoil"))->DeliveryQuantity);
				TestEqual(TEXT("Existing order price"), PreviousFunds - Controller->GetAvailableFunds(),
					Items->FindItem(TEXT("PottingSoil"))->Price);
			}
			TestTrue(TEXT("Section stays expanded after ordering"), Widget->ExpandedSections.Contains(TEXT("Soil")));
		}
		else
		{
			AddError(TEXT("Missing order button"));
		}
	}
	Widget->SearchInput->SetText(FText::FromString(TEXT("zzzxzzzxzz")));
	TestTrue(TEXT("No-match search keeps a status visible"),
		Widget->SearchAnchor->IsOpen() && Widget->SearchResultButtons.IsEmpty());
	Widget->HandleClearSearch();
	TestTrue(TEXT("Clear empties the field and dismisses suggestions"),
		Widget->SearchInput->GetText().IsEmpty() && !Widget->SearchAnchor->IsOpen());
	Widget->SearchInput->SetText(FText::FromString(TEXT("pot")));

	// This fixture has no gameplay camera. Exercise the immediate close path.
	const auto* ExitBlend = FindFProperty<FFloatProperty>(
		ABotanicusPlayerController::StaticClass(), TEXT("ComputerCameraExitBlendTime"));
	if (!TestNotNull(TEXT("Camera transition setting"), ExitBlend))
	{
		return false;
	}
	ExitBlend->SetPropertyValue_InContainer(Controller, 0.4f);
	Controller->ClientOpenOrderCatalogFromComputer(nullptr);
	Widget->HandleCloseClicked();
	TestEqual(TEXT("Closing collapses the terminal"), Widget->GetVisibility(), ESlateVisibility::Collapsed);
	TestTrue(TEXT("Closing the terminal clears the search"), Widget->SearchInput->GetText().IsEmpty());
	TestFalse(TEXT("Closing restores movement and look immediately after a repeated open"),
		Controller->IsMoveInputIgnored() || Controller->IsLookInputIgnored());
	Widget->HandleCloseClicked();
	TestEqual(TEXT("A second close keeps the terminal closed"), Widget->GetVisibility(), ESlateVisibility::Collapsed);

	Controller->SetIgnoreMoveInput(true);
	Controller->ClientOpenOrderCatalogFromComputer(nullptr);
	Widget->HandleCloseClicked();
	TestTrue(TEXT("Closing preserves a movement lock from another system"), Controller->IsMoveInputIgnored());
	TestFalse(TEXT("The reopened terminal releases its look lock"), Controller->IsLookInputIgnored());
	Controller->SetIgnoreMoveInput(false);
	TestFalse(TEXT("The terminal leaves no movement lock behind"), Controller->IsMoveInputIgnored());
	return true;
}

#endif
