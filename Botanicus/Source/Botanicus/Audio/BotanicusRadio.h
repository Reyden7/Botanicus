#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Interaction/BotanicusInteractable.h"
#include "BotanicusRadio.generated.h"

class UBotanicusRadioSpeakerComponent;
class UBotanicusRadioProgram;
class USoundAttenuation;
class USoundWave;

UENUM()
enum class EBotanicusRadioSegment : uint8
{
	Song,
	Jingle,
	Spoken,
	Standby,
	SongAnnouncement
};

USTRUCT()
struct FBotanicusRadioPlayback
{
	GENERATED_BODY()

	UPROPERTY()
	EBotanicusRadioSegment Segment = EBotanicusRadioSegment::Standby;

	UPROPERTY()
	TObjectPtr<USoundWave> Sound;

	UPROPERTY()
	double StartedAt = 0.0;

	UPROPERTY()
	uint32 Revision = 0;

	UPROPERTY()
	TObjectPtr<USoundWave> SongAfterAnnouncement;

	UPROPERTY()
	float SongStartOffset = 0.0f;

	UPROPERTY()
	bool bAudible = true;

	UPROPERTY()
	double PowerChangedAt = 0.0;

	UPROPERTY()
	uint32 PowerRevision = 0;
};

UCLASS()
class BOTANICUS_API ABotanicusRadio : public AActor, public IBotanicusInteractable
{
	GENERATED_BODY()

public:
	ABotanicusRadio();
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual FBotanicusInteractionPrompt GetInteractionPrompt_Implementation(AActor* Interactor) const override;
	virtual bool CanInteract_Implementation(AActor* Interactor) const override;
	virtual void Interact_Implementation(AActor* Interactor) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(EditAnywhere, Category="Radio|Programmation")
	TObjectPtr<UBotanicusRadioProgram> Program;

	UPROPERTY(EditAnywhere, Category="Radio|Programmation", meta=(ClampMin="0", ClampMax="100"))
	int32 SongsBeforeJingle = 1;

	UPROPERTY(EditAnywhere, Category="Radio|Programmation", meta=(ClampMin="0", ClampMax="100"))
	int32 SongsBeforeSpokenSegment = 1;

	UPROPERTY(EditAnywhere, Category="Radio|Spatialisation")
	TObjectPtr<USoundAttenuation> RadioAttenuation;

	// The standard player interaction trace reaches 300 cm.
	UPROPERTY(EditAnywhere, Category="Radio|Interaction", meta=(ClampMin="1", ClampMax="300", Units="cm"))
	float InteractionRange = 220.0f;

	UPROPERTY(EditAnywhere, Category="Radio|Volume", meta=(ClampMin="0", UIMax="1"))
	float MasterVolume = 0.65f;

	UPROPERTY(EditAnywhere, Category="Radio|Volume", meta=(ClampMin="0", UIMax="1"))
	float SongVolume = 0.60f;

	UPROPERTY(EditAnywhere, Category="Radio|Volume", meta=(ClampMin="0", UIMax="1"))
	float JingleVolume = 0.65f;

	UPROPERTY(EditAnywhere, Category="Radio|Volume", meta=(ClampMin="0", UIMax="1"))
	float SpokenVolume = 0.92f;

	UPROPERTY(EditAnywhere, Category="Radio|Volume", meta=(ClampMin="0", UIMax="1"))
	float BackgroundVolume = 0.14f;

	UPROPERTY(EditAnywhere, Category="Radio|Volume", meta=(ClampMin="0", UIMax="1"))
	float SwitchVolume = 0.65f;

	UPROPERTY(EditAnywhere, Category="Radio|Fondus", meta=(ClampMin="0", Units="s"))
	float SegmentFadeIn = 0.045f;

	UPROPERTY(EditAnywhere, Category="Radio|Fondus", meta=(ClampMin="0", Units="s"))
	float PowerOffFade = 0.22f;

	UPROPERTY(EditAnywhere, Category="Radio|Fondus", meta=(ClampMin="0", Units="s"))
	float BackgroundFade = 0.35f;

	UPROPERTY(EditAnywhere, Category="Radio|Fondus", meta=(ClampMin="0", Units="s"))
	float AnnouncementOverlap = 1.4f;

	UPROPERTY(EditAnywhere, Category="Radio|Volume", meta=(ClampMin="0", ClampMax="1"))
	float SongGainUnderAnnouncement = 0.15f;

	UPROPERTY(EditAnywhere, Category="Radio|Fondus", meta=(ClampMin="0", Units="s"))
	float SongRiseAfterAnnouncement = 0.45f;

	UPROPERTY(EditAnywhere, Category="Radio|Fondus", meta=(ClampMin="0", Units="s"))
	float SongEndFade = 1.8f;

private:
	friend class UBotanicusRadioSpeakerComponent;

	struct FPlaylist
	{
		TArray<USoundWave*> Remaining;
		TWeakObjectPtr<USoundWave> Last;
		USoundWave* Draw(const TArray<TObjectPtr<USoundWave>>& Entries);
	};

	void SetSegment(EBotanicusRadioSegment Segment, USoundWave* Sound,
		USoundWave* SongAfterAnnouncement = nullptr, float SongStartOffset = 0.0f);
	void AdvanceProgram();
	void PlaySelectedSong(USoundWave* Song);
	void PlayProgramSegment(EBotanicusRadioSegment Segment, USoundWave* Sound);
	void RegisterOutput(UBotanicusRadioSpeakerComponent& Output);
	void UnregisterOutput(UBotanicusRadioSpeakerComponent& Output);
	bool TryGetPlaybackTime(double& OutTime);
	float GetSegmentVolume() const;

	UFUNCTION()
	void OnRep_Playback();

	UPROPERTY(ReplicatedUsing=OnRep_Playback)
	FBotanicusRadioPlayback Playback;

	TArray<TWeakObjectPtr<UBotanicusRadioSpeakerComponent>> Outputs;

	FPlaylist SongPlaylist;
	FPlaylist JinglePlaylist;
	FPlaylist SpokenPlaylist;
	FTimerHandle ScheduleTimer;
	FTimerHandle ClockRetryTimer;
	double LastToggleAt = -1.0;
	int32 SongsSinceInterruption = 0;
	bool bJingleNext = true;
};
