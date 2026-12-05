#if WITH_DEV_AUTOMATION_TESTS

#include "Growing/BotanicusCarnivore.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBotanicusCarnivoreClockTest, "Botanicus.Growing.Carnivore.ClockAndBehavior",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBotanicusCarnivoreClockTest::RunTest(const FString& Parameters)
{
	using EBehavior = EBotanicusCarnivoreBehavior;
	FBotanicusCarnivoreSettings Settings;
	Settings.SatietyDrainPerGameHour = 120.f;
	Settings.JuvenileDrainMultiplier = .5f;
	Settings.bCanEscape = true;
	Settings.EscapeGracePeriod = .5f;
	Settings.MinimumSatietyForGrowth = .40f;
	Settings.HungryGrowthMultiplier = .25f;

	FBotanicusCarnivoreState State;
	State.Advance(Settings, .02f, 60.);
	State.Advance(Settings, .02f, 120.);
	TestEqual(TEXT("Dormant seed stays full"), State.Satiety, 100.f);
	State.Advance(Settings, .30f, 121.);
	State.Advance(Settings, .30f, 121.25);
	TestEqual(TEXT("Drains in game-minute batches"), State.Satiety, 100.f);
	State.Advance(Settings, .30f, 156.);
	TestEqual(TEXT("Calm after 35 game minutes"), State.Behavior, EBehavior::Calm);
	State.Advance(Settings, .30f, 191.);
	TestEqual(TEXT("Hungry below 40 percent"), State.Behavior, EBehavior::Hungry);
	TestEqual(TEXT("Species can slow rather than stop growth"), State.GrowthMultiplier(Settings), .25f);
	State.Advance(Settings, .30f, 231.);
	TestEqual(TEXT("Aggressive while escape grace is active"), State.Behavior, EBehavior::Aggressive);
	TestEqual(TEXT("Counts only time at the escape threshold"), State.EscapeHours, 10.f / 60.f, .0001f);
	State.Advance(Settings, .30f, 252.);
	TestEqual(TEXT("Escape after continuous hunger"), State.Behavior, EBehavior::Escaped);
	TestEqual(TEXT("Escaped plant does not grow"), State.GrowthMultiplier(Settings), 0.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBotanicusCarnivoreFoodTest, "Botanicus.Growing.Carnivore.FoodAndRestore",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBotanicusCarnivoreFoodTest::RunTest(const FString& Parameters)
{
	using EBehavior = EBotanicusCarnivoreBehavior;
	FBotanicusCarnivoreSettings Settings;
	Settings.MaxSatiety = 80.f;
	Settings.InitialSatiety = 8.f;
	Settings.SatietyDrainPerGameHour = 120.f;
	Settings.AcceptedFoods.Add(TEXT("TestMeat"), 25.f);
	Settings.FoodValueMultiplier = 2.f;
	Settings.bDrainAfterMaturity = false;
	Settings.bCanEscape = true;
	Settings.EscapeThreshold = .2f;
	Settings.EscapeGracePeriod = 2.f;

	FBotanicusCarnivoreState State;
	State.Restore(Settings, 1.f, 1000.);
	State.Advance(Settings, 1.f, 1015.);
	TestEqual(TEXT("Maturity can disable drain"), State.Satiety, 8.f);
	TestFalse(TEXT("Rejects unconfigured item"), State.TryFeed(Settings, TEXT("WrongItem"), 1.f));
	TestFalse(TEXT("Rejects a negative amount"), State.TryFeed(Settings, TEXT("TestMeat"), -1.f));
	TestTrue(TEXT("Accepts configured food"), State.TryFeed(Settings, TEXT("TestMeat"), 1.f));
	TestEqual(TEXT("Food value scales by amount and multiplier"), State.Satiety, 58.f);
	TestEqual(TEXT("Returns to calm"), State.Behavior, EBehavior::Calm);
	TestEqual(TEXT("Feeding resets escape grace"), State.EscapeHours, 0.f);
	TestTrue(TEXT("Clamps to capacity"), State.TryFeed(Settings, TEXT("TestMeat"), 10.f));
	TestEqual(TEXT("Uses the species capacity"), State.Satiety, 80.f);
	TestFalse(TEXT("Full plant rejects more food"), State.TryFeed(Settings, TEXT("TestMeat"), 1.f));

	State.Restore(Settings, 1.f, 0.);
	TestEqual(TEXT("Loaded state uses the new server clock baseline"), State.Satiety, 80.f);
	FBotanicusCarnivoreState Legacy;
	Legacy.Restore(Settings, .50f, 0.);
	TestEqual(TEXT("Old save uses the species initial satiety"), Legacy.Satiety, 8.f);
	return true;
}


IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBotanicusCarnivoreOutsideFeedingTest,
	"Botanicus.Growing.Carnivore.OutsideFeedingClock",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBotanicusCarnivoreOutsideFeedingTest::RunTest(const FString& Parameters)
{
	using EBehavior = EBotanicusCarnivoreBehavior;
	FBotanicusCarnivoreSettings Settings;
	Settings.InitialSatiety = 0.f;
	Settings.SatietyDrainPerGameHour = 60.f;
	Settings.bCanEscape = true;
	Settings.EscapeGracePeriod = .1f;
	Settings.AcceptedFoods.Add(TEXT("Meat"), 35.f);

	FBotanicusCarnivoreState State;
	State.Restore(Settings, 1.f, 0.);
	State.Advance(Settings, 1.f, 6.);
	TestEqual(TEXT("Plant has escaped"), State.Behavior, EBehavior::Escaped);
	State.bOutside = true;
	State.Advance(Settings, 1.f, 35., true);
	TestTrue(TEXT("A mobile plant can eat"), State.TryFeed(Settings, TEXT("Meat"), 1.f));
	TestEqual(TEXT("One portion leaves the plant hungry"), State.Behavior, EBehavior::Hungry);
	State.Advance(Settings, 1.f, 36.);
	TestEqual(TEXT("Only time since the meal drains its satiety"), State.Satiety, 34.f);
	TestTrue(TEXT("A second portion raises satiety above the return threshold"),
		State.TryFeed(Settings, TEXT("Meat"), 1.f) && State.GetRatio(Settings) >= .60f);
	return true;
}

#endif
