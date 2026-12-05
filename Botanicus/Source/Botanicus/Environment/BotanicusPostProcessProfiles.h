// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/BlendableInterface.h"
#include "Engine/DataAsset.h"
#include "BotanicusPostProcessProfiles.generated.h"

class FSceneView;

USTRUCT(BlueprintType)
struct FBotanicusColorGrade
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category="Color", meta=(InlineEditConditionToggle))
	bool bOverrideSaturation = false;

	UPROPERTY(EditAnywhere, Category="Color", meta=(EditCondition="bOverrideSaturation", ColorGradingMode="saturation"))
	FVector4 Saturation = FVector4(1., 1., 1., 1.);

	UPROPERTY(EditAnywhere, Category="Color", meta=(InlineEditConditionToggle))
	bool bOverrideContrast = false;

	UPROPERTY(EditAnywhere, Category="Color", meta=(EditCondition="bOverrideContrast", ColorGradingMode="contrast"))
	FVector4 Contrast = FVector4(1., 1., 1., 1.);

	UPROPERTY(EditAnywhere, Category="Color", meta=(InlineEditConditionToggle))
	bool bOverrideGamma = false;

	UPROPERTY(EditAnywhere, Category="Color", meta=(EditCondition="bOverrideGamma", ColorGradingMode="gamma"))
	FVector4 Gamma = FVector4(1., 1., 1., 1.);

	UPROPERTY(EditAnywhere, Category="Color", meta=(InlineEditConditionToggle))
	bool bOverrideGain = false;

	UPROPERTY(EditAnywhere, Category="Color", meta=(EditCondition="bOverrideGain", ColorGradingMode="gain"))
	FVector4 Gain = FVector4(1., 1., 1., 1.);

	UPROPERTY(EditAnywhere, Category="Color", meta=(InlineEditConditionToggle))
	bool bOverrideOffset = false;

	UPROPERTY(EditAnywhere, Category="Color", meta=(EditCondition="bOverrideOffset", ColorGradingMode="offset"))
	FVector4 Offset = FVector4(0., 0., 0., 0.);
};

USTRUCT(BlueprintType)
struct FBotanicusPostProcessProfile
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category="Lens", meta=(InlineEditConditionToggle))
	bool bOverrideBloom = false;

	UPROPERTY(EditAnywhere, Category="Lens", meta=(EditCondition="bOverrideBloom", ClampMin="0.0", DisplayName="Bloom Intensity"))
	float Bloom = 0.f;

	UPROPERTY(EditAnywhere, Category="Lens", meta=(InlineEditConditionToggle))
	bool bOverrideBloomThreshold = false;

	UPROPERTY(EditAnywhere, Category="Lens", meta=(EditCondition="bOverrideBloomThreshold", ClampMin="-1.0", UIMax="8.0"))
	float BloomThreshold = 1.f;

	UPROPERTY(EditAnywhere, Category="Exposure", meta=(InlineEditConditionToggle))
	bool bOverrideExposure = false;

	UPROPERTY(EditAnywhere, Category="Exposure", meta=(EditCondition="bOverrideExposure", ClampMin="-4.0", ClampMax="4.0", DisplayName="Exposure Compensation Offset (EV)"))
	float Exposure = 0.f;

	UPROPERTY(EditAnywhere, Category="Color", meta=(InlineEditConditionToggle))
	bool bOverrideWhiteTemperature = false;

	UPROPERTY(EditAnywhere, Category="Color", meta=(EditCondition="bOverrideWhiteTemperature", ClampMin="1500.0", ClampMax="15000.0"))
	float WhiteTemperature = 6500.f;

	UPROPERTY(EditAnywhere, Category="Color", meta=(InlineEditConditionToggle))
	bool bOverrideWhiteTint = false;

	UPROPERTY(EditAnywhere, Category="Color", meta=(EditCondition="bOverrideWhiteTint", ClampMin="-1.0", ClampMax="1.0"))
	float WhiteTint = 0.f;

	UPROPERTY(EditAnywhere, Category="Lens", meta=(InlineEditConditionToggle))
	bool bOverrideVignette = false;

	UPROPERTY(EditAnywhere, Category="Lens", meta=(EditCondition="bOverrideVignette", ClampMin="0.0", ClampMax="1.0"))
	float Vignette = 0.f;

	UPROPERTY(EditAnywhere, Category="Lens", meta=(InlineEditConditionToggle))
	bool bOverrideSharpen = false;

	UPROPERTY(EditAnywhere, Category="Lens", meta=(EditCondition="bOverrideSharpen", ClampMin="0.0", ClampMax="10.0"))
	float Sharpen = 0.f;

	UPROPERTY(EditAnywhere, Category="Lens", meta=(InlineEditConditionToggle))
	bool bOverrideLensFlare = false;

	UPROPERTY(EditAnywhere, Category="Lens", meta=(EditCondition="bOverrideLensFlare", ClampMin="0.0"))
	float LensFlare = 0.f;

	UPROPERTY(EditAnywhere, Category="Lens", meta=(InlineEditConditionToggle))
	bool bOverrideChromaticAberration = false;

	UPROPERTY(EditAnywhere, Category="Lens", meta=(EditCondition="bOverrideChromaticAberration", ClampMin="0.0", ClampMax="5.0"))
	float ChromaticAberration = 0.f;

	UPROPERTY(EditAnywhere, Category="Color")
	FBotanicusColorGrade Global;

	UPROPERTY(EditAnywhere, Category="Color")
	FBotanicusColorGrade Shadows;

	UPROPERTY(EditAnywhere, Category="Color")
	FBotanicusColorGrade Midtones;

	UPROPERTY(EditAnywhere, Category="Color")
	FBotanicusColorGrade Highlights;
};

UENUM(BlueprintType)
enum class EBotanicusPostProcessZone : uint8
{
	Exterior,
	Preparation,
	Sales,
	Clandestine
};

/** Relative adjustments applied after the current time profile. */
USTRUCT(BlueprintType)
struct FBotanicusPostProcessZoneProfile
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category="Local Zone")
	bool bEnabled = false;

	UPROPERTY(EditAnywhere, Category="Local Zone", meta=(EditCondition="bEnabled", ClampMin="0.0", UIMin="0.8", UIMax="1.2"))
	float SaturationMultiplier = 1.f;

	UPROPERTY(EditAnywhere, Category="Local Zone", meta=(EditCondition="bEnabled", ClampMin="0.0", UIMin="0.8", UIMax="1.2"))
	float ContrastMultiplier = 1.f;

	UPROPERTY(EditAnywhere, Category="Local Zone", meta=(EditCondition="bEnabled", ClampMin="0.0", UIMin="0.0", UIMax="1.5"))
	float BloomMultiplier = 1.f;

	UPROPERTY(EditAnywhere, Category="Local Zone", meta=(EditCondition="bEnabled", ClampMin="-1.0", ClampMax="1.0"))
	float VignetteOffset = 0.f;

	UPROPERTY(EditAnywhere, Category="Local Zone", meta=(EditCondition="bEnabled", ClampMin="0.0"))
	FVector ShadowGainMultiplier = FVector::OneVector;

	UPROPERTY(EditAnywhere, Category="Local Zone", meta=(EditCondition="bEnabled", ClampMin="0.0"))
	FVector MidtoneGainMultiplier = FVector::OneVector;
};

/** Applies the day/night palette inside the existing unbound Post Process Volume. */
UCLASS(BlueprintType)
class BOTANICUS_API UBotanicusPostProcessProfiles : public UDataAsset, public IBlendableInterface
{
	GENERATED_BODY()

public:
	UBotanicusPostProcessProfiles();

	/** Opt in when at least one visual override is ready. Off uses the volume as authored. */
	UPROPERTY(EditAnywhere, Category="Day and Night")
	bool bUseTimeProfiles = false;

	/** Real game minutes on each side of the seasonal sunrise or sunset. */
	UPROPERTY(EditAnywhere, Category="Day and Night", meta=(ClampMin="1.0", ClampMax="180.0"))
	float TwilightMinutes = 60.f;

	UPROPERTY(EditAnywhere, Category="Day and Night")
	FBotanicusPostProcessProfile Day;
	UPROPERTY(EditAnywhere, Category="Day and Night")
	FBotanicusPostProcessProfile Sunrise;
	UPROPERTY(EditAnywhere, Category="Day and Night")
	FBotanicusPostProcessProfile Sunset;
	UPROPERTY(EditAnywhere, Category="Day and Night")
	FBotanicusPostProcessProfile Night;

	UPROPERTY(EditAnywhere, Category="Local Zones")
	TMap<EBotanicusPostProcessZone, FBotanicusPostProcessZoneProfile> ZoneProfiles;

	virtual void OverrideBlendableSettings(FSceneView& View, float Weight) const override;
	void ApplyTimeProfile(FSceneView& View, float Weight, float Minute, float SunriseMinute, float SunsetMinute) const;
};

/** Reference this asset in a bounded Post Process Volume. Its priority and radius remain native to Unreal. */
UCLASS(BlueprintType)
class BOTANICUS_API UBotanicusLocalPostProcessProfile : public UDataAsset, public IBlendableInterface
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category="Local Zone")
	TObjectPtr<UBotanicusPostProcessProfiles> Profiles;
	UPROPERTY(EditAnywhere, Category="Local Zone")
	EBotanicusPostProcessZone Zone = EBotanicusPostProcessZone::Clandestine;

	virtual void OverrideBlendableSettings(FSceneView& View, float Weight) const override;
};

