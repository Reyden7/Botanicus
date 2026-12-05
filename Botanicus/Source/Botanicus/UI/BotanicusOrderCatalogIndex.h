// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "Catalog/BotanicusItemCatalog.h"
#include "Growing/BotanicusPlantCatalog.h"
#include "UI/BotanicusCommandPanelSettings.h"

class UBotanicusItemCatalogSubsystem;
class UBotanicusPlantSubsystem;

struct FBotanicusCommandItem
{
	FBotanicusItemDefinition Definition;
	EBotanicusCommandPanelTab Tab = EBotanicusCommandPanelTab::Preparation;
	FName Section;
	TOptional<EBotanicusPlantElement> Element;
	bool bRequiresCarnivoreUnlock = false;
	int32 DisplayOrder = 0;
	FText Name;
	FText Path;
	FString SearchName;
	TArray<FString> NameWords;
	TArray<FString> SearchTerms;
};

/** Local presentation and search index shared by browsing and autocomplete. */
class FBotanicusOrderCatalogIndex
{
public:
	void Build(const UBotanicusItemCatalogSubsystem& Catalog,
		const UBotanicusPlantSubsystem& Plants, const UBotanicusCommandPanelSettings& Settings);
	TArray<int32> Search(const FText& Query, bool bCarnivoresUnlocked) const;
	static const FText& GetTabLabel(EBotanicusCommandPanelTab Tab);
	static bool IsVisible(const FBotanicusCommandItem& Item, bool bCarnivoresUnlocked);

	TArray<FBotanicusCommandSection> Sections;
	TArray<FBotanicusCommandItem> Items;
};
