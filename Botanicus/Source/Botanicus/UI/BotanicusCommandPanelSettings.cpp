// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/BotanicusCommandPanelSettings.h"

UBotanicusCommandPanelSettings::UBotanicusCommandPanelSettings()
{
	const auto AddSection = [this](FName Key, EBotanicusCommandPanelTab Tab,
		const FText& Label, const TCHAR* Icon)
	{
		FBotanicusCommandSection& Section = Sections.AddDefaulted_GetRef();
		Section.Key = Key;
		Section.Tab = Tab;
		Section.Label = Label;
		Section.DisplayOrder = Sections.Num() * 10;
		if (*Icon)
		{
			Section.Icon = TSoftObjectPtr<UTexture2D>(FSoftObjectPath(FString::Printf(
				TEXT("/Game/Botanicus/UI/Command/Textures/T_Command_%s.T_Command_%s"), Icon, Icon)));
		}
	};

	using ETab = EBotanicusCommandPanelTab;
	AddSection(TEXT("SeedNormal"), ETab::Seeds,
		NSLOCTEXT("BotanicusOrders", "SeedNormalSection", "Normal"), TEXT("Nature"));
	AddSection(TEXT("SeedWater"), ETab::Seeds,
		NSLOCTEXT("BotanicusOrders", "SeedWaterSection", "Eau"), TEXT("Water"));
	AddSection(TEXT("SeedFire"), ETab::Seeds,
		NSLOCTEXT("BotanicusOrders", "SeedFireSection", "Feu"), TEXT("Fire"));
	AddSection(TEXT("SeedIce"), ETab::Seeds,
		NSLOCTEXT("BotanicusOrders", "SeedIceSection", "Glace"), TEXT("Ice"));
	AddSection(TEXT("SeedShadow"), ETab::Seeds,
		NSLOCTEXT("BotanicusOrders", "SeedShadowSection", "Ténèbres"), TEXT("Level"));
	AddSection(TEXT("SeedCarnivores"), ETab::Seeds,
		NSLOCTEXT("BotanicusOrders", "SeedCarnivoresSection", "Plantes carnivores"), TEXT(""));
	AddSection(TEXT("Tools"), ETab::GardeningTools,
		NSLOCTEXT("BotanicusOrders", "ToolsSection", "Outils"), TEXT("WateringCan"));
	AddSection(TEXT("Companions"), ETab::GardeningTools,
		NSLOCTEXT("BotanicusOrders", "CompanionsSection", "Robots compagnons"), TEXT(""));
	AddSection(TEXT("PreparationPots"), ETab::Preparation,
		NSLOCTEXT("BotanicusOrders", "PreparationPotsSection", "Pots"), TEXT(""));
	AddSection(TEXT("Soil"), ETab::Preparation,
		NSLOCTEXT("BotanicusOrders", "SoilSection", "Terreau"), TEXT(""));
	AddSection(TEXT("PreparationFurniture"), ETab::Preparation,
		NSLOCTEXT("BotanicusOrders", "PreparationFurnitureSection", "Meubles"), TEXT("Preparation"));
	AddSection(TEXT("Packaging"), ETab::Preparation,
		NSLOCTEXT("BotanicusOrders", "PackagingSection", "Conditionnement"), TEXT(""));
	AddSection(TEXT("SalesPots"), ETab::Sales,
		NSLOCTEXT("BotanicusOrders", "SalesPotsSection", "Pots"), TEXT(""));
	AddSection(TEXT("SalesFurniture"), ETab::Sales,
		NSLOCTEXT("BotanicusOrders", "SalesFurnitureSection", "Meubles"), TEXT("Sales"));
	AddSection(TEXT("Automation"), ETab::Sales,
		NSLOCTEXT("BotanicusOrders", "AutomationSection", "Automatisation"), TEXT(""));
}
