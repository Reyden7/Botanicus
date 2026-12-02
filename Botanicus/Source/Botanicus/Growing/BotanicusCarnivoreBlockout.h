#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Growing/BotanicusCarnivore.h"
#include "BotanicusCarnivoreBlockout.generated.h"

class UMaterialInterface;
class UMaterialInstanceDynamic;
class UStaticMeshComponent;

UENUM(BlueprintType)
enum class EBotanicusCarnivoreMealPhase : uint8
{
	Idle, Opening, Offering, Closing, Chewing
};

/** Client-side presentation for a plant slot. This actor does not own botanical or inventory state. */
UCLASS(Blueprintable)
class BOTANICUS_API ABotanicusCarnivoreBlockout : public AActor
{
	GENERATED_BODY()

public:
	ABotanicusCarnivoreBlockout();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	void SetPlantPresentation(EBotanicusCarnivoreBehavior Behavior, float Height);
	void PlayMeal(FVector From);
	float GetMealDuration() const { return OpenDuration + OfferDuration + CloseDuration + ChewDuration; }
	void SetEscapeWarning(float Progress) { EscapeWarning = Progress; }
	void SetMobilePose(EBotanicusCarnivoreActivity Activity, float Speed, double Age, const FBotanicusCarnivoreAISettings& Profile);
	UStaticMeshComponent* GetCanopy() const { return UpperShell; }
	UStaticMeshComponent* GetStem() const { return Stem; }

protected:
	UPROPERTY(EditDefaultsOnly, Category="Feeding", meta=(ClampMin="0.01", Units="s"))
	float OpenDuration = .15f;
	UPROPERTY(EditDefaultsOnly, Category="Feeding", meta=(ClampMin="0.01", Units="s"))
	float OfferDuration = .25f;
	UPROPERTY(EditDefaultsOnly, Category="Feeding", meta=(ClampMin="0.01", Units="s"))
	float CloseDuration = .10f;
	UPROPERTY(EditDefaultsOnly, Category="Feeding", meta=(ClampMin="0.01", Units="s"))
	float ChewDuration = 1.f;
	UPROPERTY(EditDefaultsOnly, Category="Feeding", meta=(ClampMin="1", ClampMax="8"))
	int32 ChewCount = 4;
	UPROPERTY(EditDefaultsOnly, Category="Appearance")
	TObjectPtr<UMaterialInterface> PaletteMaterial;
	UPROPERTY(EditDefaultsOnly, Category="Appearance")
	TObjectPtr<UMaterialInterface> MeatMaterial;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Presentation")
	TObjectPtr<USceneComponent> StemPivot;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Presentation")
	TObjectPtr<USceneComponent> UpperJaw;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Presentation")
	TObjectPtr<USceneComponent> LowerJaw;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Presentation")
	TObjectPtr<USceneComponent> LeftLeafPivot;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Presentation")
	TObjectPtr<USceneComponent> RightLeafPivot;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="Presentation")
	EBotanicusCarnivoreBehavior CurrentBehavior = EBotanicusCarnivoreBehavior::Satisfied;
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="Presentation")
	EBotanicusCarnivoreMealPhase MealPhase = EBotanicusCarnivoreMealPhase::Idle;
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="Presentation")
	float JawAngle = 0.f;

	UFUNCTION(BlueprintImplementableEvent, Category="Presentation")
	void OnBehaviorChanged(EBotanicusCarnivoreBehavior Behavior);
	UFUNCTION(BlueprintImplementableEvent, Category="Presentation")
	void OnMealQueued(FVector From);

private:
	void ApplyPalette();
	void BeginMeal(FVector From);

	UPROPERTY() TObjectPtr<UStaticMeshComponent> Stem;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> UpperShell;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> FoodVisual;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Shells;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Leaves;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Teeth;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Interior;
	UPROPERTY(VisibleAnywhere, Category="Presentation") TArray<TObjectPtr<USceneComponent>> RootPivots;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> RootParts;
	EBotanicusCarnivoreActivity MobileActivity = EBotanicusCarnivoreActivity::Potted;
	double MobileActionAge = 0.;
	float EscapeWarning = 0.f;
	float MobileSpeed = 0.f;
	float RootCycle = 0.f;
	float WindupTime = .25f;
	float BiteTime = .15f;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> ShellColor;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> LeafColor;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> StemColor;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> IvoryColor;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> InteriorColor;
	TArray<FVector> QueuedMeals;
	FVector MealFrom = FVector::ZeroVector;
	double MealStart = -1.;
};
