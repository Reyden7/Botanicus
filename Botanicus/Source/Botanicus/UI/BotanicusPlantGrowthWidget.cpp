// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/BotanicusPlantGrowthWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/Border.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Engine/Texture2D.h"
#include "Rendering/DrawElements.h"

namespace
{
struct FIndicatorCenters
{
	float Water = 126.f;
	float Growth = 234.f;
	float Satiety = 290.f;
};

FIndicatorCenters GetIndicatorCenters(bool bShowWater, bool bShowSatiety)
{
	if (bShowSatiety)
		return {70.f, bShowWater ? 180.f : 126.f, bShowWater ? 290.f : 234.f};
	return {126.f, bShowWater ? 234.f : 180.f, 290.f};
}

UTextBlock* AddPlantText(UWidgetTree* Tree, UCanvasPanel* Canvas,
	const TCHAR* Name, const TCHAR* Preview, const FVector2D Position,
	const FVector2D Size, const int32 FontSize)
{
	UTextBlock* Text = Tree->ConstructWidget<UTextBlock>(
		UTextBlock::StaticClass(), FName(Name));
	Text->SetText(FText::FromString(Preview));
	Text->SetJustification(ETextJustify::Center);
	Text->SetColorAndOpacity(FLinearColor::White);
	Text->SetFont(FSlateFontInfo(
		LoadObject<UObject>(nullptr, TEXT("/Engine/EngineFonts/Roboto.Roboto")),
		FontSize, TEXT("Bold")));
	UCanvasPanelSlot* Slot = Canvas->AddChildToCanvas(Text);
	Slot->SetPosition(Position);
	Slot->SetSize(Size);
	Slot->SetZOrder(3);
	return Text;
}

UImage* AddPlantIcon(UWidgetTree* Tree, UCanvasPanel* Canvas,
	const TCHAR* Name, const TCHAR* TexturePath, const FVector2D Position)
{
	UImage* Image = Tree->ConstructWidget<UImage>(
		UImage::StaticClass(), FName(Name));
	Image->SetBrushFromTexture(
		LoadObject<UTexture2D>(nullptr, TexturePath), true);
	UCanvasPanelSlot* Slot = Canvas->AddChildToCanvas(Image);
	Slot->SetPosition(Position);
	Slot->SetSize(FVector2D(58.0f, 58.0f));
	Slot->SetZOrder(2);
	return Image;
}

void DrawRing(FSlateWindowElementList& Elements, const FGeometry& Geometry,
	const int32 Layer, const FVector2D Center, const float Radius,
	const float Percent, const FLinearColor Color)
{
	constexpr int32 Segments = 64;
	TArray<FVector2D> Background;
	Background.Reserve(Segments + 1);
	for (int32 Index = 0; Index <= Segments; ++Index)
	{
		const float Angle = -HALF_PI + 2.0f * PI * Index / Segments;
		Background.Add(Center + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * Radius);
	}
	FSlateDrawElement::MakeLines(Elements, Layer, Geometry.ToPaintGeometry(),
		Background, ESlateDrawEffect::None,
		FLinearColor(0.24f, 0.26f, 0.25f, 0.95f*Color.A), true, 8.0f);

	const int32 FilledSegments = FMath::Max(1,
		FMath::RoundToInt(Segments * FMath::Clamp(Percent, 0.0f, 1.0f)));
	TArray<FVector2D> Progress;
	Progress.Reserve(FilledSegments + 1);
	for (int32 Index = 0; Index <= FilledSegments; ++Index)
	{
		const float Angle = -HALF_PI + 2.0f * PI * Index / Segments;
		Progress.Add(Center + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * Radius);
	}
	FSlateDrawElement::MakeLines(Elements, Layer + 1,
		Geometry.ToPaintGeometry(), Progress, ESlateDrawEffect::None,
		Color, true, 8.0f);
}
}

void UBotanicusPlantGrowthWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		USizeBox* Root = WidgetTree->ConstructWidget<USizeBox>();
		Root->SetWidthOverride(360.0f);
		Root->SetHeightOverride(180.0f);
		UCanvasPanel* Canvas = WidgetTree->ConstructWidget<UCanvasPanel>();
		Root->SetContent(Canvas);
		PlantNameText = AddPlantText(WidgetTree, Canvas, TEXT("PlantNameText"),
			TEXT("AURÉLIA DOUCE"), FVector2D(30.0f, 2.0f),
			FVector2D(300.0f, 34.0f), 21);
		WaterIcon = AddPlantIcon(WidgetTree, Canvas, TEXT("WaterIcon"),
			TEXT("/Game/Botanicus/UI/Plant/Textures/T_PlantUI_Water.T_PlantUI_Water"),
			FVector2D(97.0f, 52.0f));
		GrowthIcon = AddPlantIcon(WidgetTree, Canvas, TEXT("GrowthIcon"),
			TEXT("/Game/Botanicus/UI/Plant/Textures/T_PlantUI_Growth.T_PlantUI_Growth"),
			FVector2D(205.0f, 52.0f));
		WaterPercentText = AddPlantText(WidgetTree, Canvas,
			TEXT("WaterPercentText"), TEXT("46%"), FVector2D(83.0f, 124.0f),
			FVector2D(86.0f, 32.0f), 19);
		GrowthPercentText = AddPlantText(WidgetTree, Canvas,
			TEXT("GrowthPercentText"), TEXT("32%"), FVector2D(191.0f, 124.0f),
			FVector2D(86.0f, 32.0f), 19);
		WidgetTree->RootWidget = Root;
	}
	if (UCanvasPanel* Canvas = GrowthIcon ? Cast<UCanvasPanel>(GrowthIcon->GetParent()) : nullptr)
	{
		if (SatietyIconTexture)
		{
			SatietyIcon = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("SatietyIcon"));
			SatietyIcon->SetBrushFromTexture(SatietyIconTexture, true);
			Canvas->AddChildToCanvas(SatietyIcon)->SetZOrder(2);
		}
		else
		{
			SatietySymbol = AddPlantText(WidgetTree, Canvas, TEXT("SatietySymbol"), TEXT("◆"),
				FVector2D(0., 0.), FVector2D(58.), 26);
		}
		SatietyPercentText = AddPlantText(WidgetTree, Canvas, TEXT("SatietyPercentText"), TEXT(""),
			FVector2D(0., 0.), FVector2D(86., 32.), 19);
	}
	RefreshIndicatorLayout();
	SetVisibility(ESlateVisibility::HitTestInvisible);
}

void UBotanicusPlantGrowthWidget::SetPlantState(
	FText PlantName, const float Water, const float Growth)
{
	SetPlantStatus(PlantName, Water, Growth, -1.f);
}

void UBotanicusPlantGrowthWidget::SetPlantStatus(
	FText PlantName, const float Water, const float Growth, const float Satiety)
{
	SatietyPercent = Satiety < 0.f ? -1.f : FMath::Clamp(Satiety, 0.f, 1.f);
	if (SatietyPercentText && SatietyPercent >= 0.f)
		SatietyPercentText->SetText(FText::Format(NSLOCTEXT("BotanicusPlantUI", "SatietyPercent", "{0}%"),
			FText::AsNumber(FMath::RoundToInt(SatietyPercent * 100.f))));

	WaterPercent = FMath::Clamp(Water, 0.0f, 1.0f);
	GrowthPercent = FMath::Clamp(Growth, 0.0f, 1.0f);
	if (PlantNameText)
	{
		PlantNameText->SetText(
			FText::FromString(PlantName.ToString().ToUpper()));
	}
	if (WaterPercentText)
	{
		WaterPercentText->SetText(FText::FromString(FString::Printf(
			TEXT("%d%%"), FMath::RoundToInt(WaterPercent * 100.0f))));
	}
	if (GrowthPercentText)
	{
		GrowthPercentText->SetText(FText::FromString(FString::Printf(
			TEXT("%d%%"), FMath::RoundToInt(GrowthPercent * 100.0f))));
	}
    RefreshIndicatorLayout();
	InvalidateLayoutAndVolatility();
}

int32 UBotanicusPlantGrowthWidget::NativePaint(
	const FPaintArgs& Args, const FGeometry& AllottedGeometry,
	const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, const int32 LayerId,
	const FWidgetStyle& InWidgetStyle, const bool bParentEnabled) const
{
	const FVector2D Size = AllottedGeometry.GetLocalSize();
	const float ScaleX = Size.X / 360.0f;
	const float ScaleY = Size.Y / 128.0f;
	const float Radius = 40.0f * FMath::Min(ScaleX, ScaleY);
	const bool bShowWater = GrowthPercent < 1.f;
	const bool bShowSatiety = SatietyPercent >= 0.f;
	const FIndicatorCenters Centers = GetIndicatorCenters(bShowWater, bShowSatiety);
	const auto PaintIndicator = [&](float X, float Value, FLinearColor Color)
	{
		DrawRing(OutDrawElements, AllottedGeometry, LayerId, FVector2D(X * ScaleX, 44.f * ScaleY), Radius,
			Value, Color * InWidgetStyle.GetColorAndOpacityTint());
	};
	if (bShowWater)
		PaintIndicator(Centers.Water, WaterPercent, FLinearColor(0.02f, 0.55f, 1.0f));
	PaintIndicator(Centers.Growth, GrowthPercent, FLinearColor(0.35f, 0.86f, 0.12f));
	if (bShowSatiety)
		PaintIndicator(Centers.Satiety, SatietyPercent, FLinearColor(0.96f, 0.56f, 0.20f));
	return Super::NativePaint(Args, AllottedGeometry, MyCullingRect,
		OutDrawElements, LayerId + 2, InWidgetStyle, bParentEnabled);
}

void UBotanicusPlantGrowthWidget::RefreshIndicatorLayout()
{
    if(!WidgetTree)return;
    if(auto* Root=Cast<USizeBox>(WidgetTree->RootWidget)){Root->SetWidthOverride(360);Root->SetHeightOverride(128);}
    // Reuse the authored glyphs and native rings; this group has no panel.
    WidgetTree->ForEachWidget([this](UWidget* W)
    {
        if(auto* Image=Cast<UImage>(W);Image && Image!=WaterIcon && Image!=GrowthIcon && Image!=SatietyIcon)Image->SetVisibility(ESlateVisibility::Collapsed);
        if(auto* Border=Cast<UBorder>(W))Border->SetBrushColor(FLinearColor::Transparent);
    });
    if(PlantNameText)PlantNameText->SetVisibility(ESlateVisibility::Collapsed);
	const bool bShowWater = GrowthPercent < 1.f;
	const bool bShowSatiety = SatietyPercent >= 0.f;
	const FIndicatorCenters Centers = GetIndicatorCenters(bShowWater, bShowSatiety);
	const auto Place = [](UWidget* Widget, float Center, float Y, FVector2D Size, bool bVisible)
	{
		if (!Widget)
			return;
		Widget->SetVisibility(bVisible ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		if (auto* Slot = Cast<UCanvasPanelSlot>(Widget->Slot))
		{
			Slot->SetAnchors(FAnchors(0, 0));
			Slot->SetAlignment(FVector2D::ZeroVector);
			Slot->SetPosition(FVector2D(Center - Size.X * .5, Y));
			Slot->SetSize(Size);
		}
	};
	Place(WaterIcon, Centers.Water, 15.f, FVector2D(58), bShowWater);
	Place(WaterPercentText, Centers.Water, 92.f, FVector2D(86, 32), bShowWater);
	Place(GrowthIcon, Centers.Growth, 15.f, FVector2D(58), true);
	Place(GrowthPercentText, Centers.Growth, 92.f, FVector2D(86, 32), true);
	Place(SatietyIcon, Centers.Satiety, 15.f, FVector2D(58), bShowSatiety);
	Place(SatietySymbol, Centers.Satiety, 26.f, FVector2D(58), bShowSatiety);
	Place(SatietyPercentText, Centers.Satiety, 92.f, FVector2D(86, 32), bShowSatiety);
}
