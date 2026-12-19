#include "Audio/BotanicusRadio.h"

#include "Audio/BotanicusRadioProgram.h"
#include "Audio/BotanicusRadioSpeakerComponent.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/Pawn.h"
#include "Interaction/BotanicusInteractionComponent.h"
#include "Net/UnrealNetwork.h"
#include "Sound/SoundWave.h"
#include "TimerManager.h"

namespace
{
	bool HasAudio(const USoundWave* Sound)
	{
		return Sound && Sound->Duration > 0.0f;
	}
}

ABotanicusRadio::ABotanicusRadio()
{
	bReplicates = true;
	bAlwaysRelevant = true;
	CreateDefaultSubobject<UBotanicusRadioSpeakerComponent>(TEXT("RadioOutput"));
}

void ABotanicusRadio::BeginPlay()
{
	Super::BeginPlay();
	if (HasAuthority())
	{
		Playback.PowerChangedAt = GetWorld()->GetTimeSeconds();
		++Playback.PowerRevision;
		AdvanceProgram();
	}
}

void ABotanicusRadio::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearAllTimersForObject(this);
	for (const auto& Output : Outputs)
	{
		if (auto* Speaker = Output.Get())
			Speaker->StopPlayback();
	}
	Super::EndPlay(EndPlayReason);
}


void ABotanicusRadio::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ABotanicusRadio, Playback);
}

FBotanicusInteractionPrompt ABotanicusRadio::GetInteractionPrompt_Implementation(AActor* Interactor) const
{
	FBotanicusInteractionPrompt Prompt;
	Prompt.ActionText = !Playback.bAudible
		? NSLOCTEXT("BotanicusRadio", "On", "Allumer la radio")
		: NSLOCTEXT("BotanicusRadio", "Off", "Éteindre la radio");
	Prompt.TargetName = NSLOCTEXT("BotanicusRadio", "TargetName", "Radio");
	Prompt.bCanInteract = CanInteract_Implementation(Interactor);
	return Prompt;
}

bool ABotanicusRadio::CanInteract_Implementation(AActor* Interactor) const
{
	const APawn* Pawn = Cast<APawn>(Interactor);
	return Pawn && FVector::DistSquared(Pawn->GetPawnViewLocation(), GetActorLocation()) <= FMath::Square(InteractionRange);
}

void ABotanicusRadio::Interact_Implementation(AActor* Interactor)
{
	// Group near-simultaneous presses from different players into a single toggle.
	const double Now = GetWorld()->GetTimeSeconds();
	if (!HasAuthority() || !CanInteract_Implementation(Interactor) || Now - LastToggleAt < 0.35)
		return;

	// The editor pivot is on the supporting surface. Validate sight to the visible body from the server's pawn.
	FVector Centre;
	FVector Extent;
	GetActorBounds(true, Centre, Extent);
	const auto* Pawn = CastChecked<APawn>(Interactor);
	FHitResult Hit;
	if (UBotanicusInteractionComponent::TracePastEquippedPreviews(*GetWorld(), *Pawn, ECC_Visibility,
		Pawn->GetPawnViewLocation(), Centre, Hit) && Hit.GetActor() != this)
	{
		return;
	}

	// The receiver can be silent while the station's programme continues on the server.
	LastToggleAt = Now;
	Playback.bAudible = !Playback.bAudible;
	Playback.PowerChangedAt = Now;
	++Playback.PowerRevision;
	ForceNetUpdate();
	OnRep_Playback();
}

void ABotanicusRadio::SetSegment(EBotanicusRadioSegment Segment, USoundWave* Sound,
	USoundWave* SongAfterAnnouncement, float SongStartOffset)
{
	const AGameStateBase* GameState = GetWorld()->GetGameState();
	Playback.Segment = Segment;
	Playback.Sound = Sound;
	Playback.SongAfterAnnouncement = SongAfterAnnouncement;
	Playback.SongStartOffset = SongStartOffset;
	Playback.StartedAt = GameState ? GameState->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
	++Playback.Revision;
	ForceNetUpdate();
	OnRep_Playback();
}

USoundWave* ABotanicusRadio::FPlaylist::Draw(const TArray<TObjectPtr<USoundWave>>& Entries)
{
	if (Remaining.IsEmpty())
	{
		for (USoundWave* Entry : Entries)
		{
			if (HasAudio(Entry))
				Remaining.AddUnique(Entry);
		}
	}
	if (Remaining.IsEmpty())
		return nullptr;

	const int32 LastIndex = Remaining.Find(Last.Get());
	int32 Choices = Remaining.Num();
	if (LastIndex != INDEX_NONE && Choices > 1)
		Remaining.Swap(LastIndex, --Choices);

	const int32 Selection = FMath::RandHelper(Choices);
	USoundWave* Sound = Remaining[Selection];
	Remaining.RemoveAtSwap(Selection);
	Last = Sound;
	return Sound;
}

void ABotanicusRadio::AdvanceProgram()
{
	if (Program)
	{
		for (int32 Attempt = 0; Attempt < 2; ++Attempt)
		{
			const int32 WantedSongs = bJingleNext ? SongsBeforeJingle : SongsBeforeSpokenSegment;
			if (SongsSinceInterruption < WantedSongs)
			{
				if (USoundWave* Song = SongPlaylist.Draw(Program->Songs))
				{
					PlaySelectedSong(Song);
					return;
				}
			}

			const bool bTryJingle = bJingleNext;
			bJingleNext = !bJingleNext;
			SongsSinceInterruption = 0;
			USoundWave* Sound = bTryJingle ? JinglePlaylist.Draw(Program->Jingles) : SpokenPlaylist.Draw(Program->SpokenSegments);
			if (Sound)
			{
				PlayProgramSegment(bTryJingle ? EBotanicusRadioSegment::Jingle : EBotanicusRadioSegment::Spoken, Sound);
				return;
			}
		}

		if (USoundWave* Song = SongPlaylist.Draw(Program->Songs))
		{
			PlaySelectedSong(Song);
			return;
		}
	}
	SetSegment(EBotanicusRadioSegment::Standby, nullptr);
}

void ABotanicusRadio::PlaySelectedSong(USoundWave* Song)
{
	++SongsSinceInterruption;
	const auto* Announcement = Program->SongAnnouncements.Find(Song);
	if (Announcement && HasAudio(Announcement->Get()))
	{
		const float VoiceDuration = (*Announcement)->Duration;
		const float Overlap = FMath::Min3(AnnouncementOverlap, VoiceDuration * 0.5f, Song->Duration * 0.5f);
		const float SongStart = VoiceDuration - Overlap;
		SetSegment(EBotanicusRadioSegment::SongAnnouncement, Announcement->Get(), Song, SongStart);
		GetWorldTimerManager().SetTimer(ScheduleTimer, this, &ThisClass::AdvanceProgram, SongStart + Song->Duration);
		return;
	}
	PlayProgramSegment(EBotanicusRadioSegment::Song, Song);
}

void ABotanicusRadio::PlayProgramSegment(EBotanicusRadioSegment Segment, USoundWave* Sound)
{
	SetSegment(Segment, Sound);
	GetWorldTimerManager().SetTimer(ScheduleTimer, this, &ThisClass::AdvanceProgram, Sound->Duration);
}

float ABotanicusRadio::GetSegmentVolume() const
{
	switch (Playback.Segment)
	{
		case EBotanicusRadioSegment::Song: return SongVolume;
		case EBotanicusRadioSegment::Jingle: return JingleVolume;
		case EBotanicusRadioSegment::Spoken:
		case EBotanicusRadioSegment::SongAnnouncement: return SpokenVolume;
		default: return SwitchVolume;
	}
}

void ABotanicusRadio::RegisterOutput(UBotanicusRadioSpeakerComponent& Output)
{
	Outputs.AddUnique(&Output);
	double Now;
	if ((Playback.Revision != 0 || Playback.PowerRevision != 0) && TryGetPlaybackTime(Now))
		Output.ApplyPlayback(*this, Now);
}

void ABotanicusRadio::UnregisterOutput(UBotanicusRadioSpeakerComponent& Output)
{
	Outputs.Remove(&Output);
}

bool ABotanicusRadio::TryGetPlaybackTime(double& OutTime)
{
	const AGameStateBase* GameState = GetWorld()->GetGameState();
	if (!GameState && !HasAuthority())
	{
		GetWorldTimerManager().SetTimer(ClockRetryTimer, this, &ThisClass::OnRep_Playback, 0.05f);
		return false;
	}

	GetWorldTimerManager().ClearTimer(ClockRetryTimer);
	OutTime = GameState ? GameState->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
	return true;
}

void ABotanicusRadio::OnRep_Playback()
{
	double Now;
	if (Outputs.IsEmpty() || !TryGetPlaybackTime(Now))
		return;

	for (const auto& Output : Outputs)
	{
		if (auto* Speaker = Output.Get())
			Speaker->ApplyPlayback(*this, Now);
	}
}

