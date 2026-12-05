// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/BotanicusOrderCatalogWidget.h"

#include "BotanicusPlayerController.h"
#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateNoResource.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Catalog/BotanicusItemCatalogSubsystem.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/ButtonSlot.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/ExpandableArea.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/NativeWidgetHost.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ProgressBar.h"
#include "Components/ScaleBox.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/Slider.h"
#include "Components/Spacer.h"
#include "Components/TextBlock.h"
#include "Growing/BotanicusPlantSubsystem.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/GameInstance.h"
#include "Engine/Texture2D.h"
#include "GameFramework/GameStateBase.h"
#include "Styling/CoreStyle.h"
#include "UI/BotanicusCommandPanelSettings.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SMenuAnchor.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
const FLinearColor CommandGold(0.97f, 0.76f, 0.27f, 1.0f);
const FLinearColor CommandCream(1.0f, 0.88f, 0.60f, 1.0f);
const FLinearColor CommandGreen(0.055f, 0.18f, 0.105f, 0.98f);
const FLinearColor CommandPanelGreen(0.075f, 0.24f, 0.14f, 0.96f);
const FLinearColor CommandRowGreen(0.16f, 0.27f, 0.16f, 0.97f);

void MakeButtonChromeInvisible(UButton* Button)
{
	if (!Button)
	{
		return;
	}
	FButtonStyle Style = Button->GetStyle();
	FSlateBrush Invisible;
	Invisible.DrawAs = ESlateBrushDrawType::NoDrawType;
	Style.SetNormal(Invisible);
	Style.SetHovered(Invisible);
	Style.SetPressed(Invisible);
	Style.SetDisabled(Invisible);
	Style.NormalPadding = FMargin(0.0f);
	Style.PressedPadding = FMargin(0.0f);
	Button->SetStyle(Style);
	Button->SetBackgroundColor(FLinearColor::White);
}

FSlateBrush MakeTextureBrush(
	const TCHAR* AssetName,
	const FVector2D& Size,
	const FLinearColor& Tint = FLinearColor::White)
{
	FSlateBrush Brush;
	Brush.DrawAs = ESlateBrushDrawType::Image;
	Brush.ImageSize = Size;
	Brush.TintColor = FSlateColor(Tint);
	Brush.SetResourceObject(LoadObject<UTexture2D>(
		nullptr,
		*FString::Printf(
			TEXT("/Game/Botanicus/UI/Command/Textures/%s.%s"),
			AssetName,
			AssetName)));
	return Brush;
}

void ApplyTextureButtonStyle(
	UButton* Button,
	const TCHAR* NormalAsset,
	const TCHAR* PressedAsset,
	const FVector2D& Size)
{
	if (!Button)
	{
		return;
	}
	FButtonStyle Style = Button->GetStyle();
	const FSlateBrush Normal = MakeTextureBrush(NormalAsset, Size);
	const FSlateBrush Pressed = MakeTextureBrush(PressedAsset, Size);
	Style.SetNormal(Normal);
	Style.SetHovered(Normal);
	Style.SetPressed(Pressed);
	Style.SetDisabled(MakeTextureBrush(
		NormalAsset,
		Size,
		FLinearColor(0.45f, 0.45f, 0.45f, 0.65f)));
	Style.NormalPadding = FMargin(0.0f);
	Style.PressedPadding = FMargin(1.0f, 2.0f, 0.0f, 0.0f);
	Button->SetStyle(Style);
	Button->SetBackgroundColor(FLinearColor::White);
}

void SetTextSize(UTextBlock* Text, int32 Size)
{
	if (!Text)
	{
		return;
	}
	Text->SetFont(FCoreStyle::GetDefaultFontStyle("Bold", Size));
}

UTexture2D* LoadCommandTexture(const TCHAR* AssetName)
{
	return LoadObject<UTexture2D>(
		nullptr,
		*FString::Printf(
			TEXT("/Game/Botanicus/UI/Command/Textures/%s.%s"),
			AssetName,
			AssetName));
}

UImage* MakeCommandImage(
	UWidgetTree* Tree,
	const TCHAR* AssetName,
	const FVector2D& Size)
{
	UImage* Image = Tree->ConstructWidget<UImage>();
	if (UTexture2D* Texture = LoadCommandTexture(AssetName))
	{
		Image->SetBrushFromTexture(Texture, true);
	}
	Image->SetDesiredSizeOverride(Size);
	Image->SetVisibility(ESlateVisibility::HitTestInvisible);
	return Image;
}

USizeBox* WrapAtSize(
	UWidgetTree* Tree,
	UWidget* Child,
	float Width,
	float Height)
{
	USizeBox* Box = Tree->ConstructWidget<USizeBox>();
	Box->SetWidthOverride(Width);
	Box->SetHeightOverride(Height);
	Box->AddChild(Child);
	return Box;
}

void ApplyLayoutOffset(UWidget* Widget, const FVector2D& Offset)
{
	if (Widget)
	{
		Widget->SetRenderTranslation(Offset);
	}
}

void AddIconAndText(
	UWidgetTree* Tree,
	UButton* Button,
	const TCHAR* IconAsset,
	const FText& Label,
	float IconSize,
	int32 TextSize,
	const FLinearColor& TextColor = CommandCream)
{
	UHorizontalBox* Content = Tree->ConstructWidget<UHorizontalBox>();
	Content->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	UImage* Icon = MakeCommandImage(
		Tree, IconAsset, FVector2D(IconSize, IconSize));
	UHorizontalBoxSlot* IconSlot =
		Content->AddChildToHorizontalBox(
			WrapAtSize(Tree, Icon, IconSize, IconSize));
	IconSlot->SetVerticalAlignment(VAlign_Center);
	IconSlot->SetPadding(FMargin(0.0f, 0.0f, 8.0f, 0.0f));

	UTextBlock* Text = Tree->ConstructWidget<UTextBlock>();
	Text->SetText(Label);
	Text->SetColorAndOpacity(FSlateColor(TextColor));
	Text->SetJustification(ETextJustify::Center);
	SetTextSize(Text, TextSize);
	UHorizontalBoxSlot* TextSlot = Content->AddChildToHorizontalBox(Text);
	TextSlot->SetVerticalAlignment(VAlign_Center);
	Button->AddChild(Content);
}

struct FCommandElementStyle
{
	const TCHAR* Background;
	const TCHAR* Icon;
	FText Label;
};

FCommandElementStyle ElementStyleForSeed(TOptional<EBotanicusPlantElement> Element)
{
	// Noctiflore uses the separate clandestine plant data, without a botanical
	// element. Keep its original rare badge while leaving it ungrouped.
	switch (Element.Get(EBotanicusPlantElement::Shadow))
	{
	case EBotanicusPlantElement::Fire:
		return {TEXT("T_Command_BadgeFire"), TEXT("T_Command_Fire"),
			NSLOCTEXT("BotanicusOrders", "FireBadge", "FEU")};
	case EBotanicusPlantElement::Ice:
		return {TEXT("T_Command_BadgeIce"), TEXT("T_Command_Ice"),
			NSLOCTEXT("BotanicusOrders", "IceBadge", "GLACE")};
	case EBotanicusPlantElement::Water:
		return {TEXT("T_Command_BadgeWater"), TEXT("T_Command_Water"),
			NSLOCTEXT("BotanicusOrders", "WaterBadge", "EAU")};
	case EBotanicusPlantElement::Shadow:
		return {TEXT("T_Command_BadgeShadow"), TEXT("T_Command_Level"),
			NSLOCTEXT("BotanicusOrders", "ShadowBadge", "RARE")};
	default:
		return {TEXT("T_Command_BadgeNature"), TEXT("T_Command_Nature"),
			NSLOCTEXT("BotanicusOrders", "NatureBadge", "NATURE")};
	}
}

FText WeightClassText(EBotanicusItemWeightClass WeightClass)
{
	switch (WeightClass)
	{
	case EBotanicusItemWeightClass::Hotbar:
		return NSLOCTEXT("BotanicusOrders", "HotbarWeight", "Petit colis");
	case EBotanicusItemWeightClass::Handheld:
		return NSLOCTEXT("BotanicusOrders", "HandheldWeight", "Outil en main");
	case EBotanicusItemWeightClass::OnePlayerCarry:
		return NSLOCTEXT("BotanicusOrders", "SoloWeight", "Portage solo");
	case EBotanicusItemWeightClass::TwoPlayerCarry:
		return NSLOCTEXT("BotanicusOrders", "CoopWeight", "Portage à deux");
	default:
		return FText::GetEmpty();
	}
}
}

void UBotanicusMainShopUpgradeRowWidget::InitializeRow(
	ABotanicusPlayerController* InController)
{
	BotanicusController = InController;
	RefreshProgress();
}

void UBotanicusMainShopUpgradeRowWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	BuildLayout();
}

void UBotanicusMainShopUpgradeRowWidget::BuildLayout()
{
	UBorder* Outline = WidgetTree->ConstructWidget<UBorder>();
	Outline->SetBrushColor(CommandGold);
	Outline->SetPadding(FMargin(1.0f));
	WidgetTree->RootWidget = Outline;

	UBorder* Surface = WidgetTree->ConstructWidget<UBorder>();
	Surface->SetBrushColor(CommandRowGreen);
	Surface->SetPadding(FMargin(16.0f, 13.0f));
	Outline->AddChild(Surface);

	UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>();
	Surface->AddChild(Row);

	NameLabel = WidgetTree->ConstructWidget<UTextBlock>();
	NameLabel->SetColorAndOpacity(FSlateColor(CommandCream));
	NameLabel->SetAutoWrapText(true);
	SetTextSize(NameLabel, 18);
	UHorizontalBoxSlot* NameSlot = Row->AddChildToHorizontalBox(NameLabel);
	NameSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	NameSlot->SetVerticalAlignment(VAlign_Center);

	CostLabel = WidgetTree->ConstructWidget<UTextBlock>();
	CostLabel->SetColorAndOpacity(FSlateColor(CommandGold));
	CostLabel->SetMargin(FMargin(14.0f));
	SetTextSize(CostLabel, 16);
	Row->AddChildToHorizontalBox(CostLabel)->SetVerticalAlignment(VAlign_Center);

	UpgradeButton = WidgetTree->ConstructWidget<UButton>();
	const FVector2D ButtonSize(212.0f, 44.0f);
	ApplyTextureButtonStyle(UpgradeButton, TEXT("T_Command_OrderNormal"),
		TEXT("T_Command_OrderPressed"), ButtonSize);
	UpgradeButtonLabel = WidgetTree->ConstructWidget<UTextBlock>();
	UpgradeButtonLabel->SetColorAndOpacity(FSlateColor(CommandCream));
	SetTextSize(UpgradeButtonLabel, 13);
	UPanelSlot* LabelSlot = UpgradeButton->AddChild(UpgradeButtonLabel);
	CastChecked<UButtonSlot>(LabelSlot)->SetHorizontalAlignment(HAlign_Center);
	CastChecked<UButtonSlot>(LabelSlot)->SetVerticalAlignment(VAlign_Center);
	Row->AddChildToHorizontalBox(WrapAtSize(WidgetTree, UpgradeButton, ButtonSize.X, ButtonSize.Y))
		->SetVerticalAlignment(VAlign_Center);
	UpgradeButton->OnClicked.AddDynamic(this, &UBotanicusMainShopUpgradeRowWidget::HandleUpgradeClicked);
}

void UBotanicusMainShopUpgradeRowWidget::RefreshProgress()
{
	if (!BotanicusController)
	{
		return;
	}

	const int32 Level = BotanicusController->GetMainShopLevel();
	const int32 Capacity =
		BotanicusController->GetMainShopVisitorCapacity();
	const int32 TotalPopulation =
		BotanicusController->GetTargetVisitorPopulation();
	const int32 Cost =
		BotanicusController->GetMainShopUpgradeCost();

	if (NameLabel)
	{
		NameLabel->SetText(
			FText::Format(
				NSLOCTEXT(
					"BotanicusOrders",
					"MainShopName",
					"BOUTIQUE PRINCIPALE  -  NIVEAU {0}\n"
					"{1} DANS LA BOUTIQUE  •  {2} PNJ DANS LE NIVEAU"),
				FText::AsNumber(Level),
				FText::AsNumber(Capacity),
				FText::AsNumber(TotalPopulation)));
	}
	if (CostLabel)
	{
		CostLabel->SetText(
			FText::Format(
				NSLOCTEXT(
					"BotanicusOrders",
					"MainShopCost",
					"{0} credits"),
				FText::AsNumber(Cost)));
	}
	if (UpgradeButtonLabel)
	{
		UpgradeButtonLabel->SetText(
			FText::Format(
				NSLOCTEXT(
					"BotanicusOrders",
					"MainShopUpgradeButton",
					"PASSER AU NIVEAU {0}"),
				FText::AsNumber(Level + 1)));
	}
	if (UpgradeButton)
	{
		UpgradeButton->SetIsEnabled(
			BotanicusController->CanUpgradeMainShop());
	}
}

void UBotanicusMainShopUpgradeRowWidget::HandleUpgradeClicked()
{
	if (BotanicusController)
	{
		BotanicusController->NotifyOrderCatalogButtonPressed();
		BotanicusController->UpgradeMainShop();
	}
}

void UBotanicusWorkbenchUpgradeRowWidget::InitializeRow(
	ABotanicusPlayerController* InController)
{
	BotanicusController = InController;
	RefreshProgress();
}

void UBotanicusWorkbenchUpgradeRowWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	BuildLayout();
}

void UBotanicusWorkbenchUpgradeRowWidget::BuildLayout()
{
	UBorder* Root = WidgetTree->ConstructWidget<UBorder>();
	Root->SetBrushColor(FLinearColor(0.04f, 0.20f, 0.34f, 0.99f));
	Root->SetPadding(FMargin(16.0f, 13.0f));
	WidgetTree->RootWidget = Root;

	UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>();
	Root->AddChild(Row);

	UVerticalBox* Details = WidgetTree->ConstructWidget<UVerticalBox>();
	UHorizontalBoxSlot* DetailsSlot =
		Row->AddChildToHorizontalBox(Details);
	DetailsSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	DetailsSlot->SetVerticalAlignment(VAlign_Center);

	NameLabel = WidgetTree->ConstructWidget<UTextBlock>();
	NameLabel->SetColorAndOpacity(FSlateColor(FLinearColor::White));
	SetTextSize(NameLabel, 20);
	Details->AddChildToVerticalBox(NameLabel);

	CostLabel = WidgetTree->ConstructWidget<UTextBlock>();
	CostLabel->SetColorAndOpacity(
		FSlateColor(FLinearColor(0.96f, 0.82f, 0.28f, 1.0f)));
	CostLabel->SetMargin(FMargin(14.0f));
	SetTextSize(CostLabel, 16);
	UHorizontalBoxSlot* CostSlot =
		Row->AddChildToHorizontalBox(CostLabel);
	CostSlot->SetVerticalAlignment(VAlign_Center);

	UpgradeButton = WidgetTree->ConstructWidget<UButton>();
	UpgradeButton->SetBackgroundColor(
		FLinearColor(0.08f, 0.42f, 0.88f, 1.0f));
	UpgradeButtonLabel = WidgetTree->ConstructWidget<UTextBlock>();
	UpgradeButtonLabel->SetColorAndOpacity(
		FSlateColor(FLinearColor::White));
	UpgradeButtonLabel->SetMargin(FMargin(14.0f, 9.0f));
	SetTextSize(UpgradeButtonLabel, 13);
	UpgradeButton->AddChild(UpgradeButtonLabel);
	UHorizontalBoxSlot* ButtonSlot =
		Row->AddChildToHorizontalBox(UpgradeButton);
	ButtonSlot->SetVerticalAlignment(VAlign_Center);
	ButtonSlot->SetPadding(FMargin(8.0f, 0.0f, 0.0f, 0.0f));
	UpgradeButton->OnClicked.AddDynamic(
		this,
		&UBotanicusWorkbenchUpgradeRowWidget::HandleUpgradeClicked);
}

void UBotanicusWorkbenchUpgradeRowWidget::RefreshProgress()
{
	if (!BotanicusController)
	{
		return;
	}
	const int32 Level =
		BotanicusController->GetPreparationWorkbenchLevel();
	const int32 Cost =
		BotanicusController->GetPreparationWorkbenchUpgradeCost();
	const bool bMaximumLevel = Level >= 5;

	if (NameLabel)
	{
		NameLabel->SetText(
			FText::FromString(
				FString::Printf(
					TEXT(
						"ATELIER DE PREPARATION - NIVEAU %d\n%d EMPLACEMENT%s POUR POT DE VENTE"),
					Level,
					Level,
					Level > 1 ? TEXT("S") : TEXT(""))));
	}
	if (CostLabel)
	{
		CostLabel->SetText(
			bMaximumLevel
				? FText::FromString(TEXT("NIVEAU MAXIMUM"))
				: FText::Format(
					NSLOCTEXT(
						"BotanicusOrders",
						"WorkbenchUpgradeCost",
						"{0} credits"),
					FText::AsNumber(Cost)));
	}
	if (UpgradeButtonLabel)
	{
		UpgradeButtonLabel->SetText(
			bMaximumLevel
				? FText::FromString(TEXT("MAXIMUM"))
				: FText::Format(
					NSLOCTEXT(
						"BotanicusOrders",
						"WorkbenchUpgradeButton",
						"PASSER AU NIVEAU {0}"),
					FText::AsNumber(Level + 1)));
	}
	if (UpgradeButton)
	{
		UpgradeButton->SetIsEnabled(
			BotanicusController->
				CanUpgradePreparationWorkbench());
	}
}

void UBotanicusWorkbenchUpgradeRowWidget::HandleUpgradeClicked()
{
	if (BotanicusController)
	{
		BotanicusController->NotifyOrderCatalogButtonPressed();
		BotanicusController->UpgradePreparationWorkbench();
	}
}

void UBotanicusOrderItemRowWidget::InitializeRow(
	ABotanicusPlayerController* InController,
	const FBotanicusItemDefinition& InDefinition,
	bool bInShowSeedElement,
	TOptional<EBotanicusPlantElement> Element)
{
	BotanicusController = InController;
	ItemKey = InDefinition.ItemKey;
	Price = FMath::Max(0, InDefinition.Price);
	if (NameLabel)
	{
		NameLabel->SetText(
			InDefinition.DisplayName.IsEmpty()
				? FText::FromName(InDefinition.ItemKey)
				: InDefinition.DisplayName);
	}
	if (DetailsLabel)
	{
		DetailsLabel->SetText(
			ItemKey == TEXT("SelfCheckout")
				? NSLOCTEXT(
					"BotanicusOrders",
					"SelfCheckoutDetails",
					"1 par commande - boutique niveau 3 - livraison 5 s")
				: FText::Format(
				NSLOCTEXT(
					"BotanicusOrders",
					"ItemDetails",
					"{0}  •  x{1}  •  livraison {2} s"),
				WeightClassText(InDefinition.WeightClass),
				FText::AsNumber(FMath::Max(1, InDefinition.DeliveryQuantity)),
				FText::AsNumber(
					FMath::Max(0.1f, InDefinition.DeliveryDelaySeconds))));
	}
	if (PriceLabel)
	{
		PriceLabel->SetText(
			FText::Format(
				NSLOCTEXT("BotanicusOrders", "Price", "{0} crédits"),
				FText::AsNumber(Price)));
	}
	if (ItemIcon)
	{
		UTexture2D* Texture = InDefinition.Icon.LoadSynchronous();
		if (Texture)
		{
			ItemIcon->SetBrushFromTexture(Texture, true);
		}
		if (ItemIconArea)
		{
			ItemIconArea->SetVisibility(
				!bInShowSeedElement && Texture
					? ESlateVisibility::HitTestInvisible
					: ESlateVisibility::Collapsed);
		}
	}
	if (ElementBadgeArea)
	{
		ElementBadgeArea->SetVisibility(
			bInShowSeedElement ? ESlateVisibility::HitTestInvisible
							   : ESlateVisibility::Collapsed);
	}
	const FCommandElementStyle ElementStyle =
		ElementStyleForSeed(Element);
	if (bInShowSeedElement && ElementBadgeBackground)
	{
		if (UTexture2D* Texture =
			LoadCommandTexture(ElementStyle.Background))
		{
			ElementBadgeBackground->SetBrushFromTexture(Texture, true);
		}
	}
	if (bInShowSeedElement && ElementBadgeIcon)
	{
		if (UTexture2D* Texture =
			LoadCommandTexture(ElementStyle.Icon))
		{
			ElementBadgeIcon->SetBrushFromTexture(Texture, true);
		}
	}
	if (bInShowSeedElement && ElementBadgeLabel)
	{
		ElementBadgeLabel->SetText(ElementStyle.Label);
	}
	RefreshAvailability(
		BotanicusController
			? BotanicusController->GetAvailableFunds()
			: 0);
}

void UBotanicusOrderItemRowWidget::RefreshAvailability(
	int32 AvailableFunds)
{
	if (DetailsLabel &&
		ItemKey == TEXT("SelfCheckout") &&
		BotanicusController)
	{
		const int32 Level =
			BotanicusController->GetMainShopLevel();
		const int32 Limit =
			BotanicusController->GetSelfCheckoutLimit();
		const int32 Count =
			BotanicusController->
				GetSelfCheckoutOwnedOrOrderedCount();
		DetailsLabel->SetText(
			Level < 3
				? FText::FromString(
					TEXT(
						"VERROUILLEE - boutique niveau 3 - 1 par commande"))
				: FText::FromString(
					FString::Printf(
						TEXT(
							"1 par commande - limite %d/%d - livraison 5 s"),
						Count,
						Limit)));
	}
	if (OrderButton)
	{
		OrderButton->SetIsEnabled(
			BotanicusController &&
			!ItemKey.IsNone() &&
			AvailableFunds >= Price &&
			BotanicusController->
				CanOrderCatalogItem(ItemKey));
	}
}

void UBotanicusOrderItemRowWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	BuildLayout();
}

void UBotanicusOrderItemRowWidget::BuildLayout()
{
	const UBotanicusCommandPanelSettings* Layout =
		GetDefault<UBotanicusCommandPanelSettings>();
	UBorder* Root = WidgetTree->ConstructWidget<UBorder>(
		UBorder::StaticClass(),
		TEXT("OrderItemBorder"));
	RowBorder = Root;
	Root->SetBrushColor(FLinearColor::White);
	if (UTexture2D* ItemBackground =
		LoadCommandTexture(TEXT("T_Command_ItemBackground")))
	{
		Root->SetBrushFromTexture(ItemBackground);
	}
	Root->SetPadding(FMargin(26.0f, 6.0f, 10.0f, 6.0f));
	WidgetTree->RootWidget = Root;

	UHorizontalBox* Row =
		WidgetTree->ConstructWidget<UHorizontalBox>();
	Root->AddChild(Row);

	ItemIcon = WidgetTree->ConstructWidget<UImage>();
	ItemIcon->SetDesiredSizeOverride(Layout->ItemIcon.Size);
	ApplyLayoutOffset(ItemIcon, Layout->ItemIcon.Offset);
	ItemIcon->SetVisibility(ESlateVisibility::HitTestInvisible);
	ItemIconArea = WrapAtSize(
		WidgetTree,
		ItemIcon,
		Layout->ItemIcon.Size.X,
		Layout->ItemIcon.Size.Y);
	UHorizontalBoxSlot* ItemIconSlot =
		Row->AddChildToHorizontalBox(ItemIconArea);
	ItemIconSlot->SetVerticalAlignment(VAlign_Center);
	ItemIconSlot->SetPadding(FMargin(0.0f, 0.0f, 10.0f, 0.0f));

	UVerticalBox* Description =
		WidgetTree->ConstructWidget<UVerticalBox>();
	UHorizontalBoxSlot* DescriptionSlot =
		Row->AddChildToHorizontalBox(Description);
	DescriptionSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	DescriptionSlot->SetVerticalAlignment(VAlign_Center);

	NameLabel = WidgetTree->ConstructWidget<UTextBlock>();
	NameLabel->SetColorAndOpacity(FSlateColor(FLinearColor::White));
	NameLabel->SetColorAndOpacity(FSlateColor(CommandCream));
	SetTextSize(NameLabel, 16);
	Description->AddChildToVerticalBox(NameLabel);

	DetailsLabel = WidgetTree->ConstructWidget<UTextBlock>();
	DetailsLabel->SetColorAndOpacity(
		FSlateColor(FLinearColor(0.83f, 0.76f, 0.58f, 1.0f)));
	SetTextSize(DetailsLabel, 11);
	Description->AddChildToVerticalBox(DetailsLabel);

	UOverlay* ElementBadge = WidgetTree->ConstructWidget<UOverlay>();
	ElementBadge->SetVisibility(ESlateVisibility::HitTestInvisible);
	ElementBadgeBackground = WidgetTree->ConstructWidget<UImage>();
	ElementBadgeBackground->SetDesiredSizeOverride(Layout->ElementBadge.Size);
	ElementBadge->AddChildToOverlay(ElementBadgeBackground);
	UHorizontalBox* ElementBadgeContent =
		WidgetTree->ConstructWidget<UHorizontalBox>();
	ElementBadgeContent->SetVisibility(ESlateVisibility::HitTestInvisible);
	ElementBadgeIcon = WidgetTree->ConstructWidget<UImage>();
	ElementBadgeIcon->SetDesiredSizeOverride(FVector2D(17.0f, 17.0f));
	UHorizontalBoxSlot* ElementIconSlot =
		ElementBadgeContent->AddChildToHorizontalBox(
			WrapAtSize(WidgetTree, ElementBadgeIcon, 17.0f, 17.0f));
	ElementIconSlot->SetVerticalAlignment(VAlign_Center);
	ElementIconSlot->SetPadding(FMargin(0.0f, 0.0f, 5.0f, 0.0f));
	ElementBadgeLabel = WidgetTree->ConstructWidget<UTextBlock>();
	ElementBadgeLabel->SetColorAndOpacity(FSlateColor(CommandCream));
	ElementBadgeLabel->SetJustification(ETextJustify::Center);
	SetTextSize(ElementBadgeLabel, 9);
	ElementBadgeContent->AddChildToHorizontalBox(ElementBadgeLabel)
		->SetVerticalAlignment(VAlign_Center);
	UOverlaySlot* ElementContentSlot =
		ElementBadge->AddChildToOverlay(ElementBadgeContent);
	ElementContentSlot->SetHorizontalAlignment(HAlign_Center);
	ElementContentSlot->SetVerticalAlignment(VAlign_Center);
	ElementBadgeArea = WrapAtSize(
		WidgetTree,
		ElementBadge,
		Layout->ElementBadge.Size.X,
		Layout->ElementBadge.Size.Y);
	UHorizontalBoxSlot* ElementBadgeSlot =
		Row->AddChildToHorizontalBox(ElementBadgeArea);
	ApplyLayoutOffset(ElementBadge, Layout->ElementBadge.Offset);
	ElementBadgeSlot->SetVerticalAlignment(VAlign_Center);
	ElementBadgeSlot->SetPadding(FMargin(8.0f, 0.0f, 10.0f, 0.0f));

	PriceLabel = WidgetTree->ConstructWidget<UTextBlock>();
	PriceLabel->SetColorAndOpacity(
		FSlateColor(CommandGold));
	PriceLabel->SetJustification(ETextJustify::Right);
	PriceLabel->SetMargin(FMargin(4.0f, 0.0f, 0.0f, 0.0f));
	SetTextSize(PriceLabel, 15);
	UHorizontalBox* PriceContent =
		WidgetTree->ConstructWidget<UHorizontalBox>();
	PriceContent->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	UImage* CreditCoin = MakeCommandImage(
		WidgetTree, TEXT("T_Command_CreditCoin"), FVector2D(24.0f, 24.0f));
	UHorizontalBoxSlot* CoinSlot =
		PriceContent->AddChildToHorizontalBox(
			WrapAtSize(WidgetTree, CreditCoin, 24.0f, 24.0f));
	CoinSlot->SetVerticalAlignment(VAlign_Center);
	PriceContent->AddChildToHorizontalBox(PriceLabel)
		->SetVerticalAlignment(VAlign_Center);
	UHorizontalBoxSlot* PriceSlot =
		Row->AddChildToHorizontalBox(
			WrapAtSize(
				WidgetTree,
				PriceContent,
				Layout->PriceArea.Size.X,
				Layout->PriceArea.Size.Y));
	ApplyLayoutOffset(PriceContent, Layout->PriceArea.Offset);
	PriceSlot->SetVerticalAlignment(VAlign_Center);

	OrderButton = WidgetTree->ConstructWidget<UButton>();
	ApplyTextureButtonStyle(
		OrderButton,
		TEXT("T_Command_OrderNormal"),
		TEXT("T_Command_OrderPressed"),
		Layout->OrderButton.Size);
	ApplyLayoutOffset(OrderButton, Layout->OrderButton.Offset);
	AddIconAndText(
		WidgetTree,
		OrderButton,
		TEXT("T_Command_Cart"),
		NSLOCTEXT("BotanicusOrders", "OrderButton", "COMMANDER"),
		22.0f,
		12);
	UHorizontalBoxSlot* ButtonSlot =
		Row->AddChildToHorizontalBox(
			WrapAtSize(
				WidgetTree,
				OrderButton,
				Layout->OrderButton.Size.X,
				Layout->OrderButton.Size.Y));
	ButtonSlot->SetVerticalAlignment(VAlign_Center);
	ButtonSlot->SetPadding(FMargin(8.0f, 0.0f, 0.0f, 0.0f));
	ButtonSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
	OrderButton->OnClicked.AddDynamic(
		this,
		&UBotanicusOrderItemRowWidget::HandleOrderClicked);
}

void UBotanicusOrderItemRowWidget::SetSearchHighlight(bool bHighlighted)
{
	RowBorder->SetBrushColor(bHighlighted ? FLinearColor(1.65f, 1.33f, 0.68f) : FLinearColor::White);
	NameLabel->SetColorAndOpacity(FSlateColor(bHighlighted ? CommandGold : CommandCream));
}

void UBotanicusOrderItemRowWidget::HandleOrderClicked()
{
	if (BotanicusController && !ItemKey.IsNone())
	{
		BotanicusController->NotifyOrderCatalogButtonPressed();
		BotanicusController->PlaceCatalogOrder(ItemKey);
	}
}

void UBotanicusOrderCatalogWidget::InitializeWithController(
	ABotanicusPlayerController* InController)
{
	BotanicusController = InController;
	RefreshCatalog();
	Refresh();
}

void UBotanicusOrderCatalogWidget::RefreshCatalog()
{
	const UGameInstance* GameInstance = BotanicusController ? BotanicusController->GetGameInstance() : nullptr;
	if (!GameInstance)
	{
		return;
	}
	const auto* Items = GameInstance->GetSubsystem<UBotanicusItemCatalogSubsystem>();
	const auto* Plants = GameInstance->GetSubsystem<UBotanicusPlantSubsystem>();
	if (Items && Plants)
	{
		CatalogIndex.Build(*Items, *Plants, *GetDefault<UBotanicusCommandPanelSettings>());
		bCarnivoreSectionUnlocked = UBotanicusPlantSubsystem::AreCarnivoresUnlocked(GetWorld());
		RebuildItemRows();
		if (SearchInput && SearchAnchor->IsOpen())
		{
			HandleSearchTextChanged(SearchInput->GetText());
		}
	}
}

void UBotanicusOrderCatalogWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	SetIsFocusable(true);
	OnVisibilityChanged.AddUniqueDynamic(this, &UBotanicusOrderCatalogWidget::HandleCatalogVisibilityChanged);
	const bool bDesignerLayoutBound = BindDesignerLayout();
	if (!bDesignerLayoutBound && GetClass() == StaticClass())
	{
		BuildLayout();
	}
	else if (!bDesignerLayoutBound)
	{
		UE_LOG(
			LogTemp,
			Error,
			TEXT("WBP_CommandComputer is active, but one or more required Designer widgets are missing. The Blueprint layout is preserved."));
	}
	else
	{
		UE_LOG(
			LogTemp,
			Display,
			TEXT("WBP_CommandComputer Designer layout successfully bound (%s)."),
			*GetClass()->GetPathName());
	}
}

void UBotanicusOrderCatalogWidget::NativeConstruct()
{
	// UNativeWidgetHost drops its content when UMG releases Slate resources.
	if (SearchHost && SearchAnchor)
	{
		SearchHost->SetContent(SearchAnchor.ToSharedRef());
	}
	Super::NativeConstruct();
}

void UBotanicusOrderCatalogWidget::NativeDestruct()
{
	CloseSearchSuggestions();
	Super::NativeDestruct();
}

bool UBotanicusOrderCatalogWidget::BindDesignerLayout()
{
	auto FindDesignerWidget = [this](const TCHAR* BaseName) -> UWidget*
	{
		if (UWidget* Widget = WidgetTree->FindWidget(BaseName))
		{
			return Widget;
		}
		return WidgetTree->FindWidget(
			*FString::Printf(TEXT("Designer_%s"), BaseName));
	};
	FundsLabel = Cast<UTextBlock>(FindDesignerWidget(TEXT("FundsLabel")));
	LevelLabel = Cast<UTextBlock>(FindDesignerWidget(TEXT("LevelLabel")));
	PendingOrdersLabel = Cast<UTextBlock>(FindDesignerWidget(TEXT("PendingOrdersLabel")));
	PendingOrdersBox = Cast<UVerticalBox>(FindDesignerWidget(TEXT("PendingOrdersBox")));
	ItemsScroll = Cast<UScrollBox>(FindDesignerWidget(TEXT("ItemsScroll")));
	ItemsBox = Cast<UVerticalBox>(FindDesignerWidget(TEXT("ItemsBox")));
	CatalogScrollSlider = Cast<USlider>(FindDesignerWidget(TEXT("CatalogScrollSlider")));
	UWidget* OldShopState = FindDesignerWidget(TEXT("ShopStateBackground"));
	const bool bHasSearch = UpdateDesignerHeader(
		Cast<UCanvasPanel>(WidgetTree->RootWidget), FindDesignerWidget(TEXT("TitleLabel")),
		FindDesignerWidget(TEXT("LevelCard")), OldShopState);
	for (const TCHAR* Name : {TEXT("ShopOpenButton"), TEXT("ShopOpenButtonLabel"),
		TEXT("ShopStateIcon"), TEXT("ShopStateBackground")})
	{
		if (UWidget* OldWidget = FindDesignerWidget(Name))
		{
			OldWidget->RemoveFromParent();
		}
	}

	if (ItemsScroll)
	{
		ItemsScroll->OnUserScrolled.AddUniqueDynamic(
			this, &UBotanicusOrderCatalogWidget::HandleCatalogScrollChanged);
	}
	if (CatalogScrollSlider)
	{
		CatalogScrollSlider->OnValueChanged.AddUniqueDynamic(
			this, &UBotanicusOrderCatalogWidget::HandleCatalogSliderChanged);
		CatalogScrollSlider->OnMouseCaptureBegin.AddUniqueDynamic(
			this, &UBotanicusOrderCatalogWidget::HandleCatalogSliderPressed);
	}

	if (UButton* Button = Cast<UButton>(FindDesignerWidget(TEXT("CloseButton"))))
	{
		Button->OnClicked.AddUniqueDynamic(this, &UBotanicusOrderCatalogWidget::HandleCloseClicked);
	}
	const TCHAR* TabNames[] = {TEXT("SeedsTab"), TEXT("ToolsTab"), TEXT("CareTab"),
		TEXT("PreparationTab"), TEXT("SalesTab"), TEXT("BuildingsTab")};
	const FName HandlerNames[] = {
		GET_FUNCTION_NAME_CHECKED(UBotanicusOrderCatalogWidget, HandleSeedsTabClicked),
		GET_FUNCTION_NAME_CHECKED(UBotanicusOrderCatalogWidget, HandleToolsTabClicked),
		GET_FUNCTION_NAME_CHECKED(UBotanicusOrderCatalogWidget, HandleCareAndMaintenanceTabClicked),
		GET_FUNCTION_NAME_CHECKED(UBotanicusOrderCatalogWidget, HandlePreparationTabClicked),
		GET_FUNCTION_NAME_CHECKED(UBotanicusOrderCatalogWidget, HandleSalesTabClicked),
		GET_FUNCTION_NAME_CHECKED(UBotanicusOrderCatalogWidget, HandleBuildingsTabClicked)
	};
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(TabNames); ++Index)
	{
		UButton* Button = Cast<UButton>(FindDesignerWidget(TabNames[Index]));
		TabButtons.Add(Button);
		if (Button)
		{
			FScriptDelegate Clicked;
			Clicked.BindUFunction(this, HandlerNames[Index]);
			Button->OnClicked.AddUnique(Clicked);
			SetDesignerTabLabel(*Button, FBotanicusOrderCatalogIndex::GetTabLabel(
				static_cast<EBotanicusCommandPanelTab>(Index)));
		}
	}
	if (UButton* Button = Cast<UButton>(FindDesignerWidget(TEXT("ScrollUpButton"))))
	{
		Button->OnClicked.AddUniqueDynamic(this, &UBotanicusOrderCatalogWidget::HandleCatalogScrollUpClicked);
	}
	if (UButton* Button = Cast<UButton>(FindDesignerWidget(TEXT("ScrollDownButton"))))
	{
		Button->OnClicked.AddUniqueDynamic(this, &UBotanicusOrderCatalogWidget::HandleCatalogScrollDownClicked);
	}
	const bool bHasCoreDesignerLayout =
		FundsLabel && LevelLabel && ItemsScroll && ItemsBox && PendingOrdersBox && bHasSearch;
	RefreshTabButtons();
	UE_LOG(
		LogTemp,
		Display,
		TEXT("Command Designer binding: Funds=%d Level=%d ItemsScroll=%d ItemsBox=%d PendingBox=%d Search=%d Tabs=%d Close=%d"),
		FundsLabel != nullptr,
		LevelLabel != nullptr,
		ItemsScroll != nullptr,
		ItemsBox != nullptr,
		PendingOrdersBox != nullptr,
		bHasSearch,
		TabButtons.Num(),
		FindDesignerWidget(TEXT("CloseButton")) != nullptr);
	return bHasCoreDesignerLayout;
}

bool UBotanicusOrderCatalogWidget::UpdateDesignerHeader(
	UCanvasPanel* Canvas, UWidget* Title, UWidget* LevelCard, UWidget* OldShopState)
{
	const auto* TitleSlot = Title ? Cast<UCanvasPanelSlot>(Title->Slot) : nullptr;
	auto* LevelSlot = LevelCard ? Cast<UCanvasPanelSlot>(LevelCard->Slot) : nullptr;
	auto* LevelLabelSlot = LevelLabel ? Cast<UCanvasPanelSlot>(LevelLabel->Slot) : nullptr;
	const auto* ShopSlot = OldShopState ? Cast<UCanvasPanelSlot>(OldShopState->Slot) : nullptr;
	if (!Canvas || !TitleSlot || !LevelSlot || !LevelLabelSlot || !ShopSlot)
	{
		return false;
	}
	const FVector2D LevelPosition = ShopSlot->GetPosition() + (ShopSlot->GetSize() - LevelSlot->GetSize()) * 0.5;
	const FVector2D Translation = LevelPosition - LevelSlot->GetPosition();
	LevelSlot->SetPosition(LevelPosition);
	LevelLabelSlot->SetPosition(LevelLabelSlot->GetPosition() + Translation);

	const auto& Layout = GetDefault<UBotanicusCommandPanelSettings>()->Search;
	const double Left = TitleSlot->GetPosition().X + TitleSlot->GetSize().X + 16.0;
	const double Width = FMath::Clamp(Layout.Size.X, 1.0, FMath::Max(1.0, LevelPosition.X - Left - 16.0));
	auto* SearchSlot = Canvas->AddChildToCanvas(BuildSearchBar());
	SearchSlot->SetAnchors(TitleSlot->GetAnchors());
	SearchSlot->SetSize(FVector2D(Width, Layout.Size.Y));
	SearchSlot->SetPosition(FVector2D(
		(Left + LevelPosition.X - Width) * 0.5,
		LevelPosition.Y + (LevelSlot->GetSize().Y - Layout.Size.Y) * 0.5) + Layout.Offset);
	SearchSlot->SetZOrder(5);
	return true;
}

void UBotanicusOrderCatalogWidget::SetDesignerTabLabel(UButton& Button, const FText& Label)
{
	Button.SetToolTipText(Label);
	UWidget* Icon = Button.GetContent();
	if (Icon)
	{
		Icon->RemoveFromParent();
		Icon->SetVisibility(ESlateVisibility::HitTestInvisible);
	}
	auto* Column = WidgetTree->ConstructWidget<UVerticalBox>();
	Column->SetVisibility(ESlateVisibility::HitTestInvisible);
	if (Icon)
	{
		Column->AddChildToVerticalBox(WrapAtSize(WidgetTree, Icon, 49.0f, 43.0f))
			->SetHorizontalAlignment(HAlign_Center);
	}
	auto* Text = WidgetTree->ConstructWidget<UTextBlock>();
	Text->SetText(Label);
	Text->SetColorAndOpacity(FSlateColor(CommandCream));
	Text->SetJustification(ETextJustify::Center);
	Text->SetWrapTextAt(113.0f);
	SetTextSize(Text, 11);
	Column->AddChildToVerticalBox(Text)->SetHorizontalAlignment(HAlign_Center);
	auto* ContentSlot = CastChecked<UButtonSlot>(Button.AddChild(Column));
	ContentSlot->SetHorizontalAlignment(HAlign_Center);
	ContentSlot->SetVerticalAlignment(VAlign_Center);
}

UNativeWidgetHost* UBotanicusOrderCatalogWidget::BuildSearchBar()
{
	static const FSlateRoundedBoxBrush Surface(CommandGreen, 5.0f, CommandGold, 1.0f);
	static const FSlateRoundedBoxBrush MenuSurface(CommandPanelGreen, 5.0f, CommandGold, 1.0f);
	static const FEditableTextBoxStyle InputStyle = FEditableTextBoxStyle()
		.SetBackgroundImageNormal(FSlateNoResource())
		.SetBackgroundImageHovered(FSlateNoResource())
		.SetBackgroundImageFocused(FSlateNoResource())
		.SetForegroundColor(FSlateColor(CommandCream))
		.SetFocusedForegroundColor(FSlateColor(CommandCream))
		.SetFont(FCoreStyle::GetDefaultFontStyle("Regular", 16))
		.SetPadding(FMargin(0.0f));
	static const FButtonStyle ClearStyle = FButtonStyle()
		.SetNormal(FSlateNoResource())
		.SetHovered(FSlateRoundedBoxBrush(CommandRowGreen, 4.0f))
		.SetPressed(FSlateRoundedBoxBrush(CommandPanelGreen, 4.0f));
	const auto& SearchStyle = FCoreStyle::Get().GetWidgetStyle<FSearchBoxStyle>("SearchBox");

	const int32 MaxSuggestions = FMath::Clamp(GetDefault<UBotanicusCommandPanelSettings>()->MaxSearchSuggestions, 1, 12);
	const TSharedRef<SWidget> Menu =
		SNew(SBorder)
		.BorderImage(&MenuSurface)
		.Padding(3.0f)
		[
			SNew(SBox)
			.MaxDesiredHeight(MaxSuggestions * 44.0f)
			[
				SAssignNew(SearchResults, SScrollBox)
			]
		];

	SAssignNew(SearchAnchor, SMenuAnchor)
		.Placement(MenuPlacement_ComboBox)
		.Method(EPopupMethod::UseCurrentWindow)
		.UseApplicationMenuStack(false)
		.OnGetMenuContent_Lambda([Menu]() { return Menu; })
		[
			SNew(SBorder)
			.BorderImage(&Surface)
			.Padding(FMargin(10.0f, 3.0f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.0f, 0.0f, 9.0f, 0.0f)
				[
					SNew(SImage).Image(&SearchStyle.GlassImage).ColorAndOpacity(CommandCream)
				]
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
				[
					SAssignNew(SearchInput, SEditableTextBox)
					.Style(&InputStyle)
					.HintText(NSLOCTEXT("BotanicusOrders", "SearchHint", "Rechercher un article..."))
					.ClearKeyboardFocusOnCommit(false)
					.OnTextChanged_UObject(this, &UBotanicusOrderCatalogWidget::HandleSearchTextChanged)
					.OnKeyDownHandler_UObject(this, &UBotanicusOrderCatalogWidget::HandleSearchKeyDown)
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SButton)
					.ButtonStyle(&ClearStyle)
					.ContentPadding(FMargin(5.0f, 1.0f))
					.IsFocusable(false)
					.ToolTipText(NSLOCTEXT("BotanicusOrders", "ClearSearch", "Effacer la recherche"))
					.Visibility_Lambda([this]() { return SearchInput->GetText().IsEmpty() ? EVisibility::Hidden : EVisibility::Visible; })
					.OnClicked_UObject(this, &UBotanicusOrderCatalogWidget::HandleClearSearch)
					[
						SNew(STextBlock).Text(FText::FromString(TEXT("×"))).ColorAndOpacity(CommandCream)
						.Font(FCoreStyle::GetDefaultFontStyle("Bold", 18))
					]
				]
			]
		];

	SearchHost = WidgetTree->ConstructWidget<UNativeWidgetHost>(UNativeWidgetHost::StaticClass(), TEXT("CatalogSearch"));
	SearchHost->SetContent(SearchAnchor.ToSharedRef());
	return SearchHost;
}

void UBotanicusOrderCatalogWidget::RebuildSearchSuggestions()
{
	SearchResults->ClearChildren();
	SearchResultButtons.Reset();
	SearchResults->ScrollToStart();
	if (SearchMatches.IsEmpty())
	{
		SearchResults->AddSlot().Padding(10.0f, 8.0f)
		[
			SNew(STextBlock)
			.Text(NSLOCTEXT("BotanicusOrders", "SearchNoResults", "Aucun article trouvé"))
			.ColorAndOpacity(CommandCream)
		];
		return;
	}

	static const FButtonStyle ResultStyle = FButtonStyle()
		.SetNormal(FSlateNoResource())
		.SetHovered(FSlateRoundedBoxBrush(CommandRowGreen, 4.0f))
		.SetPressed(FSlateRoundedBoxBrush(CommandGreen, 4.0f));
	static const FSlateRoundedBoxBrush SelectedStyle(CommandRowGreen, 4.0f, CommandGold, 1.0f);
	const int32 Limit = FMath::Clamp(GetDefault<UBotanicusCommandPanelSettings>()->MaxSearchSuggestions, 1, 12);
	const int32 Count = bShowingAllSearchResults ? SearchMatches.Num() : FMath::Min(SearchMatches.Num(), Limit);
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const FBotanicusCommandItem& Item = CatalogIndex.Items[SearchMatches[Index]];
		const auto Button =
			SNew(SButton)
			.ButtonStyle(&ResultStyle)
			.IsFocusable(false)
			.ContentPadding(FMargin(0.0f))
			.OnClicked_UObject(this, &UBotanicusOrderCatalogWidget::NavigateToSearchResult, Index)
			[
				SNew(SBorder)
				.BorderImage_Lambda([this, Index]() -> const FSlateBrush*
				{
					return SelectedSearchResult == Index ? &SelectedStyle : FStyleDefaults::GetNoBrush();
				})
				.Padding(FMargin(9.0f, 4.0f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock).Text(Item.Name).ColorAndOpacity(CommandCream)
						.Font(FCoreStyle::GetDefaultFontStyle("Bold", 13))
						.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock).Text(Item.Path).ColorAndOpacity(CommandGold)
						.Font(FCoreStyle::GetDefaultFontStyle("Regular", 10))
						.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
					]
				]
			];
		SearchResults->AddSlot()[Button];
		SearchResultButtons.Add(Button);
	}
}

void UBotanicusOrderCatalogWidget::ShowSearchSuggestions()
{
	RebuildSearchSuggestions();
	if (!SearchAnchor->IsOpen())
	{
		SearchAnchor->SetIsOpen(true, false);
	}
}

void UBotanicusOrderCatalogWidget::CloseSearchSuggestions()
{
	SelectedSearchResult = INDEX_NONE;
	bShowingAllSearchResults = false;
	if (SearchAnchor && SearchAnchor->IsOpen())
	{
		SearchAnchor->SetIsOpen(false, false);
	}
}

void UBotanicusOrderCatalogWidget::HandleSearchTextChanged(const FText& Text)
{
	SelectedSearchResult = INDEX_NONE;
	bShowingAllSearchResults = false;
	const FString Query = Text.ToString().TrimStartAndEnd();
	if (Query.IsEmpty() || GetVisibility() != ESlateVisibility::Visible)
	{
		SearchMatches.Reset();
		CloseSearchSuggestions();
		return;
	}
	SearchMatches = CatalogIndex.Search(Text, bCarnivoreSectionUnlocked);
	ShowSearchSuggestions();
}

FReply UBotanicusOrderCatalogWidget::HandleSearchKeyDown(const FGeometry&, const FKeyEvent& Event)
{
	const FKey Key = Event.GetKey();
	if (Key == EKeys::Escape)
	{
		if (SearchAnchor->IsOpen())
		{
			CloseSearchSuggestions();
		}
		else
		{
			HandleCloseClicked();
		}
		return FReply::Handled();
	}
	if (SearchInput->GetText().ToString().TrimStartAndEnd().IsEmpty())
	{
		return FReply::Unhandled();
	}
	if (Key == EKeys::Enter)
	{
		if (SearchAnchor->IsOpen() && SearchResultButtons.IsValidIndex(SelectedSearchResult))
		{
			return NavigateToSearchResult(SelectedSearchResult);
		}
		bShowingAllSearchResults = true;
		ShowSearchSuggestions();
		return FReply::Handled();
	}
	if (Key == EKeys::Up || Key == EKeys::Down)
	{
		if (!SearchAnchor->IsOpen())
		{
			ShowSearchSuggestions();
		}
		const int32 Count = SearchResultButtons.Num();
		if (Count > 0)
		{
			const int32 Direction = Key == EKeys::Up ? -1 : 1;
			SelectedSearchResult = SelectedSearchResult == INDEX_NONE
				? (Direction > 0 ? 0 : Count - 1)
				: (SelectedSearchResult + Direction + Count) % Count;
			SearchResults->ScrollDescendantIntoView(SearchResultButtons[SelectedSearchResult], false);
		}
		return FReply::Handled();
	}
	return FReply::Unhandled();
}

FReply UBotanicusOrderCatalogWidget::HandleClearSearch()
{
	SearchInput->SetText(FText::GetEmpty());
	CloseSearchSuggestions();
	return FReply::Handled().SetUserFocus(SearchInput.ToSharedRef(), EFocusCause::SetDirectly);
}

FReply UBotanicusOrderCatalogWidget::NavigateToSearchResult(int32 ResultIndex)
{
	if (!SearchMatches.IsValidIndex(ResultIndex))
	{
		return FReply::Handled();
	}
	const FBotanicusCommandItem& Item = CatalogIndex.Items[SearchMatches[ResultIndex]];
	if (!CatalogIndex.IsVisible(Item, UBotanicusPlantSubsystem::AreCarnivoresUnlocked(GetWorld())))
	{
		Refresh();
		return FReply::Handled();
	}
	if (!Item.Section.IsNone())
	{
		ExpandedSections.Add(Item.Section);
	}
	const FName ItemKey = Item.Definition.ItemKey;
	BotanicusController->NotifyOrderCatalogButtonPressed();
	SelectTab(Item.Tab);
	if (auto* Row = RowsByItem.FindRef(ItemKey).Get(); Row && ItemsScroll)
	{
		Row->SetSearchHighlight(true);
		HighlightedRow = Row;
		HighlightTimeRemaining = 2.5f;
		ItemsScroll->ScrollWidgetIntoView(Row, true, EDescendantScrollDestination::Center, 8.0f);
	}
	return FReply::Handled();
}

void UBotanicusOrderCatalogWidget::HandleCatalogVisibilityChanged(ESlateVisibility InVisibility)
{
	if (InVisibility != ESlateVisibility::Visible && SearchInput)
	{
		SearchInput->SetText(FText::GetEmpty());
		CloseSearchSuggestions();
		if (HighlightedRow.IsValid())
		{
			HighlightedRow->SetSearchHighlight(false);
			HighlightedRow.Reset();
		}
	}
}

void UBotanicusOrderCatalogWidget::NativeTick(
	const FGeometry& MyGeometry,
	float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	RefreshAccumulator += InDeltaTime;
	if (RefreshAccumulator >= 0.2f)
	{
		RefreshAccumulator = 0.0f;
		Refresh();
	}
	if (HighlightTimeRemaining > 0.0f)
	{
		HighlightTimeRemaining -= InDeltaTime;
		if (HighlightTimeRemaining <= 0.0f && HighlightedRow.IsValid())
		{
			HighlightedRow->SetSearchHighlight(false);
			HighlightedRow.Reset();
		}
	}
	SyncCatalogScrollbar();
}

void UBotanicusOrderCatalogWidget::BuildLayout()
{
	const UBotanicusCommandPanelSettings* Layout =
		GetDefault<UBotanicusCommandPanelSettings>();
	UCanvasPanel* StyledRoot = WidgetTree->ConstructWidget<UCanvasPanel>(
		UCanvasPanel::StaticClass(),
		TEXT("OrderCatalogRoot"));
	WidgetTree->RootWidget = StyledRoot;

	UImage* Frame = MakeCommandImage(
		WidgetTree,
		TEXT("T_Command_Frame"),
		FVector2D(1672.0f, 941.0f));
	UCanvasPanelSlot* FrameSlot = StyledRoot->AddChildToCanvas(Frame);
	FrameSlot->SetAnchors(FAnchors(0.0f, 0.0f, 1.0f, 1.0f));
	FrameSlot->SetOffsets(FMargin(0.0f));

	UBorder* StyledPanel = WidgetTree->ConstructWidget<UBorder>();
	StyledPanel->SetBrushColor(FLinearColor::White);
	if (UTexture2D* ShopPanel =
		LoadCommandTexture(TEXT("T_Command_ShopPanel")))
	{
		StyledPanel->SetBrushFromTexture(ShopPanel);
	}
	StyledPanel->SetPadding(FMargin(14.0f, 10.0f));
	UCanvasPanelSlot* StyledPanelSlot =
		StyledRoot->AddChildToCanvas(StyledPanel);
	StyledPanelSlot->SetAnchors(FAnchors(
		Layout->ScreenMinAnchor.X,
		Layout->ScreenMinAnchor.Y,
		Layout->ScreenMaxAnchor.X,
		Layout->ScreenMaxAnchor.Y));
	StyledPanelSlot->SetOffsets(FMargin(0.0f));

	UVerticalBox* StyledColumn =
		WidgetTree->ConstructWidget<UVerticalBox>();
	StyledPanel->AddChild(StyledColumn);

	UBorder* HeaderSurface = WidgetTree->ConstructWidget<UBorder>();
	HeaderSurface->SetBrushColor(
		FLinearColor(0.025f, 0.125f, 0.075f, 0.98f));
	HeaderSurface->SetPadding(FMargin(10.0f, 5.0f));
	UVerticalBoxSlot* StyledHeaderSlot =
		StyledColumn->AddChildToVerticalBox(HeaderSurface);
	StyledHeaderSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 6.0f));
	UHorizontalBox* StyledHeader =
		WidgetTree->ConstructWidget<UHorizontalBox>();
	HeaderSurface->AddChild(StyledHeader);

	UImage* Logo = MakeCommandImage(
		WidgetTree, TEXT("T_Command_Nature"), Layout->Logo.Size);
	ApplyLayoutOffset(Logo, Layout->Logo.Offset);
	UHorizontalBoxSlot* LogoSlot =
		StyledHeader->AddChildToHorizontalBox(
			WrapAtSize(
				WidgetTree,
				Logo,
				Layout->Logo.Size.X,
				Layout->Logo.Size.Y));
	LogoSlot->SetVerticalAlignment(VAlign_Center);
	LogoSlot->SetPadding(FMargin(0.0f, 0.0f, 10.0f, 0.0f));

	UVerticalBox* TitleColumn =
		WidgetTree->ConstructWidget<UVerticalBox>();
	ApplyLayoutOffset(TitleColumn, Layout->TitleOffset);
	UTextBlock* StyledTitle = WidgetTree->ConstructWidget<UTextBlock>();
	StyledTitle->SetText(
		NSLOCTEXT("BotanicusOrders", "CatalogTitle", "PANNEAU DE COMMANDE"));
	StyledTitle->SetColorAndOpacity(FSlateColor(CommandCream));
	SetTextSize(StyledTitle, 25);
	TitleColumn->AddChildToVerticalBox(StyledTitle);
	UTextBlock* Subtitle = WidgetTree->ConstructWidget<UTextBlock>();
	Subtitle->SetText(NSLOCTEXT(
		"BotanicusOrders",
		"CatalogSubtitle",
		"TERMINAL DE GESTION - BOTANICUS"));
	Subtitle->SetColorAndOpacity(FSlateColor(CommandGold));
	SetTextSize(Subtitle, 10);
	TitleColumn->AddChildToVerticalBox(Subtitle);
	UHorizontalBoxSlot* StyledTitleSlot =
		StyledHeader->AddChildToHorizontalBox(TitleColumn);
	StyledTitleSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	StyledTitleSlot->SetVerticalAlignment(VAlign_Center);

	auto MakeHeaderCard = [this, StyledHeader](
		const TCHAR* IconAsset,
		const TCHAR* BackgroundAsset,
		TObjectPtr<UTextBlock>& ValueLabel,
		const FText& Caption,
		const FBotanicusCommandElementLayout& ElementLayout)
	{
		UOverlay* Card = WidgetTree->ConstructWidget<UOverlay>();
		ApplyLayoutOffset(Card, ElementLayout.Offset);
		UImage* CardBackground = MakeCommandImage(
			WidgetTree, BackgroundAsset, ElementLayout.Size);
		Card->AddChildToOverlay(CardBackground);
		UHorizontalBox* CardRow = WidgetTree->ConstructWidget<UHorizontalBox>();
		CardRow->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		UImage* CardIcon = MakeCommandImage(
			WidgetTree, IconAsset, FVector2D(28.0f, 28.0f));
		UHorizontalBoxSlot* CardIconSlot =
			CardRow->AddChildToHorizontalBox(
				WrapAtSize(WidgetTree, CardIcon, 28.0f, 28.0f));
		CardIconSlot->SetVerticalAlignment(VAlign_Center);
		CardIconSlot->SetPadding(FMargin(0.0f, 0.0f, 7.0f, 0.0f));
		UVerticalBox* Copy = WidgetTree->ConstructWidget<UVerticalBox>();
		ValueLabel = WidgetTree->ConstructWidget<UTextBlock>();
		ValueLabel->SetColorAndOpacity(FSlateColor(CommandCream));
		SetTextSize(ValueLabel, 13);
		Copy->AddChildToVerticalBox(ValueLabel);
		UTextBlock* CardCaption = WidgetTree->ConstructWidget<UTextBlock>();
		CardCaption->SetText(Caption);
		CardCaption->SetColorAndOpacity(FSlateColor(CommandGold));
		SetTextSize(CardCaption, 8);
		Copy->AddChildToVerticalBox(CardCaption);
		CardRow->AddChildToHorizontalBox(Copy)->SetVerticalAlignment(VAlign_Center);
		UOverlaySlot* CardRowSlot = Card->AddChildToOverlay(CardRow);
		CardRowSlot->SetHorizontalAlignment(HAlign_Center);
		CardRowSlot->SetVerticalAlignment(VAlign_Center);
		UHorizontalBoxSlot* CardSlot =
			StyledHeader->AddChildToHorizontalBox(
				WrapAtSize(
					WidgetTree,
					Card,
					ElementLayout.Size.X,
					ElementLayout.Size.Y));
		CardSlot->SetVerticalAlignment(VAlign_Center);
		CardSlot->SetPadding(FMargin(5.0f, 0.0f));
	};

	MakeHeaderCard(
		TEXT("T_Command_CreditCoin"),
		TEXT("T_Command_CreditsBackground"),
		FundsLabel,
		NSLOCTEXT("BotanicusOrders", "CreditsCaption", "CREDITS"),
		Layout->Credits);
	UHorizontalBoxSlot* SearchSlot = StyledHeader->AddChildToHorizontalBox(
		WrapAtSize(WidgetTree, BuildSearchBar(), Layout->Search.Size.X, Layout->Search.Size.Y));
	SearchSlot->SetVerticalAlignment(VAlign_Center);
	SearchSlot->SetPadding(FMargin(8.0f, 0.0f));

	MakeHeaderCard(
		TEXT("T_Command_Level"),
		TEXT("T_Command_LevelBackground"),
		LevelLabel,
		NSLOCTEXT("BotanicusOrders", "LevelCaption", "BOUTIQUE"),
		Layout->Level);

	UButton* StyledCloseButton = WidgetTree->ConstructWidget<UButton>();
	ApplyTextureButtonStyle(
		StyledCloseButton,
		TEXT("T_Command_CloseNormal"),
		TEXT("T_Command_ClosePressed"),
		Layout->CloseButton.Size);
	ApplyLayoutOffset(StyledCloseButton, Layout->CloseButton.Offset);
	AddIconAndText(
		WidgetTree,
		StyledCloseButton,
		TEXT("T_Command_Close"),
		NSLOCTEXT("BotanicusOrders", "Close", "FERMER"),
		25.0f,
		13);
	UHorizontalBoxSlot* StyledCloseSlot =
		StyledHeader->AddChildToHorizontalBox(
			WrapAtSize(
				WidgetTree,
				StyledCloseButton,
				Layout->CloseButton.Size.X,
				Layout->CloseButton.Size.Y));
	StyledCloseSlot->SetVerticalAlignment(VAlign_Center);
	StyledCloseSlot->SetPadding(FMargin(5.0f, 0.0f, 0.0f, 0.0f));
	StyledCloseButton->OnClicked.AddDynamic(
		this, &UBotanicusOrderCatalogWidget::HandleCloseClicked);

	UBorder* TabsSurface = WidgetTree->ConstructWidget<UBorder>();
	TabsSurface->SetBrushColor(
		FLinearColor(0.020f, 0.105f, 0.060f, 0.99f));
	TabsSurface->SetPadding(FMargin(5.0f, 5.0f));
	UVerticalBoxSlot* StyledTabsSlot =
		StyledColumn->AddChildToVerticalBox(TabsSurface);
	StyledTabsSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 6.0f));
	UHorizontalBox* StyledTabs =
		WidgetTree->ConstructWidget<UHorizontalBox>();
	TabsSurface->AddChild(StyledTabs);

	auto AddStyledTab = [this, StyledTabs, Layout](
		const TCHAR* IconAsset, const FText& Label) -> UButton*
	{
		UButton* Button = WidgetTree->ConstructWidget<UButton>();
		MakeButtonChromeInvisible(Button);
		Button->SetToolTipText(Label);
		ApplyLayoutOffset(Button, Layout->Tab.Offset);
		UOverlay* TabOverlay = WidgetTree->ConstructWidget<UOverlay>();
		UImage* TabBackground = MakeCommandImage(
			WidgetTree,
			TEXT("T_Command_TabBackground"),
			Layout->Tab.Size);
		TabBackground->SetColorAndOpacity(FLinearColor::White);
		TabOverlay->AddChildToOverlay(TabBackground);
		UImage* TabIcon = MakeCommandImage(
			WidgetTree,
			IconAsset,
			FVector2D(Layout->TabIconSize, Layout->TabIconSize));
		TabIcon->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		UOverlaySlot* TabContentSlot = TabOverlay->AddChildToOverlay(
			WrapAtSize(
				WidgetTree, TabIcon, Layout->TabIconSize,
				Layout->TabIconSize));
		TabContentSlot->SetHorizontalAlignment(HAlign_Center);
		TabContentSlot->SetVerticalAlignment(VAlign_Center);
		Button->AddChild(WrapAtSize(
			WidgetTree,
			TabOverlay,
			Layout->Tab.Size.X,
			Layout->Tab.Size.Y));
		UHorizontalBoxSlot* Slot =
			StyledTabs->AddChildToHorizontalBox(Button);
		Slot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		Slot->SetPadding(FMargin(2.0f));
		TabButtons.Add(Button);
		return Button;
	};

	UButton* StyledSeedsButton = AddStyledTab(
		TEXT("T_Command_TabSeeds"),
		FBotanicusOrderCatalogIndex::GetTabLabel(EBotanicusCommandPanelTab::Seeds));
	StyledSeedsButton->OnClicked.AddDynamic(
		this, &UBotanicusOrderCatalogWidget::HandleSeedsTabClicked);
	UButton* StyledToolsButton = AddStyledTab(
		TEXT("T_Command_TabTools"),
		FBotanicusOrderCatalogIndex::GetTabLabel(EBotanicusCommandPanelTab::GardeningTools));
	StyledToolsButton->OnClicked.AddDynamic(
		this, &UBotanicusOrderCatalogWidget::HandleToolsTabClicked);
	UButton* StyledCareButton = AddStyledTab(
		TEXT("T_Command_TabCare"),
		FBotanicusOrderCatalogIndex::GetTabLabel(EBotanicusCommandPanelTab::CareAndMaintenance));
	StyledCareButton->OnClicked.AddDynamic(
		this, &UBotanicusOrderCatalogWidget::HandleCareAndMaintenanceTabClicked);
	UButton* StyledPreparationButton = AddStyledTab(
		TEXT("T_Command_Preparation"),
		FBotanicusOrderCatalogIndex::GetTabLabel(EBotanicusCommandPanelTab::Preparation));
	StyledPreparationButton->OnClicked.AddDynamic(
		this, &UBotanicusOrderCatalogWidget::HandlePreparationTabClicked);
	UButton* StyledSalesButton = AddStyledTab(
		TEXT("T_Command_TabSales"),
		FBotanicusOrderCatalogIndex::GetTabLabel(EBotanicusCommandPanelTab::Sales));
	StyledSalesButton->OnClicked.AddDynamic(
		this, &UBotanicusOrderCatalogWidget::HandleSalesTabClicked);
	UButton* StyledBuildingsButton = AddStyledTab(
		TEXT("T_Command_TabBuildings"),
		FBotanicusOrderCatalogIndex::GetTabLabel(EBotanicusCommandPanelTab::Buildings));
	StyledBuildingsButton->OnClicked.AddDynamic(
		this, &UBotanicusOrderCatalogWidget::HandleBuildingsTabClicked);

	UHorizontalBox* MainArea = WidgetTree->ConstructWidget<UHorizontalBox>();
	UVerticalBoxSlot* MainAreaSlot =
		StyledColumn->AddChildToVerticalBox(MainArea);
	MainAreaSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));

	UBorder* CatalogBorder = WidgetTree->ConstructWidget<UBorder>();
	CatalogBorder->SetBrushColor(FLinearColor(0.018f, 0.085f, 0.048f, 0.99f));
	CatalogBorder->SetPadding(FMargin(8.0f));
	UHorizontalBoxSlot* CatalogBorderSlot =
		MainArea->AddChildToHorizontalBox(CatalogBorder);
	CatalogBorderSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	CatalogBorderSlot->SetPadding(FMargin(0.0f, 0.0f, 8.0f, 0.0f));

	UOverlay* ItemsOverlay = WidgetTree->ConstructWidget<UOverlay>();
	CatalogBorder->AddChild(ItemsOverlay);
	ItemsScroll = WidgetTree->ConstructWidget<UScrollBox>();
	ItemsScroll->SetScrollBarVisibility(ESlateVisibility::Collapsed);
	ItemsScroll->OnUserScrolled.AddDynamic(
		this,
		&UBotanicusOrderCatalogWidget::HandleCatalogScrollChanged);
	ItemsBox = WidgetTree->ConstructWidget<UVerticalBox>();
	ItemsScroll->AddChild(ItemsBox);
	UOverlaySlot* ItemsScrollSlot =
		ItemsOverlay->AddChildToOverlay(ItemsScroll);
	ItemsScrollSlot->SetHorizontalAlignment(HAlign_Fill);
	ItemsScrollSlot->SetVerticalAlignment(VAlign_Fill);
	ItemsScrollSlot->SetPadding(FMargin(0.0f, 0.0f, 31.0f, 0.0f));
	UVerticalBox* CatalogScrollControls =
		WidgetTree->ConstructWidget<UVerticalBox>();
	UButton* ScrollUpButton = WidgetTree->ConstructWidget<UButton>();
	ScrollUpButton->SetBackgroundColor(FLinearColor::Transparent);
	UImage* ScrollUpImage = MakeCommandImage(
		WidgetTree, TEXT("T_Command_ScrollArrow"), FVector2D(22.0f, 22.0f));
	ScrollUpImage->SetRenderTransformAngle(180.0f);
	ScrollUpButton->AddChild(ScrollUpImage);
	CatalogScrollControls->AddChildToVerticalBox(
		WrapAtSize(WidgetTree, ScrollUpButton, 24.0f, 24.0f));
	ScrollUpButton->OnClicked.AddDynamic(
		this, &UBotanicusOrderCatalogWidget::HandleCatalogScrollUpClicked);

	CatalogScrollSlider = WidgetTree->ConstructWidget<USlider>();
	CatalogScrollSlider->SetOrientation(Orient_Vertical);
	CatalogScrollSlider->SetMinValue(0.0f);
	CatalogScrollSlider->SetMaxValue(1.0f);
	CatalogScrollSlider->SetStepSize(0.01f);
	CatalogScrollSlider->SetIndentHandle(false);
	CatalogScrollSlider->SetSliderBarColor(FLinearColor(0.03f, 0.13f, 0.07f, 1.0f));
	CatalogScrollSlider->SetSliderHandleColor(FLinearColor::White);
	FSliderStyle SliderStyle = CatalogScrollSlider->GetWidgetStyle();
	if (UTexture2D* ThumbTexture = LoadCommandTexture(TEXT("T_Command_ScrollThumb")))
	{
		FSlateBrush ThumbBrush;
		ThumbBrush.SetResourceObject(ThumbTexture);
		// Slate rotates a vertical slider's thumb by 90 degrees.
		ThumbBrush.ImageSize = FVector2D(76.0f, 22.0f);
		ThumbBrush.DrawAs = ESlateBrushDrawType::Image;
		SliderStyle.SetNormalThumbImage(ThumbBrush);
		SliderStyle.SetHoveredThumbImage(ThumbBrush);
		SliderStyle.SetDisabledThumbImage(ThumbBrush);
	}
	FSlateBrush InvisibleBar;
	InvisibleBar.DrawAs = ESlateBrushDrawType::NoDrawType;
	InvisibleBar.ImageSize = FVector2D(1.0f, 1.0f);
	SliderStyle.SetNormalBarImage(InvisibleBar);
	SliderStyle.SetHoveredBarImage(InvisibleBar);
	SliderStyle.SetDisabledBarImage(InvisibleBar);
	SliderStyle.BarThickness = 2.0f;
	CatalogScrollSlider->SetWidgetStyle(SliderStyle);
	CatalogScrollSlider->OnValueChanged.AddDynamic(
		this, &UBotanicusOrderCatalogWidget::HandleCatalogSliderChanged);
	UOverlay* SliderOverlay = WidgetTree->ConstructWidget<UOverlay>();
	UImage* SliderTrack = MakeCommandImage(
		WidgetTree,
		TEXT("T_Command_ScrollTrack"),
		FVector2D(24.0f, 366.0f));
	SliderOverlay->AddChildToOverlay(SliderTrack);
	UOverlaySlot* FunctionalSliderSlot =
		SliderOverlay->AddChildToOverlay(CatalogScrollSlider);
	FunctionalSliderSlot->SetHorizontalAlignment(HAlign_Fill);
	FunctionalSliderSlot->SetVerticalAlignment(VAlign_Fill);
	UVerticalBoxSlot* SliderSlot =
		CatalogScrollControls->AddChildToVerticalBox(
			WrapAtSize(WidgetTree, SliderOverlay, 24.0f, 366.0f));
	SliderSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));

	UButton* ScrollDownButton = WidgetTree->ConstructWidget<UButton>();
	ScrollDownButton->SetBackgroundColor(FLinearColor::Transparent);
	ScrollDownButton->AddChild(MakeCommandImage(
		WidgetTree, TEXT("T_Command_ScrollArrow"), FVector2D(22.0f, 22.0f)));
	CatalogScrollControls->AddChildToVerticalBox(
		WrapAtSize(WidgetTree, ScrollDownButton, 24.0f, 24.0f));
	ScrollDownButton->OnClicked.AddDynamic(
		this, &UBotanicusOrderCatalogWidget::HandleCatalogScrollDownClicked);
	UOverlaySlot* CatalogScrollSlot =
		ItemsOverlay->AddChildToOverlay(
			WrapAtSize(
				WidgetTree,
				CatalogScrollControls,
				Layout->Scrollbar.Size.X,
				Layout->Scrollbar.Size.Y));
	ApplyLayoutOffset(CatalogScrollControls, Layout->Scrollbar.Offset);
	CatalogScrollSlot->SetHorizontalAlignment(HAlign_Right);
	CatalogScrollSlot->SetVerticalAlignment(VAlign_Center);
	CatalogScrollSlot->SetPadding(FMargin(0.0f, 0.0f, 2.0f, 0.0f));

	UBorder* DeliveryBorder = WidgetTree->ConstructWidget<UBorder>();
	DeliveryBorder->SetBrushColor(FLinearColor(0.025f, 0.115f, 0.066f, 0.99f));
	DeliveryBorder->SetPadding(FMargin(9.0f));
	USizeBox* DeliverySize = WrapAtSize(
		WidgetTree, DeliveryBorder, Layout->DeliveryPanelWidth, 1.0f);
	ApplyLayoutOffset(DeliveryBorder, Layout->DeliveryPanelOffset);
	DeliverySize->ClearHeightOverride();
	UHorizontalBoxSlot* DeliverySlot =
		MainArea->AddChildToHorizontalBox(DeliverySize);
	DeliverySlot->SetVerticalAlignment(VAlign_Fill);

	UVerticalBox* DeliveryColumn =
		WidgetTree->ConstructWidget<UVerticalBox>();
	DeliveryBorder->AddChild(DeliveryColumn);
	UHorizontalBox* DeliveryHeader =
		WidgetTree->ConstructWidget<UHorizontalBox>();
	UImage* DeliveryIcon = MakeCommandImage(
		WidgetTree, TEXT("T_Command_Sales"), FVector2D(28.0f, 28.0f));
	DeliveryHeader->AddChildToHorizontalBox(
		WrapAtSize(WidgetTree, DeliveryIcon, 28.0f, 28.0f));
	UTextBlock* DeliveryTitle = WidgetTree->ConstructWidget<UTextBlock>();
	DeliveryTitle->SetText(NSLOCTEXT(
		"BotanicusOrders", "DeliveryTitle", "LIVRAISONS EN COURS"));
	DeliveryTitle->SetColorAndOpacity(FSlateColor(CommandCream));
	DeliveryTitle->SetMargin(FMargin(7.0f, 0.0f));
	SetTextSize(DeliveryTitle, 10);
	DeliveryHeader->AddChildToHorizontalBox(DeliveryTitle)->SetVerticalAlignment(VAlign_Center);
	DeliveryColumn->AddChildToVerticalBox(DeliveryHeader);

	PendingOrdersLabel = WidgetTree->ConstructWidget<UTextBlock>();
	PendingOrdersLabel->SetColorAndOpacity(
		FSlateColor(FLinearColor(0.70f, 0.79f, 0.60f, 1.0f)));
	PendingOrdersLabel->SetAutoWrapText(true);
	PendingOrdersLabel->SetMargin(FMargin(0.0f, 8.0f));
	SetTextSize(PendingOrdersLabel, 9);
	DeliveryColumn->AddChildToVerticalBox(PendingOrdersLabel);
	UScrollBox* DeliveryScroll = WidgetTree->ConstructWidget<UScrollBox>();
	DeliveryScroll->SetScrollBarVisibility(ESlateVisibility::Collapsed);
	UVerticalBoxSlot* DeliveryScrollSlot =
		DeliveryColumn->AddChildToVerticalBox(DeliveryScroll);
	DeliveryScrollSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	PendingOrdersBox = WidgetTree->ConstructWidget<UVerticalBox>();
	DeliveryScroll->AddChild(PendingOrdersBox);

	RefreshTabButtons();
}

void UBotanicusOrderCatalogWidget::RebuildItemRows()
{
	if (!ItemsBox || !BotanicusController)
	{
		return;
	}

	ItemsBox->ClearChildren();
	ItemRows.Reset();
	RowsByItem.Reset();
	VisibleSections.Reset();
	MainShopUpgradeRow = nullptr;
	WorkbenchUpgradeRow = nullptr;
	if (ActiveTab == EBotanicusCommandPanelTab::Buildings)
	{
		MainShopUpgradeRow =
			CreateWidget<UBotanicusMainShopUpgradeRowWidget>(
				GetOwningPlayer(),
				UBotanicusMainShopUpgradeRowWidget::StaticClass());
		if (MainShopUpgradeRow)
		{
			MainShopUpgradeRow->InitializeRow(BotanicusController);
			UVerticalBoxSlot* ShopRowSlot =
				ItemsBox->AddChildToVerticalBox(MainShopUpgradeRow);
			ShopRowSlot->SetPadding(
				FMargin(0.0f, 0.0f, 0.0f, 12.0f));
		}
		return;
	}

	const auto AddItemRow = [this](UVerticalBox* Container, const FBotanicusCommandItem& Item)
	{
		auto* Row = CreateWidget<UBotanicusOrderItemRowWidget>(GetOwningPlayer());
		if (Row)
		{
			Row->InitializeRow(BotanicusController, Item.Definition,
				Item.Tab == EBotanicusCommandPanelTab::Seeds, Item.Element);
			Container->AddChildToVerticalBox(Row)->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 7.0f));
			ItemRows.Add(Row);
			RowsByItem.Add(Item.Definition.ItemKey, Row);
		}
	};

	TMap<FName, TArray<const FBotanicusCommandItem*>> ItemsBySection;
	for (const FBotanicusCommandItem& Item : CatalogIndex.Items)
	{
		if (Item.Tab == ActiveTab && CatalogIndex.IsVisible(Item, bCarnivoreSectionUnlocked))
		{
			ItemsBySection.FindOrAdd(Item.Section).Add(&Item);
		}
	}
	for (const FBotanicusCommandSection& Section : CatalogIndex.Sections)
	{
		if (Section.Tab != ActiveTab)
		{
			continue;
		}
		const auto* Items = ItemsBySection.Find(Section.Key);
		if (!Items && Section.Key == TEXT("SeedCarnivores") && !bCarnivoreSectionUnlocked)
		{
			continue;
		}
		UVerticalBox* Body = AddSection(Section, Items ? Items->Num() : 0);
		if (Items)
		{
			for (const FBotanicusCommandItem* Item : *Items)
			{
				AddItemRow(Body, *Item);
			}
		}
	}
	if (const auto* StandaloneItems = ItemsBySection.Find(NAME_None))
	{
		for (const FBotanicusCommandItem* Item : *StandaloneItems)
		{
			AddItemRow(ItemsBox, *Item);
		}
	}
}

UVerticalBox* UBotanicusOrderCatalogWidget::AddSection(const FBotanicusCommandSection& Section, int32 Count)
{
	auto* Area = WidgetTree->ConstructWidget<UExpandableArea>();
	Area->SetBorderBrush(FSlateRoundedBoxBrush(CommandGreen, 5.0f, CommandGold, 1.0f));
	Area->SetHeaderPadding(FMargin(12.0f, 7.0f));
	Area->SetAreaPadding(FMargin(4.0f, 5.0f, 4.0f, 0.0f));

	auto* Header = WidgetTree->ConstructWidget<UHorizontalBox>();
	Header->SetVisibility(ESlateVisibility::HitTestInvisible);
	if (UTexture2D* Icon = Section.Icon.LoadSynchronous())
	{
		auto* Image = WidgetTree->ConstructWidget<UImage>();
		Image->SetBrushFromTexture(Icon);
		Header->AddChildToHorizontalBox(WrapAtSize(WidgetTree, Image, 20.0f, 20.0f))
			->SetPadding(FMargin(0.0f, 0.0f, 8.0f, 0.0f));
	}
	auto* Label = WidgetTree->ConstructWidget<UTextBlock>();
	Label->SetText(FText::Format(NSLOCTEXT("BotanicusOrders", "SectionCount", "{0}  ({1})"),
		Section.Label, FText::AsNumber(Count)));
	Label->SetColorAndOpacity(FSlateColor(CommandCream));
	SetTextSize(Label, 15);
	Header->AddChildToHorizontalBox(Label)->SetVerticalAlignment(VAlign_Center);

	auto* Body = WidgetTree->ConstructWidget<UVerticalBox>();
	Area->SetContentForSlot(TEXT("Header"), Header);
	Area->SetContentForSlot(TEXT("Body"), Body);
	Area->SetIsExpanded(ExpandedSections.Contains(Section.Key));
	VisibleSections.Add(Area, Section.Key);
	Area->OnExpansionChanged.AddDynamic(this, &UBotanicusOrderCatalogWidget::HandleSectionExpansionChanged);
	ItemsBox->AddChildToVerticalBox(Area)->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 7.0f));
	return Body;
}

void UBotanicusOrderCatalogWidget::HandleSectionExpansionChanged(UExpandableArea* Area, bool bExpanded)
{
	if (const FName* Key = VisibleSections.Find(Area))
	{
		if (bExpanded)
		{
			ExpandedSections.Add(*Key);
		}
		else
		{
			ExpandedSections.Remove(*Key);
		}
		BotanicusController->NotifyOrderCatalogButtonPressed();
	}
}

void UBotanicusOrderCatalogWidget::Refresh()
{
	const UBotanicusCommandPanelSettings* Layout =
		GetDefault<UBotanicusCommandPanelSettings>();
	if (!BotanicusController)
	{
		return;
	}

	const bool bUnlocked = UBotanicusPlantSubsystem::AreCarnivoresUnlocked(GetWorld());
	if (bCarnivoreSectionUnlocked != bUnlocked)
	{
		bCarnivoreSectionUnlocked = bUnlocked;
		if (ActiveTab == EBotanicusCommandPanelTab::Seeds)
		{
			RebuildItemRows();
		}
		if (SearchInput && SearchAnchor->IsOpen())
		{
			HandleSearchTextChanged(SearchInput->GetText());
		}
	}
	const int32 Funds = BotanicusController->GetAvailableFunds();
	const int32 DevelopmentLevel =
		BotanicusController->GetMainShopLevel();
	if (FundsLabel)
	{
		FundsLabel->SetText(
			FText::Format(
				NSLOCTEXT("BotanicusOrders", "Funds", "{0} crédits"),
				FText::AsNumber(Funds)));
	}
	for (UBotanicusOrderItemRowWidget* Row : ItemRows)
	{
		if (Row)
		{
			Row->RefreshAvailability(Funds);
		}
	}
	if (MainShopUpgradeRow)
	{
		MainShopUpgradeRow->RefreshProgress();
	}
	if (WorkbenchUpgradeRow)
	{
		WorkbenchUpgradeRow->RefreshProgress();
	}
	if (LevelLabel)
	{
		LevelLabel->SetText(
			FText::Format(
				NSLOCTEXT(
					"BotanicusOrders",
					"ShopLevel",
					"NIVEAU {0}"),
				FText::AsNumber(DevelopmentLevel)));
		LevelLabel->SetVisibility(ESlateVisibility::HitTestInvisible);
	}

	if (!PendingOrdersLabel)
	{
		return;
	}
	const TArray<FBotanicusPendingOrder>& Orders =
		BotanicusController->GetPendingOrders();
	if (Orders.Num() == 0)
	{
		if (PendingOrdersBox && PendingOrderCardIds.Num() > 0)
		{
			PendingOrdersBox->ClearChildren();
			PendingOrderCardIds.Reset();
			PendingOrderTimeLabels.Reset();
			PendingOrderProgressBars.Reset();
		}
		PendingOrdersLabel->SetText(
			NSLOCTEXT(
				"BotanicusOrders",
				"NoPendingOrders",
				"Aucune livraison en attente."));
		return;
	}

	const UWorld* World = GetWorld();
	const AGameStateBase* GameState =
		World ? World->GetGameState() : nullptr;
	const float ServerTime = GameState
		? GameState->GetServerWorldTimeSeconds()
		: (World ? World->GetTimeSeconds() : 0.0f);
	if (PendingOrdersBox)
	{
		PendingOrdersLabel->SetText(
			FText::Format(
				NSLOCTEXT(
					"BotanicusOrders",
					"PendingCount",
					"{0} LIVRAISON(S) EN ROUTE"),
				FText::AsNumber(Orders.Num())));
		const UGameInstance* DeliveryGameInstance =
			BotanicusController->GetGameInstance();
		const UBotanicusItemCatalogSubsystem* DeliveryCatalog =
			DeliveryGameInstance
				? DeliveryGameInstance->GetSubsystem<
					UBotanicusItemCatalogSubsystem>()
				: nullptr;
		bool bMustRebuildCards =
			PendingOrderCardIds.Num() != Orders.Num();
		if (!bMustRebuildCards)
		{
			for (int32 Index = 0; Index < Orders.Num(); ++Index)
			{
				if (PendingOrderCardIds[Index] != Orders[Index].OrderId)
				{
					bMustRebuildCards = true;
					break;
				}
			}
		}

		if (bMustRebuildCards)
		{
			PendingOrdersBox->ClearChildren();
			PendingOrderCardIds.Reset();
			PendingOrderTimeLabels.Reset();
			PendingOrderProgressBars.Reset();

			for (const FBotanicusPendingOrder& Order : Orders)
			{
				UBorder* OrderCard = WidgetTree->ConstructWidget<UBorder>();
				OrderCard->SetBrushColor(
					FLinearColor(0.07f, 0.23f, 0.13f, 1.0f));
				OrderCard->SetPadding(FMargin(7.0f));
				UVerticalBoxSlot* CardSlot =
					PendingOrdersBox->AddChildToVerticalBox(OrderCard);
				CardSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 7.0f));

				UHorizontalBox* CardRow =
					WidgetTree->ConstructWidget<UHorizontalBox>();
				OrderCard->AddChild(CardRow);
				UVerticalBox* CardColumn =
					WidgetTree->ConstructWidget<UVerticalBox>();
				UHorizontalBoxSlot* CardCopySlot =
					CardRow->AddChildToHorizontalBox(CardColumn);
				CardCopySlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
				CardCopySlot->SetVerticalAlignment(VAlign_Center);
				UTextBlock* OrderName =
					WidgetTree->ConstructWidget<UTextBlock>();
				OrderName->SetText(Order.DisplayName);
				OrderName->SetColorAndOpacity(FSlateColor(CommandCream));
				OrderName->SetAutoWrapText(true);
				SetTextSize(OrderName, 10);
				CardColumn->AddChildToVerticalBox(OrderName);

				UTextBlock* OrderTime =
					WidgetTree->ConstructWidget<UTextBlock>();
				OrderTime->SetColorAndOpacity(FSlateColor(CommandGold));
				SetTextSize(OrderTime, 9);
				CardColumn->AddChildToVerticalBox(OrderTime);

				UProgressBar* Progress =
					WidgetTree->ConstructWidget<UProgressBar>();
				Progress->SetFillColorAndOpacity(
					FLinearColor(0.58f, 0.78f, 0.13f, 1.0f));
				UVerticalBoxSlot* ProgressSlot =
					CardColumn->AddChildToVerticalBox(
						WrapAtSize(WidgetTree, Progress, 146.0f, 7.0f));
				ProgressSlot->SetPadding(
					FMargin(0.0f, 5.0f, 0.0f, 0.0f));

				UImage* ParcelIcon = MakeCommandImage(
					WidgetTree,
					TEXT("T_Command_Parcel"),
					Layout->ParcelIcon.Size);
				ApplyLayoutOffset(ParcelIcon, Layout->ParcelIcon.Offset);
				UHorizontalBoxSlot* ParcelSlot =
					CardRow->AddChildToHorizontalBox(
						WrapAtSize(
							WidgetTree,
							ParcelIcon,
							Layout->ParcelIcon.Size.X,
							Layout->ParcelIcon.Size.Y));
				ParcelSlot->SetVerticalAlignment(VAlign_Center);
				ParcelSlot->SetPadding(
					FMargin(7.0f, 0.0f, 0.0f, 0.0f));

				PendingOrderCardIds.Add(Order.OrderId);
				PendingOrderTimeLabels.Add(OrderTime);
				PendingOrderProgressBars.Add(Progress);
			}
		}

		for (int32 Index = 0; Index < Orders.Num(); ++Index)
		{
			const FBotanicusPendingOrder& Order = Orders[Index];
			const float Remaining = FMath::Max(
				0.0f, Order.DeliveryServerTime - ServerTime);
			float TotalDuration = FMath::Max(0.1f, Remaining);
			if (DeliveryCatalog)
			{
				if (const FBotanicusItemDefinition* Definition =
					DeliveryCatalog->FindItem(Order.ItemKey))
				{
					TotalDuration = FMath::Max(
						0.1f, Definition->DeliveryDelaySeconds);
				}
			}
			if (PendingOrderTimeLabels.IsValidIndex(Index) &&
				PendingOrderTimeLabels[Index])
			{
				PendingOrderTimeLabels[Index]->SetText(
					FText::FromString(FString::Printf(
						TEXT("x%d  -  arrivée dans %.1f s"),
						Order.Quantity,
						Remaining)));
			}
			if (PendingOrderProgressBars.IsValidIndex(Index) &&
				PendingOrderProgressBars[Index])
			{
				PendingOrderProgressBars[Index]->SetPercent(FMath::Clamp(
					1.0f - Remaining / TotalDuration, 0.03f, 1.0f));
			}
		}
		return;
	}
	FString Summary = TEXT("EN LIVRAISON : ");
	for (int32 Index = 0; Index < Orders.Num(); ++Index)
	{
		const FBotanicusPendingOrder& Order = Orders[Index];
		const float Remaining =
			FMath::Max(0.0f, Order.DeliveryServerTime - ServerTime);
		if (Index > 0)
		{
			Summary += TEXT("   |   ");
		}
		Summary += FString::Printf(
			TEXT("%s x%d — %.1f s"),
			*Order.DisplayName.ToString(),
			Order.Quantity,
			Remaining);
	}
	PendingOrdersLabel->SetText(FText::FromString(Summary));
}

void UBotanicusOrderCatalogWidget::ShowBuildingTab()
{
	SelectTab(EBotanicusCommandPanelTab::Buildings);
}

void UBotanicusOrderCatalogWidget::SelectTab(
	EBotanicusCommandPanelTab NewTab)
{
	CloseSearchSuggestions();
	const bool bTabChanged = ActiveTab != NewTab;
	ActiveTab = NewTab;
	RefreshTabButtons();
	RebuildItemRows();
	if (bTabChanged && ItemsScroll)
	{
		ItemsScroll->ScrollToStart();
	}
	Refresh();
}

void UBotanicusOrderCatalogWidget::RefreshTabButtons()
{
	for (int32 Index = 0; Index < TabButtons.Num(); ++Index)
	{
		if (UButton* Button = TabButtons[Index])
		{
			Button->SetBackgroundColor(FLinearColor::White);
			Button->SetColorAndOpacity(
				Index == static_cast<int32>(ActiveTab)
					? FLinearColor(1.25f, 1.16f, 0.76f, 1.0f)
					: FLinearColor(0.78f, 0.78f, 0.74f, 1.0f));
		}
	}
}

void UBotanicusOrderCatalogWidget::SyncCatalogScrollbar()
{
	if (!ItemsScroll || !CatalogScrollSlider || bSyncingCatalogScrollbar)
	{
		return;
	}
	const float EndOffset = ItemsScroll->GetScrollOffsetOfEnd();
	const float NormalizedOffset = EndOffset > KINDA_SMALL_NUMBER
		? FMath::Clamp(ItemsScroll->GetScrollOffset() / EndOffset, 0.0f, 1.0f)
		: 0.0f;
	bSyncingCatalogScrollbar = true;
	CatalogScrollSlider->SetValue(NormalizedOffset);
	CatalogScrollSlider->SetIsEnabled(EndOffset > KINDA_SMALL_NUMBER);
	bSyncingCatalogScrollbar = false;
}

void UBotanicusOrderCatalogWidget::HandleCatalogScrollChanged(float CurrentOffset)
{
	SyncCatalogScrollbar();
}

void UBotanicusOrderCatalogWidget::HandleCatalogSliderPressed()
{
	if (BotanicusController)
		BotanicusController->NotifyOrderCatalogButtonPressed();
}

void UBotanicusOrderCatalogWidget::HandleCatalogSliderChanged(float Value)
{
	if (!ItemsScroll || bSyncingCatalogScrollbar)
	{
		return;
	}
	bSyncingCatalogScrollbar = true;
	ItemsScroll->SetScrollOffset(
		FMath::Clamp(Value, 0.0f, 1.0f) *
		ItemsScroll->GetScrollOffsetOfEnd());
	bSyncingCatalogScrollbar = false;
}

void UBotanicusOrderCatalogWidget::HandleCatalogScrollUpClicked()
{
	if (BotanicusController)
		BotanicusController->NotifyOrderCatalogButtonPressed();
	if (ItemsScroll)
	{
		ItemsScroll->SetScrollOffset(
			FMath::Max(0.0f, ItemsScroll->GetScrollOffset() - 160.0f));
	}
}

void UBotanicusOrderCatalogWidget::HandleCatalogScrollDownClicked()
{
	if (BotanicusController)
		BotanicusController->NotifyOrderCatalogButtonPressed();
	if (ItemsScroll)
	{
		ItemsScroll->SetScrollOffset(FMath::Min(
			ItemsScroll->GetScrollOffsetOfEnd(),
			ItemsScroll->GetScrollOffset() + 160.0f));
	}
}

void UBotanicusOrderCatalogWidget::HandleSeedsTabClicked()
{
	if (BotanicusController)
		BotanicusController->NotifyOrderCatalogButtonPressed();
	SelectTab(EBotanicusCommandPanelTab::Seeds);
}

void UBotanicusOrderCatalogWidget::HandleToolsTabClicked()
{
	if (BotanicusController)
		BotanicusController->NotifyOrderCatalogButtonPressed();
	SelectTab(EBotanicusCommandPanelTab::GardeningTools);
}

void UBotanicusOrderCatalogWidget::HandleCareAndMaintenanceTabClicked()
{
	if (BotanicusController)
		BotanicusController->NotifyOrderCatalogButtonPressed();
	SelectTab(EBotanicusCommandPanelTab::CareAndMaintenance);
}

void UBotanicusOrderCatalogWidget::
	HandlePreparationTabClicked()
{
	if (BotanicusController)
		BotanicusController->NotifyOrderCatalogButtonPressed();
	SelectTab(EBotanicusCommandPanelTab::Preparation);
}

void UBotanicusOrderCatalogWidget::HandleSalesTabClicked()
{
	if (BotanicusController)
		BotanicusController->NotifyOrderCatalogButtonPressed();
	SelectTab(EBotanicusCommandPanelTab::Sales);
}

void UBotanicusOrderCatalogWidget::
	HandleBuildingsTabClicked()
{
	if (BotanicusController)
		BotanicusController->NotifyOrderCatalogButtonPressed();
	SelectTab(EBotanicusCommandPanelTab::Buildings);
}

void UBotanicusOrderCatalogWidget::HandleCloseClicked()
{
	if (BotanicusController)
	{
		BotanicusController->NotifyOrderCatalogButtonPressed();
		BotanicusController->ToggleOrderCatalog();
	}
}

