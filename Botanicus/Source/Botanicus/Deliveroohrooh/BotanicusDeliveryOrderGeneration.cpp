#include "Deliveroohrooh/BotanicusDeliveryOrderManager.h"

#include "Algo/Count.h"
#include "BotanicusGameState.h"
#include "Catalog/BotanicusItemCatalogSubsystem.h"
#include "Deliveroohrooh/BotanicusDeliveryOrderSettings.h"
#include "Deliveroohrooh/BotanicusDeliveryOrderActors.h"
#include "EngineUtils.h"
#include "Environment/BotanicusSeasonSettings.h"
#include "Growing/BotanicusPlantSubsystem.h"

using EResult = EBotanicusDeliveryOrderResult;

EResult ABotanicusDeliveryOrderManager::CheckGeneration(bool bDevelopment, FGuid ExistingOrder) const
{
	if (!HasAuthority())
		return EResult::NotAuthority;
	const auto* State = Shop();
	if (!Settings || !Settings->bEnabled || !State ||
		(bDevelopment && (!CanUseDevelopmentButton(GetWorld()) || !Settings->bAllowPIETestOrders)))
		return EResult::Disabled;
	if (State->GetMainShopLevel() < Settings->UnlockShopLevel)
		return EResult::Locked;
	if (!bDevelopment && !IsArrivalDaylight())
		return EResult::Night;
	if (!ExistingOrder.IsValid() &&
		Algo::CountIf(Orders, [](const auto& Order) { return !IsTerminal(Order.State); }) >= GetCapacity())
		return EResult::AtCapacity;
	if (ActiveCourier.IsValid() || Algo::CountIf(Orders,
		[ExistingOrder](const auto& Order) { return IsCarrierState(Order.State) && Order.Id != ExistingOrder; })
		>= FMath::Clamp(Settings->MaxActiveCarriers, 0, 1))
		return EResult::CarrierBusy;
	return EResult::Success;
}

bool ABotanicusDeliveryOrderManager::IsArrivalDaylight() const
{
	const auto* State = Shop();
	if (!Settings || !State)
		return false;
	if (!Settings->bOnlyArriveDuringDay)
		return true;

	const auto* Seasons = GetDefault<UBotanicusSeasonSettings>();
	const float Minute = State->GetDayTimeMinutes();
	const auto& Profile = Seasons->GetProfile(Seasons->EvaluateEnvironment(State->GetCurrentDayNumber(), Minute).Season);
	return Minute >= Profile.SunriseTimeMinutes && Minute < Profile.SunsetTimeMinutes;
}

EResult ABotanicusDeliveryOrderManager::GenerateAndDispatch(bool bDevelopment, FGuid& OutId)
{
	OutId.Invalidate();
	if (HasAuthority())
		ExpireOrders();
	const FGuid PendingId = RestoredPendingOrder;
	const EResult Gate = CheckGeneration(bDevelopment, PendingId);
	if (Gate != EResult::Success)
		return Gate;

	TActorIterator<ABotanicusDeliveryOrderFlightRoute> Route(GetWorld());
	if (!Route || !Settings->PigeonClass || !Settings->PaperClass)
		return EResult::SpawnUnavailable;

	FGuid Id = PendingId;
	if (!Id.IsValid())
	{
		const EResult Result = Generate(bDevelopment, Id);
		if (Result != EResult::Success)
			return Result;
	}
	if (!DispatchCourier(Id, **Route))
	{
		if (!PendingId.IsValid())
			CancelOrder(Id);
		return EResult::SpawnUnavailable;
	}

	RestoredPendingOrder.Invalidate();
	NextArrivalSeconds = 0.;
	OutId = Id;
	return EResult::Success;
}

bool ABotanicusDeliveryOrderManager::DispatchCourier(FGuid OrderId, const ABotanicusDeliveryOrderFlightRoute& Route)
{
	FActorSpawnParameters Spawn;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	const auto* Defaults = Settings->PigeonClass.GetDefaultObject();
	const FTransform StartTransform = Route.Start->GetComponentTransform();
	const FVector Start = StartTransform.TransformPositionNoScale(Defaults->StartOffset);
	auto* Pigeon = GetWorld()->SpawnActor<ABotanicusDeliveryOrderPigeon>(
		Settings->PigeonClass, Start, StartTransform.Rotator(), Spawn);
	if (!Pigeon)
		return false;

	auto* Paper = GetWorld()->SpawnActor<ABotanicusDeliveryOrderPaper>(
		Settings->PaperClass, Start, FRotator::ZeroRotator, Spawn);
	if (!Paper || !Pigeon->BeginCourierFlight(*this, OrderId, Route, *Paper))
	{
		if (Paper)
			Paper->Destroy();
		Pigeon->Destroy();
		return false;
	}
	ActiveCourier = Pigeon;
	return true;
}

bool ABotanicusDeliveryOrderManager::BuildOrder(FName TemplateId, const FBotanicusDeliveryOrderTemplate& Model,
	FBotanicusDeliveryOrder& Order) const
{
	const auto* State = Shop();
	const auto* Game = GetGameInstance();
	const auto* Plants = Game ? Game->GetSubsystem<UBotanicusPlantSubsystem>() : nullptr;
	const auto* Items = Game ? Game->GetSubsystem<UBotanicusItemCatalogSubsystem>() : nullptr;
	if (!State || !Plants || !Items || !Model.bEnabled || Model.MinimumShopLevel > State->GetMainShopLevel()
		|| !FMath::IsFinite(Model.SelectionWeight) || Model.SelectionWeight <= 0.f
		|| !FMath::IsFinite(Model.DurationSeconds) || Model.DurationSeconds <= 0.f
		|| Model.Customer.IsEmpty() || Model.Plants.IsEmpty())
		return false;

	TSet<TPair<FName, EBotanicusOrderPackagingRequirement>> Seen;
	int64 Value = 0;
	for (const auto& Line : Model.Plants)
	{
		const auto* Plant = Plants->FindPlant(Line.PlantKey);
		const auto* Seed = Plant ? Items->FindItem(Plant->SeedItemKey) : nullptr;
		const auto* Harvest = Plant ? Items->FindItem(Plant->HarvestItemKey) : nullptr;
		const int32 SeedTabs = static_cast<int32>(EBotanicusCatalogTab::Seeds) |
			static_cast<int32>(EBotanicusCatalogTab::CarnivoreSeeds);
		if (!Plant || !Seed || !Harvest || !Seed->bPurchasable || (Seed->CatalogTabs & SeedTabs) == 0
			|| (Plant->bIsCarnivorous && (Plant->CarnivoreUnlockShopLevel <= 0 ||
				State->GetMainShopLevel() < Plant->CarnivoreUnlockShopLevel))
			|| !Harvest->bWholePlant || Harvest->SalePrice <= 0 || Line.Quantity <= 0 || Line.RequiredGrowthPercent != 100
			|| Seen.Contains({Line.PlantKey, Line.Packaging}))
			return false;
		Seen.Add({Line.PlantKey, Line.Packaging});
		auto& Entry = Order.Lines.AddDefaulted_GetRef();
		Entry.PlantKey = Line.PlantKey;
		Entry.Packaging = Line.Packaging;
		Entry.PlantName = Plant->DisplayName;
		Entry.Required = Line.Quantity;
		Entry.UnitSaleValue = State->GetTrendAdjustedSalePrice(*Harvest);
		Value += static_cast<int64>(Entry.UnitSaleValue) * Entry.Required;
		if (Value > MAX_int32)
			return false;
	}
	Order.TemplateId = TemplateId;
	Order.Customer = Model.Customer;
	Order.DurationSeconds = Model.DurationSeconds;
	Order.PlantValueCredits = static_cast<int32>(Value);
	Order.BonusCredits = FMath::Max(0, Model.BonusCredits);
	if (Value + Order.BonusCredits > MAX_int32)
		return false;
	Order.TotalCredits = Order.PlantValueCredits + Order.BonusCredits;
	Order.SuccessReputationPoints = FMath::Clamp(Model.SuccessReputationPoints, 0, 400);
	Order.ExpiryReputationPoints = FMath::Clamp(Model.ExpiryReputationPoints, 0, 400);
	return true;
}

EResult ABotanicusDeliveryOrderManager::Generate(bool bDevelopment, FGuid& OutId)
{
	OutId.Invalidate();
	if (HasAuthority())
		ExpireOrders();
	const EResult Gate = CheckGeneration(bDevelopment);
	if (Gate != EResult::Success)
		return Gate;
	const auto* Table = Settings->Templates.Get();
	if (!Table || Table->GetRowStruct() != FBotanicusDeliveryOrderTemplate::StaticStruct())
		return EResult::NoEligibleTemplate;

	// Weighted reservoir selection, without retaining every eligible order.
	FBotanicusDeliveryOrder Selected;
	double TotalWeight = 0.;
	for (const auto& Entry : Table->GetRowMap())
	{
		const auto& Model = *reinterpret_cast<const FBotanicusDeliveryOrderTemplate*>(Entry.Value);
		FBotanicusDeliveryOrder Candidate;
		if (!BuildOrder(Entry.Key, Model, Candidate))
			continue;

		TotalWeight += Model.SelectionWeight;
		if (FMath::FRand() * TotalWeight < Model.SelectionWeight)
			Selected = MoveTemp(Candidate);
	}
	if (Selected.TemplateId.IsNone())
		return EResult::NoEligibleTemplate;

	do
		Selected.Id = FGuid::NewGuid();
	while (FindOrder(Selected.Id));
	Selected.PaperId = FGuid::NewGuid();
	OutId = Selected.Id;
	// Keep a small recent history. Terminal entries never consume capacity.
	while (Orders.Num() >= GetCapacity() + 32)
	{
		const int32 Oldest = Orders.IndexOfByPredicate([](const auto& Order) { return IsTerminal(Order.State); });
		if (Oldest == INDEX_NONE)
			break;
		Orders.RemoveAt(Oldest);
	}
	auto& NewOrder = Orders.Add_GetRef(MoveTemp(Selected));
	ChangeOrder(NewOrder, EBotanicusDeliveryOrderState::Generated);
	return EResult::Success;
}

FText ABotanicusDeliveryOrderManager::GetGenerationMessage(EResult Result, const FBotanicusDeliveryOrder* Order)
{
	switch (Result)
	{
	case EResult::Success:
		if (Order)
			return FText::Format(NSLOCTEXT("Deliveroohrooh", "Generated", "Commande générée pour {0} ({1})."),
				Order->Customer, FText::FromName(Order->TemplateId));
		break;
	case EResult::Locked: return NSLOCTEXT("Deliveroohrooh", "Locked", "Le niveau de la boutique est insuffisant.");
	case EResult::Night: return NSLOCTEXT("Deliveroohrooh", "Night", "Les arrivées normales sont limitées à la journée.");
	case EResult::CarrierBusy: return NSLOCTEXT("Deliveroohrooh", "CarrierBusy", "Un pigeon voyageur est déjà en vol ou attend devant le magasin.");
	case EResult::AtCapacity: return NSLOCTEXT("Deliveroohrooh", "AtCapacity", "La capacité de commandes du magasin est atteinte.");
	case EResult::NoEligibleTemplate: return NSLOCTEXT("Deliveroohrooh", "NoTemplate", "Aucun modèle valide avec les plantes débloquées.");
	case EResult::SpawnUnavailable: return NSLOCTEXT("Deliveroohrooh", "SpawnUnavailable", "L’arrivée du pigeon n’est pas configurée dans ce niveau.");
	default: break;
	}
	return NSLOCTEXT("Deliveroohrooh", "Disabled", "La génération de test est indisponible dans cette session.");
}
