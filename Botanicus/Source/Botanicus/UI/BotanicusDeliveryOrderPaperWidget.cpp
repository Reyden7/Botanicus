#include "UI/BotanicusDeliveryOrderPaperWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Catalog/BotanicusItemCatalogSubsystem.h"
#include "Components/Border.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/ScaleBox.h"
#include "Components/ScaleBoxSlot.h"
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

UTextBlock* UBotanicusDeliveryOrderPaperWidget::MakeText(int32 Size, FLinearColor Color, bool bBold)
{
	auto* Text = WidgetTree->ConstructWidget<UTextBlock>();
	Text->SetFont(FCoreStyle::GetDefaultFontStyle(bBold ? TEXT("Bold") : TEXT("Regular"), Size));
	Text->SetColorAndOpacity(FSlateColor(Color));
	return Text;
}

void UBotanicusDeliveryOrderPaperWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	auto* Edge = WidgetTree->ConstructWidget<UBorder>();
	Edge->SetBrush(*FCoreStyle::Get().GetBrush("WhiteBrush"));
	Edge->SetBrushColor(AccentColor);
	Edge->SetPadding(FMargin(3));
	WidgetTree->RootWidget = Edge;

	auto* Paper = WidgetTree->ConstructWidget<UBorder>();
	Paper->SetBrush(*FCoreStyle::Get().GetBrush("WhiteBrush"));
	Paper->SetBrushColor(PaperColor);
	Paper->SetPadding(FMargin(33, 22));
	Edge->SetContent(Paper);

	auto* Body = WidgetTree->ConstructWidget<UVerticalBox>();
	Paper->SetContent(Body);

	auto* Company = MakeText(49, AccentColor, true);
	Company->SetText(LOCTEXT("Company", "deliveroohrooh"));
	Body->AddChildToVerticalBox(Company);

	Identification = MakeText(17, InkColor, true);
	Body->AddChildToVerticalBox(Identification)->SetPadding(FMargin(0, 0, 0, 12));
	Customer = MakeText(25, InkColor);
	Customer->SetAutoWrapText(true);
	Body->AddChildToVerticalBox(Customer);

	auto* TimeRow = WidgetTree->ConstructWidget<UHorizontalBox>();
	auto* TimeLabel = MakeText(25, AccentColor, true);
	TimeLabel->SetText(LOCTEXT("Time", "Temps restant"));
	TimeRow->AddChildToHorizontalBox(TimeLabel)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	Countdown = MakeText(29, GreenTimerColor, true);
	TimeRow->AddChildToHorizontalBox(Countdown);
	Body->AddChildToVerticalBox(TimeRow)->SetPadding(FMargin(0, 8, 0, 18));

	auto* Rule = MakeText(23, AccentColor, true);
	Rule->SetText(LOCTEXT("Maturity", "Plantes demandées · maturité 100 %"));
	Body->AddChildToVerticalBox(Rule)->SetPadding(FMargin(0, 0, 0, 5));
	Progress = MakeText(21, AccentColor, true);
	Body->AddChildToVerticalBox(Progress);

	// Keep the full list on the physical page when more requests are added to the dataset.
	auto* List = WidgetTree->ConstructWidget<USizeBox>();
	List->SetMaxDesiredHeight(270.f);
	auto* Fit = WidgetTree->ConstructWidget<UScaleBox>();
	Fit->SetStretch(EStretch::ScaleToFit);
	Fit->SetStretchDirection(EStretchDirection::DownOnly);
	PlantRows = WidgetTree->ConstructWidget<UVerticalBox>();
	Fit->SetContent(PlantRows);
	CastChecked<UScaleBoxSlot>(PlantRows->Slot)->SetHorizontalAlignment(HAlign_Fill);
	List->SetContent(Fit);
	Body->AddChildToVerticalBox(List);

	AmountRows = WidgetTree->ConstructWidget<UVerticalBox>();
	Body->AddChildToVerticalBox(AmountRows);
	auto AddAmount = [this](const FText& Label, int32 Size, bool bBold)
	{
		auto* Row = WidgetTree->ConstructWidget<UHorizontalBox>();
		auto* Caption = MakeText(Size, InkColor, bBold);
		Caption->SetText(Label);
		Row->AddChildToHorizontalBox(Caption)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		auto* Value = MakeText(Size, bBold ? AccentColor : InkColor, bBold);
		Row->AddChildToHorizontalBox(Value);
		AmountRows->AddChildToVerticalBox(Row)->SetPadding(FMargin(0, 3));
		return Value;
	};
	auto* Divider = WidgetTree->ConstructWidget<UBorder>();
	Divider->SetBrush(*FCoreStyle::Get().GetBrush("WhiteBrush"));
	Divider->SetBrushColor(AccentColor);
	Divider->SetPadding(FMargin(0, 1));
	AmountRows->AddChildToVerticalBox(Divider)->SetPadding(FMargin(0, 12, 0, 6));
	PlantValue = AddAmount(LOCTEXT("PlantValue", "Valeur commerciale"), 23, false);
	Bonus = AddAmount(LOCTEXT("Bonus", "Prime de commande"), 23, false);
	Total = AddAmount(LOCTEXT("Total", "Récompense totale"), 29, true);

	Status = MakeText(20, AccentColor, true);
	Status->SetAutoWrapText(true);
	Body->AddChildToVerticalBox(Status)->SetPadding(FMargin(0, 15, 0, 0));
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

void UBotanicusDeliveryOrderPaperWidget::RefreshOrder()
{
	if (!PlantRows)
		return;
	const auto* Orders = Manager.Get();
	FBotanicusDeliveryOrder Order;
	const bool bFound = Orders && Orders->GetOrder(OrderId, Order);
	PlantRows->ClearChildren();
	DurationSeconds = bFound ? Order.DurationSeconds : 0.f;
	const FString Number = bCompact ? Order.Id.ToString(EGuidFormats::Digits).Left(8)
		: Order.Id.ToString(EGuidFormats::DigitsWithHyphens);
	AmountRows->SetVisibility(bCompact ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	Identification->SetText(bFound
		? FText::Format(LOCTEXT("OrderId", "Commande n° {0}"), FText::FromString(Number))
		: FText::GetEmpty());
	Customer->SetText(Order.Customer);
	Customer->SetVisibility((bCompact || Order.Customer.IsEmpty()) ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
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
		if (Harvest && !Harvest->Icon.IsNull())
		{
			auto* Icon = WidgetTree->ConstructWidget<UImage>();
			Icon->SetDesiredSizeOverride(FVector2D(27, 27));
			Row->AddChildToHorizontalBox(Icon)->SetPadding(FMargin(0, 0, 9, 0));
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

		auto* PlantName = MakeText(24, InkColor);
		PlantName->SetText(Line.PlantName.IsEmpty() ? FText::FromName(Line.PlantKey) : Line.PlantName);
		PlantName->SetAutoWrapText(true);
		auto* Description = WidgetTree->ConstructWidget<UVerticalBox>();
		Description->AddChildToVerticalBox(PlantName);
		auto* Preparation = MakeText(bCompact ? 16 : 19, AccentColor);
		Preparation->SetText(Line.Packaging == EBotanicusOrderPackagingRequirement::SalePotRequired
			? LOCTEXT("SalePot", "Pot de vente obligatoire") : LOCTEXT("Harvested", "Sans pot de vente"));
		Description->AddChildToVerticalBox(Preparation);
		Row->AddChildToHorizontalBox(Description)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		auto* Count = MakeText(24, bShowProgress && Line.Deposited >= Line.Required ? GreenTimerColor : InkColor, true);
		Count->SetText(bShowProgress
			? FText::Format(LOCTEXT("Progress", "{0} / {1}"), FText::AsNumber(Line.Deposited), FText::AsNumber(Line.Required))
			: FText::Format(LOCTEXT("Quantity", "× {0}"), FText::AsNumber(Line.Required)));
		Row->AddChildToHorizontalBox(Count)->SetPadding(FMargin(9, 0, 0, 0));
		PlantRows->AddChildToVerticalBox(Row)->SetPadding(FMargin(0, 4));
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
