#include "UI/BotanicusDeliveryOrderPaperWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Catalog/BotanicusItemCatalogSubsystem.h"
#include "Components/Border.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/ScaleBox.h"
#include "Components/ScaleBoxSlot.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Deliveroohrooh/BotanicusDeliveryOrderManager.h"
#include "Engine/AssetManager.h"
#include "Engine/GameInstance.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Growing/BotanicusPlantSubsystem.h"
#include "Styling/CoreStyle.h"

#define LOCTEXT_NAMESPACE "DeliveroohroohPaper"

using EOrderState = EBotanicusDeliveryOrderState;

namespace
{
constexpr float FrameWidth = 3.f;
constexpr float ScrollGutter = 14.f;

FText OrderStatus(EOrderState State)
{
	switch (State)
	{
	case EOrderState::Collected:
		return LOCTEXT("Collected", "En attente d’affichage sur le tableau");
	case EOrderState::Active:
	case EOrderState::Preparing:
		return LOCTEXT("Preparing", "En cours de préparation");
	case EOrderState::ReadyForPickup:
		return LOCTEXT("Ready", "Commande complète");
	case EOrderState::DroneIncoming:
		return LOCTEXT("DroneIncoming", "En attente du drone");
	case EOrderState::Loading:
		return LOCTEXT("Loading", "Commande verrouillée · Chargement");
	case EOrderState::InTransit:
		return LOCTEXT("Shipping", "En cours d’expédition");
	case EOrderState::Completed:
		return LOCTEXT("Completed", "Livrée");
	case EOrderState::Expired:
		return LOCTEXT("Expired", "Expirée");
	case EOrderState::Destroyed:
		return LOCTEXT("Destroyed", "Détruite");
	case EOrderState::Cancelled:
		return LOCTEXT("Cancelled", "Annulée");
	default:
		return LOCTEXT("Incoming", "En cours de remise");
	}
}
}

UTextBlock* UBotanicusDeliveryOrderPaperWidget::MakeText(int32 Size, FLinearColor Color, bool bBold, float Width)
{
	auto* Text = WidgetTree->ConstructWidget<UTextBlock>();
	Text->SetFont(FCoreStyle::GetDefaultFontStyle(bBold ? TEXT("Bold") : TEXT("Regular"), Size));
	Text->SetColorAndOpacity(FSlateColor(Color));
	Text->SetWrappingPolicy(ETextWrappingPolicy::AllowPerCharacterWrapping);
	Text->SetWrapTextAt(Width > 0.f ? Width : GetBodyWidth());
	return Text;
}

float UBotanicusDeliveryOrderPaperWidget::GetBodyWidth() const
{
	return FMath::Max(100.f, LayoutWidth - PaperPadding.GetTotalSpaceAlong<Orient_Horizontal>());
}

float UBotanicusDeliveryOrderPaperWidget::GetExpandedWidth() const
{
	return LayoutWidth + 2.f * FrameWidth + ScrollGutter;
}

void UBotanicusDeliveryOrderPaperWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	auto* Edge = WidgetTree->ConstructWidget<UBorder>();
	Edge->SetBrush(*FCoreStyle::Get().GetBrush("WhiteBrush"));
	Edge->SetBrushColor(AccentColor);
	Edge->SetPadding(FMargin(FrameWidth));
	WidgetTree->RootWidget = Edge;

	Page = WidgetTree->ConstructWidget<UBorder>();
	Page->SetBrush(*FCoreStyle::Get().GetBrush("WhiteBrush"));
	Page->SetBrushColor(PaperColor);
	Page->SetPadding(FMargin(0));
	Page->SetClipping(EWidgetClipping::ClipToBounds);
	Edge->SetContent(Page);

	auto* Fit = WidgetTree->ConstructWidget<UScaleBox>();
	Fit->SetStretch(EStretch::ScaleToFit);
	Fit->SetStretchDirection(EStretchDirection::DownOnly);
	Page->SetContent(Fit);
	Layout = WidgetTree->ConstructWidget<USizeBox>();
	Layout->SetWidthOverride(LayoutWidth);
	Fit->SetContent(Layout);
	auto* FitSlot = CastChecked<UScaleBoxSlot>(Layout->Slot);
	FitSlot->SetHorizontalAlignment(HAlign_Center);
	FitSlot->SetVerticalAlignment(VAlign_Top);
	auto* InnerMargin = WidgetTree->ConstructWidget<UBorder>();
	InnerMargin->SetBrushColor(FLinearColor::Transparent);
	InnerMargin->SetPadding(PaperPadding);
	Layout->SetContent(InnerMargin);

	auto* Body = WidgetTree->ConstructWidget<UVerticalBox>();
	InnerMargin->SetContent(Body);

	auto* Company = MakeText(TitleFontSize, AccentColor, true);
	Company->SetText(LOCTEXT("Company", "deliveroohrooh"));
	Body->AddChildToVerticalBox(Company);

	Identification = MakeText(SmallFontSize, InkColor, true);
	Body->AddChildToVerticalBox(Identification)->SetPadding(FMargin(0, 0, 0, SectionSpacing));
	Customer = MakeText(BodyFontSize, InkColor);
	Body->AddChildToVerticalBox(Customer);

	auto AddPair = [this](UVerticalBox* Parent, const FText& Label, int32 Size, FLinearColor LabelColor,
		FLinearColor ValueColor, bool bBold)
	{
		const float Gap = 2.f * LineSpacing;
		const float ColumnWidth = FMath::Max(1.f, (GetBodyWidth() - Gap) * .5f);
		auto* Row = WidgetTree->ConstructWidget<UHorizontalBox>();
		auto* CaptionColumn = WidgetTree->ConstructWidget<USizeBox>();
		CaptionColumn->SetWidthOverride(ColumnWidth);
		auto* Caption = MakeText(Size, LabelColor, bBold, ColumnWidth);
		Caption->SetText(Label);
		CaptionColumn->SetContent(Caption);
		Row->AddChildToHorizontalBox(CaptionColumn)->SetPadding(FMargin(0, 0, Gap, 0));
		auto* Value = MakeText(Size, ValueColor, bBold, ColumnWidth);
		Value->SetJustification(ETextJustify::Right);
		Row->AddChildToHorizontalBox(Value)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		Parent->AddChildToVerticalBox(Row)->SetPadding(FMargin(0, LineSpacing));
		return Value;
	};
	Countdown = AddPair(Body, LOCTEXT("Time", "Temps restant"), BodyFontSize, AccentColor, GreenTimerColor, true);

	auto* Rule = MakeText(BodyFontSize, AccentColor, true);
	Rule->SetText(LOCTEXT("Maturity", "Plantes demandées · maturité 100 %"));
	Body->AddChildToVerticalBox(Rule)->SetPadding(FMargin(0, SectionSpacing, 0, LineSpacing));
	Progress = MakeText(SmallFontSize, AccentColor, true);
	Body->AddChildToVerticalBox(Progress);

	PlantRows = WidgetTree->ConstructWidget<UVerticalBox>();
	Body->AddChildToVerticalBox(PlantRows);

	AmountRows = WidgetTree->ConstructWidget<UVerticalBox>();
	Body->AddChildToVerticalBox(AmountRows);
	auto* Divider = WidgetTree->ConstructWidget<UBorder>();
	Divider->SetBrush(*FCoreStyle::Get().GetBrush("WhiteBrush"));
	Divider->SetBrushColor(AccentColor);
	Divider->SetPadding(FMargin(0, 1));
	AmountRows->AddChildToVerticalBox(Divider)->SetPadding(FMargin(0, SectionSpacing, 0, LineSpacing));
	PlantValue = AddPair(AmountRows, LOCTEXT("PlantValue", "Valeur commerciale"), BodyFontSize, InkColor, InkColor, false);
	Bonus = AddPair(AmountRows, LOCTEXT("Bonus", "Prime de commande"), BodyFontSize, InkColor, InkColor, false);
	auto* TotalLabel = MakeText(BodyFontSize, InkColor, true);
	TotalLabel->SetText(LOCTEXT("Total", "Récompense totale"));
	AmountRows->AddChildToVerticalBox(TotalLabel)->SetPadding(FMargin(0, LineSpacing, 0, 0));
	Total = MakeText(EmphasisFontSize, AccentColor, true);
	Total->SetJustification(ETextJustify::Right);
	AmountRows->AddChildToVerticalBox(Total);

	Status = MakeText(SmallFontSize, AccentColor, true);
	Body->AddChildToVerticalBox(Status)->SetPadding(FMargin(0, SectionSpacing, 0, 0));
	RefreshOrder();
}

void UBotanicusDeliveryOrderPaperWidget::BindDeliveryOrder(ABotanicusDeliveryOrderManager* Orders, FGuid InOrderId)
{
	if (Manager.Get() == Orders && OrderId == InOrderId)
		return;
	if (auto* Previous = Manager.Get())
		Previous->OnOrdersChanged.RemoveDynamic(this, &UBotanicusDeliveryOrderPaperWidget::RefreshOrder);
	Manager = Orders;
	OrderId = InOrderId;
	if (Orders)
		Orders->OnOrdersChanged.AddUniqueDynamic(this, &UBotanicusDeliveryOrderPaperWidget::RefreshOrder);
	RefreshOrder();
}

void UBotanicusDeliveryOrderPaperWidget::SetCompactMode(bool bCompactMode)
{
	if (bCompact == bCompactMode)
		return;
	bCompact = bCompactMode;
	RefreshOrder();
}

void UBotanicusDeliveryOrderPaperWidget::SetExpandedMode()
{
	if (Scroll || !Page || !Layout)
		return;
	Layout->RemoveFromParent();
	Scroll = WidgetTree->ConstructWidget<UScrollBox>();
	Scroll->SetScrollbarThickness(FVector2D(ScrollGutter - 4.f, 0.f));
	Scroll->SetScrollbarPadding(FMargin(2.f, 0.f));
	Scroll->SetScrollBarVisibility(ESlateVisibility::HitTestInvisible);
	Scroll->AddChild(Layout);
	Page->SetContent(Scroll);
}

bool UBotanicusDeliveryOrderPaperWidget::ScrollNote(bool bDown)
{
	if (!Scroll || Scroll->GetScrollOffsetOfEnd() <= 0.f)
		return false;
	const float Step = 3.f * static_cast<float>(BodyFontSize);
	Scroll->SetScrollOffset(FMath::Clamp(Scroll->GetScrollOffset() + (bDown ? Step : -Step), 0.f,
		Scroll->GetScrollOffsetOfEnd()));
	return true;
}

void UBotanicusDeliveryOrderPaperWidget::RefreshOrder()
{
	if (!PlantRows)
		return;
	const auto* Orders = Manager.Get();
	FBotanicusDeliveryOrder Order;
	const bool bFound = Orders && Orders->GetOrder(OrderId, Order);
	PlantRows->ClearChildren();
	DurationSeconds = bFound ? Order.DurationSeconds : 0.f;
	const FString Number = Order.Id.ToString(EGuidFormats::Digits).Left(8);
	Identification->SetText(bFound
		? FText::Format(LOCTEXT("OrderId", "Commande n° {0}"), FText::FromString(Number))
		: FText::GetEmpty());
	Customer->SetText(Order.Customer);
	Customer->SetVisibility(Order.Customer.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	Status->SetText(bFound ? OrderStatus(Order.State) : LOCTEXT("Unavailable", "Commande indisponible"));
	const auto Amount = [bFound](int32 Credits)
	{
		return bFound ? FText::Format(LOCTEXT("Credits", "{0} crédits"), FText::AsNumber(Credits)) : FText::GetEmpty();
	};
	PlantValue->SetText(Amount(Order.PlantValueCredits));
	Bonus->SetText(Amount(Order.BonusCredits));
	Total->SetText(Amount(Order.TotalCredits));

	auto* Game = GetGameInstance();
	auto* Plants = Game ? Game->GetSubsystem<UBotanicusPlantSubsystem>() : nullptr;
	auto* Items = Game ? Game->GetSubsystem<UBotanicusItemCatalogSubsystem>() : nullptr;
	int32 TotalRequired = 0;
	int32 TotalDeposited = 0;
	const bool bShowProgress = bFound && Order.State >= EOrderState::Active && Order.State < EOrderState::Completed;
	for (const auto& Line : Order.Lines)
	{
		TotalRequired += Line.Required;
		TotalDeposited += Line.Deposited;
		auto* Row = WidgetTree->ConstructWidget<UHorizontalBox>();
		const auto* Plant = Plants ? Plants->FindPlant(Line.PlantKey) : nullptr;
		const auto* Harvest = Plant && Items ? Items->FindItem(Plant->HarvestItemKey) : nullptr;
		const float IconWidth = bCompact ? 22.f : 27.f;
		const float Gap = 2.f * LineSpacing;
		float DescriptionWidth = GetBodyWidth();
		if (Harvest && !Harvest->Icon.IsNull())
		{
			auto* Icon = WidgetTree->ConstructWidget<UImage>();
			Icon->SetDesiredSizeOverride(FVector2D(IconWidth));
			auto* IconSlot = Row->AddChildToHorizontalBox(Icon);
			IconSlot->SetPadding(FMargin(0, 0, Gap, 0));
			IconSlot->SetVerticalAlignment(VAlign_Top);
			DescriptionWidth -= IconWidth + Gap;
			if (auto* Texture = Harvest->Icon.Get())
				Icon->SetBrushFromTexture(Texture);
			else
			{
				const auto TexturePath = Harvest->Icon.ToSoftObjectPath();
				const TWeakObjectPtr<UImage> PendingIcon(Icon);
				UAssetManager::GetStreamableManager().RequestAsyncLoad(TexturePath, [TexturePath, PendingIcon]
				{
					if (auto* Image = PendingIcon.Get())
						Image->SetBrushFromTexture(Cast<UTexture2D>(TexturePath.ResolveObject()));
				});
			}
		}

		const float CountWidth = GetBodyWidth() * .28f;
		DescriptionWidth = FMath::Max(1.f, DescriptionWidth - CountWidth - Gap);
		auto* PlantName = MakeText(BodyFontSize, InkColor, false, DescriptionWidth);
		PlantName->SetText(Line.PlantName.IsEmpty() ? FText::FromName(Line.PlantKey) : Line.PlantName);
		auto* Description = WidgetTree->ConstructWidget<UVerticalBox>();
		Description->AddChildToVerticalBox(PlantName);
		auto* Preparation = MakeText(SmallFontSize, AccentColor, false, DescriptionWidth);
		Preparation->SetText(Line.Packaging == EBotanicusOrderPackagingRequirement::SalePotRequired
			? LOCTEXT("SalePot", "Pot de vente obligatoire") : LOCTEXT("Harvested", "Sans pot de vente"));
		Description->AddChildToVerticalBox(Preparation);
		Row->AddChildToHorizontalBox(Description)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		auto* Count = MakeText(BodyFontSize, bShowProgress && Line.Deposited >= Line.Required ? GreenTimerColor : InkColor,
			true, CountWidth);
		Count->SetJustification(ETextJustify::Right);
		Count->SetText(bShowProgress
			? FText::Format(LOCTEXT("Progress", "{0} / {1}"), FText::AsNumber(Line.Deposited), FText::AsNumber(Line.Required))
			: FText::Format(LOCTEXT("Quantity", "× {0}"), FText::AsNumber(Line.Required)));
		auto* CountColumn = WidgetTree->ConstructWidget<USizeBox>();
		CountColumn->SetWidthOverride(CountWidth);
		CountColumn->SetContent(Count);
		Row->AddChildToHorizontalBox(CountColumn)->SetPadding(FMargin(Gap, 0, 0, 0));
		PlantRows->AddChildToVerticalBox(Row)->SetPadding(FMargin(0, LineSpacing));
	}
	Progress->SetVisibility(bShowProgress ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	Progress->SetText(FText::Format(LOCTEXT("OverallProgress", "Progression {0} / {1}"),
		FText::AsNumber(TotalDeposited), FText::AsNumber(TotalRequired)));
	RefreshTimer();
}

void UBotanicusDeliveryOrderPaperWidget::NativeTick(const FGeometry& Geometry, float DeltaTime)
{
	Super::NativeTick(Geometry, DeltaTime);
	RefreshCountdown();
}

void UBotanicusDeliveryOrderPaperWidget::RefreshCountdown()
{
	if (const auto* World = GetWorld(); World && World->GetTimeSeconds() >= NextCountdownRefresh)
		RefreshTimer();
}

void UBotanicusDeliveryOrderPaperWidget::RefreshTimer()
{
	if (const auto* World = GetWorld())
		NextCountdownRefresh = World->GetTimeSeconds() + 1.;
	if (!Countdown)
		return;
	const auto* Orders = Manager.Get();
	FLinearColor Unused;
	const FText Time = Orders ? Orders->GetTimerText(OrderId, Unused) : FText::GetEmpty();
	if (!Countdown->GetText().EqualTo(Time))
		Countdown->SetText(Time);

	const double Ratio = Orders && DurationSeconds > 0.f ? Orders->GetRemainingSeconds(OrderId) / DurationSeconds : 0.;
	const float Orange = FMath::Clamp(OrangeThreshold, 0.f, 1.f);
	const float Red = FMath::Clamp(RedThreshold, 0.f, Orange);
	Countdown->SetColorAndOpacity(FSlateColor(Ratio < Red ? RedTimerColor
		: Ratio <= Orange ? OrangeTimerColor : GreenTimerColor));
}

#undef LOCTEXT_NAMESPACE
