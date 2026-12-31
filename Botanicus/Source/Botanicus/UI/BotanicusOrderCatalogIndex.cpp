// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/BotanicusOrderCatalogIndex.h"

#include "Algo/LevenshteinDistance.h"
#include "Catalog/BotanicusItemCatalogSubsystem.h"
#include "Gardening/BotanicusGardeningRobot.h"
#include "Gardening/BotanicusGardeningRobotBase.h"
#include "Growing/BotanicusMultiPlantPotActor.h"
#include "Growing/BotanicusPlantPotActor.h"
#include "Growing/BotanicusPlantSubsystem.h"
#include "Growing/BotanicusWateringCanActor.h"
#include "IllegalTrade/BotanicusIllegalPlanterActor.h"
#include "Sales/BotanicusSalePotActor.h"
#include "Sales/BotanicusSelfCheckoutActor.h"
#include "Tools/BotanicusMultiToolActor.h"

namespace
{
using ETab = EBotanicusCommandPanelTab;

FName SeedSection(EBotanicusPlantElement Element)
{
	switch (Element)
	{
	case EBotanicusPlantElement::Water: return TEXT("SeedWater");
	case EBotanicusPlantElement::Fire: return TEXT("SeedFire");
	case EBotanicusPlantElement::Ice: return TEXT("SeedIce");
	case EBotanicusPlantElement::Shadow: return TEXT("SeedShadow");
	case EBotanicusPlantElement::Normal: return TEXT("SeedNormal");
	}
	return NAME_None;
}

bool HasTab(const FBotanicusItemDefinition& Item, EBotanicusCatalogTab Tab)
{
	return (Item.CatalogTabs & static_cast<int32>(Tab)) != 0;
}

void Classify(FBotanicusCommandItem& Entry, const UBotanicusPlantSubsystem& Plants)
{
	const FBotanicusItemDefinition& Item = Entry.Definition;
	const FBotanicusPlantDefinition* Plant = Plants.FindPlantBySeed(Item.ItemKey);
	if (Plant || HasTab(Item, EBotanicusCatalogTab::Seeds) ||
		HasTab(Item, EBotanicusCatalogTab::CarnivoreSeeds))
	{
		Entry.Tab = ETab::Seeds;
		Entry.bRequiresCarnivoreUnlock = HasTab(Item, EBotanicusCatalogTab::CarnivoreSeeds) ||
			(Plant && Plant->bIsCarnivorous);
		if (Plant)
		{
			Entry.Element = Plant->Element;
		}
		if (Entry.bRequiresCarnivoreUnlock)
		{
			Entry.Section = TEXT("SeedCarnivores");
		}
		else if (Entry.Element.IsSet())
		{
			Entry.Section = SeedSection(Entry.Element.GetValue());
		}
		return;
	}

	const UClass* Actor = Item.WorldActorClass.LoadSynchronous();
	if (Actor && (Actor->IsChildOf<ABotanicusGardeningRobotBase>() ||
		Actor->IsChildOf<ABotanicusGardeningRobot>()))
	{
		Entry.Tab = ETab::GardeningTools;
		Entry.Section = TEXT("Companions");
	}
	else if (Item.ItemKey == TEXT("WateringCan") ||
		(Actor && (Actor->IsChildOf<ABotanicusWateringCanActor>() ||
			Actor->IsChildOf<ABotanicusMultiToolActor>())))
	{
		Entry.Tab = ETab::GardeningTools;
		Entry.Section = TEXT("Tools");
	}
	else if (Item.ItemKey == TEXT("PottingSoil") || Item.bSaleSoil)
	{
		Entry.Tab = ETab::Preparation;
		Entry.Section = TEXT("Soil");
	}
	else if (Actor && Actor->IsChildOf<ABotanicusSalePotActor>())
	{
		Entry.Tab = ETab::Sales;
		Entry.Section = TEXT("SalesPots");
	}
	else if (Actor && Actor->IsChildOf<ABotanicusSelfCheckoutActor>())
	{
		Entry.Tab = ETab::Sales;
		Entry.Section = TEXT("Automation");
	}
	else if (Actor && (Actor->IsChildOf<ABotanicusPlantPotActor>() ||
		Actor->IsChildOf<ABotanicusMultiPlantPotActor>() ||
		Actor->IsChildOf<ABotanicusIllegalPlanterActor>()))
	{
		Entry.Tab = ETab::Preparation;
		Entry.Section = TEXT("PreparationPots");
	}
	else if (Item.ItemKey == TEXT("IllegalPreparationTable") || Item.ItemKey == TEXT("IllegalPlantPouchEmpty"))
	{
		Entry.Tab = ETab::Preparation;
		Entry.Section = TEXT("Packaging");
	}
	else if (HasTab(Item, EBotanicusCatalogTab::Preparation))
	{
		Entry.Tab = ETab::Preparation;
		if (Item.Category == EBotanicusItemCategory::Equipment)
		{
			Entry.Section = TEXT("PreparationFurniture");
		}
	}
	else if (HasTab(Item, EBotanicusCatalogTab::CareAndMaintenance))
	{
		Entry.Tab = ETab::CareAndMaintenance;
	}
	else if (HasTab(Item, EBotanicusCatalogTab::Sales))
	{
		Entry.Tab = ETab::Sales;
		Entry.Section = TEXT("SalesFurniture");
	}
	// Preparation also retains the old standalone hand tools, such as the cutter.
}

FString Normalize(const FString& Text)
{
	static const TCHAR* Accents[] = {
		TEXT("àáâãäå"), TEXT("ç"), TEXT("èéêë"), TEXT("ìíîï"), TEXT("ñ"),
		TEXT("òóôõö"), TEXT("ùúûü"), TEXT("ýÿ")
	};
	static const TCHAR Replacements[] = TEXT("aceinouy");
	FString Result;
	Result.Reserve(Text.Len());
	for (TCHAR Letter : Text.ToLower())
	{
		if (Letter >= 0x0300 && Letter <= 0x036f)
		{
			continue;
		}
		if (Letter == TEXT('œ') || Letter == TEXT('æ'))
		{
			Result += Letter == TEXT('œ') ? TEXT("oe") : TEXT("ae");
			continue;
		}
		for (int32 Index = 0; Index < UE_ARRAY_COUNT(Accents); ++Index)
		{
			if (FCString::Strchr(Accents[Index], Letter))
			{
				Letter = Replacements[Index];
				break;
			}
		}
		if (FChar::IsAlnum(Letter))
		{
			Result.AppendChar(Letter);
		}
		else if (!Result.IsEmpty() && Result[Result.Len() - 1] != TEXT(' '))
		{
			Result.AppendChar(TEXT(' '));
		}
	}
	Result.TrimEndInline();
	return Result;
}

FText ItemTypeLabel(EBotanicusItemCategory Category)
{
	switch (Category)
	{
	case EBotanicusItemCategory::Supply: return NSLOCTEXT("BotanicusOrders", "SupplyType", "Fourniture");
	case EBotanicusItemCategory::Equipment: return NSLOCTEXT("BotanicusOrders", "EquipmentType", "Équipement");
	case EBotanicusItemCategory::Decoration: return NSLOCTEXT("BotanicusOrders", "DecorationType", "Décoration");
	case EBotanicusItemCategory::Tool: return NSLOCTEXT("BotanicusOrders", "ToolType", "Outil");
	}
	return FText::GetEmpty();
}

int32 ScoreItem(const FBotanicusCommandItem& Item, const FString& Query)
{
	if (Item.SearchName == Query) return 0;
	if (Item.SearchName.StartsWith(Query)) return 1;
	if (Item.NameWords.ContainsByPredicate([&Query](const FString& Word) { return Word.StartsWith(Query); })) return 2;
	if (Item.SearchTerms.ContainsByPredicate([&Query](const FString& Term) { return Term.Contains(Query); })) return 3;
	if (Item.SearchName.Contains(Query)) return 4;
	if (Query.Len() < 3 || Query.Len() > 40)
	{
		return INDEX_NONE;
	}

	// Compare bounded prefixes as well as whole words so "aro" finds "arrosoir".
	const int32 Tolerance = Query.Len() >= 8 ? 2 : 1;
	int32 BestDistance = Tolerance + 1;
	const auto Compare = [&](const FString& Word)
	{
		for (int32 Length = FMath::Max(3, Query.Len() - Tolerance);
			Length <= FMath::Min(Word.Len(), Query.Len() + Tolerance); ++Length)
		{
			BestDistance = FMath::Min(BestDistance,
				Algo::LevenshteinDistance(Query, FStringView(*Word, Length)));
		}
	};
	Compare(Item.SearchName);
	for (const FString& Word : Item.NameWords)
	{
		Compare(Word);
	}
	return BestDistance <= Tolerance ? 4 + BestDistance : INDEX_NONE;
}
}

const FText& FBotanicusOrderCatalogIndex::GetTabLabel(EBotanicusCommandPanelTab Tab)
{
	static const FText Labels[] = {
		NSLOCTEXT("BotanicusOrders", "SeedsTabLabel", "Graines"),
		NSLOCTEXT("BotanicusOrders", "ToolsCompanionsTabLabel", "Outils / Compagnons"),
		NSLOCTEXT("BotanicusOrders", "CareTabLabel", "Soins et entretien"),
		NSLOCTEXT("BotanicusOrders", "PreparationTabLabel", "Préparation"),
		NSLOCTEXT("BotanicusOrders", "SalesTabLabel", "Vente"),
		NSLOCTEXT("BotanicusOrders", "ShopManagementTabLabel", "Gestion du magasin")
	};
	return Labels[static_cast<uint8>(Tab)];
}

void FBotanicusOrderCatalogIndex::Build(const UBotanicusItemCatalogSubsystem& Catalog,
	const UBotanicusPlantSubsystem& Plants, const UBotanicusCommandPanelSettings& Settings)
{
	Sections.Reset();
	Items.Reset();
	TSet<FName> SectionKeys;
	for (const FBotanicusCommandSection& Section : Settings.Sections)
	{
		if (!Section.Key.IsNone() && !SectionKeys.Contains(Section.Key) && Section.Tab != ETab::Buildings)
		{
			Sections.Add(Section);
			SectionKeys.Add(Section.Key);
		}
	}
	Sections.StableSort([](const auto& A, const auto& B) { return A.DisplayOrder < B.DisplayOrder; });

	const auto FindSection = [this](FName Key)
	{
		return Sections.FindByPredicate([Key](const auto& Section) { return Section.Key == Key; });
	};
	TSet<FName> Seen;
	for (const FBotanicusItemDefinition& Definition : Catalog.GetAllItems())
	{
		if (Definition.ItemKey.IsNone() || Seen.Contains(Definition.ItemKey) ||
			!Definition.bPurchasable || Definition.CatalogTabs == 0)
		{
			continue;
		}
		const FBotanicusItemDefinition* Orderable = Catalog.FindItem(Definition.ItemKey);
		if (!Orderable || !Orderable->bPurchasable)
		{
			continue;
		}
		Seen.Add(Definition.ItemKey);
		FBotanicusCommandItem& Entry = Items.AddDefaulted_GetRef();
		Entry.Definition = Definition;
		Classify(Entry, Plants);
		const FBotanicusCommandItemPresentation* Presentation = Settings.ItemPresentation.Find(Definition.ItemKey);
		if (Presentation)
		{
			Entry.DisplayOrder = Presentation->DisplayOrder;
			if (const FBotanicusCommandSection* Override = FindSection(Presentation->Section);
				Override && Entry.Tab != ETab::Seeds && Override->Tab != ETab::Seeds)
			{
				Entry.Tab = Override->Tab;
				Entry.Section = Override->Key;
			}
			for (const FText& Keyword : Presentation->SearchKeywords)
			{
				Entry.SearchTerms.Add(Normalize(Keyword.ToString()));
			}
		}
		const FBotanicusCommandSection* Section = FindSection(Entry.Section);
		if (Section && Section->Tab != Entry.Tab)
		{
			Section = nullptr;
		}
		if (!Section)
		{
			Entry.Section = NAME_None;
		}
		const FText& TabLabel = GetTabLabel(Entry.Tab);
		Entry.Name = Definition.DisplayName.IsEmpty()
			? FText::FromName(Definition.ItemKey) : Definition.DisplayName;
		Entry.Path = Section ? FText::Format(NSLOCTEXT("BotanicusOrders", "SearchPath", "{0}  ›  {1}"),
			TabLabel, Section->Label) : TabLabel;
		Entry.SearchName = Normalize(Entry.Name.ToString());
		Entry.SearchName.ParseIntoArray(Entry.NameWords, TEXT(" "), true);
		Entry.SearchTerms.Add(Normalize(TabLabel.ToString()));
		Entry.SearchTerms.Add(Normalize(ItemTypeLabel(Definition.Category).ToString()));
		if (Section)
		{
			Entry.SearchTerms.Add(Normalize(Section->Label.ToString()));
		}
		if (Entry.Element.IsSet())
		{
			if (const FBotanicusCommandSection* Element = FindSection(SeedSection(Entry.Element.GetValue())))
			{
				Entry.SearchTerms.Add(Normalize(Element->Label.ToString()));
			}
		}
	}
	Items.StableSort([](const auto& A, const auto& B)
	{
		if (A.DisplayOrder != B.DisplayOrder) return A.DisplayOrder < B.DisplayOrder;
		if (A.SearchName != B.SearchName) return A.SearchName < B.SearchName;
		return A.Definition.ItemKey.LexicalLess(B.Definition.ItemKey);
	});
}

bool FBotanicusOrderCatalogIndex::IsVisible(const FBotanicusCommandItem& Item, bool bCarnivoresUnlocked)
{
	return !Item.bRequiresCarnivoreUnlock || bCarnivoresUnlocked;
}

TArray<int32> FBotanicusOrderCatalogIndex::Search(const FText& Text, bool bCarnivoresUnlocked) const
{
	const FString Query = Normalize(Text.ToString());
	TArray<int32> Results;
	if (Query.IsEmpty())
	{
		return Results;
	}
	TArray<TPair<int32, int32>> Hits;
	for (int32 Index = 0; Index < Items.Num(); ++Index)
	{
		if (IsVisible(Items[Index], bCarnivoresUnlocked))
		{
			const int32 Score = ScoreItem(Items[Index], Query);
			if (Score != INDEX_NONE)
			{
				Hits.Emplace(Score, Index);
			}
		}
	}
	Hits.StableSort([](const auto& A, const auto& B) { return A.Key < B.Key; });
	Results.Reserve(Hits.Num());
	for (const auto& Hit : Hits)
	{
		Results.Add(Hit.Value);
	}
	return Results;
}
