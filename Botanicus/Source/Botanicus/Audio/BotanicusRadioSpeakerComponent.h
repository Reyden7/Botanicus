#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "BotanicusRadioSpeakerComponent.generated.h"

class ABotanicusRadio;
class UAudioComponent;
class USoundWave;

UCLASS(ClassGroup=(Audio), meta=(BlueprintSpawnableComponent, DisplayName="Radio Speaker"))
class BOTANICUS_API UBotanicusRadioSpeakerComponent : public UActorComponent
{
	GENERATED_BODY()

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(EditAnywhere, Category="Radio", meta=(ClampMin="0", UIMax="1"))
	float VolumeMultiplier = 1.0f;

private:
	friend class ABotanicusRadio;

	UAudioComponent* CreateAudio(FName Name, const FVector& Location, const ABotanicusRadio& Radio);
	void ApplyPlayback(const ABotanicusRadio& Radio, double Now);
	void StartAnnouncedSong();
	void PlaySong(const ABotanicusRadio& Radio, USoundWave& Song, float Offset, float Gain);
	void PlayPowerOnCue(float Offset);
	void StopProgramme(float Fade);
	void StopPlayback();

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> ProgrammeAudio;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> AnnouncementAudio;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> BackgroundAudio;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> SwitchAudio;

	TWeakObjectPtr<ABotanicusRadio> Station;
	FTimerHandle PowerOnCueTimer;
	FTimerHandle BackgroundFadeTimer;
	FTimerHandle AnnouncedSongTimer;
	FTimerHandle RestoreSongVolumeTimer;
	FTimerHandle SongEndFadeTimer;
	uint32 AppliedRevision = 0;
	uint32 AppliedPowerRevision = 0;
};
