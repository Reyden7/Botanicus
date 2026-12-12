#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "BotanicusInteractionHighlightSettings.generated.h"

UCLASS(Config=Game, DefaultConfig, meta=(DisplayName="Botanicus Interaction Highlight"))
class BOTANICUS_API UBotanicusInteractionHighlightSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Config, Category="Interaction Highlight")
	bool bEnableInteractionHighlight = true;

	UPROPERTY(EditAnywhere, Config, Category="Interaction Highlight", meta=(ClampMin="0"))
	float FadeInDuration = 0.08f;

	UPROPERTY(EditAnywhere, Config, Category="Interaction Highlight", meta=(ClampMin="0"))
	float FadeOutDuration = 0.12f;

	UPROPERTY(EditAnywhere, Config, Category="Interaction Highlight")
	bool bEnablePulse = false;

	UPROPERTY(EditAnywhere, Config, Category="Interaction Highlight", meta=(ClampMin="0", Units="Hz"))
	float PulseSpeed = 1.0f;

	UPROPERTY(EditAnywhere, Config, Category="Interaction Highlight", meta=(ClampMin="0", ClampMax="0.25"))
	float PulseIntensity = 0.06f;

	/** Reserve this stencil for interaction outlines. Stencils 1 and 2 are in use. */
	UPROPERTY(EditAnywhere, Config, Category="Interaction Highlight", meta=(ClampMin="3", ClampMax="255"))
	int32 CustomStencilValue = 16;
};
