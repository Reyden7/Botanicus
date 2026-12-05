#pragma once

#include "Blueprint/UserWidget.h"
#include "BotanicusLocalPlayer.h"
#include "Containers/Ticker.h"
#include "GenericPlatform/GenericWindow.h"
#include "Scalability.h"
#include "BotanicusGraphicsSettingsWidget.generated.h"

class SComboBoxBase;
class STextBlock;
class SVerticalBox;
class SWidgetSwitcher;
class UGameUserSettings;
template<typename OptionType> class SComboBox;

UCLASS()
class BOTANICUS_API UBotanicusGraphicsSettingsWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void BeginEdit();
	void AbortEdit();
	void GoBack();
	FSimpleDelegate OnBack;

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void ReleaseSlateResources(bool bReleaseChildren) override;
	virtual void NativeDestruct() override;

private:
	using FOption = TSharedPtr<FString>;

	struct FSettings
	{
		EWindowMode::Type Mode = EWindowMode::Windowed;
		FIntPoint Resolution = FIntPoint::ZeroValue;
		bool bVSync = false;
		float FrameLimit = 0.f;
		float RenderScale = 100.f;
		Scalability::FQualityLevels Quality;
		FBotanicusVisualPreferences Visual;
		bool bCustom = false;
	};

	struct FChoice
	{
		TArray<FOption> Options;
		TFunction<int32()> GetIndex;
		TFunction<void(int32)> SetIndex;
		TSharedPtr<SComboBox<FOption>> Combo;
		TSharedPtr<STextBlock> Selected;
	};

	void ReadSettings();
	void BuildResolutionOptions();
	void RefreshValues();
	void EditPreset(int32 Index);
	int32 FindPreset() const;
	void Apply();
	void Commit();
	void Cancel();
	void SetDefaults();
	bool CheckConfirmation(float DeltaSeconds);
	bool CanApplyVideoMode() const;
	UGameUserSettings* NativeSettings() const;
	UBotanicusLocalPlayer* LocalPlayer() const;

	TSharedRef<SVerticalBox> AddPage(int32 Index);
	void AddChoice(SVerticalBox& Page, FText Label, const TArray<FString>& Options, TFunction<int32()> GetIndex,
		TFunction<void(int32)> SetIndex, bool bResolution = false);
	void AddToggle(SVerticalBox& Page, FText Label, bool& Value);
	void AddSlider(SVerticalBox& Page, FText Label, float& Value, float Min, float Max, float Step, float DisplayFactor);
	TSharedRef<SWidget> ActionButton(FText Label, TFunction<void()> Action, bool bAccent = false);

	FSettings Original;
	FSettings Draft;
	TArray<FIntPoint> Resolutions;
	TArray<float> FrameLimits{30.f, 60.f, 90.f, 120.f, 144.f, 165.f, 240.f, 0.f};
	TArray<TUniquePtr<FChoice>> Choices;
	TArray<TFunction<void()>> RefreshSliders;
	FChoice* ResolutionChoice = nullptr;
	FChoice* FrameLimitChoice = nullptr;
	TSharedPtr<SWidgetSwitcher> Pages;
	TSharedPtr<STextBlock> Status;
	FTSTicker::FDelegateHandle ConfirmationTicker;
	double ConfirmUntil = 0.;
	int32 LastSeconds = INDEX_NONE;
	int32 CurrentPage = 0;
	bool bPendingVideo = false;
	bool bSyncing = false;
	bool bDynamicResolution = false;
};
