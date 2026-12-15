#pragma once

#include "Engine/LocalPlayer.h"
#include "BotanicusLocalPlayer.generated.h"

USTRUCT(BlueprintType)
struct FBotanicusVisualPreferences
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Graphics")
	bool bBloom = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Graphics")
	bool bVignette = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Graphics")
	bool bColorGrading = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Graphics")
	bool bMotionBlur = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Graphics")
	bool bEmoteDepthOfField = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Graphics", meta=(ClampMin="0", ClampMax="1"))
	float Sharpness = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Graphics", meta=(ClampMin="0", ClampMax="1"))
	float GameplayEffects = 1.f;
};

UCLASS()
class BOTANICUS_API UBotanicusLocalPlayer : public ULocalPlayer
{
	GENERATED_BODY()

public:
	virtual void PlayerAdded(UGameViewportClient* InViewportClient, FPlatformUserId InUserId) override;
	virtual FSceneView* CalcSceneView(FSceneViewFamily* ViewFamily, FVector& OutViewLocation, FRotator& OutViewRotation,
		FViewport* Viewport, FViewElementDrawer* ViewDrawer = nullptr, int32 StereoViewIndex = INDEX_NONE) override;

	const FBotanicusVisualPreferences& GetVisualPreferences() const { return VisualPreferences; }

	UFUNCTION(BlueprintCallable, Category="Botanicus|Graphics")
	void ApplyVisualPreferences(const FBotanicusVisualPreferences& Preferences, bool bSave = true);

	void LoadVisualPreferences();
	float GetCelShadingStrength() const { return CelShadingStrength; }
	float GetOutlineStrength() const { return OutlineStrength; }
	static constexpr float MaxOutlineWidthMm = 50.f;
	float GetOutlineWidthMm() const { return OutlineWidthMm; }
	void SetCartoonSettings(float CelShading, float Outline, float WidthMm, bool bSave);

private:
	FString GetPreferencesSection() const;
	FBotanicusVisualPreferences VisualPreferences;
	float CelShadingStrength = .48f;
	float OutlineStrength = .58f;
	float OutlineWidthMm = 5.f;
};
