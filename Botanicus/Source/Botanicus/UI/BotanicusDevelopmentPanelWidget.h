// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Components/ComboBoxString.h"
#include "BotanicusDevelopmentPanelWidget.generated.h"

class ABotanicusPlayerController;
class ABotanicusAmbienceDirector;
class UButton;
class UBorder;
class UBotanicusGraphicsSettingsWidget;
class USlider;
class UTextBlock;
class UVerticalBox;

/** Separate development-only command panel toggled with N. */
UCLASS()
class BOTANICUS_API UBotanicusDevelopmentPanelWidget
	: public UUserWidget
{
	GENERATED_BODY()

public:
	void InitializeWithController(
		ABotanicusPlayerController* InController);
	void Refresh();
	void CloseGraphicsPage();
	void SetActionFeedback(const FText& Message);

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeTick(
		const FGeometry& MyGeometry,
		float InDeltaTime) override;
	virtual FReply NativeOnKeyDown(
		const FGeometry& InGeometry,
		const FKeyEvent& InKeyEvent) override;
	virtual FReply NativeOnPreviewMouseButtonDown(
		const FGeometry& InGeometry,
		const FPointerEvent& InMouseEvent) override;

private:
	void BuildLayout();
	void BuildCartoonControls(UVerticalBox& Column);

	UFUNCTION()
	void HandleCartoonSettingChanged(float Value);

	UFUNCTION()
	void BeginCartoonSliderDrag();

	UFUNCTION()
	void EndCartoonSliderDrag();

	UPROPERTY(Transient)
	TObjectPtr<USlider> CelShadingSlider;

	UPROPERTY(Transient)
	TObjectPtr<USlider> OutlineSlider;

	UPROPERTY(Transient)
	TObjectPtr<USlider> OutlineWidthSlider;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> CelShadingPercentage;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> OutlinePercentage;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> OutlineWidthLabel;

	bool bDraggingCartoonSlider = false;

	UFUNCTION()
	void HandleSunShadowPreviewChanged(FString SelectedItem, ESelectInfo::Type SelectionType);

	UFUNCTION()
	void HandleShadowTintPreviewChanged(FString SelectedItem, ESelectInfo::Type SelectionType);

	TWeakObjectPtr<ABotanicusAmbienceDirector> AmbienceDirector;

	UPROPERTY(Transient)
	TObjectPtr<UComboBoxString> ShadowTintPreviewSelector;

	UPROPERTY(Transient)
	TObjectPtr<UComboBoxString> SunShadowPreviewSelector;

	UFUNCTION()
	void OpenGraphicsPage();

	UPROPERTY(Transient)
	TObjectPtr<UBorder> CommandPanel;

	UPROPERTY(Transient)
	TObjectPtr<UBotanicusGraphicsSettingsWidget> GraphicsPage;

	UFUNCTION()
	void HandleAddCreditsClicked();

	UFUNCTION()
	void HandleTimeScaleClicked();

	UFUNCTION()
	void HandleDecreaseLevelClicked();

	UFUNCTION()
	void HandleIncreaseLevelClicked();

	UFUNCTION()
	void HandleCloseClicked();

	UFUNCTION()
	void HandleGenerateDeliveryOrderClicked();

	UFUNCTION()
	void HandleResetPlayerPositionClicked();

	UPROPERTY(Transient)
	TObjectPtr<ABotanicusPlayerController> BotanicusController;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> FundsLabel;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> TimeScaleLabel;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> ShopLevelLabel;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> ActionFeedbackLabel;

	UPROPERTY(Transient)
	TObjectPtr<UButton> DecreaseLevelButton;

	UPROPERTY(Transient)
	TObjectPtr<UButton> IncreaseLevelButton;

	UPROPERTY(Transient)
	TObjectPtr<UButton> AddCreditsButton;

	UPROPERTY(Transient)
	TObjectPtr<UButton> TimeScaleButton;

	UPROPERTY(Transient)
	TObjectPtr<UButton> GenerateDeliveryOrderButton;

	UPROPERTY(Transient)
	TObjectPtr<UButton> ResetPlayerPositionButton;
};
