#include "BotanicusLocalPlayer.h"

#include "Engine/Engine.h"
#include "Misc/ConfigCacheIni.h"
#include "SceneView.h"

namespace
{
	void NeutralizeColorGrading(FFinalPostProcessSettings& Settings)
	{
		const FVector4 Neutral(1., 1., 1., 1.);
		const FVector4 Zero(0., 0., 0., 0.);
		Settings.WhiteTemp = 6500.f;
		Settings.WhiteTint = 0.f;
		Settings.ColorSaturation = Settings.ColorSaturationShadows = Settings.ColorSaturationMidtones = Settings.ColorSaturationHighlights = Neutral;
		Settings.ColorContrast = Settings.ColorContrastShadows = Settings.ColorContrastMidtones = Settings.ColorContrastHighlights = Neutral;
		Settings.ColorGamma = Settings.ColorGammaShadows = Settings.ColorGammaMidtones = Settings.ColorGammaHighlights = Neutral;
		Settings.ColorGain = Settings.ColorGainShadows = Settings.ColorGainMidtones = Settings.ColorGainHighlights = Neutral;
		Settings.ColorOffset = Settings.ColorOffsetShadows = Settings.ColorOffsetMidtones = Settings.ColorOffsetHighlights = Zero;
		Settings.ColorGradingIntensity = 0.f;
		Settings.ColorGradingLUT = nullptr;
		Settings.SetLUT(nullptr);
	}
}

FString UBotanicusLocalPlayer::GetPreferencesSection() const
{
#if WITH_EDITOR
	if (const auto* Context = GEngine ? GEngine->GetWorldContextFromWorld(GetWorld()) : nullptr;
		Context && Context->WorldType == EWorldType::PIE)
		return FString::Printf(TEXT("Botanicus.Graphics.PIE.%d.%d"), Context->PIEInstance, GetLocalPlayerIndex());
#endif
	return FString::Printf(TEXT("Botanicus.Graphics.%d"), FMath::Max(0, GetLocalPlayerIndex()));
}

void UBotanicusLocalPlayer::PlayerAdded(UGameViewportClient* InViewportClient, FPlatformUserId InUserId)
{
	Super::PlayerAdded(InViewportClient, InUserId);
	LoadVisualPreferences();
}

void UBotanicusLocalPlayer::LoadVisualPreferences()
{
	FBotanicusVisualPreferences Preferences;
	if (GConfig)
	{
		const FString Section = GetPreferencesSection();
		GConfig->GetBool(*Section, TEXT("Bloom"), Preferences.bBloom, GGameUserSettingsIni);
		GConfig->GetBool(*Section, TEXT("Vignette"), Preferences.bVignette, GGameUserSettingsIni);
		GConfig->GetBool(*Section, TEXT("ColorGrading"), Preferences.bColorGrading, GGameUserSettingsIni);
		GConfig->GetBool(*Section, TEXT("MotionBlur"), Preferences.bMotionBlur, GGameUserSettingsIni);
		GConfig->GetBool(*Section, TEXT("EmoteDepthOfField"), Preferences.bEmoteDepthOfField, GGameUserSettingsIni);
		GConfig->GetFloat(*Section, TEXT("Sharpness"), Preferences.Sharpness, GGameUserSettingsIni);
		GConfig->GetFloat(*Section, TEXT("GameplayEffects"), Preferences.GameplayEffects, GGameUserSettingsIni);
		GConfig->GetFloat(*Section, TEXT("CelShadingStrength"), CelShadingStrength, GGameUserSettingsIni);
		GConfig->GetFloat(*Section, TEXT("OutlineStrength"), OutlineStrength, GGameUserSettingsIni);
		GConfig->GetFloat(*Section, TEXT("OutlineWidthMm"), OutlineWidthMm, GGameUserSettingsIni);
	}
	ApplyVisualPreferences(Preferences, false);
	SetCartoonSettings(CelShadingStrength, OutlineStrength, OutlineWidthMm, false);
}

void UBotanicusLocalPlayer::ApplyVisualPreferences(const FBotanicusVisualPreferences& Preferences, bool bSave)
{
	VisualPreferences = Preferences;
	VisualPreferences.Sharpness = FMath::Clamp(Preferences.Sharpness, 0.f, 1.f);
	VisualPreferences.GameplayEffects = FMath::Clamp(Preferences.GameplayEffects, 0.f, 1.f);
	if (!bSave || !GConfig)
		return;

	const FString Section = GetPreferencesSection();
	GConfig->SetBool(*Section, TEXT("Bloom"), VisualPreferences.bBloom, GGameUserSettingsIni);
	GConfig->SetBool(*Section, TEXT("Vignette"), VisualPreferences.bVignette, GGameUserSettingsIni);
	GConfig->SetBool(*Section, TEXT("ColorGrading"), VisualPreferences.bColorGrading, GGameUserSettingsIni);
	GConfig->SetBool(*Section, TEXT("MotionBlur"), VisualPreferences.bMotionBlur, GGameUserSettingsIni);
	GConfig->SetBool(*Section, TEXT("EmoteDepthOfField"), VisualPreferences.bEmoteDepthOfField, GGameUserSettingsIni);
	GConfig->SetFloat(*Section, TEXT("Sharpness"), VisualPreferences.Sharpness, GGameUserSettingsIni);
	GConfig->SetFloat(*Section, TEXT("GameplayEffects"), VisualPreferences.GameplayEffects, GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
}

void UBotanicusLocalPlayer::SetCartoonSettings(float CelShading, float Outline, float WidthMm, bool bSave)
{
	CelShadingStrength = FMath::Clamp(CelShading, 0.f, 1.f);
	OutlineStrength = FMath::Clamp(Outline, 0.f, 1.f);
	OutlineWidthMm = FMath::Clamp(WidthMm, 0.f, MaxOutlineWidthMm);
	if (!bSave || !GConfig)
		return;

	const FString Section = GetPreferencesSection();
	GConfig->SetFloat(*Section, TEXT("CelShadingStrength"), CelShadingStrength, GGameUserSettingsIni);
	GConfig->SetFloat(*Section, TEXT("OutlineStrength"), OutlineStrength, GGameUserSettingsIni);
	GConfig->SetFloat(*Section, TEXT("OutlineWidthMm"), OutlineWidthMm, GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
}

FSceneView* UBotanicusLocalPlayer::CalcSceneView(FSceneViewFamily* ViewFamily, FVector& OutViewLocation,
	FRotator& OutViewRotation, FViewport* Viewport, FViewElementDrawer* ViewDrawer, int32 StereoViewIndex)
{
	FSceneView* View = Super::CalcSceneView(ViewFamily, OutViewLocation, OutViewRotation, Viewport, ViewDrawer, StereoViewIndex);
	if (!View)
		return nullptr;

	auto& Settings = View->FinalPostProcessSettings;
	if (!VisualPreferences.bBloom)
	{
		Settings.BloomIntensity = 0.f;
		Settings.BloomConvolutionIntensity = 0.f;
	}
	if (!VisualPreferences.bVignette)
		Settings.VignetteIntensity = 0.f;
	if (!VisualPreferences.bColorGrading)
		NeutralizeColorGrading(Settings);
	if (!VisualPreferences.bEmoteDepthOfField)
		Settings.DepthOfFieldEnabled = false;

	Settings.Sharpen *= VisualPreferences.Sharpness;
	Settings.MotionBlurAmount = VisualPreferences.bMotionBlur
		? (Settings.MotionBlurAmount > 0.f ? Settings.MotionBlurAmount : .22f) : 0.f;
	if (VisualPreferences.bMotionBlur && Settings.MotionBlurMax <= 0.f)
		Settings.MotionBlurMax = 4.f;
	return View;
}
