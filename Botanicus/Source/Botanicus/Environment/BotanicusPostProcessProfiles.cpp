// Copyright Epic Games, Inc. All Rights Reserved.

#include "Environment/BotanicusPostProcessProfiles.h"

#include "BlendableManager.h"
#include "BotanicusGameState.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Environment/BotanicusAmbienceDirector.h"
#include "Environment/BotanicusDayNightMath.h"
#include "Environment/BotanicusSeasonSettings.h"
#include "SceneInterface.h"
#include "SceneView.h"

namespace
{
	template<typename TValue>
	void BlendValue(TValue& Output, bool bFrom, const TValue& From, bool bTo, const TValue& To, float Alpha, float Weight)
	{
		if (bFrom || bTo)
		{
			// A missing override blends back to the authored settings of this view.
			const TValue Target = FMath::Lerp(bFrom ? From : Output, bTo ? To : Output, Alpha);
			Output = FMath::Lerp(Output, Target, Weight);
		}
	}

	void BlendColorGrade(FVector4& Saturation, FVector4& Contrast, FVector4& Gamma,
		FVector4& Gain, FVector4& Offset, const FBotanicusColorGrade& From, const FBotanicusColorGrade& To,
		float Alpha, float Weight)
	{
		BlendValue(Saturation, From.bOverrideSaturation, From.Saturation, To.bOverrideSaturation, To.Saturation, Alpha, Weight);
		BlendValue(Contrast, From.bOverrideContrast, From.Contrast, To.bOverrideContrast, To.Contrast, Alpha, Weight);
		BlendValue(Gamma, From.bOverrideGamma, From.Gamma, To.bOverrideGamma, To.Gamma, Alpha, Weight);
		BlendValue(Gain, From.bOverrideGain, From.Gain, To.bOverrideGain, To.Gain, Alpha, Weight);
		BlendValue(Offset, From.bOverrideOffset, From.Offset, To.bOverrideOffset, To.Offset, Alpha, Weight);
	}

	// Each local volume targets the same incoming grade. Higher priority layers blend over
	// earlier layers without multiplying two zone corrections in an overlap.
	struct FZonePostProcessBase
	{
		FVector4 Saturation;
		FVector4 Contrast;
		FVector4 ShadowGain;
		FVector4 MidtoneGain;
		float Bloom;
		float Vignette;

		static FName GetFName()
		{
			static const FName Name(TEXT("BotanicusZonePostProcessBase"));
			return Name;
		}
	};

	void BlendRelativeColor(FVector4& Result, const FVector4& Base, const FVector& Multiplier, float Weight)
	{
		const FVector4 Target(Base.X * Multiplier.X, Base.Y * Multiplier.Y, Base.Z * Multiplier.Z, Base.W);
		Result = FMath::Lerp(Result, Target, Weight);
	}

	void BlendProfile(FFinalPostProcessSettings& Settings, const FBotanicusPostProcessProfile& From,
		const FBotanicusPostProcessProfile& To, float Alpha, float Weight)
	{
		Weight = FMath::Clamp(Weight, 0.f, 1.f);
		BlendValue(Settings.BloomIntensity, From.bOverrideBloom, From.Bloom, To.bOverrideBloom, To.Bloom, Alpha, Weight);
		BlendValue(Settings.BloomThreshold, From.bOverrideBloomThreshold, From.BloomThreshold,
			To.bOverrideBloomThreshold, To.BloomThreshold, Alpha, Weight);
		BlendValue(Settings.WhiteTemp, From.bOverrideWhiteTemperature, From.WhiteTemperature,
			To.bOverrideWhiteTemperature, To.WhiteTemperature, Alpha, Weight);
		BlendValue(Settings.WhiteTint, From.bOverrideWhiteTint, From.WhiteTint, To.bOverrideWhiteTint, To.WhiteTint, Alpha, Weight);
		BlendValue(Settings.VignetteIntensity, From.bOverrideVignette, From.Vignette,
			To.bOverrideVignette, To.Vignette, Alpha, Weight);
		BlendValue(Settings.Sharpen, From.bOverrideSharpen, From.Sharpen, To.bOverrideSharpen, To.Sharpen, Alpha, Weight);
		BlendValue(Settings.LensFlareIntensity, From.bOverrideLensFlare, From.LensFlare,
			To.bOverrideLensFlare, To.LensFlare, Alpha, Weight);
		BlendValue(Settings.SceneFringeIntensity, From.bOverrideChromaticAberration, From.ChromaticAberration,
			To.bOverrideChromaticAberration, To.ChromaticAberration, Alpha, Weight);

		// Treat exposure as an offset; the director still owns the EV100 range and adaptation.
		const float FromEV = From.bOverrideExposure ? From.Exposure : 0.f;
		const float ToEV = To.bOverrideExposure ? To.Exposure : 0.f;
		Settings.AutoExposureBias += FMath::Lerp(FromEV, ToEV, Alpha) * Weight;

		BlendColorGrade(Settings.ColorSaturation, Settings.ColorContrast, Settings.ColorGamma,
			Settings.ColorGain, Settings.ColorOffset, From.Global, To.Global, Alpha, Weight);
		BlendColorGrade(Settings.ColorSaturationShadows, Settings.ColorContrastShadows, Settings.ColorGammaShadows,
			Settings.ColorGainShadows, Settings.ColorOffsetShadows, From.Shadows, To.Shadows, Alpha, Weight);
		BlendColorGrade(Settings.ColorSaturationMidtones, Settings.ColorContrastMidtones, Settings.ColorGammaMidtones,
			Settings.ColorGainMidtones, Settings.ColorOffsetMidtones, From.Midtones, To.Midtones, Alpha, Weight);
		BlendColorGrade(Settings.ColorSaturationHighlights, Settings.ColorContrastHighlights, Settings.ColorGammaHighlights,
			Settings.ColorGainHighlights, Settings.ColorOffsetHighlights, From.Highlights, To.Highlights, Alpha, Weight);
	}
}

UBotanicusPostProcessProfiles::UBotanicusPostProcessProfiles()
{
	for (const auto Zone : {EBotanicusPostProcessZone::Exterior, EBotanicusPostProcessZone::Preparation,
		EBotanicusPostProcessZone::Sales, EBotanicusPostProcessZone::Clandestine})
		ZoneProfiles.Add(Zone);
}

void UBotanicusPostProcessProfiles::OverrideBlendableSettings(FSceneView& View, float Weight) const
{
	if (!bUseTimeProfiles)
		return;

	const UWorld* World = View.Family && View.Family->Scene ? View.Family->Scene->GetWorld() : nullptr;
	if (!World || World->GetNetMode() == NM_DedicatedServer)
		return;

	for (TActorIterator<ABotanicusAmbienceDirector> It(World); It; ++It)
	{
		ApplyTimeProfile(View, Weight, It->GetPostProcessMinutes(), It->GetPostProcessSunrise(), It->GetPostProcessSunset());
		return;
	}

	if (const auto* State = World->GetGameState<ABotanicusGameState>())
	{
		const auto* Seasons = GetDefault<UBotanicusSeasonSettings>();
		const auto Season = Seasons->EvaluateEnvironment(State->GetCurrentDayNumber(), State->GetDayTimeMinutes()).Season;
		const auto& Profile = Seasons->GetProfile(Season);
		ApplyTimeProfile(View, Weight, State->GetDayTimeMinutes(), Profile.SunriseTimeMinutes, Profile.SunsetTimeMinutes);
	}
}

void UBotanicusPostProcessProfiles::ApplyTimeProfile(
	FSceneView& View, float Weight, float Minute, float SunriseMinute, float SunsetMinute) const
{
	Minute = BotanicusDayNight::WrapMinutes(Minute);
	SunriseMinute = FMath::Clamp(SunriseMinute, 0.f, 1438.f);
	SunsetMinute = FMath::Clamp(SunsetMinute, SunriseMinute + 1.f, 1439.f);
	const float DayLength = SunsetMinute - SunriseMinute;
	const float Width = FMath::Min(FMath::Max(1.f, TwilightMinutes), .49f * FMath::Min(DayLength, 1440.f - DayLength));
	const float AtSunrise = BotanicusDayNight::SignedMinuteDelta(SunriseMinute, Minute);
	const float AtSunset = BotanicusDayNight::SignedMinuteDelta(SunsetMinute, Minute);
	auto& Settings = View.FinalPostProcessSettings;

	if (FMath::Abs(AtSunrise) < Width)
	{
		if (AtSunrise < 0.f)
			BlendProfile(Settings, Night, Sunrise, FMath::SmoothStep(-Width, 0.f, AtSunrise), Weight);
		else
			BlendProfile(Settings, Sunrise, Day, FMath::SmoothStep(0.f, Width, AtSunrise), Weight);
		return;
	}
	if (FMath::Abs(AtSunset) < Width)
	{
		if (AtSunset < 0.f)
			BlendProfile(Settings, Day, Sunset, FMath::SmoothStep(-Width, 0.f, AtSunset), Weight);
		else
			BlendProfile(Settings, Sunset, Night, FMath::SmoothStep(0.f, Width, AtSunset), Weight);
		return;
	}

	const auto& Profile = Minute >= SunriseMinute && Minute <= SunsetMinute ? Day : Night;
	BlendProfile(Settings, Profile, Profile, 0.f, Weight);
}

void UBotanicusLocalPostProcessProfile::OverrideBlendableSettings(FSceneView& View, float Weight) const
{
	const auto* Profile = Profiles ? Profiles->ZoneProfiles.Find(Zone) : nullptr;
	if (!Profile || !Profile->bEnabled || Weight <= 0.f)
		return;

	auto& Settings = View.FinalPostProcessSettings;
	FBlendableEntry* Iterator = nullptr;
	const auto* Base = Settings.BlendableManager.IterateBlendables<FZonePostProcessBase>(Iterator);
	if (!Base)
	{
		const FZonePostProcessBase Incoming{Settings.ColorSaturation, Settings.ColorContrast, Settings.ColorGainShadows,
			Settings.ColorGainMidtones, Settings.BloomIntensity, Settings.VignetteIntensity};
		Base = Settings.BlendableManager.PushBlendableData(1.f, Incoming);
	}

	Weight = FMath::Min(Weight, 1.f);
	BlendRelativeColor(Settings.ColorSaturation, Base->Saturation, FVector(Profile->SaturationMultiplier), Weight);
	BlendRelativeColor(Settings.ColorContrast, Base->Contrast, FVector(Profile->ContrastMultiplier), Weight);
	BlendRelativeColor(Settings.ColorGainShadows, Base->ShadowGain, Profile->ShadowGainMultiplier, Weight);
	BlendRelativeColor(Settings.ColorGainMidtones, Base->MidtoneGain, Profile->MidtoneGainMultiplier, Weight);
	Settings.BloomIntensity = FMath::Lerp(Settings.BloomIntensity, Base->Bloom * Profile->BloomMultiplier, Weight);
	Settings.VignetteIntensity = FMath::Lerp(Settings.VignetteIntensity,
		FMath::Clamp(Base->Vignette + Profile->VignetteOffset, 0.f, 1.f), Weight);
}

