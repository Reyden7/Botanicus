#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "BotanicusRadioProgram.generated.h"

class USoundWave;

UCLASS(BlueprintType)
class BOTANICUS_API UBotanicusRadioProgram : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category="Radio")
	TObjectPtr<USoundWave> SwitchSound;

	UPROPERTY(EditAnywhere, Category="Radio", meta=(DisplayName="Effet d’allumage"))
	TObjectPtr<USoundWave> PowerOnCue;

	UPROPERTY(EditAnywhere, Category="Radio")
	TObjectPtr<USoundWave> Welcome;

	UPROPERTY(EditAnywhere, Category="Radio")
	TObjectPtr<USoundWave> BackgroundMusic;

	UPROPERTY(EditAnywhere, Category="Radio")
	TArray<TObjectPtr<USoundWave>> Songs;

	// Key: the song in Songs. Value: the optional voice clip played immediately before it.
	UPROPERTY(EditAnywhere, Category="Radio", meta=(DisplayName="Annonces par titre"))
	TMap<TObjectPtr<USoundWave>, TObjectPtr<USoundWave>> SongAnnouncements;

	UPROPERTY(EditAnywhere, Category="Radio")
	TArray<TObjectPtr<USoundWave>> Jingles;

	UPROPERTY(EditAnywhere, Category="Radio")
	TArray<TObjectPtr<USoundWave>> SpokenSegments;
};
