// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/BotanicusInteractionTargetWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ProgressBar.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Engine/Texture2D.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "UI/BotanicusHudStyle.h"
#include "UI/BotanicusHudLayoutWidget.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	// The key plate is part of T_HUD_ActionBackground (1452 x 519).
	const FVector2D KeyPlateCenter(219.0 / 1452.0, 300.0 / 519.0);
	constexpr double KeyPlateRight = 341.0 / 1452.0;
	constexpr double KeyIconSize = 54.0;
	constexpr double MinPanelWidth = 310.0;
	constexpr double MinPanelHeight = 108.0;
	constexpr double MaxPanelWidth = 620.0;
	constexpr double TextGap = 12.0;
	constexpr double TextRightPadding = 32.0;
	constexpr double LineGap = 4.0;
}

UBotanicusInteractionTargetWidget::UBotanicusInteractionTargetWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	static ConstructorHelpers::FObjectFinder<UTexture2D> RightClickTexture(
		TEXT("/Game/PCKeyboardMouseIconPack/Textures/T_MouseRightClick.T_MouseRightClick"));
	RightMouseIcon = RightClickTexture.Object;
}

void UBotanicusInteractionTargetWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		USizeBox* Size = WidgetTree->ConstructWidget<USizeBox>();
		Size->SetWidthOverride(310.0f);
		Size->SetHeightOverride(108.0f);

		UOverlay* Overlay = WidgetTree->ConstructWidget<UOverlay>();
		Size->SetContent(Overlay);
		UImage* Background = WidgetTree->ConstructWidget<UImage>(
			UImage::StaticClass(), TEXT("ActionBackground"));
		Background->SetBrushFromTexture(BotanicusHudStyle::LoadTexture(
			TEXT("T_HUD_ActionBackground")), true);
		if (UOverlaySlot* BackgroundOverlaySlot =
				Overlay->AddChildToOverlay(Background))
		{
			BackgroundOverlaySlot->SetHorizontalAlignment(HAlign_Fill);
			BackgroundOverlaySlot->SetVerticalAlignment(VAlign_Fill);
		}

		UCanvasPanel* Content = WidgetTree->ConstructWidget<UCanvasPanel>();
		Overlay->AddChildToOverlay(Content);

		UImage* FallbackKeyIcon = WidgetTree->ConstructWidget<UImage>(
			UImage::StaticClass(), TEXT("KeyIcon"));
		FallbackKeyIcon->SetBrushFromTexture(LoadObject<UTexture2D>(nullptr,
			TEXT("/Game/PCKeyboardMouseIconPack/Textures/T_KeyboardE.T_KeyboardE")),
			true);
		Content->AddChildToCanvas(FallbackKeyIcon);

		ActionLabel = WidgetTree->ConstructWidget<UTextBlock>(
			UTextBlock::StaticClass(), TEXT("ActionLabel"));
		ActionLabel->SetText(FText::FromString(TEXT("INTERAGIR")));
		ActionLabel->SetColorAndOpacity(
			FSlateColor(BotanicusHudStyle::PrimaryText()));
		ActionLabel->SetFont(FSlateFontInfo(
			FCoreStyle::GetDefaultFont(), 14, TEXT("Bold")));
		UCanvasPanelSlot* ActionSlot = Content->AddChildToCanvas(ActionLabel);
		ActionSlot->SetPosition(FVector2D(84.0f, 28.0f));
		ActionSlot->SetSize(FVector2D(190.0f, 28.0f));

		TargetNameText = WidgetTree->ConstructWidget<UTextBlock>(
			UTextBlock::StaticClass(), TEXT("TargetNameText"));
		TargetNameText->SetColorAndOpacity(
			FSlateColor(FLinearColor(0.75f, 0.80f, 0.69f, 1.0f)));
		TargetNameText->SetFont(FSlateFontInfo(
			FCoreStyle::GetDefaultFont(), 12));
		TargetNameText->SetAutoWrapText(true);
		UCanvasPanelSlot* NameSlot = Content->AddChildToCanvas(TargetNameText);
		NameSlot->SetPosition(FVector2D(84.0f, 54.0f));
		NameSlot->SetSize(FVector2D(190.0f, 38.0f));
		WidgetTree->RootWidget = Size;
	}
	if (WidgetTree)
	{
		ActionBackground = Cast<UImage>(
			WidgetTree->FindWidget(TEXT("ActionBackground")));
		KeyIcon = Cast<UImage>(WidgetTree->FindWidget(TEXT("KeyIcon")));
		ActionLabel = Cast<UTextBlock>(
			WidgetTree->FindWidget(TEXT("ActionLabel")));
	}
	if (ActionBackground)
	{
		FSlateBrush Brush = ActionBackground->GetBrush();
		Brush.DrawAs = ESlateBrushDrawType::Image;
		Brush.Margin = FMargin(0.0f);
		ActionBackground->SetBrush(Brush);
	}
	if (UCanvasPanelSlot* KeySlot = KeyIcon ? Cast<UCanvasPanelSlot>(KeyIcon->Slot) : nullptr)
	{
		// Share the background's coordinate space so DPI and panel resizing
		// move the icon with the artwork, without stretching the glyph.
		KeySlot->SetAnchors(FAnchors(KeyPlateCenter.X, KeyPlateCenter.Y));
		KeySlot->SetAlignment(FVector2D(.5, .5));
		KeySlot->SetPosition(FVector2D::ZeroVector);
		KeySlot->SetSize(FVector2D(KeyIconSize, KeyIconSize));
		KeySlot->SetAutoSize(false);
	}
	EnsureHoldIndicators();
	RefreshHoldIndicators();
	SetVisibility(ESlateVisibility::Collapsed);
}

void UBotanicusInteractionTargetWidget::SetLayoutOwner(
	UBotanicusHudLayoutWidget* InLayoutOwner)
{
	LayoutOwner = InLayoutOwner;
}

void UBotanicusInteractionTargetWidget::SetTargetName(const FText& TargetName)
{
    RestoreContextDecorations();
	if (!TargetNameText || TargetName.IsEmpty())
	{
		ClearTarget();
		return;
	}
	TargetNameText->SetText(TargetName);
	// The target label is refreshed periodically. Preserve a hold animation
	// started by this widget's owning local controller while that happens.
	if (!bLocalHoldProgressActive)
	{
		bShowHoldProgress = false;
		HoldProgress = 0.0f;
	}
	if (ActionLabel)
	{
		ActionLabel->SetText(
			bLocalHoldProgressActive
				? NSLOCTEXT(
					"BotanicusInteraction",
					"PickUpHold",
					"PRENDRE")
				: NSLOCTEXT(
					"BotanicusInteraction",
					"Interact",
					"INTERAGIR"));
	}
	SetPromptIcon(false);
	UpdateAdaptiveHeight();
	SetVisibility(ESlateVisibility::HitTestInvisible);
	RefreshHoldIndicators();
}

void UBotanicusInteractionTargetWidget::SetKeyboardPrompt(
	const FText& InActionText,
	const FText& InTargetName)
{
    RestoreContextDecorations();
	if (!TargetNameText || InActionText.IsEmpty() || InTargetName.IsEmpty())
	{
		ClearTarget();
		return;
	}

	TargetNameText->SetText(InTargetName);
	if (!bLocalHoldProgressActive)
	{
		bShowHoldProgress = false;
		HoldProgress = 0.0f;
	}
	if (ActionLabel)
	{
		ActionLabel->SetText(InActionText);
	}
	SetPromptIcon(false);
	UpdateAdaptiveHeight();
	SetVisibility(ESlateVisibility::HitTestInvisible);
	InvalidateLayoutAndVolatility();
	RefreshHoldIndicators();
}

void UBotanicusInteractionTargetWidget::BeginLocalHoldProgress(
	float DurationSeconds)
{
	if (bLocalHoldProgressActive)
	{
		// The server also confirms the hold to the owning client. Do not restart
		// an animation which was already started immediately from local input.
		LocalHoldDuration = FMath::Max(0.1f, DurationSeconds);
		bShowHoldProgress = true;
		SetVisibility(ESlateVisibility::HitTestInvisible);
		return;
	}
	bLocalHoldProgressActive = true;
	bShowHoldProgress = true;
	LocalHoldElapsed = 0.0f;
	LocalHoldDuration = FMath::Max(0.1f, DurationSeconds);
	HoldProgress = 0.0f;
	if (ActionLabel)
	{
		ActionLabel->SetText(NSLOCTEXT(
			"BotanicusInteraction",
			"PickUpHold",
			"PRENDRE"));
	}
	SetPromptIcon(false);
	UpdateAdaptiveHeight();
	SetVisibility(ESlateVisibility::HitTestInvisible);
	InvalidateLayoutAndVolatility();
	RefreshHoldIndicators();
}

void UBotanicusInteractionTargetWidget::EndLocalHoldProgress()
{
	bLocalHoldProgressActive = false;
	bShowHoldProgress = false;
	LocalHoldElapsed = 0.0f;
	HoldProgress = 0.0f;
	InvalidateLayoutAndVolatility();
	RefreshHoldIndicators();
}

void UBotanicusInteractionTargetWidget::NativeTick(
	const FGeometry& MyGeometry,
	float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	if (!bLocalHoldProgressActive)
	{
		return;
	}

	LocalHoldElapsed += InDeltaTime;
	HoldProgress = FMath::Clamp(
		LocalHoldElapsed / LocalHoldDuration,
		0.0f,
		1.0f);
	bShowHoldProgress = true;
	InvalidateLayoutAndVolatility();
	RefreshHoldIndicators();
}

void UBotanicusInteractionTargetWidget::SetPassivePlantPrompt(const FText& PlantName)
{
    if(bLocalHoldProgressActive)SetTargetName(PlantName);
    else ClearTarget();
}

void UBotanicusInteractionTargetWidget::SetLeftMousePrompt(
	const FText& InActionText,
	const FText& InTargetName,
	bool bRequiresHold)
{
	SetMousePrompt(InActionText, InTargetName, bRequiresHold, false);
}

void UBotanicusInteractionTargetWidget::SetRightMousePrompt(const FText& InActionText, const FText& InTargetName)
{
	SetMousePrompt(InActionText, InTargetName, false, true);
}

void UBotanicusInteractionTargetWidget::SetMousePrompt(
	const FText& InActionText, const FText& InTargetName, bool bRequiresHold, bool bRightMouse)
{
    RestoreContextDecorations();
	if (!TargetNameText || InActionText.IsEmpty())
	{
		ClearTarget();
		return;
	}
	TargetNameText->SetText(InTargetName);
	if (bLocalHoldProgressActive)
	{
		UpdateAdaptiveHeight();
		SetVisibility(ESlateVisibility::HitTestInvisible);
		return;
	}
	if (ActionLabel)
	{
		ActionLabel->SetText(InActionText);
	}
	SetPromptIcon(!bRightMouse, bRightMouse);
	bShowHoldProgress = bRequiresHold;
	if (!bShowHoldProgress)
	{
		HoldProgress = 0.0f;
	}
	UpdateAdaptiveHeight();
	SetVisibility(ESlateVisibility::HitTestInvisible);
	InvalidateLayoutAndVolatility();
	RefreshHoldIndicators();
}

void UBotanicusInteractionTargetWidget::SetHoldProgress(float InProgress)
{
	HoldProgress = FMath::Clamp(InProgress, 0.0f, 1.0f);
	bShowHoldProgress = true;
	InvalidateLayoutAndVolatility();
	RefreshHoldIndicators();
}

void UBotanicusInteractionTargetWidget::ClearTarget()
{
	// A short-lived focus miss must not cancel an input action which is still
	// being held by the owning player. Remote clients encounter these misses
	// more often while replicated actors update. The controller explicitly
	// ends the hold on release, cancellation or completion.
	if (bLocalHoldProgressActive)
	{
		SetVisibility(ESlateVisibility::HitTestInvisible);
		return;
	}
	if (TargetNameText)
	{
		TargetNameText->SetText(FText::GetEmpty());
	}
	ApplyPanelSize(MinPanelWidth, MinPanelHeight);
	bLocalHoldProgressActive = false;
	LocalHoldElapsed = 0.0f;
	HoldProgress = 0.0f;
	bShowHoldProgress = false;
	RefreshHoldIndicators();
	SetVisibility(ESlateVisibility::Collapsed);
}

int32 UBotanicusInteractionTargetWidget::NativePaint(
	const FPaintArgs& Args,
	const FGeometry& AllottedGeometry,
	const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements,
	int32 LayerId,
	const FWidgetStyle& InWidgetStyle,
	bool bParentEnabled) const
{
	return Super::NativePaint(
		Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId,
		InWidgetStyle, bParentEnabled);
}

void UBotanicusInteractionTargetWidget::SetPromptIcon(bool bLeftMouse, bool bRightMouse)
{
	bLeftMousePrompt = bLeftMouse;
	if (KeyIcon)
	{
		if (bRightMouse)
		{
			KeyIcon->SetBrushFromTexture(RightMouseIcon, true);
			return;
		}
		const TCHAR* TexturePath = bLeftMouse
			? TEXT("/Game/PCKeyboardMouseIconPack/Textures/T_MouseLeftClick.T_MouseLeftClick")
			: TEXT("/Game/PCKeyboardMouseIconPack/Textures/T_KeyboardE.T_KeyboardE");
		KeyIcon->SetBrushFromTexture(LoadObject<UTexture2D>(nullptr, TexturePath), true);
	}
}

void UBotanicusInteractionTargetWidget::EnsureHoldIndicators()
{
	if (!WidgetTree || !KeyIcon || KeyboardHoldBadge)
	{
		return;
	}

	UCanvasPanel* ParentCanvas = Cast<UCanvasPanel>(KeyIcon->GetParent());
	UCanvasPanelSlot* KeySlot = Cast<UCanvasPanelSlot>(KeyIcon->Slot);
	if (!ParentCanvas || !KeySlot)
	{
		return;
	}

	// Match the opaque bounds of T_KeyboardE within its transparent border.
	constexpr float BadgeSize = KeyIconSize * (96.f / 128.f);
	constexpr float CornerRadius = KeyIconSize * (16.f / 128.f);
	const FVector2D BadgeExtent(BadgeSize, BadgeSize);
	const FLinearColor Background(FColor(30, 30, 30));
	const FLinearColor Yellow(FColor(250, 195, 43));

	KeyboardHoldBadge = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("KeyboardHoldBadge"));
	KeyboardHoldBadge->SetVisibility(ESlateVisibility::Collapsed);
	UCanvasPanelSlot* BadgeSlot = ParentCanvas->AddChildToCanvas(KeyboardHoldBadge);
	BadgeSlot->SetAnchors(KeySlot->GetAnchors());
	BadgeSlot->SetAlignment(KeySlot->GetAlignment());
	BadgeSlot->SetPosition(KeySlot->GetPosition());
	BadgeSlot->SetSize(BadgeExtent);
	BadgeSlot->SetZOrder(KeySlot->GetZOrder() + 1);

	KeyboardHoldFill = WidgetTree->ConstructWidget<UProgressBar>(UProgressBar::StaticClass(), TEXT("KeyboardHoldFill"));
	FProgressBarStyle BarStyle = KeyboardHoldFill->GetWidgetStyle();
	BarStyle.SetBackgroundImage(FSlateRoundedBoxBrush(Background, CornerRadius))
		.SetFillImage(FSlateRoundedBoxBrush(Yellow, CornerRadius));
	KeyboardHoldFill->SetWidgetStyle(BarStyle);
	KeyboardHoldFill->SetBarFillType(EProgressBarFillType::BottomToTop);
	KeyboardHoldFill->SetBarFillStyle(EProgressBarFillStyle::Mask);
	KeyboardHoldFill->SetBorderPadding(FVector2D::ZeroVector);
	KeyboardHoldFill->SetFillColorAndOpacity(FLinearColor::White);
	UOverlaySlot* FillSlot = KeyboardHoldBadge->AddChildToOverlay(KeyboardHoldFill);
	FillSlot->SetHorizontalAlignment(HAlign_Fill);
	FillSlot->SetVerticalAlignment(VAlign_Fill);

	auto* Letter = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("KeyboardHoldLetter"));
	Letter->SetText(FText::FromString(TEXT("E")));
	Letter->SetColorAndOpacity(FSlateColor(FLinearColor::White));
	FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 16);
	Font.OutlineSettings.OutlineSize = 1;
	Font.OutlineSettings.OutlineColor = Background;
	Letter->SetFont(Font);
	UOverlaySlot* LetterSlot = KeyboardHoldBadge->AddChildToOverlay(Letter);
	LetterSlot->SetHorizontalAlignment(HAlign_Center);
	LetterSlot->SetVerticalAlignment(VAlign_Center);

	constexpr int32 SegmentCount = 40;
	const FVector2D Center = KeySlot->GetPosition();
	const double Radius = KeyIconSize * .45;
	const FAnchors KeyAnchors = KeySlot->GetAnchors();

	HoldRingSegments.Reserve(SegmentCount);
	for (int32 Index = 0; Index < SegmentCount; ++Index)
	{
		const float Angle = -UE_HALF_PI + UE_TWO_PI *
			(static_cast<float>(Index) / SegmentCount);
		UImage* Segment = WidgetTree->ConstructWidget<UImage>();
		Segment->SetBrush(
			*FCoreStyle::Get().GetBrush(TEXT("WhiteBrush")));
		Segment->SetVisibility(ESlateVisibility::Collapsed);
		Segment->SetRenderTransformAngle(FMath::RadiansToDegrees(Angle) + 90.0f);

		if (UCanvasPanelSlot* SegmentSlot =
				ParentCanvas->AddChildToCanvas(Segment))
		{
			SegmentSlot->SetAnchors(KeyAnchors);
			SegmentSlot->SetAlignment(FVector2D(0.5f, 0.5f));
			SegmentSlot->SetPosition(
				Center + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) *
					Radius);
			SegmentSlot->SetSize(FVector2D(3.0f, 6.0f));
			SegmentSlot->SetZOrder(KeySlot->GetZOrder() + 2);
		}
		HoldRingSegments.Add(Segment);
	}
}

void UBotanicusInteractionTargetWidget::RefreshHoldIndicators()
{
	EnsureHoldIndicators();
	if (KeyboardHoldBadge)
	{
		KeyboardHoldBadge->SetVisibility(bShowHoldProgress && !bLeftMousePrompt
			? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		KeyboardHoldFill->SetPercent(HoldProgress);
	}

	const bool bShowMouseRing = bShowHoldProgress && bLeftMousePrompt;
	const int32 ActiveSegmentCount = FMath::Clamp(
		FMath::CeilToInt(HoldProgress * HoldRingSegments.Num()),
		0,
		HoldRingSegments.Num());
	for (int32 Index = 0; Index < HoldRingSegments.Num(); ++Index)
	{
		UImage* Segment = HoldRingSegments[Index];
		if (!Segment)
		{
			continue;
		}
		Segment->SetVisibility(
			bShowMouseRing
				? ESlateVisibility::HitTestInvisible
				: ESlateVisibility::Collapsed);
		Segment->SetColorAndOpacity(
			Index < ActiveSegmentCount
				? FLinearColor(0.62f, 0.95f, 0.20f, 1.0f)
				: FLinearColor(0.08f, 0.10f, 0.06f, 0.92f));
	}
}

void UBotanicusInteractionTargetWidget::UpdateAdaptiveHeight()
{
	if (!TargetNameText)
	{
		return;
	}

	const bool bShowAction = ActionLabel && ActionLabel->GetVisibility() != ESlateVisibility::Collapsed;
	const bool bShowTarget = !TargetNameText->GetText().IsEmpty();
	if (bShowAction)
	{
		ActionLabel->SetAutoWrapText(false);
		ActionLabel->SetWrapTextAt(0.0f);
		ForceLayoutPrepass();
	}

	const double ActionWidth = bShowAction ? ActionLabel->GetDesiredSize().X : 0.0;
	const double PanelWidth = FMath::Clamp(
		(ActionWidth + TextGap + TextRightPadding) / (1.0 - KeyPlateRight),
		MinPanelWidth, MaxPanelWidth);
	const double TextLeft = PanelWidth * KeyPlateRight + TextGap;
	const double TextWidth = PanelWidth - TextLeft - TextRightPadding;
	if (bShowAction)
	{
		ActionLabel->SetWrapTextAt(TextWidth);
	}
	TargetNameText->SetAutoWrapText(false);
	TargetNameText->SetWrapTextAt(TextWidth);
	ForceLayoutPrepass();

	const double ActionHeight = bShowAction ? ActionLabel->GetDesiredSize().Y : 0.0;
	const double TargetHeight = bShowTarget ? TargetNameText->GetDesiredSize().Y : 0.0;
	const double VerticalGap = bShowAction && bShowTarget ? LineGap : 0.0;
	const double TextHeight = ActionHeight + VerticalGap + TargetHeight;
	// Keep the text block centred on the key, within the panel's inner edge.
	const double PanelHeight = FMath::Max(MinPanelHeight, TextHeight / .60);
	const double TextTop = PanelHeight * KeyPlateCenter.Y - TextHeight * .5;
	ApplyPanelSize(PanelWidth, PanelHeight);

	if (UCanvasPanelSlot* ActionSlot = bShowAction ? Cast<UCanvasPanelSlot>(ActionLabel->Slot) : nullptr)
	{
		ActionSlot->SetPosition(FVector2D(TextLeft, TextTop));
		ActionSlot->SetSize(FVector2D(TextWidth, ActionHeight));
	}
	if (UCanvasPanelSlot* TargetSlot = Cast<UCanvasPanelSlot>(TargetNameText->Slot))
	{
		TargetSlot->SetPosition(FVector2D(TextLeft, TextTop + ActionHeight + VerticalGap));
		TargetSlot->SetSize(FVector2D(TextWidth, TargetHeight));
	}
}

void UBotanicusInteractionTargetWidget::ApplyPanelSize(
	float NewWidth,
	float NewHeight)
{
	NewWidth = FMath::Max(static_cast<float>(MinPanelWidth), NewWidth);
	NewHeight = FMath::Max(static_cast<float>(MinPanelHeight), NewHeight);
	if (USizeBox* RootSizeBox = WidgetTree
		? Cast<USizeBox>(WidgetTree->RootWidget)
		: nullptr)
	{
		RootSizeBox->SetWidthOverride(NewWidth);
		RootSizeBox->SetHeightOverride(NewHeight);
	}
	if (ActionBackground)
	{
		if (UCanvasPanelSlot* BackgroundSlot =
			Cast<UCanvasPanelSlot>(ActionBackground->Slot))
		{
			FVector2D Size = BackgroundSlot->GetSize();
			Size.X = NewWidth;
			Size.Y = NewHeight;
			BackgroundSlot->SetSize(Size);
		}
	}
	if (LayoutOwner)
	{
		LayoutOwner->SetInteractionSize(FVector2D(NewWidth, NewHeight));
	}
}

void UBotanicusInteractionTargetWidget::RestoreContextDecorations()
{
    if(!bPlainCheckoutStatus) return;bPlainCheckoutStatus=false;
    if(KeyIcon) KeyIcon->SetVisibility(ContextKeyVisibility);
    if(ActionLabel) ActionLabel->SetVisibility(ContextActionVisibility);
    if(ActionBackground) ActionBackground->SetVisibility(ContextBackgroundVisibility);
}
void UBotanicusInteractionTargetWidget::SetContextStatus(const FText& Status)
{
    if(!TargetNameText || Status.IsEmpty()) {ClearTarget();return;}
    if(!bPlainCheckoutStatus)
    {
        ContextKeyVisibility=KeyIcon ? KeyIcon->GetVisibility() : ESlateVisibility::HitTestInvisible;
        ContextActionVisibility=ActionLabel ? ActionLabel->GetVisibility() : ESlateVisibility::HitTestInvisible;
        ContextBackgroundVisibility=ActionBackground ? ActionBackground->GetVisibility() : ESlateVisibility::HitTestInvisible;
    }
    bPlainCheckoutStatus=true;bLocalHoldProgressActive=false;bShowHoldProgress=false;HoldProgress=0;
    TargetNameText->SetText(Status);if(KeyIcon) KeyIcon->SetVisibility(ESlateVisibility::Collapsed);
    if(ActionLabel) ActionLabel->SetVisibility(ESlateVisibility::Collapsed);if(ActionBackground) ActionBackground->SetVisibility(ESlateVisibility::Collapsed);
    RefreshHoldIndicators();UpdateAdaptiveHeight();SetVisibility(ESlateVisibility::HitTestInvisible);
}
