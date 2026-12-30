// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Growing/BotanicusPlantCatalog.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "BotanicusPlantSubsystem.generated.h"

UCLASS()
class BOTANICUS_API UBotanicusPlantSubsystem
	: public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(
		FSubsystemCollectionBase& Collection) override;

	const FBotanicusPlantDefinition* FindPlant(FName PlantKey) const;
	static FName CommercialCarnivoreKey();
	static float GetPlantVisualYaw(float VisualSize);
	static FVector GetGrowthMeshOriginOffset(
		const AActor& Container, const UStaticMesh& Mesh, const FVector& Scale);
	const FBotanicusPlantDefinition* GetValidationCarnivoreDefinition() const;
	static bool AreCarnivoresUnlocked(const UWorld* World, bool bAllowValidation = true);
	const FBotanicusPlantDefinition* FindPlantBySeed(
		FName SeedItemKey) const;
	const FBotanicusPlantDefinition* FindPlantByHarvestItem(
		FName HarvestItemKey) const;

	UFUNCTION(BlueprintCallable, Category="Botanicus|Growing")
	TArray<FBotanicusPlantDefinition> GetAllPlants() const;

private:
	UPROPERTY(Transient)
	TObjectPtr<UBotanicusPlantCatalog> LoadedCatalog;

#if WITH_EDITORONLY_DATA
	UPROPERTY(Transient)
	TObjectPtr<UBotanicusPlantCatalog> DevelopmentCarnivores;
#endif

	UPROPERTY(Transient)
	TArray<FBotanicusPlantDefinition> NativeFallbackPlants;
};
