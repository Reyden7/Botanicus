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
class UTextBlock;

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
	void SetDeliveryOrderFeedback(const FText& Message);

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
};
