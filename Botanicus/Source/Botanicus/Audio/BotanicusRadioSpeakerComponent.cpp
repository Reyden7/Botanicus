#include "Audio/BotanicusRadioSpeakerComponent.h"

#include "Audio/BotanicusRadio.h"
#include "Audio/BotanicusRadioProgram.h"
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundWave.h"
#include "TimerManager.h"

void UBotanicusRadioSpeakerComponent::BeginPlay()
{
	Super::BeginPlay();
	if (GetNetMode() == NM_DedicatedServer)
		return;

	AActor* Owner = GetOwner();
	auto* Radio = Cast<ABotanicusRadio>(Owner);
	if (!Radio)
		Radio = Cast<ABotanicusRadio>(UGameplayStatics::GetActorOfClass(Owner, ABotanicusRadio::StaticClass()));
	if (!Radio)
		return;

	FVector Location;
	FVector Extent;
	Owner->GetActorBounds(true, Location, Extent);
	ProgrammeAudio = CreateAudio(TEXT("RadioProgramme"), Location, *Radio);
	AnnouncementAudio = CreateAudio(TEXT("RadioAnnouncement"), Location, *Radio);
	BackgroundAudio = CreateAudio(TEXT("RadioBackground"), Location, *Radio);
	SwitchAudio = CreateAudio(TEXT("RadioSwitch"), Location, *Radio);
	Station = Radio;
	Radio->RegisterOutput(*this);
}

void UBotanicusRadioSpeakerComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (auto* Radio = Station.Get())
		Radio->UnregisterOutput(*this);

	StopPlayback();
	for (UAudioComponent* Audio : { ProgrammeAudio.Get(), AnnouncementAudio.Get(), BackgroundAudio.Get(), SwitchAudio.Get() })
	{
		if (IsValid(Audio))
			Audio->DestroyComponent();
	}
	Super::EndPlay(EndPlayReason);
}

UAudioComponent* UBotanicusRadioSpeakerComponent::CreateAudio(FName Name, const FVector& Location, const ABotanicusRadio& Radio)
{
	AActor* Owner = GetOwner();
	UAudioComponent* Audio = NewObject<UAudioComponent>(Owner, Name);
	Audio->bAutoActivate = false;
	Audio->bAllowSpatialization = true;
	Audio->SetupAttachment(Owner->GetRootComponent());
	Audio->SetAttenuationSettings(Radio.RadioAttenuation);
	Audio->SetLowPassFilterEnabled(true);
	Audio->SetLowPassFilterFrequency(8000.0f);
	Audio->RegisterComponent();
	Audio->SetWorldLocation(Location);
	return Audio;
}

void UBotanicusRadioSpeakerComponent::StopPlayback()
{
	StopProgramme(0.0f);
	GetWorld()->GetTimerManager().ClearTimer(PowerOnCueTimer);
	if (IsValid(SwitchAudio))
		SwitchAudio->Stop();
}

void UBotanicusRadioSpeakerComponent::StopProgramme(float Fade)
{
	FTimerManager& Timers = GetWorld()->GetTimerManager();
	Timers.ClearTimer(BackgroundFadeTimer);
	Timers.ClearTimer(AnnouncedSongTimer);
	Timers.ClearTimer(RestoreSongVolumeTimer);
	Timers.ClearTimer(SongEndFadeTimer);
	for (UAudioComponent* Audio : { ProgrammeAudio.Get(), AnnouncementAudio.Get(), BackgroundAudio.Get() })
	{
		if (!IsValid(Audio))
			continue;

		if (Fade > 0.0f)
			Audio->FadeOut(Fade, 0.0f);
		else
			Audio->Stop();
	}
}

void UBotanicusRadioSpeakerComponent::ApplyPlayback(const ABotanicusRadio& Radio, double Now)
{
	const FBotanicusRadioPlayback& Playback = Radio.Playback;
	const bool bPowerChanged = AppliedPowerRevision != Playback.PowerRevision;
	if (AppliedRevision == Playback.Revision && !bPowerChanged)
		return;

	AppliedRevision = Playback.Revision;
	AppliedPowerRevision = Playback.PowerRevision;
	const float Volume = Radio.MasterVolume * VolumeMultiplier;
	const float PowerOffset = FMath::Max(0.0, Now - Playback.PowerChangedAt);
	if (bPowerChanged)
	{
		FTimerManager& Timers = GetWorld()->GetTimerManager();
		Timers.ClearTimer(PowerOnCueTimer);
		SwitchAudio->Stop();
		USoundWave* Click = Radio.Program ? Radio.Program->SwitchSound.Get() : nullptr;
		const float ClickRemaining = (Click ? Click->Duration : 0.0f) - PowerOffset;
		if (ClickRemaining > 0.0f)
		{
			SwitchAudio->SetSound(Click);
			SwitchAudio->SetVolumeMultiplier(Volume * Radio.SwitchVolume);
			SwitchAudio->Play(PowerOffset);
		}
		if (Playback.bAudible && Radio.Program && Radio.Program->PowerOnCue)
		{
			if (ClickRemaining > 0.0f)
			{
				// Play the whole cue after a locally heard click, even if a loading frame delays this timer.
				Timers.SetTimer(PowerOnCueTimer, FTimerDelegate::CreateUObject(this, &ThisClass::PlayPowerOnCue, 0.0f),
					ClickRemaining, false);
			}
			else
			{
				PlayPowerOnCue(-ClickRemaining);
			}
		}
	}

	if (!Playback.bAudible)
	{
		if (bPowerChanged)
			StopProgramme(FMath::Max(0.0f, Radio.PowerOffFade - PowerOffset));
		return;
	}

	StopProgramme(0.0f);
	const float Offset = FMath::Max(0.0, Now - Playback.StartedAt);
	USoundWave* Sound = Playback.Sound;
	const float Remaining = Sound ? Sound->Duration - Offset : 0.0f;
	if (Playback.Segment == EBotanicusRadioSegment::SongAnnouncement)
	{
		if (Remaining > 0.0f)
		{
			AnnouncementAudio->SetSound(Sound);
			AnnouncementAudio->FadeIn(FMath::Min(Radio.SegmentFadeIn, Remaining), Volume * Radio.SpokenVolume, Offset);
		}

		const float UntilSong = Playback.SongStartOffset - Offset;
		if (UntilSong > 0.0f)
			GetWorld()->GetTimerManager().SetTimer(AnnouncedSongTimer, this, &ThisClass::StartAnnouncedSong, UntilSong);
		else
			StartAnnouncedSong();
		return;
	}

	if (Remaining <= 0.0f)
		return;

	const float Gain = Volume * Radio.GetSegmentVolume();
	if (Playback.Segment == EBotanicusRadioSegment::Song)
	{
		PlaySong(Radio, *Sound, Offset, Gain);
		return;
	}

	ProgrammeAudio->SetSound(Sound);
	ProgrammeAudio->FadeIn(FMath::Min(Radio.SegmentFadeIn, Remaining), Gain, Offset);
	if (Playback.Segment != EBotanicusRadioSegment::Spoken)
		return;

	USoundWave* Background = Radio.Program ? Radio.Program->BackgroundMusic.Get() : nullptr;
	if (!Background || Background->Duration <= 0.0f)
		return;

	BackgroundAudio->SetSound(Background);
	const float Fade = FMath::Min(Radio.BackgroundFade, Remaining * 0.5f);
	BackgroundAudio->FadeIn(Fade, Volume * Radio.BackgroundVolume, FMath::Fmod(Offset, Background->Duration));
	if (Fade > 0.0f)
	{
		GetWorld()->GetTimerManager().SetTimer(BackgroundFadeTimer, FTimerDelegate::CreateWeakLambda(this, [this, Fade]
		{
			BackgroundAudio->FadeOut(Fade, 0.0f);
		}), Remaining - Fade, false);
	}
}

void UBotanicusRadioSpeakerComponent::PlaySong(const ABotanicusRadio& Radio, USoundWave& Song, float Offset, float Gain)
{
	const float Remaining = Song.Duration - Offset;
	const float Fade = FMath::Min(Radio.SongEndFade, Song.Duration * 0.5f);
	const float EntryFade = FMath::Min(Radio.SegmentFadeIn, Remaining * 0.5f);
	const float EndGain = Fade > 0.0f ? FMath::Min(1.0f, Remaining / Fade) : 1.0f;
	ProgrammeAudio->SetSound(&Song);
	ProgrammeAudio->FadeIn(EntryFade, Gain * EndGain, Offset);
	if (Fade <= 0.0f)
		return;

	// Seeking into the outro uses the current level of the fade instead of jumping to full volume.
	const float UntilFade = FMath::Max3(Remaining - Fade, EntryFade, KINDA_SMALL_NUMBER);
	GetWorld()->GetTimerManager().SetTimer(SongEndFadeTimer, FTimerDelegate::CreateWeakLambda(this, [this, Remaining, UntilFade]
	{
		GetWorld()->GetTimerManager().ClearTimer(RestoreSongVolumeTimer);
		ProgrammeAudio->FadeOut(FMath::Max(0.0f, Remaining - UntilFade), 0.0f);
	}), UntilFade, false);
}

void UBotanicusRadioSpeakerComponent::PlayPowerOnCue(float Offset)
{
	auto* Radio = Station.Get();
	if (!Radio || !Radio->Playback.bAudible || !Radio->Program || !Radio->Program->PowerOnCue)
		return;

	USoundWave* Cue = Radio->Program->PowerOnCue;
	if (Offset >= Cue->Duration)
		return;

	SwitchAudio->Stop();
	SwitchAudio->SetSound(Cue);
	SwitchAudio->SetVolumeMultiplier(Radio->MasterVolume * VolumeMultiplier * Radio->SwitchVolume);
	SwitchAudio->Play(Offset);
}

void UBotanicusRadioSpeakerComponent::StartAnnouncedSong()
{
	auto* Radio = Station.Get();
	double Now;
	if (!Radio || !Radio->TryGetPlaybackTime(Now))
		return;

	const FBotanicusRadioPlayback& Playback = Radio->Playback;
	USoundWave* Song = Playback.SongAfterAnnouncement;
	if (!Playback.bAudible || !Song || !Playback.Sound)
		return;

	const float Offset = FMath::Max(0.0, Now - Playback.StartedAt);
	const float SongOffset = FMath::Max(0.0f, Offset - Playback.SongStartOffset);
	const float SongRemaining = Song->Duration - SongOffset;
	if (SongRemaining <= 0.0f)
		return;

	const float VoiceRemaining = Playback.Sound->Duration - Offset;
	const float NormalGain = Radio->MasterVolume * VolumeMultiplier * Radio->SongVolume;
	const float Gain = VoiceRemaining > 0.0f ? NormalGain * Radio->SongGainUnderAnnouncement : NormalGain;
	PlaySong(*Radio, *Song, SongOffset, Gain);
	if (VoiceRemaining > 0.0f)
	{
		const float Rise = Radio->SongRiseAfterAnnouncement;
		GetWorld()->GetTimerManager().SetTimer(RestoreSongVolumeTimer, FTimerDelegate::CreateWeakLambda(this, [this, Rise, NormalGain]
		{
			ProgrammeAudio->AdjustVolume(Rise, NormalGain);
		}), VoiceRemaining, false);
	}
}

