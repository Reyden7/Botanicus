#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BotanicusPigeonHitFeedback.generated.h"

class UMaterialInstanceDynamic;
class UMaterialInterface;
class UMeshComponent;
class UStaticMesh;
class UStaticMeshComponent;
class UWidgetComponent;
class STextBlock;

USTRUCT()
struct FBotanicusPigeonHitPart
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<UStaticMesh> Mesh;

	UPROPERTY()
	FTransform RelativeTransform = FTransform::Identity;
};

/** Local, short-lived feedback for a confirmed pigeon hit. */
UCLASS(NotBlueprintable)
class BOTANICUS_API ABotanicusPigeonHitFeedback : public AActor
{
	GENERATED_BODY()

public:
	ABotanicusPigeonHitFeedback();
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	static TArray<FBotanicusPigeonHitPart> CaptureParts(const USceneComponent& Visual, const FVector& Origin);
	static void Play(UWorld& World, const FVector& Origin, int32 Score, USceneComponent* MovingVisual = nullptr,
		TConstArrayView<FBotanicusPigeonHitPart> FrozenParts = {});

private:
	void AttachFlash(USceneComponent* MovingVisual, TConstArrayView<FBotanicusPigeonHitPart> FrozenParts);
	void ClearFlash();
	void AnimateScore();

	UPROPERTY()
	TObjectPtr<UWidgetComponent> ScoreWidget;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> FlashMaterial;

	UPROPERTY()
	TArray<TObjectPtr<UMaterialInterface>> PreviousOverlays;

	TArray<TWeakObjectPtr<UMeshComponent>> FlashMeshes;
	TArray<TWeakObjectPtr<UStaticMeshComponent>> FrozenMeshes;
	TSharedPtr<STextBlock> ScoreText;
	float Age = 0.f;
};
