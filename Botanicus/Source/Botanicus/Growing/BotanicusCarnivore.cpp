#include "Growing/BotanicusCarnivore.h"
#include "BotanicusGameState.h"
#include "Engine/World.h"

double FBotanicusCarnivoreState::ReadGameMinutes(const UWorld* World)
{
	const auto* Clock = World ? World->GetGameState<ABotanicusGameState>() : nullptr;
	return Clock ? Clock->GetElapsedGameMinutes() : 0.;
}

double FBotanicusCarnivoreState::ReadTransportMinute(const UWorld* World)
{
	const auto* Clock = World ? World->GetGameState<ABotanicusGameState>() : nullptr;
	return Clock ? (Clock->GetCurrentDayNumber() - 1) * 1440. + Clock->GetDayTimeMinutes() : 0.;
}

bool FBotanicusCarnivoreState::IsCalmAndRooted(float WorldTime) const
{
	return IsSet() && !bOutside && WorldTime >= MealEndTime &&
		(Behavior == EBotanicusCarnivoreBehavior::Calm || Behavior == EBotanicusCarnivoreBehavior::Satisfied);
}

bool FBotanicusCarnivoreState::CanHarvest(const FBotanicusCarnivoreSettings& Settings, float Growth, float WorldTime) const
{
	return Growth >= 1.f && IsCalmAndRooted(WorldTime) && GetRatio(Settings) >= Settings.MinimumHarvestSatiety;
}

FBotanicusCarnivoreState FBotanicusCarnivoreState::ForTransport(double GameMinutes) const
{
	auto Copy = *this;
	if (IsSet())
		Copy.TransportStartMinute = GameMinutes;
	return Copy;
}

void FBotanicusCarnivoreState::ResumeTransport(const FBotanicusCarnivoreSettings& Settings, float Growth, const UWorld* World)
{
	if (TransportStartMinute >= 0. && !Settings.bPauseSatietyInInventory)
	{
		auto CarriedSettings = Settings;
		CarriedSettings.bCanEscape = false;
		const double CarriedMinutes = FMath::Max(0., ReadTransportMinute(World) - TransportStartMinute);
		Restore(CarriedSettings, Growth, 0.);
		Advance(CarriedSettings, Growth, CarriedMinutes, true);
	}
	TransportStartMinute = -1.;
	Restore(Settings, Growth, ReadGameMinutes(World));
}

float FBotanicusCarnivoreState::GetRatio(const FBotanicusCarnivoreSettings& Settings) const
{
	return IsSet() ? FMath::Clamp(Satiety / FMath::Max(.01f, Settings.MaxSatiety), 0.f, 1.f) : -1.f;
}

float FBotanicusCarnivoreState::GrowthMultiplier(const FBotanicusCarnivoreSettings& Settings) const
{
	if (bOutside || Behavior == EBotanicusCarnivoreBehavior::Escaped)
		return 0.f;
	return bFeedingActive && GetRatio(Settings) < Settings.MinimumSatietyForGrowth
		? FMath::Clamp(Settings.HungryGrowthMultiplier, 0.f, 1.f) : 1.f;
}

void FBotanicusCarnivoreState::Restore(const FBotanicusCarnivoreSettings& Settings, float Growth, double GameMinutes)
{
	if (!PlantId.IsValid())
		PlantId = FGuid::NewGuid();
	Satiety = FMath::Clamp(IsSet() ? Satiety : Settings.InitialSatiety, 0.f, FMath::Max(.01f, Settings.MaxSatiety));
	bFeedingActive = Growth >= FMath::Clamp(Settings.FeedingStartsAtGrowth, 0.f, 1.f);
	EscapeHours = FMath::Max(0.f, EscapeHours);
	if (!Settings.bCanEscape || !bFeedingActive)
	{
		Behavior = EBotanicusCarnivoreBehavior::Calm;
		EscapeHours = 0.f;
	}
	LastGameMinute = GameMinutes;
	UpdateBehavior(Settings);
}

bool FBotanicusCarnivoreState::Advance(const FBotanicusCarnivoreSettings& Settings, float Growth, double GameMinutes, bool bFlush)
{
	const FBotanicusCarnivoreState Previous = *this;
	if (!IsSet())
		Restore(Settings, Growth, GameMinutes);

	const bool bActive = Growth >= FMath::Clamp(Settings.FeedingStartsAtGrowth, 0.f, 1.f);
	if (bFeedingActive != bActive || !bActive || LastGameMinute < 0. || GameMinutes < LastGameMinute)
	{
		bFeedingActive = bActive;
		LastGameMinute = GameMinutes;
		UpdateBehavior(Settings);
		return !(*this == Previous);
	}
	if (Behavior == EBotanicusCarnivoreBehavior::Escaped)
	{
		LastGameMinute = GameMinutes;
		return !(*this == Previous);
	}
	if ((!bFlush && GameMinutes - LastGameMinute < 1.) || GameMinutes <= LastGameMinute)
		return !(*this == Previous);

	const float Hours = static_cast<float>((GameMinutes - LastGameMinute) / 60.);
	LastGameMinute = GameMinutes;
	const float StageMultiplier = Growth < .999f ? Settings.JuvenileDrainMultiplier :
		Settings.bDrainAfterMaturity ? Settings.MatureDrainMultiplier : 0.f;
	const float Rate = FMath::Max(0.f, Settings.SatietyDrainPerGameHour * StageMultiplier);
	const float EscapeSatiety = FMath::Clamp(Settings.EscapeThreshold, 0.f, 1.f) * FMath::Max(.01f, Settings.MaxSatiety);
	const float PreviousSatiety = Satiety;
	Satiety = FMath::Max(0.f, Satiety - Hours * Rate);
	if (!bOutside && Settings.bCanEscape && Satiety <= EscapeSatiety)
	{
		const float TimeToThreshold = PreviousSatiety > EscapeSatiety && Rate > 0.f
			? (PreviousSatiety - EscapeSatiety) / Rate : 0.f;
		EscapeHours += FMath::Max(0.f, Hours - TimeToThreshold);
		if (EscapeHours >= FMath::Max(0.f, Settings.EscapeGracePeriod))
			Behavior = EBotanicusCarnivoreBehavior::Escaped;
	}
	else
	{
		EscapeHours = 0.f;
	}
	UpdateBehavior(Settings);
	return !(*this == Previous);
}

bool FBotanicusCarnivoreState::TryFeed(const FBotanicusCarnivoreSettings& Settings, FName FoodItemId, float Amount, bool bCanCancelEscape)
{
	const float* FoodValue = Settings.AcceptedFoods.Find(FoodItemId);
	if (!bFeedingActive || (Behavior == EBotanicusCarnivoreBehavior::Escaped && !bOutside && !bCanCancelEscape) || FoodItemId.IsNone() ||
		!FoodValue || *FoodValue <= 0.f || Settings.FoodValueMultiplier <= 0.f || !FMath::IsFinite(Amount) || Amount <= 0.f)
		return false;

	const double Gain = static_cast<double>(Amount) * *FoodValue * Settings.FoodValueMultiplier;
	const float Maximum = FMath::Max(.01f, Settings.MaxSatiety);
	if (!FMath::IsFinite(Gain) || Gain <= 0. || Satiety >= Maximum)
		return false;

	const float Updated = static_cast<float>(FMath::Min(static_cast<double>(Maximum), Satiety + Gain));
	if (Updated <= Satiety)
		return false;
	Satiety = Updated;
	const bool bAboveEscapeThreshold = GetRatio(Settings) > Settings.EscapeThreshold;
	if (bOutside || bAboveEscapeThreshold)
		EscapeHours = 0.f;
	if ((bOutside || bAboveEscapeThreshold) && Behavior == EBotanicusCarnivoreBehavior::Escaped)
		Behavior = EBotanicusCarnivoreBehavior::Aggressive;
	++FeedRevision;
	UpdateBehavior(Settings);
	return true;
}

void FBotanicusCarnivoreState::UpdateBehavior(const FBotanicusCarnivoreSettings& Settings)
{
	if (Behavior == EBotanicusCarnivoreBehavior::Escaped)
		return;
	const float Ratio = GetRatio(Settings);
	const float Satisfied = FMath::Clamp(Settings.SatisfiedThreshold, 0.f, 1.f);
	const float Hungry = FMath::Clamp(Settings.HungryThreshold, 0.f, Satisfied);
	const float Aggressive = FMath::Clamp(Settings.AggressiveThreshold, 0.f, Hungry);
	if (!bFeedingActive || Ratio >= Satisfied)
		Behavior = EBotanicusCarnivoreBehavior::Satisfied;
	else if (Ratio >= Hungry)
		Behavior = EBotanicusCarnivoreBehavior::Calm;
	else if (Ratio >= Aggressive)
		Behavior = EBotanicusCarnivoreBehavior::Hungry;
	else
		Behavior = EBotanicusCarnivoreBehavior::Aggressive;
}
