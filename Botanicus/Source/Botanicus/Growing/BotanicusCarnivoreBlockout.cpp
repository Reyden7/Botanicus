#include "Growing/BotanicusCarnivoreBlockout.h"
#include "Growing/BotanicusCarnivorePrototype.h"
#include "GameFramework/Pawn.h"
#include "Engine/World.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerState.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

ABotanicusCarnivoreBlockout::ABotanicusCarnivoreBlockout()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = .025f;
	SetReplicates(false);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cone(TEXT("/Engine/BasicShapes/Cone.Cone"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Palette(TEXT("/Game/Botanicus/Carnivores/Materials/M_Carnivore_Blockout.M_Carnivore_Blockout"));
	PaletteMaterial = Palette.Object;

	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("PlantBase")));
	const auto Pivot = [&](FName Name, USceneComponent* Parent, FVector At)
	{
		auto* Component = CreateDefaultSubobject<USceneComponent>(Name);
		Component->SetupAttachment(Parent);
		Component->SetRelativeLocation(At);
		return Component;
	};
	const auto Part = [&](FName Name, USceneComponent* Parent, UStaticMesh* Shape, FVector At, FVector Scale)
	{
		auto* Component = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Component->SetupAttachment(Parent);
		Component->SetStaticMesh(Shape);
		Component->SetRelativeLocation(At);
		Component->SetRelativeScale3D(Scale);
		Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Component->SetGenerateOverlapEvents(false);
		return Component;
	};

	StemPivot = Pivot(TEXT("StemPivot"), GetRootComponent(), FVector::ZeroVector);
	Stem = Part(TEXT("Stem"), StemPivot, Cylinder.Object, FVector(0., 0., 24.), FVector(.072, .072, .48));
	LeftLeafPivot = Pivot(TEXT("LeftLeafPivot"), StemPivot, FVector(0., 0., 18.));
	RightLeafPivot = Pivot(TEXT("RightLeafPivot"), StemPivot, FVector(0., 0., 26.));
	Leaves.Add(Part(TEXT("LeftLeaf"), LeftLeafPivot, Sphere.Object, FVector(13., 0., 0.), FVector(.34, .14, .037)));
	Leaves.Add(Part(TEXT("RightLeaf"), RightLeafPivot, Sphere.Object, FVector(12., 0., 0.), FVector(.30, .13, .036)));

	UpperJaw = Pivot(TEXT("UpperJawPivot"), StemPivot, FVector(-6., 0., 52.));
	LowerJaw = Pivot(TEXT("LowerJawPivot"), StemPivot, FVector(-6., 0., 51.));
	UpperShell = Part(TEXT("UpperJaw"), UpperJaw, Sphere.Object, FVector(17., 0., 4.2), FVector(.48, .33, .115));
	Shells.Add(UpperShell);
	Shells.Add(Part(TEXT("LowerJaw"), LowerJaw, Sphere.Object, FVector(17., 0., -3.2), FVector(.46, .32, .105)));
	Interior.Add(Part(TEXT("UpperPalate"), UpperJaw, Sphere.Object, FVector(17., 0., .3), FVector(.425, .284, .032)));
	Interior.Add(Part(TEXT("LowerPalate"), LowerJaw, Sphere.Object, FVector(17., 0., .55), FVector(.415, .275, .032)));

	const FVector ToothPositions[] = {
		{17., 13., 0.}, {24., 11., 0.}, {30., 8., 0.}, {34.5, 3.8, 0.},
		{17., -13., 0.}, {24., -11., 0.}, {30., -8., 0.}, {34.5, -3.8, 0.}
	};
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(ToothPositions); ++Index)
	{
		const auto& At = ToothPositions[Index];
		auto* Upper = Part(FName(*FString::Printf(TEXT("UpperTooth%02d"), Index)), UpperJaw, Cone.Object,
			At + FVector(0., 0., -1.6), FVector(.027, .027, .05));
		Upper->SetRelativeRotation(FRotator(180., 0., 0.));
		Teeth.Add(Upper);
		Teeth.Add(Part(FName(*FString::Printf(TEXT("LowerTooth%02d"), Index)), LowerJaw, Cone.Object,
			At + FVector(-1.6, 0., 1.8), FVector(.024, .024, .043)));
	}
	for (int32 Index = 0; Index < 4; ++Index)
	{
		auto* RootLeg = Pivot(FName(*FString::Printf(TEXT("RootPivot%d"), Index)), GetRootComponent(), FVector(0., 0., 4.));
		auto* RootShape = Part(FName(*FString::Printf(TEXT("RootLeg%d"), Index)), RootLeg, Sphere.Object,
			FVector(11., 0., -5.), FVector(.34, .075, .065));
		RootShape->SetRelativeRotation(FRotator(-23., 0., 0.));
		RootShape->SetHiddenInGame(true);
		RootPivots.Add(RootLeg);
		RootParts.Add(RootShape);
	}
	FoodVisual = Part(TEXT("MealVisual"), GetRootComponent(), nullptr, FVector::ZeroVector, FVector::OneVector);
	FoodVisual->SetAbsolute(false, false, true);
	FoodVisual->SetHiddenInGame(true);
	FoodVisual->SetCastShadow(false);
}

void ABotanicusCarnivoreBlockout::BeginPlay()
{
	Super::BeginPlay();
	if (PaletteMaterial)
	{
		const auto MakeColor = [&](FLinearColor Color)
		{
			auto* Material = UMaterialInstanceDynamic::Create(PaletteMaterial, this);
			Material->SetVectorParameterValue(TEXT("Tint"), Color);
			return Material;
		};
		StemColor = MakeColor(FLinearColor(.07f, .29f, .035f));
		LeafColor = MakeColor(FLinearColor(.23f, .60f, .08f));
		ShellColor = MakeColor(FLinearColor(.20f, .48f, .07f));
		IvoryColor = MakeColor(FLinearColor(.92f, .89f, .68f));
		InteriorColor = MakeColor(FLinearColor(.036f, .009f, .025f));
		Stem->SetMaterial(0, StemColor);
		for (UStaticMeshComponent* Part : Shells) Part->SetMaterial(0, ShellColor);
		for (UStaticMeshComponent* Part : Leaves) Part->SetMaterial(0, LeafColor);
		for (UStaticMeshComponent* Part : Teeth) Part->SetMaterial(0, IvoryColor);
		for (UStaticMeshComponent* Part : Interior) Part->SetMaterial(0, InteriorColor);
		for (UStaticMeshComponent* Part : RootParts) Part->SetMaterial(0, StemColor);
	}
	const UClass* Roast = LoadClass<ABotanicusMeatBlockout>(nullptr,
		TEXT("/Game/Botanicus/Carnivores/BP_Item_Meat_Blockout.BP_Item_Meat_Blockout_C"));
	const auto* Defaults = Roast ? Roast->GetDefaultObject<ABotanicusMeatBlockout>() : GetDefault<ABotanicusMeatBlockout>();
	Defaults->ApplyFeedingAppearance(*FoodVisual);
	ApplyPalette();
}

void ABotanicusCarnivoreBlockout::SetPlantPresentation(EBotanicusCarnivoreBehavior Behavior, float Height)
{
	SetActorScale3D(FVector(FMath::Max(Height, 5.f) / 62.f));
	if (CurrentBehavior != Behavior)
	{
		CurrentBehavior = Behavior;
		ApplyPalette();
		OnBehaviorChanged(Behavior);
	}
}

void ABotanicusCarnivoreBlockout::ApplyPalette()
{
	const FLinearColor Colors[] = {
		{.17f, .43f, .055f}, {.27f, .52f, .07f}, {.91f, .36f, .025f}, {.74f, .045f, .055f}, {.31f, .14f, .46f}
	};
	const auto& Color = Colors[static_cast<int32>(CurrentBehavior)];
	if (ShellColor)
		ShellColor->SetVectorParameterValue(TEXT("Tint"), Color);
	if (LeafColor)
		LeafColor->SetVectorParameterValue(TEXT("Tint"), FLinearColor::LerpUsingHSV(FLinearColor(.19f, .43f, .065f), Color, .35f));
	if (StemColor)
		StemColor->SetVectorParameterValue(TEXT("Tint"), FLinearColor::LerpUsingHSV(FLinearColor(.06f, .22f, .028f), Color, .22f));
}

void ABotanicusCarnivoreBlockout::PlayMeal(FVector From)
{
	OnMealQueued(From);
	if (MealStart < 0.)
		BeginMeal(From);
	else if (QueuedMeals.Num() < 4)
		QueuedMeals.Add(From);
}

void ABotanicusCarnivoreBlockout::BeginMeal(FVector From)
{
	MealFrom = From;
	MealStart = GetWorld()->GetTimeSeconds();
}

void ABotanicusCarnivoreBlockout::SetMobilePose(EBotanicusCarnivoreActivity Activity, float Speed, double Age,
	const FBotanicusCarnivoreAISettings& Profile)
{
	MobileActivity = Activity;
	MobileSpeed = Speed;
	MobileActionAge = Age;
	WindupTime = Profile.AttackWindupDuration;
	BiteTime = Profile.AttackDuration;
}

void ABotanicusCarnivoreBlockout::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const auto* GameState = GetWorld()->GetGameState();
	const double Now = GameState ? GameState->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
	const auto Behavior = CurrentBehavior;
	float TargetAngle = 0.f;
	float Sway = 2.f;
	float Frequency = 2.f;
	const auto Pulse = [&](float Speed) { return .5f + .5f * FMath::Sin(Now * Speed); };
	switch (Behavior)
	{
	case EBotanicusCarnivoreBehavior::Satisfied:
		break;
	case EBotanicusCarnivoreBehavior::Calm:
		TargetAngle = 18.f * FMath::Pow(Pulse(1.f), 6.f);
		Sway = 4.f;
		break;
	case EBotanicusCarnivoreBehavior::Hungry:
		TargetAngle = 10.f + 36.f * FMath::Pow(Pulse(3.2f), 2.f);
		Sway = 7.f;
		Frequency = 3.f;
		break;
	case EBotanicusCarnivoreBehavior::Aggressive:
		TargetAngle = 61.f * FMath::Pow(Pulse(13.f), .8f);
		Sway = 13.f;
		Frequency = 7.f;
		break;
	case EBotanicusCarnivoreBehavior::Escaped:
		TargetAngle = 13.f;
		Sway = 0.f;
		break;
	}
	using EActivity = EBotanicusCarnivoreActivity;
	const bool bMobile = MobileActivity != EActivity::Potted;
	const bool bStride = bMobile && MobileSpeed > 8.f;
	const float Warning = !bMobile ? EscapeWarning : 0.f;
	if (Warning > 0.f)
	{
		TargetAngle = 65.f * FMath::Pow(Pulse(18.f), .8f);
		Sway = 6.f + Warning * 16.f;
		Frequency = 34.f;
	}
	if (bStride)
	{
		RootCycle = FMath::Fmod(RootCycle + MobileSpeed * DeltaSeconds / 14.f, UE_TWO_PI);
		Sway = FMath::GetMappedRangeValueClamped(FVector2D(0., 300.), FVector2D(1., 9.), MobileSpeed);
		Frequency = 5.f;
		TargetAngle = FMath::Max(TargetAngle, 14.f * FMath::Pow(Pulse(3.f), 4.f));
	}
	float Lunge = 0.f;
	if (MobileActivity == EActivity::Attacking)
	{
		const float WindupAlpha = FMath::Clamp(MobileActionAge / FMath::Max(.05f, WindupTime), 0., 1.);
		const float SnapAlpha = FMath::Clamp((MobileActionAge - WindupTime) / FMath::Max(.05f, BiteTime), 0., 1.);
		TargetAngle = 70.f * WindupAlpha * (1.f - SnapAlpha);
		Lunge = 17.f * FMath::Sin(SnapAlpha * UE_PI);
	}
	const bool bShowRoots = bMobile || Warning > .55f;
	for (int32 Index = 0; Index < RootPivots.Num(); ++Index)
	{
		const float Lift = bStride ? FMath::Sin(RootCycle + (Index % 2 == 0 ? 0.f : UE_PI)) : 0.f;
		RootPivots[Index]->SetRelativeRotation(FRotator(19.f * Lift, 45.f + Index * 90.f + 12.f * Lift, 0.f));
		RootPivots[Index]->SetRelativeLocation(FVector(0., 0., bMobile ? FMath::Max(0.f, Lift) * 9.f : -8.f + Warning * 8.f));
		RootParts[Index]->SetHiddenInGame(!bShowRoots);
	}
	StemPivot->SetRelativeLocation(FVector(Lunge, 0., Warning * 4.f));

	FVector Toward = FVector::ZeroVector;
	float BestDistance = FMath::Square(320.f);
	if (GameState && (MealStart >= 0. || (!bMobile && (Behavior == EBotanicusCarnivoreBehavior::Hungry ||
		Behavior == EBotanicusCarnivoreBehavior::Aggressive))))
	{
		if (MealStart >= 0.)
			Toward = MealFrom - GetActorLocation();
		else for (const APlayerState* Player : GameState->PlayerArray)
		{
			const APawn* Pawn = Player ? Player->GetPawn() : nullptr;
			if (Pawn && FVector::DistSquared(Pawn->GetActorLocation(), GetActorLocation()) < BestDistance)
			{
				Toward = Pawn->GetActorLocation() - GetActorLocation();
				BestDistance = Toward.SizeSquared();
			}
		}
	}
	const double LocalYaw = Toward.IsNearlyZero() ? 0. : GetActorQuat().UnrotateVector(Toward).Rotation().Yaw;
	const double TargetYaw = FMath::Clamp(LocalYaw, -128., 128.);
	const float Tilt = !bMobile && Warning <= 0.f && Behavior == EBotanicusCarnivoreBehavior::Escaped ? 31.f :
		static_cast<float>(Sway * FMath::Sin(Now * Frequency)) + (Toward.IsNearlyZero() ? 0.f : 9.f);
	StemPivot->SetRelativeRotation(FMath::RInterpTo(StemPivot->GetRelativeRotation(),
		FRotator(-Tilt, TargetYaw, 0.), DeltaSeconds, 10.f));
	LeftLeafPivot->SetRelativeRotation(FRotator(-14. + Sway * FMath::Sin(Now * Frequency), 140., 0.));
	RightLeafPivot->SetRelativeRotation(FRotator(-17. - Sway * FMath::Sin(Now * Frequency), -132., 0.));

	FoodVisual->SetHiddenInGame(true);
	MealPhase = EBotanicusCarnivoreMealPhase::Idle;
	if (MealStart >= 0.)
	{
		const double Elapsed = GetWorld()->GetTimeSeconds() - MealStart;
		const double Open = FMath::Max(.01f, OpenDuration);
		const double Offer = FMath::Max(.01f, OfferDuration);
		const double Close = FMath::Max(.01f, CloseDuration);
		const double Chew = FMath::Max(.01f, ChewDuration);
		constexpr float OpenAngle = 64.f;
		if (Elapsed < Open)
		{
			MealPhase = EBotanicusCarnivoreMealPhase::Opening;
			TargetAngle = FMath::Lerp(2.f, OpenAngle, FMath::SmoothStep(0., Open, Elapsed));
		}
		else if (Elapsed < Open + Offer)
		{
			MealPhase = EBotanicusCarnivoreMealPhase::Offering;
			TargetAngle = OpenAngle;
			const FVector Mouth = UpperJaw->GetComponentTransform().TransformPosition(FVector(21., 0., -4.));
			FoodVisual->SetWorldLocation(FMath::Lerp(MealFrom, Mouth, FMath::SmoothStep(0., Offer, Elapsed - Open)));
			FoodVisual->SetHiddenInGame(false);
		}
		else if (Elapsed < Open + Offer + Close)
		{
			MealPhase = EBotanicusCarnivoreMealPhase::Closing;
			const FVector Mouth = LowerJaw->GetComponentTransform().TransformPosition(FVector(21., 0., 2.));
			FoodVisual->SetWorldLocation(Mouth);
			FoodVisual->SetHiddenInGame(false);
			TargetAngle = FMath::Lerp(OpenAngle, 1.f, FMath::SmoothStep(0., Close, Elapsed - Open - Offer));
		}
		else if (Elapsed < Open + Offer + Close + Chew)
		{
			MealPhase = EBotanicusCarnivoreMealPhase::Chewing;
			const double Progress = (Elapsed - Open - Offer - Close) / Chew;
			TargetAngle = 2.f + 24.f * FMath::Abs(FMath::Sin(Progress * PI * FMath::Max(1, ChewCount)));
		}
		else
		{
			MealStart = -1.;
			if (!QueuedMeals.IsEmpty())
			{
				BeginMeal(QueuedMeals[0]);
				QueuedMeals.RemoveAt(0, EAllowShrinking::No);
			}
		}
	}
	JawAngle = FMath::FInterpTo(JawAngle, TargetAngle, DeltaSeconds, 24.f);
	UpperJaw->SetRelativeRotation(FRotator(JawAngle * .56f, 0., 0.));
	LowerJaw->SetRelativeRotation(FRotator(-JawAngle * .44f, 0., 0.));
}
