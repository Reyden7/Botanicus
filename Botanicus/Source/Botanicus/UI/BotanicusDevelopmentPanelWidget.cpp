// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/BotanicusDevelopmentPanelWidget.h"
#include "UI/BotanicusGraphicsSettingsWidget.h"

#include "BotanicusLocalPlayer.h"
#include "BotanicusPlayerController.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Deliveroohrooh/BotanicusDeliveryOrderManager.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Slider.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Environment/BotanicusAmbienceDirector.h"
#include "Engine/DirectionalLight.h"
#include "EngineUtils.h"
#include "Input/Events.h"
#include "Input/Reply.h"
#include "InputCoreTypes.h"

namespace
{
void SetDevelopmentTextSize(UTextBlock* Text, int32 Size)
{
	if (Text)
	{
		FSlateFontInfo Font = Text->GetFont();
		Font.Size = Size;
		Text->SetFont(Font);
	}
}
FText CartoonStrengthAsPercent(float Strength)
{
	static const FNumberFormattingOptions Format = FNumberFormattingOptions().SetMaximumFractionalDigits(0);
	return FText::AsPercent(Strength, &Format);
}

FText CartoonWidthAsMillimeters(float WidthMm)
{
	return FText::Format(NSLOCTEXT("BotanicusDevelopment", "WidthMillimeters", "{0} mm"),
		FText::AsNumber(FMath::RoundToInt(WidthMm)));
}
}

void UBotanicusDevelopmentPanelWidget::InitializeWithController(
	ABotanicusPlayerController* InController)
{
	BotanicusController = InController;
	Refresh();
}

void UBotanicusDevelopmentPanelWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	SetIsFocusable(true);
	BuildLayout();
}

void UBotanicusDevelopmentPanelWidget::NativeTick(
	const FGeometry& MyGeometry,
	float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	if (IsVisible() && (!GraphicsPage || !GraphicsPage->IsVisible()))
		Refresh();
}

FReply UBotanicusDevelopmentPanelWidget::NativeOnKeyDown(
	const FGeometry& InGeometry,
	const FKeyEvent& InKeyEvent)
{
	if (GraphicsPage && GraphicsPage->IsVisible() && InKeyEvent.GetKey() == EKeys::Escape)
	{
		CloseGraphicsPage();
		return FReply::Handled();
	}

	if (InKeyEvent.GetKey() == EKeys::N ||
		InKeyEvent.GetKey() == EKeys::Escape)
	{
		if (BotanicusController)
		{
			BotanicusController->ToggleDevelopmentPanel();
		}
		return FReply::Handled();
	}
	return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
}

FReply UBotanicusDevelopmentPanelWidget::
	NativeOnPreviewMouseButtonDown(
		const FGeometry& InGeometry,
		const FPointerEvent& InMouseEvent)
{
	if ((GraphicsPage && GraphicsPage->IsVisible()) || InMouseEvent.GetEffectingButton() != EKeys::LeftMouseButton)
	{
		return Super::NativeOnPreviewMouseButtonDown(
			InGeometry,
			InMouseEvent);
	}

	const FVector2D ScreenPosition =
		InMouseEvent.GetScreenSpacePosition();
	const auto IsButtonUnderPointer =
		[&ScreenPosition](const UButton* Button)
		{
			return Button &&
				Button->GetVisibility() == ESlateVisibility::Visible &&
				Button->GetIsEnabled() &&
				Button->GetCachedGeometry().IsUnderLocation(
					ScreenPosition);
		};

	if (IsButtonUnderPointer(DecreaseLevelButton))
	{
		HandleDecreaseLevelClicked();
		return FReply::Handled();
	}
	if (IsButtonUnderPointer(IncreaseLevelButton))
	{
		HandleIncreaseLevelClicked();
		return FReply::Handled();
	}
	if (IsButtonUnderPointer(AddCreditsButton))
	{
		HandleAddCreditsClicked();
		return FReply::Handled();
	}
	if (IsButtonUnderPointer(TimeScaleButton))
	{
		HandleTimeScaleClicked();
		return FReply::Handled();
	}
	if (IsButtonUnderPointer(ResetPlayerPositionButton))
	{
		HandleResetPlayerPositionClicked();
		return FReply::Handled();
	}
	if (IsButtonUnderPointer(GenerateDeliveryOrderButton))
	{
		HandleGenerateDeliveryOrderClicked();
		return FReply::Handled();
	}
	return Super::NativeOnPreviewMouseButtonDown(
		InGeometry,
		InMouseEvent);
}

void UBotanicusDevelopmentPanelWidget::BuildLayout()
{
	UCanvasPanel* Root =
		WidgetTree->ConstructWidget<UCanvasPanel>();
	WidgetTree->RootWidget = Root;

	UBorder* Backdrop = WidgetTree->ConstructWidget<UBorder>();
	Backdrop->SetBrushColor(FLinearColor(0.0f, 0.0f, 0.0f, 0.58f));
	UCanvasPanelSlot* BackdropSlot =
		Root->AddChildToCanvas(Backdrop);
	BackdropSlot->SetAnchors(FAnchors(0.0f, 0.0f, 1.0f, 1.0f));
	BackdropSlot->SetOffsets(FMargin(0.0f));

	UBorder* Panel = WidgetTree->ConstructWidget<UBorder>();
	CommandPanel = Panel;
	Panel->SetBrushColor(
		FLinearColor(0.075f, 0.035f, 0.015f, 0.99f));
	Panel->SetPadding(FMargin(24.0f));
	UCanvasPanelSlot* PanelSlot = Root->AddChildToCanvas(Panel);
	PanelSlot->SetAnchors(FAnchors(0.5f, 0.5f));
	PanelSlot->SetAlignment(FVector2D(0.5f, 0.5f));
	PanelSlot->SetPosition(FVector2D::ZeroVector);
	const bool bDeliveryDevelopment = ABotanicusDeliveryOrderManager::CanUseDevelopmentButton(GetWorld());
	for (TActorIterator<ABotanicusAmbienceDirector> It(GetWorld()); It; ++It)
	{
		if (It->Sun != nullptr)
		{
			AmbienceDirector = *It;
			break;
		}
	}
	const float BaseHeight = bDeliveryDevelopment ? 535.f : 485.f;
	const bool bCartoonControls = Cast<UBotanicusLocalPlayer>(GetOwningLocalPlayer()) != nullptr;
	PanelSlot->SetSize(FVector2D(560.f, BaseHeight + (AmbienceDirector.IsValid() ? 85.f : 0.f) + (bCartoonControls ? 120.f : 0.f)));

	UVerticalBox* Column =
		WidgetTree->ConstructWidget<UVerticalBox>();
	Panel->AddChild(Column);

	UHorizontalBox* Header =
		WidgetTree->ConstructWidget<UHorizontalBox>();
	Column->AddChildToVerticalBox(Header);
	UTextBlock* Title = WidgetTree->ConstructWidget<UTextBlock>();
	Title->SetText(FText::FromString(TEXT("COMMANDES DEVELOPPEUR")));
	Title->SetColorAndOpacity(
		FSlateColor(FLinearColor(1.0f, 0.58f, 0.16f, 1.0f)));
	SetDevelopmentTextSize(Title, 25);
	UHorizontalBoxSlot* TitleSlot =
		Header->AddChildToHorizontalBox(Title);
	TitleSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));

	UButton* CloseButton =
		WidgetTree->ConstructWidget<UButton>();
	CloseButton->SetBackgroundColor(
		FLinearColor(0.58f, 0.12f, 0.08f, 1.0f));
	UTextBlock* CloseText =
		WidgetTree->ConstructWidget<UTextBlock>();
	CloseText->SetText(FText::FromString(TEXT("FERMER [TAB]")));
	CloseText->SetColorAndOpacity(FSlateColor(FLinearColor::White));
	CloseText->SetMargin(FMargin(12.0f, 7.0f));
	SetDevelopmentTextSize(CloseText, 13);
	CloseButton->AddChild(CloseText);
	Header->AddChildToHorizontalBox(CloseButton);
	CloseButton->OnClicked.AddDynamic(
		this,
		&UBotanicusDevelopmentPanelWidget::HandleCloseClicked);

	UButton* GraphicsButton = WidgetTree->ConstructWidget<UButton>();
	GraphicsButton->SetBackgroundColor(FLinearColor(.32f, .17f, .055f, 1.f));
	UTextBlock* GraphicsLabel = WidgetTree->ConstructWidget<UTextBlock>();
	GraphicsLabel->SetText(NSLOCTEXT("BotanicusGraphics", "Link", "Graphismes"));
	GraphicsLabel->SetMargin(FMargin(9.f, 7.f));
	SetDevelopmentTextSize(GraphicsLabel, 13);
	GraphicsButton->AddChild(GraphicsLabel);
	Header->AddChildToHorizontalBox(GraphicsButton)->SetPadding(FMargin(8.f, 0.f, 0.f, 0.f));
	GraphicsButton->OnClicked.AddDynamic(this, &UBotanicusDevelopmentPanelWidget::OpenGraphicsPage);

	ShopLevelLabel = WidgetTree->ConstructWidget<UTextBlock>();
	ShopLevelLabel->SetColorAndOpacity(
		FSlateColor(FLinearColor(0.45f, 0.82f, 1.0f, 1.0f)));
	ShopLevelLabel->SetMargin(FMargin(0.0f, 24.0f, 0.0f, 8.0f));
	SetDevelopmentTextSize(ShopLevelLabel, 19);
	Column->AddChildToVerticalBox(ShopLevelLabel);

	UHorizontalBox* LevelButtons =
		WidgetTree->ConstructWidget<UHorizontalBox>();
	Column->AddChildToVerticalBox(LevelButtons);
	auto AddButton =
		[this](UHorizontalBox* Row,
			const FString& Label,
			const FLinearColor& Color)
		{
			UButton* Button =
				WidgetTree->ConstructWidget<UButton>();
			Button->SetBackgroundColor(Color);
			UTextBlock* Text =
				WidgetTree->ConstructWidget<UTextBlock>();
			Text->SetText(FText::FromString(Label));
			Text->SetColorAndOpacity(
				FSlateColor(FLinearColor::White));
			Text->SetMargin(FMargin(14.0f, 9.0f));
			Text->SetJustification(ETextJustify::Center);
			SetDevelopmentTextSize(Text, 14);
			Button->AddChild(Text);
			UHorizontalBoxSlot* Slot =
				Row->AddChildToHorizontalBox(Button);
			Slot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			Slot->SetPadding(FMargin(3.0f));
			return Button;
		};
	DecreaseLevelButton = AddButton(
		LevelButtons,
		TEXT("NIVEAU BOUTIQUE -1"),
		FLinearColor(0.55f, 0.24f, 0.08f, 1.0f));
	DecreaseLevelButton->OnPressed.AddDynamic(
		this,
		&UBotanicusDevelopmentPanelWidget::HandleDecreaseLevelClicked);
	IncreaseLevelButton = AddButton(
		LevelButtons,
		TEXT("NIVEAU BOUTIQUE +1"),
		FLinearColor(0.10f, 0.42f, 0.72f, 1.0f));
	IncreaseLevelButton->OnPressed.AddDynamic(
		this,
		&UBotanicusDevelopmentPanelWidget::HandleIncreaseLevelClicked);

	FundsLabel = WidgetTree->ConstructWidget<UTextBlock>();
	FundsLabel->SetColorAndOpacity(
		FSlateColor(FLinearColor(1.0f, 0.82f, 0.28f, 1.0f)));
	FundsLabel->SetMargin(FMargin(0.0f, 20.0f, 0.0f, 8.0f));
	SetDevelopmentTextSize(FundsLabel, 18);
	Column->AddChildToVerticalBox(FundsLabel);
	UHorizontalBox* CreditRow =
		WidgetTree->ConstructWidget<UHorizontalBox>();
	Column->AddChildToVerticalBox(CreditRow);
	AddCreditsButton = AddButton(
		CreditRow,
		TEXT("AJOUTER 100 CREDITS"),
		FLinearColor(0.82f, 0.36f, 0.06f, 1.0f));
	AddCreditsButton->OnPressed.AddDynamic(
		this,
		&UBotanicusDevelopmentPanelWidget::HandleAddCreditsClicked);

	TimeScaleLabel = WidgetTree->ConstructWidget<UTextBlock>();
	TimeScaleLabel->SetColorAndOpacity(
		FSlateColor(FLinearColor(0.80f, 0.58f, 1.0f, 1.0f)));
	TimeScaleLabel->SetMargin(FMargin(0.0f, 20.0f, 0.0f, 8.0f));
	SetDevelopmentTextSize(TimeScaleLabel, 18);
	Column->AddChildToVerticalBox(TimeScaleLabel);
	UHorizontalBox* TimeRow =
		WidgetTree->ConstructWidget<UHorizontalBox>();
	Column->AddChildToVerticalBox(TimeRow);
	TimeScaleButton = AddButton(
		TimeRow,
		TEXT("CHANGER LA VITESSE DU TEMPS"),
		FLinearColor(0.48f, 0.20f, 0.72f, 1.0f));
	TimeScaleButton->OnPressed.AddDynamic(
		this,
		&UBotanicusDevelopmentPanelWidget::HandleTimeScaleClicked);

	auto* ResetRow = WidgetTree->ConstructWidget<UHorizontalBox>();
	Column->AddChildToVerticalBox(ResetRow)->SetPadding(FMargin(0.f, 8.f, 0.f, 0.f));
	ResetPlayerPositionButton = AddButton(ResetRow, TEXT("Reset position joueur"), FLinearColor(.12f, .40f, .42f));
	ResetPlayerPositionButton->OnPressed.AddDynamic(this, &UBotanicusDevelopmentPanelWidget::HandleResetPlayerPositionClicked);

	if (bDeliveryDevelopment)
	{
		auto* DeliveryTitle = WidgetTree->ConstructWidget<UTextBlock>();
		DeliveryTitle->SetText(NSLOCTEXT("Deliveroohrooh", "PanelTitle", "Deliveroohrooh — Commandes"));
		DeliveryTitle->SetColorAndOpacity(FSlateColor(FLinearColor(.8f, .9f, .7f)));
		DeliveryTitle->SetMargin(FMargin(0.f, 18.f, 0.f, 8.f));
		SetDevelopmentTextSize(DeliveryTitle, 18);
		Column->AddChildToVerticalBox(DeliveryTitle);
		auto* DeliveryRow = WidgetTree->ConstructWidget<UHorizontalBox>();
		Column->AddChildToVerticalBox(DeliveryRow);
		GenerateDeliveryOrderButton = AddButton(DeliveryRow, TEXT("Générer une commande de test"), FLinearColor(.21f, .43f, .27f, 1.f));
		GenerateDeliveryOrderButton->OnPressed.AddDynamic(this, &UBotanicusDevelopmentPanelWidget::HandleGenerateDeliveryOrderClicked);
	}

	if (auto* Director = AmbienceDirector.Get())
	{
		auto* ShadowRow = WidgetTree->ConstructWidget<UHorizontalBox>();
		Column->AddChildToVerticalBox(ShadowRow)->SetPadding(FMargin(0.f, 16.f, 0.f, 0.f));

		auto* ShadowTitle = WidgetTree->ConstructWidget<UTextBlock>();
		ShadowTitle->SetText(NSLOCTEXT("BotanicusShadows", "Heading", "Stylized Shadows"));
		ShadowTitle->SetColorAndOpacity(FSlateColor(FLinearColor(.8f, .9f, .7f)));
		SetDevelopmentTextSize(ShadowTitle, 18);
		auto* TitleCell = ShadowRow->AddChildToHorizontalBox(ShadowTitle);
		TitleCell->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		TitleCell->SetVerticalAlignment(VAlign_Center);

		SunShadowPreviewSelector = WidgetTree->ConstructWidget<UComboBoxString>(
			UComboBoxString::StaticClass(), TEXT("SunShadowPreviewSelector"));
		SunShadowPreviewSelector->AddOption(NSLOCTEXT("BotanicusShadows", "Original", "Original").ToString());
		SunShadowPreviewSelector->AddOption(NSLOCTEXT("BotanicusShadows", "Soft", "Stylisé doux").ToString());
		SunShadowPreviewSelector->AddOption(NSLOCTEXT("BotanicusShadows", "Cartoon", "Cartoon").ToString());
		SunShadowPreviewSelector->AddOption(NSLOCTEXT("BotanicusShadows", "Strong", "Cartoon prononcé").ToString());
		SunShadowPreviewSelector->SetSelectedIndex(static_cast<int32>(Director->GetSunShadowPreview()));
		SunShadowPreviewSelector->OnSelectionChanged.AddDynamic(this, &UBotanicusDevelopmentPanelWidget::HandleSunShadowPreviewChanged);
		ShadowRow->AddChildToHorizontalBox(SunShadowPreviewSelector)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));

		auto* TintRow = WidgetTree->ConstructWidget<UHorizontalBox>();
		Column->AddChildToVerticalBox(TintRow)->SetPadding(FMargin(0.f, 6.f, 0.f, 0.f));
		auto* TintTitle = WidgetTree->ConstructWidget<UTextBlock>();
		TintTitle->SetText(NSLOCTEXT("BotanicusShadows", "TintHeading", "Coloration des ombres"));
		TintTitle->SetColorAndOpacity(FSlateColor(FLinearColor(.8f, .9f, .7f)));
		SetDevelopmentTextSize(TintTitle, 16);
		auto* TintCell = TintRow->AddChildToHorizontalBox(TintTitle);
		TintCell->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		TintCell->SetVerticalAlignment(VAlign_Center);

		ShadowTintPreviewSelector = WidgetTree->ConstructWidget<UComboBoxString>(
			UComboBoxString::StaticClass(), TEXT("ShadowTintPreviewSelector"));
		ShadowTintPreviewSelector->AddOption(NSLOCTEXT("BotanicusShadows", "Original", "Original").ToString());
		ShadowTintPreviewSelector->AddOption(NSLOCTEXT("BotanicusShadows", "TintLight", "Coloration légère").ToString());
		ShadowTintPreviewSelector->AddOption(NSLOCTEXT("BotanicusShadows", "Cartoon", "Cartoon").ToString());
		ShadowTintPreviewSelector->AddOption(NSLOCTEXT("BotanicusShadows", "Strong", "Cartoon prononcé").ToString());
		ShadowTintPreviewSelector->SetSelectedIndex(static_cast<int32>(Director->GetShadowTintPreview()));
		ShadowTintPreviewSelector->OnSelectionChanged.AddDynamic(this, &UBotanicusDevelopmentPanelWidget::HandleShadowTintPreviewChanged);
		TintRow->AddChildToHorizontalBox(ShadowTintPreviewSelector)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	}

	if (bCartoonControls)
		BuildCartoonControls(*Column);

	ActionFeedbackLabel =
		WidgetTree->ConstructWidget<UTextBlock>();
	ActionFeedbackLabel->SetText(
		FText::FromString(
			TEXT("CLIQUEZ SUR UNE COMMANDE DE TEST")));
	ActionFeedbackLabel->SetColorAndOpacity(
		FSlateColor(FLinearColor(0.55f, 1.0f, 0.68f, 1.0f)));
	ActionFeedbackLabel->SetMargin(
		FMargin(0.0f, 14.0f, 0.0f, 0.0f));
	ActionFeedbackLabel->SetJustification(ETextJustify::Center);
	SetDevelopmentTextSize(ActionFeedbackLabel, 12);
	Column->AddChildToVerticalBox(ActionFeedbackLabel);
}

void UBotanicusDevelopmentPanelWidget::BuildCartoonControls(UVerticalBox& Column)
{
	const auto* LocalPlayer = CastChecked<UBotanicusLocalPlayer>(GetOwningLocalPlayer());
	const auto AddSlider = [this, &Column](FName Name, const FText& Label, float Value, float MaxValue,
		TObjectPtr<UTextBlock>& ValueLabel, const FText& ValueText, float TopPadding)
	{
		auto* Row = WidgetTree->ConstructWidget<UHorizontalBox>();
		Column.AddChildToVerticalBox(Row)->SetPadding(FMargin(0.f, TopPadding, 0.f, 0.f));

		auto* Title = WidgetTree->ConstructWidget<UTextBlock>();
		Title->SetText(Label);
		Title->SetColorAndOpacity(FSlateColor(FLinearColor(.8f, .9f, .7f)));
		SetDevelopmentTextSize(Title, 16);
		auto* TitleSlot = Row->AddChildToHorizontalBox(Title);
		TitleSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		TitleSlot->SetVerticalAlignment(VAlign_Center);

		auto* Slider = WidgetTree->ConstructWidget<USlider>(USlider::StaticClass(), Name);
		Slider->SetMaxValue(MaxValue);
		Slider->SetValue(Value);
		Slider->SetStepSize(MaxValue > 1.f ? 1.f : .01f);
		Slider->MouseUsesStep = MaxValue > 1.f;
		Slider->bPreventThrottling = true;
		Slider->OnValueChanged.AddDynamic(this, &ThisClass::HandleCartoonSettingChanged);
		Slider->OnMouseCaptureBegin.AddDynamic(this, &ThisClass::BeginCartoonSliderDrag);
		Slider->OnMouseCaptureEnd.AddDynamic(this, &ThisClass::EndCartoonSliderDrag);
		auto* SliderSlot = Row->AddChildToHorizontalBox(Slider);
		SliderSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		SliderSlot->SetVerticalAlignment(VAlign_Center);

		ValueLabel = WidgetTree->ConstructWidget<UTextBlock>();
		ValueLabel->SetText(ValueText);
		ValueLabel->SetMinDesiredWidth(60.f);
		ValueLabel->SetJustification(ETextJustify::Right);
		SetDevelopmentTextSize(ValueLabel, 16);
		Row->AddChildToHorizontalBox(ValueLabel)->SetVerticalAlignment(VAlign_Center);
		return Slider;
	};

	const float CelShading = LocalPlayer->GetCelShadingStrength();
	const float Outline = LocalPlayer->GetOutlineStrength();
	const float WidthMm = LocalPlayer->GetOutlineWidthMm();
	CelShadingSlider = AddSlider(TEXT("CelShadingStrength"), NSLOCTEXT("BotanicusDevelopment", "CelShading", "Cel shading"),
		CelShading, 1.f, CelShadingPercentage, CartoonStrengthAsPercent(CelShading), 16.f);
	OutlineSlider = AddSlider(TEXT("OutlineStrength"), NSLOCTEXT("BotanicusDevelopment", "BlackOutline", "Contour noir"),
		Outline, 1.f, OutlinePercentage, CartoonStrengthAsPercent(Outline), 8.f);
	OutlineWidthSlider = AddSlider(TEXT("OutlineWidthMm"), NSLOCTEXT("BotanicusDevelopment", "BlackOutlineWidth", "Épaisseur du contour"),
		WidthMm, UBotanicusLocalPlayer::MaxOutlineWidthMm, OutlineWidthLabel, CartoonWidthAsMillimeters(WidthMm), 8.f);
}

void UBotanicusDevelopmentPanelWidget::HandleCartoonSettingChanged(float)
{
	if (auto* LocalPlayer = Cast<UBotanicusLocalPlayer>(GetOwningLocalPlayer()))
	{
		const float CelShading = CelShadingSlider->GetValue();
		const float Outline = OutlineSlider->GetValue();
		const float WidthMm = OutlineWidthSlider->GetValue();
		CelShadingPercentage->SetText(CartoonStrengthAsPercent(CelShading));
		OutlinePercentage->SetText(CartoonStrengthAsPercent(Outline));
		OutlineWidthLabel->SetText(CartoonWidthAsMillimeters(WidthMm));
		LocalPlayer->SetCartoonSettings(CelShading, Outline, WidthMm, !bDraggingCartoonSlider);
	}
}

void UBotanicusDevelopmentPanelWidget::BeginCartoonSliderDrag()
{
	bDraggingCartoonSlider = true;
}

void UBotanicusDevelopmentPanelWidget::EndCartoonSliderDrag()
{
	bDraggingCartoonSlider = false;
	if (auto* LocalPlayer = Cast<UBotanicusLocalPlayer>(GetOwningLocalPlayer()))
		LocalPlayer->SetCartoonSettings(LocalPlayer->GetCelShadingStrength(), LocalPlayer->GetOutlineStrength(), LocalPlayer->GetOutlineWidthMm(), true);
}

void UBotanicusDevelopmentPanelWidget::HandleSunShadowPreviewChanged(FString SelectedItem, ESelectInfo::Type SelectionType)
{
	if (auto* Director = AmbienceDirector.Get())
	{
		const int32 Index = SunShadowPreviewSelector->FindOptionIndex(SelectedItem);
		if (Index != INDEX_NONE)
			Director->SetSunShadowPreview(static_cast<EBotanicusSunShadowPreview>(Index));
	}
}

void UBotanicusDevelopmentPanelWidget::HandleShadowTintPreviewChanged(FString SelectedItem, ESelectInfo::Type SelectionType)
{
	if (auto* Director = AmbienceDirector.Get())
	{
		const int32 Index = ShadowTintPreviewSelector->FindOptionIndex(SelectedItem);
		if (Index != INDEX_NONE)
			Director->SetShadowTintPreview(static_cast<EBotanicusShadowTintPreview>(Index));
	}
}

void UBotanicusDevelopmentPanelWidget::OpenGraphicsPage()
{
	if (!GraphicsPage)
	{
		GraphicsPage = CreateWidget<UBotanicusGraphicsSettingsWidget>(GetOwningPlayer());
		if (!GraphicsPage)
			return;

		auto* Root = CastChecked<UCanvasPanel>(WidgetTree->RootWidget);
		auto* GraphicsSlot = Root->AddChildToCanvas(GraphicsPage);
		GraphicsSlot->SetAnchors(FAnchors(.10f, .07f, .90f, .93f));
		GraphicsSlot->SetOffsets(FMargin(0.f));
		GraphicsPage->OnBack.BindUObject(this, &UBotanicusDevelopmentPanelWidget::CloseGraphicsPage);
	}
	CommandPanel->SetVisibility(ESlateVisibility::Collapsed);
	GraphicsPage->SetVisibility(ESlateVisibility::Visible);
	GraphicsPage->BeginEdit();
}

void UBotanicusDevelopmentPanelWidget::CloseGraphicsPage()
{
	if (GraphicsPage)
	{
		GraphicsPage->AbortEdit();
		GraphicsPage->SetVisibility(ESlateVisibility::Collapsed);
	}
	if (CommandPanel)
		CommandPanel->SetVisibility(ESlateVisibility::Visible);
	SetKeyboardFocus();
}

void UBotanicusDevelopmentPanelWidget::HandleGenerateDeliveryOrderClicked()
{
	if (BotanicusController)
		BotanicusController->GenerateDeliveryOrderForDevelopment();
}

void UBotanicusDevelopmentPanelWidget::HandleResetPlayerPositionClicked()
{
	if (BotanicusController)
	{
		SetActionFeedback(NSLOCTEXT("BotanicusDevelopment", "ResetPositionRequested", "Retour au point d’apparition…"));
		BotanicusController->ResetPlayerPositionForDevelopment();
	}
}

void UBotanicusDevelopmentPanelWidget::SetActionFeedback(const FText& Message)
{
	if (ActionFeedbackLabel)
		ActionFeedbackLabel->SetText(Message);
}

void UBotanicusDevelopmentPanelWidget::Refresh()
{
	if (!BotanicusController)
	{
		return;
	}
	if (ShopLevelLabel)
	{
		ShopLevelLabel->SetText(
			FText::FromString(
				FString::Printf(
					TEXT(
						"BOUTIQUE NIVEAU %d  |  CAISSES AUTO %d / %d"),
					BotanicusController->GetMainShopLevel(),
					BotanicusController->
						GetSelfCheckoutOwnedOrOrderedCount(),
					BotanicusController->GetSelfCheckoutLimit())));
	}
	if (FundsLabel)
	{
		FundsLabel->SetText(
			FText::FromString(
				FString::Printf(
					TEXT("CAISSE COMMUNE : %d CREDITS"),
					BotanicusController->GetAvailableFunds())));
	}
	if (TimeScaleLabel)
	{
		TimeScaleLabel->SetText(
			FText::FromString(
				FString::Printf(
					TEXT("VITESSE DE SIMULATION : x%.0f"),
					BotanicusController->
						GetDevelopmentTimeScale())));
	}
}

void UBotanicusDevelopmentPanelWidget::HandleAddCreditsClicked()
{
	if (BotanicusController)
	{
		if (ActionFeedbackLabel)
		{
			ActionFeedbackLabel->SetText(
				FText::FromString(
					TEXT("COMMANDE RECUE : +100 CREDITS")));
		}
		BotanicusController->AddTestCredits();
	}
}

void UBotanicusDevelopmentPanelWidget::HandleTimeScaleClicked()
{
	if (BotanicusController)
	{
		if (ActionFeedbackLabel)
		{
			ActionFeedbackLabel->SetText(
				FText::FromString(
					TEXT("COMMANDE RECUE : VITESSE DU TEMPS")));
		}
		BotanicusController->CycleDevelopmentTimeScale();
	}
}

void UBotanicusDevelopmentPanelWidget::HandleDecreaseLevelClicked()
{
	if (BotanicusController)
	{
		if (ActionFeedbackLabel)
		{
			ActionFeedbackLabel->SetText(
				FText::FromString(
					TEXT("COMMANDE RECUE : NIVEAU -1")));
		}
		BotanicusController->
			AdjustMainShopLevelForDevelopment(-1);
	}
}

void UBotanicusDevelopmentPanelWidget::HandleIncreaseLevelClicked()
{
	if (BotanicusController)
	{
		if (ActionFeedbackLabel)
		{
			ActionFeedbackLabel->SetText(
				FText::FromString(
					TEXT("COMMANDE RECUE : NIVEAU +1")));
		}
		BotanicusController->
			AdjustMainShopLevelForDevelopment(1);
	}
}

void UBotanicusDevelopmentPanelWidget::HandleCloseClicked()
{
	if (BotanicusController)
	{
		BotanicusController->ToggleDevelopmentPanel();
	}
}
