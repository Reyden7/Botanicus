// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Camera/PlayerCameraManager.h"
#include "BotanicusCameraManager.generated.h"

class UBotanicusGameplayPostProcessEffects;
class UMaterialInstanceDynamic;

/**
 *  Basic First Person camera manager.
 *  Limits min/max look pitch.
 */
UCLASS()
class ABotanicusCameraManager : public APlayerCameraManager
{
	GENERATED_BODY()
	
public:

	/** Constructor */
	ABotanicusCameraManager();

	virtual void UpdateCamera(float DeltaTime) override;

	UFUNCTION(BlueprintCallable, Category="Botanicus|Gameplay Post Process")
	void PlayGameplayPostProcessEffect(FName EffectId);

	UFUNCTION(BlueprintCallable, Category="Botanicus|Gameplay Post Process")
	void SetGameplayPostProcessIntensity(float Intensity);

	UFUNCTION(BlueprintPure, Category="Botanicus|Gameplay Post Process")
	float GetGameplayPostProcessIntensity() const { return GameplayPostProcessIntensity; }

	void ClearGameplayPostProcessEffects();

private:
	struct FActiveGameplayEffect
	{
		FName Id;
		double StartedAt;
		float EntryAlpha;
	};

	void ApplyGameplayPostProcessEffects();

	UPROPERTY(EditDefaultsOnly, Category="Botanicus|Gameplay Post Process")
	TObjectPtr<UBotanicusGameplayPostProcessEffects> GameplayEffects;

	UPROPERTY(EditDefaultsOnly, Category="Botanicus|Gameplay Post Process", meta=(ClampMin="0", ClampMax="1"))
	float GameplayPostProcessIntensity = 1.f;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> GameplayEdgeMID;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> CartoonMID;

	TArray<FActiveGameplayEffect> ActiveGameplayEffects;
	TWeakObjectPtr<APawn> EffectPawn;
	TWeakObjectPtr<UWorld> EffectWorld;
};
