#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Engine/Scene.h"
#include "BotanicusGameplayPostProcessEffects.generated.h"

class UCurveFloat;
class UMaterialInterface;

UENUM(BlueprintType)
enum class EBotanicusPostProcessRetrigger : uint8
{
	Refresh,
	Restart,
	IgnoreWhileActive
};

USTRUCT(BlueprintType)
struct FBotanicusGameplayPostProcessEffect
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category="Timing", meta=(ClampMin="0", ClampMax="1"))
	float Intensity = 1.f;

	UPROPERTY(EditAnywhere, Category="Timing", meta=(ClampMin="0", Units="s"))
	float FadeIn = 0.f;

	UPROPERTY(EditAnywhere, Category="Timing", meta=(ClampMin="0", Units="s"))
	float Hold = 0.f;

	UPROPERTY(EditAnywhere, Category="Timing", meta=(ClampMin="0", Units="s"))
	float FadeOut = 0.f;

	/** Optional easing over each fade. Time and value both run from 0 to 1. */
	UPROPERTY(EditAnywhere, Category="Timing")
	TObjectPtr<UCurveFloat> IntensityCurve;

	UPROPERTY(EditAnywhere, Category="Timing")
	int32 Priority = 0;

	UPROPERTY(EditAnywhere, Category="Timing")
	EBotanicusPostProcessRetrigger Retrigger = EBotanicusPostProcessRetrigger::Refresh;

	UPROPERTY(EditAnywhere, Category="Image", meta=(ClampMin="0", ClampMax="1"))
	float EdgeOpacity = 0.f;

	UPROPERTY(EditAnywhere, Category="Image")
	FLinearColor EdgeColor = FLinearColor::Black;

	UPROPERTY(EditAnywhere, Category="Image", meta=(ClampMin="0", ClampMax="1.4"))
	float EdgeStart = .65f;

	UPROPERTY(EditAnywhere, Category="Image", meta=(ClampMin="0.01", ClampMax="1.5"))
	float EdgeEnd = 1.05f;

	UPROPERTY(EditAnywhere, Category="Image", meta=(ClampMin="0", ClampMax="2"))
	float SaturationMultiplier = 1.f;

	UPROPERTY(EditAnywhere, Category="Post Process")
	bool bUseNativeOverrides = false;

	UPROPERTY(EditAnywhere, Category="Post Process", meta=(EditCondition="bUseNativeOverrides", EditConditionHides))
	FPostProcessSettings NativeOverrides;
};

/** A local camera plays the highest-priority live effect, with the most recent effect winning ties. */
UCLASS(BlueprintType)
class BOTANICUS_API UBotanicusGameplayPostProcessEffects : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category="Effects")
	TObjectPtr<UMaterialInterface> EdgeMaterial;

	UPROPERTY(EditAnywhere, Category="Effects")
	TMap<FName, FBotanicusGameplayPostProcessEffect> Effects;
};
