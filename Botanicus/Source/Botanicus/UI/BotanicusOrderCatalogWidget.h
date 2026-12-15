// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UI/BotanicusOrderCatalogIndex.h"
#include "BotanicusOrderCatalogWidget.generated.h"

class ABotanicusPlayerController;
class SEditableTextBox;
class SMenuAnchor;
class SScrollBox;
class UCanvasPanel;
class UExpandableArea;
class UBorder;
class UButton;
class UImage;
class UNativeWidgetHost;
class UProgressBar;
class UScrollBox;
class USlider;
class USizeBox;
class UTextBlock;
class UVerticalBox;

/** Progression row for the shared main nursery shop. */
UCLASS()
class BOTANICUS_API UBotanicusMainShopUpgradeRowWidget
	: public UUserWidget
{
	GENERATED_BODY()

public:
	void InitializeRow(
		ABotanicusPlayerController* InController);
	void RefreshProgress();

protected:
	virtual void NativeOnInitialized() override;

private:
	void BuildLayout();

	UFUNCTION()
	void HandleUpgradeClicked();

	UPROPERTY(Transient)
	TObjectPtr<ABotanicusPlayerController> BotanicusController;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> NameLabel;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> CostLabel;

	UPROPERTY(Transient)
	TObjectPtr<UButton> UpgradeButton;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> UpgradeButtonLabel;
};

/** Blue progression row for the starter preparation workbench. */
UCLASS()
class BOTANICUS_API UBotanicusWorkbenchUpgradeRowWidget
	: public UUserWidget
{
	GENERATED_BODY()

public:
	void InitializeRow(
		ABotanicusPlayerController* InController);
	void RefreshProgress();

protected:
	virtual void NativeOnInitialized() override;

private:
	void BuildLayout();

	UFUNCTION()
	void HandleUpgradeClicked();

	UPROPERTY(Transient)
	TObjectPtr<ABotanicusPlayerController> BotanicusController;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> NameLabel;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> CostLabel;

	UPROPERTY(Transient)
	TObjectPtr<UButton> UpgradeButton;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> UpgradeButtonLabel;
};

/** One catalogue entry with its server-authoritative order action. */
UCLASS()
class BOTANICUS_API UBotanicusOrderItemRowWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void InitializeRow(
		ABotanicusPlayerController* InController,
		const FBotanicusItemDefinition& InDefinition,
		bool bInShowSeedElement,
		TOptional<EBotanicusPlantElement> Element);
	void RefreshAvailability(int32 AvailableFunds);
	void SetSearchHighlight(bool bHighlighted);

protected:
	virtual void NativeOnInitialized() override;

private:
	void BuildLayout();

	UFUNCTION()
	void HandleOrderClicked();
	UPROPERTY(Transient)
	TObjectPtr<ABotanicusPlayerController> BotanicusController;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> NameLabel;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> DetailsLabel;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> PriceLabel;

	UPROPERTY(Transient)
	TObjectPtr<UImage> ItemIcon;

	UPROPERTY(Transient)
	TObjectPtr<USizeBox> ItemIconArea;

	UPROPERTY(Transient)
	TObjectPtr<USizeBox> ElementBadgeArea;

	UPROPERTY(Transient)
	TObjectPtr<UImage> ElementBadgeBackground;

	UPROPERTY(Transient)
	TObjectPtr<UImage> ElementBadgeIcon;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> ElementBadgeLabel;

	UPROPERTY(Transient)
	TObjectPtr<UButton> OrderButton;

	UPROPERTY(Transient)
	TObjectPtr<UBorder> RowBorder;

	FName ItemKey = NAME_None;
	int32 Price = 0;
	FText RegularOrderDetails;
};

/** Full native catalogue screen populated from the configured item data asset. */
UCLASS()
class BOTANICUS_API UBotanicusOrderCatalogWidget : public UUserWidget
{
	GENERATED_BODY()

#if WITH_DEV_AUTOMATION_TESTS
	friend class FBotanicusOrderCatalogTest;
#endif

public:
	void InitializeWithController(
		ABotanicusPlayerController* InController);
	void Refresh();
	void ShowBuildingTab();
	void RefreshCatalog();

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(
		const FGeometry& MyGeometry,
		float InDeltaTime) override;

private:
	void BuildLayout();
	bool BindDesignerLayout();
	bool UpdateDesignerHeader(UCanvasPanel* Canvas, UWidget* Title,
		UWidget* LevelCard, UWidget* OldShopState);
	void SetDesignerTabLabel(UButton& Button, const FText& Label);
	UNativeWidgetHost* BuildSearchBar();
	void RebuildSearchSuggestions();
	void CloseSearchSuggestions();
	void ShowSearchSuggestions();
	void HandleSearchTextChanged(const FText& Text);
	FReply HandleSearchKeyDown(const FGeometry& Geometry, const FKeyEvent& Event);
	FReply HandleClearSearch();
	FReply NavigateToSearchResult(int32 ResultIndex);
	void RebuildItemRows();
	UVerticalBox* AddSection(const FBotanicusCommandSection& Section, int32 Count);
	void SelectTab(EBotanicusCommandPanelTab NewTab);
	void RefreshTabButtons();
	void SyncCatalogScrollbar();

	UFUNCTION()
	void HandleCatalogScrollChanged(float CurrentOffset);

	UFUNCTION()
	void HandleCatalogSliderPressed();

	UFUNCTION()
	void HandleCatalogSliderChanged(float Value);

	UFUNCTION()
	void HandleCatalogScrollUpClicked();

	UFUNCTION()
	void HandleCatalogScrollDownClicked();

	UFUNCTION()
	void HandleCloseClicked();

	UFUNCTION()
	void HandleSeedsTabClicked();

	UFUNCTION()
	void HandleToolsTabClicked();

	UFUNCTION()
	void HandleCareAndMaintenanceTabClicked();

	UFUNCTION()
	void HandlePreparationTabClicked();

	UFUNCTION()
	void HandleSalesTabClicked();

	UFUNCTION()
	void HandleBuildingsTabClicked();

	UFUNCTION()
	void HandleSectionExpansionChanged(UExpandableArea* Area, bool bExpanded);

	UFUNCTION()
	void HandleCatalogVisibilityChanged(ESlateVisibility InVisibility);

	UPROPERTY(Transient)
	TObjectPtr<ABotanicusPlayerController> BotanicusController;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> FundsLabel;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> PendingOrdersLabel;

	UPROPERTY(Transient)
	TObjectPtr<UVerticalBox> PendingOrdersBox;

	TArray<FGuid> PendingOrderCardIds;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UTextBlock>> PendingOrderTimeLabels;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UProgressBar>> PendingOrderProgressBars;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> LevelLabel;

	UPROPERTY(Transient)
	TObjectPtr<UVerticalBox> ItemsBox;

	UPROPERTY(Transient)
	TObjectPtr<UScrollBox> ItemsScroll;

	UPROPERTY(Transient)
	TObjectPtr<USlider> CatalogScrollSlider;

	UPROPERTY(Transient)
	TObjectPtr<UNativeWidgetHost> SearchHost;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UBotanicusOrderItemRowWidget>> ItemRows;

	UPROPERTY(Transient)
	TObjectPtr<UBotanicusMainShopUpgradeRowWidget> MainShopUpgradeRow;

	UPROPERTY(Transient)
	TObjectPtr<UBotanicusWorkbenchUpgradeRowWidget>
		WorkbenchUpgradeRow;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UButton>> TabButtons;

	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<UBotanicusOrderItemRowWidget>> RowsByItem;

	UPROPERTY(Transient)
	TMap<TObjectPtr<UExpandableArea>, FName> VisibleSections;

	TSet<FName> ExpandedSections;
	FBotanicusOrderCatalogIndex CatalogIndex;
	TSharedPtr<SEditableTextBox> SearchInput;
	TSharedPtr<SMenuAnchor> SearchAnchor;
	TSharedPtr<SScrollBox> SearchResults;
	TArray<TSharedPtr<SWidget>> SearchResultButtons;
	TArray<int32> SearchMatches;
	int32 SelectedSearchResult = INDEX_NONE;
	bool bShowingAllSearchResults = false;
	bool bCarnivoreSectionUnlocked = false;
	TWeakObjectPtr<UBotanicusOrderItemRowWidget> HighlightedRow;
	float HighlightTimeRemaining = 0.0f;

	EBotanicusCommandPanelTab ActiveTab =
		EBotanicusCommandPanelTab::Seeds;

	float RefreshAccumulator = 0.0f;
	bool bSyncingCatalogScrollbar = false;
};
