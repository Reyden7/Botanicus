#pragma once

#include "Blueprint/UserWidget.h"
#include "BotanicusDeliveryOrderPaperWidget.generated.h"

class ABotanicusDeliveryOrderManager;
class UTextBlock;
class UVerticalBox;
class UBorder;
class UScrollBox;
class USizeBox;

UCLASS(Blueprintable)
class BOTANICUS_API UBotanicusDeliveryOrderPaperWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category="Commande")
	void BindDeliveryOrder(ABotanicusDeliveryOrderManager* Orders, FGuid InOrderId);
	void RefreshCountdown();
	void SetCompactMode(bool bCompactMode);
	void SetExpandedMode();
	bool ScrollNote(bool bDown);
	float GetExpandedWidth() const;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Papier|Mise en page", meta=(ClampMin="300"))
	float LayoutWidth = 570.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Papier|Mise en page")
	FMargin PaperPadding = FMargin(29.f, 20.f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Papier|Mise en page", meta=(ClampMin="0"))
	float SectionSpacing = 11.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Papier|Mise en page", meta=(ClampMin="0"))
	float LineSpacing = 4.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Papier|Typographie", meta=(ClampMin="1"))
	int32 TitleFontSize = 46;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Papier|Typographie", meta=(ClampMin="1"))
	int32 BodyFontSize = 23;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Papier|Typographie", meta=(ClampMin="1"))
	int32 SmallFontSize = 18;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Papier|Typographie", meta=(ClampMin="1"))
	int32 EmphasisFontSize = 28;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Papier")
	FLinearColor PaperColor = FLinearColor(.91f, .82f, .65f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Papier")
	FLinearColor InkColor = FLinearColor(.11f, .066f, .036f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Papier")
	FLinearColor AccentColor = FLinearColor(.055f, .21f, .12f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Papier|Temps", meta=(ClampMin="0", ClampMax="1"))
	float OrangeThreshold = .50f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Papier|Temps", meta=(ClampMin="0", ClampMax="1"))
	float RedThreshold = .20f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Papier|Temps")
	FLinearColor GreenTimerColor = FLinearColor(.055f, .24f, .11f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Papier|Temps")
	FLinearColor OrangeTimerColor = FLinearColor(.48f, .19f, .025f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Papier|Temps")
	FLinearColor RedTimerColor = FLinearColor(.53f, .065f, .043f);

protected:
	void NativeOnInitialized() override;
	void NativeTick(const FGeometry& Geometry, float DeltaTime) override;

private:
	UFUNCTION()
	void RefreshOrder();
	void RefreshTimer();
	UTextBlock* MakeText(int32 Size, FLinearColor Color, bool bBold = false, float Width = 0.f);
	float GetBodyWidth() const;

	TWeakObjectPtr<ABotanicusDeliveryOrderManager> Manager;
	FGuid OrderId;
	float DurationSeconds = 0.f;
	double NextCountdownRefresh = 0.;
	bool bCompact = false;

	UPROPERTY(Transient) TObjectPtr<UBorder> Page;
	UPROPERTY(Transient) TObjectPtr<USizeBox> Layout;
	UPROPERTY(Transient) TObjectPtr<UScrollBox> Scroll;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> Identification;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> Customer;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> Countdown;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> Progress;
	UPROPERTY(Transient) TObjectPtr<UVerticalBox> PlantRows;
	UPROPERTY(Transient) TObjectPtr<UVerticalBox> AmountRows;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> PlantValue;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> Bonus;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> Total;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> Status;
};
