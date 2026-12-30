// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "BotanicusInteractionTargetWidget.generated.h"

class UTextBlock;
class UImage;
class UTexture2D;
class UOverlay;
class UProgressBar;
class UCanvasPanel;
class UBotanicusHudLayoutWidget;

/** Shows the catalogue name of the actor currently outlined in blue. */
UCLASS()
class BOTANICUS_API UBotanicusInteractionTargetWidget
	: public UUserWidget
{
	GENERATED_BODY()

public:
	explicit UBotanicusInteractionTargetWidget(const FObjectInitializer& ObjectInitializer);
	void SetTargetName(const FText& TargetName);
    void SetContextStatus(const FText& Status);
	void SetKeyboardPrompt(
		const FText& ActionText,
		const FText& TargetName);
	void SetPassivePlantPrompt(const FText& PlantName);
	void SetRightMousePrompt(const FText& InActionText, const FText& InTargetName);
	void SetLeftMousePrompt(
		const FText& ActionText,
		const FText& TargetName,
		bool bRequiresHold);
	void BeginLocalHoldProgress(float DurationSeconds);
	void EndLocalHoldProgress();
	void SetHoldProgress(float InProgress);
	void ClearTarget();
	void SetLayoutOwner(UBotanicusHudLayoutWidget* InLayoutOwner);

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeTick(
		const FGeometry& MyGeometry,
		float InDeltaTime) override;
	virtual int32 NativePaint(
		const FPaintArgs& Args,
		const FGeometry& AllottedGeometry,
		const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements,
		int32 LayerId,
		const FWidgetStyle& InWidgetStyle,
		bool bParentEnabled) const override;

private:
    void RestoreContextDecorations();
    bool bPlainCheckoutStatus=false;
    ESlateVisibility ContextKeyVisibility=ESlateVisibility::HitTestInvisible;
    ESlateVisibility ContextActionVisibility=ESlateVisibility::HitTestInvisible;
    ESlateVisibility ContextBackgroundVisibility=ESlateVisibility::HitTestInvisible;
	void UpdateAdaptiveHeight();
	void ApplyPanelSize(float NewWidth, float NewHeight);
	void SetPromptIcon(bool bLeftMouse, bool bRightMouse = false);
	void SetMousePrompt(const FText& InActionText, const FText& InTargetName, bool bRequiresHold, bool bRightMouse);
	void EnsureHoldIndicators();
	void RefreshHoldIndicators();

	UPROPERTY(Transient, meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> TargetNameText;

	UPROPERTY()
	TObjectPtr<UTexture2D> RightMouseIcon;

	UPROPERTY(Transient, meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> ActionLabel;

	UPROPERTY(Transient, meta=(BindWidgetOptional))
	TObjectPtr<UImage> ActionBackground;

	UPROPERTY(Transient, meta=(BindWidgetOptional))
	TObjectPtr<UImage> KeyIcon;

	UPROPERTY(Transient)
	TObjectPtr<UBotanicusHudLayoutWidget> LayoutOwner;

	UPROPERTY(Transient)
	TObjectPtr<UOverlay> KeyboardHoldBadge;

	UPROPERTY(Transient)
	TObjectPtr<UProgressBar> KeyboardHoldFill;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UImage>> HoldRingSegments;

	bool bLeftMousePrompt = false;

	float HoldProgress = 0.0f;
	bool bShowHoldProgress = false;
	bool bLocalHoldProgressActive = false;
	float LocalHoldElapsed = 0.0f;
	float LocalHoldDuration = 1.0f;
};
