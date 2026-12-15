#include "Progression/BotanicusUpgradeShopWidget.h"

#include "BotanicusGameState.h"
#include "BotanicusPlayerController.h"
#include "Progression/BotanicusUpgradeVendor.h"
#include "InputCoreTypes.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SConstraintCanvas.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "BotanicusUpgradeShop"

void UBotanicusUpgradeShopWidget::OpenFor(ABotanicusUpgradeVendor* InVendor)
{
	Vendor = InVendor;
	SetIsFocusable(true);
}

TSharedRef<SWidget> UBotanicusUpgradeShopWidget::RebuildWidget()
{
	const auto CurrentStep = [this](EBotanicusUpgradeTrack Track)
	{
		const auto* State = GetWorld() ? GetWorld()->GetGameState<ABotanicusGameState>() : nullptr;
		return State ? State->GetVendorProgression().GetLevel(Track) : 0;
	};
	auto List = SNew(SScrollBox);
	for (const auto Track : {EBotanicusUpgradeTrack::Watering, EBotanicusUpgradeTrack::Hunting,
		EBotanicusUpgradeTrack::Visitors, EBotanicusUpgradeTrack::Delivery})
	{
		auto Section = SNew(SVerticalBox);
		Section->AddSlot().AutoHeight().Padding(0, 12, 0, 5)
		[
			SNew(STextBlock).Text(BotanicusUpgrades::GetTrackName(Track))
			.Font(FCoreStyle::GetDefaultFontStyle("Bold", 17))
		];
		const auto Steps = BotanicusUpgrades::GetSteps(Track);
		for (int32 Index = 0; Index < Steps.Num(); ++Index)
		{
			const auto& Step = Steps[Index];
			Section->AddSlot().AutoHeight().Padding(0, 1)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
				[
					SNew(STextBlock).Text(FText::Format(LOCTEXT("StepName", "{0}  {1}"), FText::AsNumber(Index + 1), Step.Name))
					.ToolTipText(Step.Description)
				]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					SNew(SBox).WidthOverride(135)
					[
						SNew(SButton)
						.IsEnabled_Lambda([this, CurrentStep, Track, Index, Cost=Step.Cost]
						{
							const auto* PC = Cast<ABotanicusPlayerController>(GetOwningPlayer());
							return PC && Vendor.IsValid() && CurrentStep(Track) == Index && PC->GetAvailableFunds() >= Cost;
						})
						.OnClicked_Lambda([this, Track, Index]
						{
							if (auto* PC = Cast<ABotanicusPlayerController>(GetOwningPlayer()); PC && Vendor.IsValid())
								Vendor->RequestUpgrade(PC, Track, Index + 1);
							return FReply::Handled();
						})
						[
							SNew(STextBlock)
							.Text_Lambda([CurrentStep, Track, Index, Cost=Step.Cost]
							{
								const int32 Current = CurrentStep(Track);
								if (Current > Index) return LOCTEXT("Purchased", "Débloqué");
								if (Current < Index) return LOCTEXT("Locked", "Verrouillé");
								return FText::Format(LOCTEXT("Price", "{0} crédits"), FText::AsNumber(Cost));
							})
						]
					]
				]
			];
		}
		List->AddSlot()[Section];
	}

	return SNew(SConstraintCanvas)
		+ SConstraintCanvas::Slot().Anchors(FAnchors(.5f,.5f)).Alignment(FVector2D(.5,.5)).Offset(FMargin(0,0,680,600))
		[
			SNew(SBorder).Padding(18).BorderBackgroundColor(FLinearColor(.12f,.09f,.055f,1))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1)
					[
						SNew(STextBlock).Text(LOCTEXT("Title", "Dépôt des améliorations"))
						.Font(FCoreStyle::GetDefaultFontStyle("Bold", 24))
					]
					+ SHorizontalBox::Slot().AutoWidth()
					[
						SNew(SButton).Text(LOCTEXT("Close", "Fermer"))
						.OnClicked_Lambda([this]{ Close(); return FReply::Handled(); })
					]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 8)
				[
					SNew(STextBlock)
					.Text_Lambda([this]
					{
						const auto* PC = Cast<ABotanicusPlayerController>(GetOwningPlayer());
						return FText::Format(LOCTEXT("Funds", "Caisse commune  ·  {0} crédits"), FText::AsNumber(PC ? PC->GetAvailableFunds() : 0));
					})
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(STextBlock).Text(LOCTEXT("Instructions", "Débloquez les améliorations ici. Les outils se commandent ensuite à la borne."))
				]
				+ SVerticalBox::Slot().FillHeight(1)
				[
					List
				]
			]
		];
}

FReply UBotanicusUpgradeShopWidget::NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	if (Event.GetKey() == EKeys::Escape)
	{
		Close();
		return FReply::Handled();
	}
	return Super::NativeOnKeyDown(Geometry, Event);
}

void UBotanicusUpgradeShopWidget::Close()
{
	RemoveFromParent();
	if (auto* PC = GetOwningPlayer())
	{
		PC->SetShowMouseCursor(false);
		PC->SetInputMode(FInputModeGameOnly());
	}
}

#undef LOCTEXT_NAMESPACE
