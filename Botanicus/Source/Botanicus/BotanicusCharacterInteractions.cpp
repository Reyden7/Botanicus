#include "BotanicusCharacter.h"
#include "Preparation/BotanicusComputerActor.h"

#include "GameFramework/GameStateBase.h"
#include "QuickBar/BotanicusQuickBarComponent.h"

void ABotanicusCharacter::SetOrderComputer(ABotanicusComputerActor* Computer)
{
	if (HasAuthority() && OrderComputer != Computer)
	{
		OrderComputer = Computer;
		ForceNetUpdate();
	}
}

bool ABotanicusCharacter::IsUsingOrderComputer() const
{
	return IsValid(OrderComputer);
}

void ABotanicusCharacter::StartBucketPour(const FBotanicusBucketPour& Pour)
{
	if (HasAuthority())
	{
		BucketPour = Pour;
		ForceNetUpdate();
	}
}

double ABotanicusCharacter::GetRobotActionTime() const
{
	const AGameStateBase* State = GetWorld()->GetGameState();
	return State ? State->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
}

FName ABotanicusCharacter::GetRobotActionItemKey() const
{
	return HasAuthority() || IsLocallyControlled()
		? GetQuickBarComponent()->GetSelectedSlot().ItemKey : GetQuickBarComponent()->GetObservedEquippedItem();
}

void ABotanicusCharacter::PlayRobotAction(EBotanicusRobotAction Action, const FVector& Target, FName ItemKey)
{
	if (HasAuthority() && !IsRobotEmotePlaying())
		MulticastRobotAction(Action, Target, GetRobotActionTime(), ItemKey);
}

void ABotanicusCharacter::MulticastRobotAction_Implementation(EBotanicusRobotAction Action, FVector_NetQuantize10 Target,
	double StartedAt, FName ItemKey)
{
	ReceiveRobotAction(Action, Target, StartedAt, ItemKey);
}

void ABotanicusCharacter::ReceiveRobotAction(EBotanicusRobotAction Action, const FVector& Target, double StartedAt, FName ItemKey)
{
	PendingRobotAction = {Action, {}, Target, StartedAt, ItemKey, true, false};
}

void ABotanicusCharacter::SetRobotActionState(EBotanicusRobotAction Action, const UObject* Source,
	bool bEnabled, const FVector& Target, bool bHasTarget, const FVector& TracePosition)
{
	if (bEnabled)
	{
		if (IsRobotEmotePlaying())
			return;
		FBotanicusRobotActionCue& Cue = ActiveRobotActions.FindOrAdd(Action);
		if (Cue.Source.Get() != Source)
			Cue = {Action, Source, Target, GetRobotActionTime(), NAME_None, bHasTarget, true};
		Cue.Target = Target;
		Cue.bHasTarget = bHasTarget;
		Cue.TracePosition = TracePosition;
	}
	else if (const FBotanicusRobotActionCue* Current = ActiveRobotActions.Find(Action);
		Current && Current->Source.Get() == Source)
	{
		ActiveRobotActions.Remove(Action);
	}
}

FBotanicusRobotActionCue ABotanicusCharacter::GetRobotActionState(EBotanicusRobotAction Action) const
{
	const FBotanicusRobotActionCue* Cue = ActiveRobotActions.Find(Action);
	return Cue && Cue->Source.IsValid() ? *Cue : FBotanicusRobotActionCue();
}

