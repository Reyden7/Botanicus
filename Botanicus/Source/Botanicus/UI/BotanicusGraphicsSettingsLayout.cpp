#include "UI/BotanicusGraphicsSettingsWidget.h"

#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SComboBox.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWidgetSwitcher.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "BotanicusGraphics"

namespace
{
	const FLinearColor PanelColor(.075f, .035f, .015f, .99f);
	const FLinearColor Accent(1.f, .58f, .16f, 1.f);
	const FLinearColor ButtonColor(.22f, .12f, .055f, 1.f);

	TSharedRef<SHorizontalBox> MakeRow(SVerticalBox& Page, FText Label)
	{
		TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
		Page.AddSlot().AutoHeight().Padding(0.f, 3.f)[Row];
		Row->AddSlot().FillWidth(1.f).VAlign(VAlign_Center)
		[
			SNew(STextBlock).Text(Label).Font(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 13))
		];
		return Row;
	}
}

TSharedRef<SWidget> UBotanicusGraphicsSettingsWidget::ActionButton(FText Label, TFunction<void()> Action, bool bAccent)
{
	return SNew(SButton)
		.ButtonColorAndOpacity(bAccent ? Accent : ButtonColor)
		.ContentPadding(FMargin(12.f, 6.f))
		.Text(Label)
		.OnClicked_Lambda([Action = MoveTemp(Action)]()
		{
			Action();
			return FReply::Handled();
		});
}

TSharedRef<SVerticalBox> UBotanicusGraphicsSettingsWidget::AddPage(int32 Index)
{
	auto Body = SNew(SVerticalBox);
	Pages->AddSlot(Index)
	[
		SNew(SScrollBox)
		+ SScrollBox::Slot().Padding(4.f, 8.f, 16.f, 8.f)[Body]
	];
	return Body;
}

void UBotanicusGraphicsSettingsWidget::AddChoice(SVerticalBox& Page, FText Label, const TArray<FString>& Options,
	TFunction<int32()> GetIndex, TFunction<void(int32)> SetIndex, bool bResolution)
{
	auto Entry = MakeUnique<FChoice>();
	auto* Item = Entry.Get();
	Item->GetIndex = MoveTemp(GetIndex);
	Item->SetIndex = MoveTemp(SetIndex);
	for (const FString& Option : Options)
		Item->Options.Add(MakeShared<FString>(Option));

	MakeRow(Page, Label)->AddSlot().FillWidth(.65f)
	[
		SAssignNew(Item->Combo, SComboBox<FOption>)
		.OptionsSource(&Item->Options)
		.IsEnabled_Lambda([this, bResolution]
		{
			return !bPendingVideo && (!bResolution || (Draft.Mode != EWindowMode::WindowedFullscreen && Resolutions.Num() > 1));
		})
		.OnGenerateWidget_Lambda([](FOption Option) -> TSharedRef<SWidget>
		{
			return SNew(STextBlock).Text(Option ? FText::FromString(*Option) : FText::GetEmpty());
		})
		.OnSelectionChanged_Lambda([this, Item](FOption Selection, ESelectInfo::Type)
		{
			if (!Selection || bSyncing || bPendingVideo)
				return;
			Item->SetIndex(Item->Options.IndexOfByKey(Selection));
			RefreshValues();
		})
		[
			SAssignNew(Item->Selected, STextBlock)
		]
	];
	if (bResolution)
		ResolutionChoice = Item;
	Choices.Add(MoveTemp(Entry));
}

void UBotanicusGraphicsSettingsWidget::AddToggle(SVerticalBox& Page, FText Label, bool& Value)
{
	MakeRow(Page, Label)->AddSlot().FillWidth(.65f)
	[
		SNew(SCheckBox)
		.IsEnabled_Lambda([this] { return !bPendingVideo; })
		.IsChecked_Lambda([&Value] { return Value ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
		.OnCheckStateChanged_Lambda([&Value](ECheckBoxState State) { Value = State == ECheckBoxState::Checked; })
	];
}

void UBotanicusGraphicsSettingsWidget::AddSlider(SVerticalBox& Page, FText Label, float& Value,
	float Min, float Max, float Step, float DisplayFactor)
{
	const bool bRenderScale = &Value == &Draft.RenderScale;
	const auto Readout = SNew(STextBlock).MinDesiredWidth(56.f).Justification(ETextJustify::Right);
	auto Refresh = [&Value, Readout, DisplayFactor]
	{
		Readout->SetText(FText::Format(LOCTEXT("Percent", "{0} %"), FText::AsNumber(FMath::RoundToInt(Value * DisplayFactor))));
	};
	RefreshSliders.Add(Refresh);
	MakeRow(Page, Label)->AddSlot().FillWidth(.65f)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f)
		[
			SNew(SSlider).MinValue(Min).MaxValue(Max).StepSize(Step)
			.IsEnabled_Lambda([this, bRenderScale] { return !bPendingVideo && (!bRenderScale || !bDynamicResolution); })
			.Value_Lambda([&Value] { return Value; })
			.OnValueChanged_Lambda([&Value, Min, Max, Step, Refresh](float NewValue)
			{
				Value = FMath::Clamp(FMath::GridSnap(NewValue, Step), Min, Max);
				Refresh();
			})
		]
		+ SHorizontalBox::Slot().AutoWidth().Padding(6.f, 0.f)[Readout]
	];
}

TSharedRef<SWidget> UBotanicusGraphicsSettingsWidget::RebuildWidget()
{
	Choices.Reset();
	RefreshSliders.Reset();
	ResolutionChoice = nullptr;
	FrameLimitChoice = nullptr;
	ReadSettings();
	const auto Tabs = SNew(SHorizontalBox);
	const TArray<FText> TabNames{LOCTEXT("Display", "Affichage"), LOCTEXT("Quality", "Qualité graphique"),
		LOCTEXT("Effects", "Effets visuels"), LOCTEXT("Comfort", "Confort visuel")};
	for (int32 Index = 0; Index < TabNames.Num(); ++Index)
	{
		Tabs->AddSlot().FillWidth(1.f).Padding(2.f)
		[
			SNew(SButton).Text(TabNames[Index])
			.IsEnabled_Lambda([this] { return !bPendingVideo; })
			.ButtonColorAndOpacity_Lambda([this, Index] { return FSlateColor(CurrentPage == Index ? Accent : ButtonColor); })
			.OnClicked_Lambda([this, Index]
			{
				CurrentPage = Index;
				Pages->SetActiveWidgetIndex(Index);
				return FReply::Handled();
			})
		];
	}

	Pages = SNew(SWidgetSwitcher);
	const auto Display = AddPage(0);
	AddChoice(*Display, LOCTEXT("WindowMode", "Mode d’affichage"), {TEXT("Plein écran"), TEXT("Fenêtré sans bordure"), TEXT("Fenêtré")},
		[this] { return int32(Draft.Mode); }, [this](int32 Index) { Draft.Mode = EWindowMode::Type(Index); BuildResolutionOptions(); });

	TArray<FString> SizeLabels;
	for (FIntPoint Size : Resolutions)
		SizeLabels.Add(FString::Printf(TEXT("%d × %d"), Size.X, Size.Y));
	AddChoice(*Display, LOCTEXT("Resolution", "Résolution"), SizeLabels,
		[this] { return Resolutions.IndexOfByKey(Draft.Resolution); },
		[this](int32 Index) { if (Resolutions.IsValidIndex(Index)) Draft.Resolution = Resolutions[Index]; }, true);
	AddToggle(*Display, LOCTEXT("VSync", "Synchronisation verticale"), Draft.bVSync);
	TArray<FString> FpsLabels;
	for (float Limit : FrameLimits)
		FpsLabels.Add(Limit == 0.f ? TEXT("Illimité") : FString::Printf(TEXT("%g"), Limit));
	AddChoice(*Display, LOCTEXT("FrameCap", "Limite d’images par seconde"), FpsLabels,
		[this] { return FrameLimits.IndexOfByKey(Draft.FrameLimit); },
		[this](int32 Index) { if (FrameLimits.IsValidIndex(Index)) Draft.FrameLimit = FrameLimits[Index]; });
	FrameLimitChoice = Choices.Last().Get();
	AddSlider(*Display, LOCTEXT("RenderScale", "Résolution de rendu"), Draft.RenderScale, 50.f, 100.f, 1.f, 1.f);
	Display->AddSlot().AutoHeight().Padding(0.f, 8.f)
	[
		SNew(STextBlock).Text(LOCTEXT("DynamicResolution", "Résolution de rendu contrôlée par le réglage dynamique du moteur."))
		.Visibility_Lambda([this] { return bDynamicResolution ? EVisibility::Visible : EVisibility::Collapsed; })
	];
	Display->AddSlot().AutoHeight().Padding(0.f, 8.f)
	[
		SNew(STextBlock).Text(LOCTEXT("PIEPreview", "En PIE, l’aperçu d’affichage reste dans la session de test."))
		.Visibility(CanApplyVideoMode() ? EVisibility::Collapsed : EVisibility::Visible)
	];

	const auto Quality = AddPage(1);
	const TArray<FString> Levels{TEXT("Faible"), TEXT("Moyen"), TEXT("Élevé"), TEXT("Ultra")};
	auto Presets = Levels;
	Presets.Add(TEXT("Personnalisé"));
	AddChoice(*Quality, LOCTEXT("Preset", "Profil de qualité"), Presets,
		[this] { return FindPreset(); }, [this](int32 Index) { EditPreset(Index); });

	using FQuality = Scalability::FQualityLevels;
	const TPair<FText, int32 FQuality::*> Groups[] = {
		{LOCTEXT("Textures", "Textures"), &FQuality::TextureQuality},
		{LOCTEXT("Shadows", "Ombres"), &FQuality::ShadowQuality},
		{LOCTEXT("EffectsQuality", "Qualité des effets"), &FQuality::EffectsQuality},
		{LOCTEXT("Foliage", "Végétation"), &FQuality::FoliageQuality},
		{LOCTEXT("Distance", "Distance d’affichage"), &FQuality::ViewDistanceQuality},
		{LOCTEXT("PostProcess", "Post Process"), &FQuality::PostProcessQuality},
		{LOCTEXT("GI", "Éclairage global"), &FQuality::GlobalIlluminationQuality},
		{LOCTEXT("Reflections", "Réflexions"), &FQuality::ReflectionQuality},
		{LOCTEXT("AA", "Anti-aliasing"), &FQuality::AntiAliasingQuality},
	};
	for (const auto& Group : Groups)
	{
		auto ChoicesForGroup = Levels;
		if (Draft.Quality.*Group.Value == 4)
			ChoicesForGroup.Add(TEXT("Cinématique"));
		const auto Field = Group.Value;
		AddChoice(*Quality, Group.Key, ChoicesForGroup, [this, Field] { return Draft.Quality.*Field; },
			[this, Field](int32 Index) { Draft.Quality.*Field = Index; Draft.bCustom = true; });
	}

	const auto Effects = AddPage(2);
	AddToggle(*Effects, LOCTEXT("Bloom", "Bloom"), Draft.Visual.bBloom);
	AddToggle(*Effects, LOCTEXT("Vignette", "Vignette"), Draft.Visual.bVignette);
	AddToggle(*Effects, LOCTEXT("Grade", "Color Grading"), Draft.Visual.bColorGrading);
	AddSlider(*Effects, LOCTEXT("Sharpness", "Netteté"), Draft.Visual.Sharpness, 0.f, 1.f, .01f, 100.f);

	const auto Comfort = AddPage(3);
	AddToggle(*Comfort, LOCTEXT("MotionBlur", "Flou de mouvement"), Draft.Visual.bMotionBlur);
	AddToggle(*Comfort, LOCTEXT("EmoteDepth", "Profondeur de champ des emotes"), Draft.Visual.bEmoteDepthOfField);
	AddSlider(*Comfort, LOCTEXT("GameplayEffects", "Effets visuels de gameplay"), Draft.Visual.GameplayEffects, 0.f, 1.f, .01f, 100.f);

	const auto Footer = SNew(SWidgetSwitcher)
		.WidgetIndex_Lambda([this] { return bPendingVideo ? 1 : 0; })
		+ SWidgetSwitcher::Slot()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 6.f, 0.f)
			[ActionButton(LOCTEXT("Apply", "Appliquer"), [this] { Apply(); }, true)]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 6.f, 0.f)
			[ActionButton(LOCTEXT("Cancel", "Annuler"), [this] { Cancel(); })]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 6.f, 0.f)
			[ActionButton(LOCTEXT("Defaults", "Rétablir les paramètres par défaut"), [this] { SetDefaults(); })]
			+ SHorizontalBox::Slot().FillWidth(1.f).HAlign(HAlign_Right)
			[ActionButton(LOCTEXT("Back", "Retour"), [this] { GoBack(); })]
		]
		+ SWidgetSwitcher::Slot()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 6.f, 0.f)
			[ActionButton(LOCTEXT("AcceptMode", "Conserver"), [this] { Apply(); }, true)]
			+ SHorizontalBox::Slot().AutoWidth()
			[ActionButton(LOCTEXT("CancelMode", "Annuler"), [this] { Cancel(); })]
		];

	RefreshValues();
	return SNew(SBorder)
		.BorderImage(FCoreStyle::Get().GetBrush(TEXT("WhiteBrush")))
		.BorderBackgroundColor(PanelColor)
		.Padding(FMargin(22.f, 16.f))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
			[SNew(STextBlock).Text(LOCTEXT("Title", "Graphismes")).ColorAndOpacity(Accent)
				.Font(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 24))]
			+ SVerticalBox::Slot().AutoHeight()[Tabs]
			+ SVerticalBox::Slot().FillHeight(1.f)[Pages.ToSharedRef()]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f, 0.f, 8.f)
			[SAssignNew(Status, STextBlock).ColorAndOpacity(Accent).AutoWrapText(true)]
			+ SVerticalBox::Slot().AutoHeight()[Footer]
		];
}

void UBotanicusGraphicsSettingsWidget::ReleaseSlateResources(bool bReleaseChildren)
{
	Super::ReleaseSlateResources(bReleaseChildren);
	Pages.Reset();
	Status.Reset();
	Choices.Reset();
	RefreshSliders.Reset();
	ResolutionChoice = nullptr;
	FrameLimitChoice = nullptr;
}

#undef LOCTEXT_NAMESPACE
