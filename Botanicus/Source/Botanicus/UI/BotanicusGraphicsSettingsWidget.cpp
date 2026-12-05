#include "UI/BotanicusGraphicsSettingsWidget.h"

#include "GameFramework/GameUserSettings.h"
#include "HAL/PlatformTime.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Widgets/Input/SComboBox.h"
#include "Widgets/Layout/SWidgetSwitcher.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	FString ResolutionLabel(FIntPoint Resolution)
	{
		return FString::Printf(TEXT("%d × %d"), Resolution.X, Resolution.Y);
	}

	constexpr int32 CustomPreset = 4;
}

UGameUserSettings* UBotanicusGraphicsSettingsWidget::NativeSettings() const
{
	return UGameUserSettings::GetGameUserSettings();
}

UBotanicusLocalPlayer* UBotanicusGraphicsSettingsWidget::LocalPlayer() const
{
	return Cast<UBotanicusLocalPlayer>(GetOwningLocalPlayer());
}

bool UBotanicusGraphicsSettingsWidget::CanApplyVideoMode() const
{
	return GetWorld() && GetWorld()->WorldType != EWorldType::PIE;
}

void UBotanicusGraphicsSettingsWidget::ReadSettings()
{
	if (const auto* Settings = NativeSettings())
	{
		Original.Mode = Settings->GetFullscreenMode();
		Original.Resolution = Settings->GetScreenResolution();
		const FIntPoint Desktop = Settings->GetDesktopResolution();
		if (Desktop.X > 0 && Desktop.Y > 0 &&
			(Original.Mode == EWindowMode::WindowedFullscreen || Original.Resolution.X <= 0 || Original.Resolution.Y <= 0))
			Original.Resolution = Desktop;
		Original.bVSync = Settings->IsVSyncEnabled();
		Original.FrameLimit = Settings->GetFrameRateLimit();
		Original.Quality = Settings->ScalabilityQuality;
		const float NativeScale = Original.Quality.ResolutionQuality;
		Original.RenderScale = NativeScale > 0.f ? FMath::Clamp(NativeScale, 50.f, 100.f) : 100.f;
		bDynamicResolution = Settings->IsDynamicResolutionEnabled();
	}
	if (const auto* Player = LocalPlayer())
		Original.Visual = Player->GetVisualPreferences();
	Original.bCustom = false;
	Draft = Original;

	if (!FrameLimits.Contains(Original.FrameLimit))
	{
		FrameLimits.Add(Original.FrameLimit);
		if (FrameLimitChoice)
		{
			FrameLimitChoice->Options.Add(MakeShared<FString>(FString::Printf(TEXT("%g"), Original.FrameLimit)));
			FrameLimitChoice->Combo->RefreshOptions();
		}
	}
	BuildResolutionOptions();
}

void UBotanicusGraphicsSettingsWidget::BeginEdit()
{
	ReadSettings();
	CurrentPage = 0;
	if (Pages)
		Pages->SetActiveWidgetIndex(CurrentPage);
	if (Status)
		Status->SetText(FText::GetEmpty());
	RefreshValues();
}

void UBotanicusGraphicsSettingsWidget::BuildResolutionOptions()
{
	TGuardValue<bool> Guard(bSyncing, true);
	Resolutions.Reset();
	const auto* Settings = NativeSettings();
	const FIntPoint Desktop = Settings ? Settings->GetDesktopResolution() : Original.Resolution;
	if (Draft.Mode == EWindowMode::WindowedFullscreen)
	{
		Draft.Resolution = Desktop.X > 0 && Desktop.Y > 0 ? Desktop : Original.Resolution;
		Resolutions.Add(Draft.Resolution);
	}
	else
	{
		if (Draft.Mode == EWindowMode::Fullscreen)
		{
			UKismetSystemLibrary::GetSupportedFullscreenResolutions(Resolutions);
			Resolutions.RemoveAll([](FIntPoint Size) { return Size.X < 800 || Size.Y < 450; });
		}
		else
		{
			UKismetSystemLibrary::GetConvenientWindowedResolutions(Resolutions);
			if (Original.Resolution.X > 0 && Original.Resolution.Y > 0 &&
				Original.Resolution.X <= Desktop.X && Original.Resolution.Y <= Desktop.Y)
				Resolutions.AddUnique(Original.Resolution);
		}
		if (Resolutions.IsEmpty() && Draft.Mode == Original.Mode && Original.Resolution.X > 0 && Original.Resolution.Y > 0)
			Resolutions.Add(Original.Resolution);

		Resolutions.Sort([](FIntPoint A, FIntPoint B) { return A.X != B.X ? A.X < B.X : A.Y < B.Y; });
		if (!Resolutions.IsEmpty() && !Resolutions.Contains(Draft.Resolution))
		{
			const FIntPoint Preferred = Draft.Resolution;
			int64 Closest = MAX_int64;
			for (FIntPoint Candidate : Resolutions)
			{
				const int64 DX = int64(Candidate.X) - Preferred.X;
				const int64 DY = int64(Candidate.Y) - Preferred.Y;
				const int64 Score = DX * DX + DY * DY;
				if (Score < Closest)
				{
					Closest = Score;
					Draft.Resolution = Candidate;
				}
			}
		}
	}
	if (ResolutionChoice)
	{
		ResolutionChoice->Options.Reset();
		for (FIntPoint Size : Resolutions)
			ResolutionChoice->Options.Add(MakeShared<FString>(ResolutionLabel(Size)));
		ResolutionChoice->Combo->RefreshOptions();
	}
}

void UBotanicusGraphicsSettingsWidget::EditPreset(int32 Index)
{
	Draft.bCustom = Index == CustomPreset;
	if (!Draft.bCustom)
	{
		const float ResolutionQuality = Draft.Quality.ResolutionQuality;
		Draft.Quality.SetFromSingleQualityLevel(Index);
		Draft.Quality.ResolutionQuality = ResolutionQuality;
	}
	RefreshValues();
}

int32 UBotanicusGraphicsSettingsWidget::FindPreset() const
{
	const int32 Level = Draft.Quality.PostProcessQuality;
	const auto& Q = Draft.Quality;
	return !Draft.bCustom && Level >= 0 && Level < CustomPreset && Q.AntiAliasingQuality == Level &&
		Q.TextureQuality == Level && Q.ShadowQuality == Level && Q.EffectsQuality == Level &&
		Q.FoliageQuality == Level && Q.ViewDistanceQuality == Level && Q.GlobalIlluminationQuality == Level &&
		Q.ReflectionQuality == Level ? Level : CustomPreset;
}

void UBotanicusGraphicsSettingsWidget::RefreshValues()
{
	TGuardValue<bool> Guard(bSyncing, true);
	for (const auto& Row : Choices)
	{
		const int32 Index = Row->GetIndex();
		const FOption Selection = Row->Options.IsValidIndex(Index) ? Row->Options[Index] : nullptr;
		Row->Combo->SetSelectedItem(Selection);
		Row->Selected->SetText(Selection ? FText::FromString(*Selection) : FText::GetEmpty());
	}
	for (const auto& Refresh : RefreshSliders)
		Refresh();
}

void UBotanicusGraphicsSettingsWidget::SetDefaults()
{
	if (bPendingVideo)
		return;

	Draft = Original;
	Draft.Mode = EWindowMode::WindowedFullscreen;
	Draft.bVSync = false;
	Draft.FrameLimit = 0.f;
	Draft.RenderScale = 100.f;
	Draft.Quality.SetDefaults();
	Draft.bCustom = false;
	Draft.Visual = FBotanicusVisualPreferences{};
	BuildResolutionOptions();
	RefreshValues();
}

void UBotanicusGraphicsSettingsWidget::Apply()
{
	auto* Settings = NativeSettings();
	if (!Settings || !LocalPlayer())
		return;
	if (bPendingVideo)
	{
		if (FPlatformTime::Seconds() >= ConfirmUntil)
			CheckConfirmation(0.f);
		else
			Commit();
		return;
	}

	const bool bVideoChanged = Draft.Mode != Original.Mode || Draft.Resolution != Original.Resolution;
	if (bVideoChanged && Resolutions.IsEmpty())
	{
		if (Status)
			Status->SetText(NSLOCTEXT("BotanicusGraphics", "NoResolution", "Aucune résolution disponible pour ce mode d’affichage."));
		return;
	}
	if (!bVideoChanged)
	{
		Commit();
		return;
	}

	bPendingVideo = true;
	ConfirmUntil = FPlatformTime::Seconds() + 15.;
	LastSeconds = INDEX_NONE;
	if (CanApplyVideoMode() && Draft.Resolution.X > 0 && Draft.Resolution.Y > 0)
	{
		Settings->SetFullscreenMode(Draft.Mode);
		Settings->SetScreenResolution(Draft.Resolution);
		Settings->ApplyResolutionSettings(false);
	}
	CheckConfirmation(0.f);
	ConfirmationTicker = FTSTicker::GetCoreTicker().AddTicker(
		FTickerDelegate::CreateUObject(this, &UBotanicusGraphicsSettingsWidget::CheckConfirmation), .2f);
}

bool UBotanicusGraphicsSettingsWidget::CheckConfirmation(float)
{
	const int32 Remaining = FMath::CeilToInt(ConfirmUntil - FPlatformTime::Seconds());
	if (Remaining <= 0)
	{
		ConfirmationTicker.Reset();
		Cancel();
		if (Status)
			Status->SetText(NSLOCTEXT("BotanicusGraphics", "Reverted", "Affichage précédent rétabli."));
		return false;
	}
	if (Status && Remaining != LastSeconds)
	{
		LastSeconds = Remaining;
		Status->SetText(FText::Format(
			NSLOCTEXT("BotanicusGraphics", "ConfirmTimer", "Conserver ce mode d’affichage ? Rétablissement dans {0} s."),
			FText::AsNumber(Remaining)));
	}
	return true;
}

void UBotanicusGraphicsSettingsWidget::Commit()
{
	auto* Settings = NativeSettings();
	auto* Player = LocalPlayer();
	if (!Settings || !Player)
		return;
	if (ConfirmationTicker.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(ConfirmationTicker);
		ConfirmationTicker.Reset();
	}
	const bool bPersistVideo = bPendingVideo && CanApplyVideoMode();
	bPendingVideo = false;
	if (bPersistVideo)
		Settings->ConfirmVideoMode();

	const bool bRenderScaleChanged = !bDynamicResolution && !FMath::IsNearlyEqual(Draft.RenderScale, Original.RenderScale);
	if (bPersistVideo || Draft.bVSync != Original.bVSync || Draft.FrameLimit != Original.FrameLimit ||
		Draft.Quality != Original.Quality || bRenderScaleChanged)
	{
		Settings->SetVSyncEnabled(Draft.bVSync);
		Settings->SetFrameRateLimit(Draft.FrameLimit);
		Settings->ScalabilityQuality = Draft.Quality;
		if (bRenderScaleChanged)
			Settings->SetResolutionScaleValueEx(Draft.RenderScale);
		Settings->ApplyNonResolutionSettings();
		Settings->SaveSettings();
	}
	Player->ApplyVisualPreferences(Draft.Visual);
	ReadSettings();
	RefreshValues();
	if (Status)
		Status->SetText(NSLOCTEXT("BotanicusGraphics", "Saved", "Paramètres appliqués."));
}

void UBotanicusGraphicsSettingsWidget::Cancel()
{
	if (ConfirmationTicker.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(ConfirmationTicker);
		ConfirmationTicker.Reset();
	}
	if (bPendingVideo && CanApplyVideoMode())
	{
		if (auto* Settings = NativeSettings())
		{
			Settings->SetScreenResolution(Original.Resolution);
			Settings->SetFullscreenMode(Original.Mode);
			Settings->ApplyResolutionSettings(false);
		}
	}
	bPendingVideo = false;
	Draft = Original;
	BuildResolutionOptions();
	RefreshValues();
	if (Status)
		Status->SetText(FText::GetEmpty());
}

void UBotanicusGraphicsSettingsWidget::AbortEdit()
{
	Cancel();
}

void UBotanicusGraphicsSettingsWidget::GoBack()
{
	Cancel();
	OnBack.ExecuteIfBound();
}

void UBotanicusGraphicsSettingsWidget::NativeDestruct()
{
	Cancel();
	Super::NativeDestruct();
}
