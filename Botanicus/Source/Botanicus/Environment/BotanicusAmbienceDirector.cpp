#include "Environment/BotanicusAmbienceDirector.h"
#include "Environment/BotanicusClandestineDoor.h"

#include "Botanicus.h"
#include "Visuals/BotanicusNoctifloreSettings.h"
#include "BotanicusGameState.h"
#include "Environment/BotanicusDayNightMath.h"
#include "Environment/BotanicusSeasonSettings.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/LightComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Curves/CurveFloat.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/Light.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/SkyLight.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"
#include "UObject/Script.h"
#include "UObject/UnrealType.h"

namespace
{
	template<typename TProperty, typename TValue>
	void SetSkyProperty(AActor* Sky, const TCHAR* Name, TValue Value)
	{
		if (TProperty* Property = FindFProperty<TProperty>(Sky->GetClass(), Name))
		{
			Property->SetPropertyValue_InContainer(Sky, Value);
		}
	}

	void SetSkyNumber(AActor* Sky, const TCHAR* Name, double Value)
	{
		// UE5 Blueprint real variables may be doubles, including this legacy sky.
		if (FNumericProperty* Property = FindFProperty<FNumericProperty>(Sky->GetClass(), Name))
		{
			if (Property->IsFloatingPoint())
			{
				Property->SetFloatingPointPropertyValue(Property->ContainerPtrToValuePtr<void>(Sky), Value);
			}
		}
	}
}

ABotanicusAmbienceDirector::ABotanicusAmbienceDirector()
{
	bReplicates = false;
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bAllowTickOnDedicatedServer = false;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("AmbienceRoot")));

	static ConstructorHelpers::FObjectFinderOptional<UMaterialInterface> Sky(
		TEXT("/Game/Botanicus/Materials/Sky/M_BotanicusStylizedSky.M_BotanicusStylizedSky"));
	StylizedSkyMaterial = Sky.Get();
}

void ABotanicusAmbienceDirector::BeginPlay()
{
	Super::BeginPlay();
	if (GetNetMode() == NM_DedicatedServer)
	{
		SetActorTickEnabled(false);
		return;
	}
	InitializeBindings();
	RefreshFromGameState(0.0f);
}

void ABotanicusAmbienceDirector::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	RefreshFromGameState(DeltaSeconds);
}

void ABotanicusAmbienceDirector::InitializeBindings()
{
	if (bBindingsInitialized) return;
	bBindingsInitialized = true;
	if (IsValid(Sun)) Sun->GetLightComponent()->SetMobility(EComponentMobility::Movable);
	if (bEnableStylizedShadows && !SunShadowPreview.IsSet())
		ApplySunShadowSourceAngle(SunShadowSourceAngle);
	if (IsValid(LegacySkySphere))
	{
		if (FObjectPropertyBase* Property = FindFProperty<FObjectPropertyBase>(LegacySkySphere->GetClass(), TEXT("Directional light actor")))
		{
			Property->SetObjectPropertyValue_InContainer(LegacySkySphere, Sun.Get());
		}
		SetSkyProperty<FBoolProperty>(LegacySkySphere, TEXT("Colors determined by sun position"), true);
		UFunction* Function = LegacySkySphere->FindFunction(TEXT("UpdateSunDirection"));
		if (Function && Function->ParmsSize == 0) SkyUpdateFunction = Function;
		else UE_LOG(LogBotanicus, Warning, TEXT("Ambience: bound sky has no parameterless UpdateSunDirection; inspect its adapter."));

		if (StylizedSkyMaterial && GetWorld() && GetWorld()->IsGameWorld())
		{
			if (auto* Mesh = LegacySkySphere->FindComponentByClass<UStaticMeshComponent>(); Mesh && Mesh->GetNumMaterials() > 0)
				StylizedSkyInstance = Mesh->CreateDynamicMaterialInstance(0, StylizedSkyMaterial);
		}
	}
	ApplyExposureSettings();
}

EBotanicusSunShadowPreview ABotanicusAmbienceDirector::GetSunShadowPreview() const
{
	return SunShadowPreview.Get(bEnableStylizedShadows ? EBotanicusSunShadowPreview::Cartoon : EBotanicusSunShadowPreview::Original);
}

bool ABotanicusAmbienceDirector::SetSunShadowPreview(EBotanicusSunShadowPreview Profile)
{
	TOptional<float> SourceAngle;
	switch (Profile)
	{
	case EBotanicusSunShadowPreview::Original:
		break;
	case EBotanicusSunShadowPreview::SoftStylized:
		SourceAngle = SoftSunShadowSourceAngle;
		break;
	case EBotanicusSunShadowPreview::Cartoon:
		SourceAngle = SunShadowSourceAngle;
		break;
	case EBotanicusSunShadowPreview::StrongCartoon:
		SourceAngle = StrongSunShadowSourceAngle;
		break;
	default:
		return false;
	}
	if (!ApplySunShadowSourceAngle(SourceAngle))
		return false;
	SunShadowPreview = Profile;
	return true;
}

bool ABotanicusAmbienceDirector::ApplySunShadowSourceAngle(TOptional<float> SourceAngle)
{
	if (!GetWorld() || !GetWorld()->IsGameWorld() || GetNetMode() == NM_DedicatedServer || !IsValid(Sun))
		return false;
	auto* Light = Sun->FindComponentByClass<UDirectionalLightComponent>();
	if (!Light)
		return false;

	// Each peer has an independent presentation world. Capture the authored angle
	// before the first local override, and restore it exactly on Original.
	if (PreviewSunLight.Get() != Light)
	{
		if (auto* PreviousLight = PreviewSunLight.Get())
			PreviousLight->SetLightSourceAngle(OriginalSunShadowSourceAngle);
		PreviewSunLight = Light;
		OriginalSunShadowSourceAngle = Light->LightSourceAngle;
	}
	const float Desired = SourceAngle.IsSet() ? FMath::Clamp(SourceAngle.GetValue(), 0.f, 90.f) : OriginalSunShadowSourceAngle;
	if (Desired != Light->LightSourceAngle)
		Light->SetLightSourceAngle(Desired);
	return true;
}

EBotanicusShadowTintPreview ABotanicusAmbienceDirector::GetShadowTintPreview() const
{
	return ShadowTintPreview.Get(bEnableStylizedShadowTint ? EBotanicusShadowTintPreview::StrongCartoon : EBotanicusShadowTintPreview::Original);
}

bool ABotanicusAmbienceDirector::SetShadowTintPreview(EBotanicusShadowTintPreview Profile)
{
	if (!GetWorld() || !GetWorld()->IsGameWorld() || GetNetMode() == NM_DedicatedServer || !IsValid(SkyLight))
		return false;
	if (Profile > EBotanicusShadowTintPreview::StrongCartoon)
		return false;

	ShadowTintPreview = Profile;
	if (BaseSkyLightColor.IsSet())
		ApplySkyLightColor(*SkyLight->GetLightComponent(), BaseSkyLightColor.GetValue());
	return true;
}

float ABotanicusAmbienceDirector::GetShadowTintStrength() const
{
	switch (GetShadowTintPreview())
	{
	case EBotanicusShadowTintPreview::Light:
		return LightTintPresetStrength;
	case EBotanicusShadowTintPreview::Cartoon:
		return CartoonTintPresetStrength;
	case EBotanicusShadowTintPreview::StrongCartoon:
		return StrongTintPresetStrength;
	default:
		return 0.f;
	}
}

FLinearColor ABotanicusAmbienceDirector::GetTemporalShadowTint() const
{
	// Use the existing smoothed clock and seasonal solar phase, including midnight wrapping.
	const float Angle = BotanicusDayNight::Evaluate(PostProcessMinutes, PostProcessSunrise, PostProcessSunset).SolarAngle;
	constexpr float TwilightArc = UE_PI / 8.f;
	if (Angle <= UE_PI)
	{
		const float Dawn = 1.f - FMath::SmoothStep(0.f, TwilightArc, Angle);
		const float Sunset = FMath::SmoothStep(UE_PI - TwilightArc, UE_PI, Angle);
		return FMath::Lerp(FMath::Lerp(DayShadowTint, DawnShadowTint, Dawn), SunsetShadowTint, Sunset);
	}
	const bool bBeforeMidnight = Angle < 1.5f * UE_PI;
	const float FromHorizon = bBeforeMidnight ? Angle - UE_PI : 2.f * UE_PI - Angle;
	return FMath::Lerp(bBeforeMidnight ? SunsetShadowTint : DawnShadowTint, NightShadowTint,
		FMath::SmoothStep(0.f, TwilightArc, FromHorizon));
}

void ABotanicusAmbienceDirector::ApplySkyLightColor(USkyLightComponent& Light, const FLinearColor& BaseColor) const
{
	const float Strength = FMath::Clamp(GetShadowTintStrength(), 0.f, 1.f) * FMath::Clamp(ShadowTintIntensity, 0.f, 1.f);
	if (Strength <= 0.f)
	{
		Light.SetLightColor(BaseColor);
		return;
	}

	// Tint only the existing fill light. Keep the original luminance where possible
	// and reserve headroom for the sky light's color representation.
	const FLinearColor Tint = GetTemporalShadowTint().GetClamped(0.f, 1.f);
	FLinearColor Target = BaseColor * FLinearColor(Tint.R, Tint.G, Tint.B, 1.f);
	const float Luminance = Target.GetLuminance();
	if (Luminance <= UE_SMALL_NUMBER)
	{
		Light.SetLightColor(BaseColor);
		return;
	}
	const float Scale = FMath::Min(BaseColor.GetLuminance() / Luminance, 1.f / FMath::Max3(Target.R, Target.G, Target.B));
	Target.R *= Scale;
	Target.G *= Scale;
	Target.B *= Scale;
	Light.SetLightColor(FMath::Lerp(BaseColor, Target, Strength));
}

void ABotanicusAmbienceDirector::ApplyExposureSettings()
{
	if (!bManageExposure || !IsValid(ExposureVolume)) return;
	FPostProcessSettings& Settings = ExposureVolume->Settings;
	Settings.bOverride_AutoExposureMethod = true;
	Settings.AutoExposureMethod = AEM_Histogram;
	Settings.bOverride_AutoExposureMinBrightness = true;
	Settings.bOverride_AutoExposureMaxBrightness = true;
	Settings.AutoExposureMinBrightness = FMath::Min(MinimumEV100, MaximumEV100);
	Settings.AutoExposureMaxBrightness = FMath::Max(Settings.AutoExposureMinBrightness + 0.01f, FMath::Max(MinimumEV100, MaximumEV100));
	Settings.bOverride_AutoExposureBias = true;
	Settings.AutoExposureBias = ExposureCompensation;
	Settings.bOverride_AutoExposureSpeedUp = true;
	Settings.bOverride_AutoExposureSpeedDown = true;
	Settings.AutoExposureSpeedUp = FMath::Max(0.1f, ExposureSpeedUp);
	Settings.AutoExposureSpeedDown = FMath::Max(0.1f, ExposureSpeedDown);
	Settings.bOverride_LocalExposureHighlightContrastScale = true;
	Settings.bOverride_LocalExposureShadowContrastScale = true;
	Settings.LocalExposureHighlightContrastScale = LocalHighlightContrast;
	Settings.LocalExposureShadowContrastScale = LocalShadowContrast;
}

void ABotanicusAmbienceDirector::RefreshFromGameState(float DeltaSeconds)
{
	if (!GetWorld() || GetNetMode() == NM_DedicatedServer) return;
	const ABotanicusGameState* State = GetWorld()->GetGameState<ABotanicusGameState>();
	if (!State) return; // Clients may not have their initial GameState yet.
	InitializeBindings();
	const float Target = State->GetDayTimeMinutes();
	const bool bFirstSample = !bHasTimeSample;
	const bool bJump = bHasTimeSample && FMath::Abs(BotanicusDayNight::SignedMinuteDelta(VisualMinutes, Target)) >= SnapThresholdMinutes;
	VisualMinutes = bFirstSample ? Target : BotanicusDayNight::SmoothMinutes(
		VisualMinutes, Target, DeltaSeconds, VisualResponseSeconds, SnapThresholdMinutes);
	// Keep the lighting's existing snap behaviour; only the grading follows a continuous sample.
	PostProcessMinutes = bFirstSample ? Target : BotanicusDayNight::SmoothMinutes(
		PostProcessMinutes, Target, DeltaSeconds, FMath::Max(.05f, PostProcessResponseSeconds), 721.f);
	bHasTimeSample = true;
    const auto* Noct=GetDefault<UBotanicusNoctifloreSettings>();
    const float TargetWeight=State->IsIllegalTradeActive() ? 1.f : 0.f;
    // First sample / late join is correct immediately; subsequent activation fades.
    const float Response=FMath::Clamp(Noct->LightTransitionSeconds,0.f,5.f);
    ClandestineWeight=!bClandestineSample || !Noct->bEnabled || Response<=0.f ? TargetWeight :
        FMath::Lerp(ClandestineWeight,TargetWeight,1.f-FMath::Exp(-3.f*FMath::Max(0.f,DeltaSeconds)/Response));
    bClandestineSample=true;
    ApplyPresentation(VisualMinutes, State->GetCurrentDayNumber(), State->IsIllegalTradeActive(), bFirstSample || bJump);
}

void ABotanicusAmbienceDirector::PreviewAtHour(float Hour, int32 DayNumber, bool bClandestine)
{
#if WITH_EDITOR
	if (GetWorld() && !GetWorld()->IsGameWorld())
	{
		InitializeBindings();
		ApplyExposureSettings();
		ClandestineWeight=bClandestine ? 1.f : 0.f;
		PostProcessMinutes = BotanicusDayNight::WrapMinutes(Hour * 60.0f);
		ApplyPresentation(PostProcessMinutes, DayNumber, bClandestine, true);
	}
#endif
}

FVector ABotanicusAmbienceDirector::GetSolarLightDirection(float SolarAngle) const
{
	const float Tilt = FMath::DegreesToRadians(FMath::Clamp(MaximumSunElevation, 5.f, 85.f));
	const float Height = FMath::Sin(SolarAngle);
	return FRotator(0.f, SolarAzimuth, 0.f).RotateVector(FVector(
		FMath::Cos(SolarAngle), FMath::Cos(Tilt) * Height, -FMath::Sin(Tilt) * Height));
}

bool ABotanicusAmbienceDirector::UpdateStylizedSky(float Sunrise, float Sunset)
{
	if (!StylizedSkyInstance)
		return false;

	// Use the same smoothed clock sample as the time-of-day grading.
	const auto Phase = BotanicusDayNight::Evaluate(PostProcessMinutes, Sunrise, Sunset);
	const float Height = FMath::Sin(Phase.SolarAngle);
	const float Day = FMath::SmoothStep(.04f, .52f, Height);
	const float Night = 1.f - FMath::SmoothStep(-.30f, -.06f, Height);
	const float Twilight = 1.f - Day - Night;
	const auto Blend = [Day, Night, Twilight](const FLinearColor& DayColor, const FLinearColor& TwilightColor,
		const FLinearColor& NightColor)
	{
		return DayColor * Day + TwilightColor * Twilight + NightColor * Night;
	};

	auto& Material = *StylizedSkyInstance;
	Material.SetVectorParameterValue(TEXT("Zenith"), Blend(DayPalette.Zenith, TwilightPalette.Zenith, NightPalette.Zenith));
	Material.SetVectorParameterValue(TEXT("Horizon"), Blend(DayPalette.Horizon, TwilightPalette.Horizon, NightPalette.Horizon));
	Material.SetVectorParameterValue(TEXT("HorizonHaze"), FMath::Lerp(NightFogColor, DayFogColor, Phase.SkyBlend));
	Material.SetVectorParameterValue(TEXT("CloudTint"), Blend(DayPalette.Clouds, TwilightPalette.Clouds, NightPalette.Clouds));
	Material.SetVectorParameterValue(TEXT("SunDirection"), FLinearColor(-GetSolarLightDirection(Phase.SolarAngle)));
	Material.SetVectorParameterValue(TEXT("CloudOffset"), FLinearColor(FMath::Cos(Phase.SolarAngle) * .075f, Height * .075f, 0.f));
	Material.SetScalarParameterValue(TEXT("Twilight"), Twilight);
	Material.SetScalarParameterValue(TEXT("Night"), Night);
	Material.SetScalarParameterValue(TEXT("CloudCoverage"), FMath::Clamp(CloudCoverage, 0.f, 1.f));
	Material.SetScalarParameterValue(TEXT("CloudOpacity"), FMath::Clamp(CloudOpacity, 0.f, 1.f));
	Material.SetScalarParameterValue(TEXT("Stars"), Night * FMath::Clamp(StarVisibility, 0.f, 1.f));
	Material.SetScalarParameterValue(TEXT("Moon"), Night * FMath::Clamp(MoonVisibility, 0.f, 1.f));
	Material.SetScalarParameterValue(TEXT("SkyIntensity"), FMath::Max(0.f, SkyAppearanceIntensity));
	return true;
}

void ABotanicusAmbienceDirector::ApplyPresentation(float Minutes, int32 DayNumber, bool bClandestine, bool bForceSky)
{
	const UBotanicusSeasonSettings* Seasons = GetDefault<UBotanicusSeasonSettings>();
	const EBotanicusSeason Season = Seasons->EvaluateEnvironment(DayNumber, Minutes).Season;
	const FBotanicusSeasonEnvironmentProfile& Profile = Seasons->GetProfile(Season);
	PostProcessSunrise = Profile.SunriseTimeMinutes;
	PostProcessSunset = Profile.SunsetTimeMinutes;
	const BotanicusDayNight::FPhase Phase = BotanicusDayNight::Evaluate(Minutes, Profile.SunriseTimeMinutes, Profile.SunsetTimeMinutes);
	if (IsValid(Sun))
	{
		Sun->SetActorRotation(GetSolarLightDirection(Phase.SolarAngle).Rotation());
		ULightComponent* Light = Sun->GetLightComponent();
		const float IntensityFactor = SunIntensityCurve ? FMath::Max(0.0f, SunIntensityCurve->GetFloatValue(Phase.Daylight)) : Phase.Daylight;
		// Even an accidentally nonzero curve endpoint cannot create a nocturnal sun.
		Light->SetIntensity(Phase.Daylight > KINDA_SMALL_NUMBER ? DaySunIntensity * IntensityFactor : 0.0f);
		Light->SetLightColor(FMath::Lerp(HorizonSunColor, NoonSunColor, FMath::Clamp(Phase.Daylight * 2.0f, 0.0f, 1.0f)));
	}
	if (IsValid(SkyLight))
	{
		USkyLightComponent* Light = SkyLight->GetLightComponent();
		Light->SetIntensity(FMath::Lerp(NightSkyIntensity, DaySkyIntensity, Phase.SkyBlend));
		BaseSkyLightColor = FMath::Lerp(NightSkyTint, FLinearColor::White, Phase.SkyBlend);
		ApplySkyLightColor(*Light, BaseSkyLightColor.GetValue());
		// No RecaptureSky, cubemap changes or real-time captures in this update.
	}
	if (IsValid(HeightFog))
	{
		UExponentialHeightFogComponent* Fog = HeightFog->GetComponent();
		Fog->SetFogDensity(FMath::Lerp(NightFogDensity, DayFogDensity, Phase.SkyBlend));
		Fog->SetFogInscatteringColor(FMath::Lerp(NightFogColor, DayFogColor, Phase.SkyBlend));
	}
	for (ALight* Actor : InteriorLights)
	{
		if (!IsValid(Actor)) continue;
        float PublicWeight=1.f;
        if(IsValid(ClandestineDoor))
        {
            const auto* GS=GetWorld()->GetGameState<ABotanicusGameState>();
            PublicWeight=ClandestineDoor->IsPresentationReady() ? ClandestineDoor->GetPublicLightWeight() : GS && GS->IsMainShopOpen() ? 1.f:0.f;
        }
        Actor->GetLightComponent()->SetIntensity(FMath::Lerp(StandbyIntensity,FMath::Lerp(InteriorNightIntensity,InteriorDayIntensity,Phase.SkyBlend),PublicWeight));
        Actor->GetLightComponent()->SetLightColor(FMath::Lerp(StandbyTint,InteriorTint,PublicWeight));
	}
	for (ALight* Actor : ClandestineLights)
	{
		if (!IsValid(Actor)) continue;
		const auto* Noct=GetDefault<UBotanicusNoctifloreSettings>();
        const float Variation=1.f+FMath::Clamp(Noct->LightVariation,0.f,.05f)*FMath::Sin(GetWorld()->GetTimeSeconds()*.45f);
        const float Weight=Noct->bEnabled ? ClandestineWeight : (bClandestine ? 1.f : 0.f);
        const float NeonWeight=IsValid(ClandestineDoor) ? ClandestineDoor->GetNeonWeight() : (1.f-Phase.SkyBlend)*Weight;
        Actor->GetLightComponent()->SetIntensity(ClandestineIntensity * NeonWeight *
            (Noct->bEnabled ? FMath::Clamp(Noct->LightIntensityMultiplier,.5f,1.5f)*Variation : 1.f));
        Actor->GetLightComponent()->SetLightColor(IsValid(ClandestineDoor) ? ClandestineDoor->NeonColor : Noct->bEnabled ? Noct->LightTint : ClandestineTint);
	}
	const double Now = FPlatformTime::Seconds();
	if (IsValid(LegacySkySphere) && (bForceSky || Now - LastSkyUpdateRealSeconds >= FMath::Max(.05f, SkyMaterialUpdateInterval)))
	{
		if (!UpdateStylizedSky(Profile.SunriseTimeMinutes, Profile.SunsetTimeMinutes) && SkyUpdateFunction.IsValid())
		{
			SetSkyNumber(LegacySkySphere, TEXT("Sun brightness"), SkySunBrightness * Phase.Daylight);
			SetSkyNumber(LegacySkySphere, TEXT("Stars brightness"), StarsBrightness);
			FEditorScriptExecutionGuard ScriptGuard;
			LegacySkySphere->ProcessEvent(SkyUpdateFunction.Get(), nullptr);
		}
		LastSkyUpdateRealSeconds = Now;
	}
}
