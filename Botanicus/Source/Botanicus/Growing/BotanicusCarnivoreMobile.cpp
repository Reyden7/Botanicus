#include "Growing/BotanicusCarnivoreMobile.h"

#include "AIController.h"
#include "BotanicusCharacter.h"
#include "BotanicusPlayerController.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameStateBase.h"
#include "Growing/BotanicusCarnivoreBlockout.h"
#include "Growing/BotanicusPlantPotActor.h"
#include "Navigation/PathFollowingComponent.h"
#include "NavigationPath.h"
#include "NavigationSystem.h"
#include "Net/UnrealNetwork.h"

namespace
{
	using EActivity = EBotanicusCarnivoreActivity;
	using EBehavior = EBotanicusCarnivoreBehavior;
	constexpr float CapsuleRadius = 23.f;
	constexpr float CapsuleHeight = 32.f;

	bool WantsToHunt(EBehavior Behavior)
	{
		return Behavior == EBehavior::Escaped || Behavior == EBehavior::Aggressive;
	}
}

ABotanicusCarnivoreMobile::ABotanicusCarnivoreMobile()
{
	SetReplicates(true);
	SetReplicateMovement(true);
	bAlwaysRelevant = true;
	SetNetUpdateFrequency(30.f);
	PrimaryActorTick.bCanEverTick = true;
	AIControllerClass = AAIController::StaticClass();
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;
	bUseControllerRotationYaw = false;
	GetCapsuleComponent()->InitCapsuleSize(CapsuleRadius, CapsuleHeight);
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	GetCapsuleComponent()->SetCanEverAffectNavigation(false);
	auto* Movement = GetCharacterMovement();
	Movement->bOrientRotationToMovement = true;
	Movement->RotationRate = FRotator(0., 440., 0.);
	Movement->MaxWalkSpeed = 180.f;
	Movement->MaxStepHeight = 32.f;
	Movement->BrakingDecelerationWalking = 1200.f;
	SetCanAffectNavigationGeneration(false);
}

void ABotanicusCarnivoreMobile::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ABotanicusCarnivoreMobile, OriginPot);
	DOREPLIFETIME(ABotanicusCarnivoreMobile, OriginSlot);
	DOREPLIFETIME(ABotanicusCarnivoreMobile, Action);
}

double ABotanicusCarnivoreMobile::ServerSeconds(const AActor& Actor)
{
	const auto* GS = Actor.GetWorld()->GetGameState();
	return GS ? GS->GetServerWorldTimeSeconds() : Actor.GetWorld()->GetTimeSeconds();
}

bool ABotanicusCarnivoreMobile::FindGroundSpot(const AActor& Context, FVector Near, FVector& Spot, float Projection)
{
	auto* World = Context.GetWorld();
	const auto* Nav = World ? FNavigationSystem::GetCurrent<UNavigationSystemV1>(World) : nullptr;
	FNavLocation OnNav;
	if (!Nav || !Nav->ProjectPointToNavigation(Near, OnNav, FVector(Projection, Projection, 145.f)))
		return false;
	Spot = OnNav.Location + FVector(0., 0., CapsuleHeight + 3.f);
	FCollisionQueryParams Query(SCENE_QUERY_STAT(CarnivoreExit), false);
	if (Context.IsA<ABotanicusCarnivoreMobile>())
		Query.AddIgnoredActor(&Context);
	return !World->OverlapBlockingTestByChannel(Spot, FQuat::Identity, ECC_Pawn,
		FCollisionShape::MakeCapsule(CapsuleRadius, CapsuleHeight), Query);
}

bool ABotanicusCarnivoreMobile::FindExit(const AActor& Context, FVector Soil, FVector& Spot, const FVector* Prefer)
{
	float Best = TNumericLimits<float>::Max();
	for (const float Radius : {95.f, 145.f, 190.f})
	{
		for (int32 Index = 0; Index < 8; ++Index)
		{
			const double Angle = Index * UE_PI * .25;
			const FVector Desired = Soil + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.) * Radius;
			FVector Candidate;
			if (!FindGroundSpot(Context, Desired, Candidate, 35.f) ||
				FVector::DistSquared2D(Candidate, Soil) < FMath::Square(72.f))
				continue;

			FCollisionQueryParams Query(SCENE_QUERY_STAT(CarnivoreExitWall), false, &Context);
			if (const auto* Mobile = Cast<ABotanicusCarnivoreMobile>(&Context))
			{
				Query.AddIgnoredActor(Mobile->GetOriginPot());
				if (Prefer && !Mobile->IsReachable(Candidate))
					continue;
			}
			FHitResult Hit;
			if (Context.GetWorld()->LineTraceSingleByChannel(Hit, Soil + FVector(0., 0., 24.), Candidate,
				ECC_WorldStatic, Query))
				continue;

			const float Score = Prefer ? FVector::DistSquared2D(Candidate, *Prefer) : Radius;
			if (Score < Best)
			{
				Best = Score;
				Spot = Candidate;
			}
			if (!Prefer)
				return true;
		}
	}
	return Best != TNumericLimits<float>::Max();
}

void ABotanicusCarnivoreMobile::Initialize(ABotanicusPlantPotActor& Pot, int32 Slot, const FVector& Exit, bool bRestored)
{
	check(HasAuthority());
	OriginPot = &Pot;
	OriginSlot = Slot;
	TransitionStart = Pot.GetSoilSurfaceForSlot(Slot);
	TransitionEnd = Exit;
	if (bRestored)
	{
		const auto SavedActivity = Pot.GetCarnivoreState(Slot).SavedActivity;
		bReturningHome = SavedActivity == EActivity::Returning || SavedActivity == EActivity::EnteringPot;
		SetActorLocation(Exit);
		SetActivity(bReturningHome ? EActivity::Returning : EActivity::Searching);
	}
	else
	{
		SetActorLocation(TransitionStart);
		SetActorEnableCollision(false);
		GetCharacterMovement()->DisableMovement();
		SetActivity(EActivity::Escaping);
	}
	ProgressLocation = Exit;
	LastProgress = ServerSeconds(*this);
	ForceNetUpdate();
}

FVector ABotanicusCarnivoreMobile::GetResumeLocation() const
{
	switch (Action.Activity)
	{
	case EActivity::Escaping:
		return TransitionEnd;
	case EActivity::EnteringPot:
		return TransitionStart;
	default:
		return GetActorLocation();
	}
}

EBotanicusCarnivoreActivity ABotanicusCarnivoreMobile::GetResumeActivity() const
{
	return bReturningHome && Action.Activity == EActivity::Feeding ? EActivity::Returning : Action.Activity;
}

void ABotanicusCarnivoreMobile::EndPlay(const EEndPlayReason::Type Reason)
{
	if (IsValid(Visual))
		Visual->Destroy();
	Super::EndPlay(Reason);
}

void ABotanicusCarnivoreMobile::SetActivity(EActivity Activity)
{
	Action.Activity = Activity;
	Action.StartedAt = ServerSeconds(*this);
	ForceNetUpdate();
}

FBotanicusInteractionPrompt ABotanicusCarnivoreMobile::GetInteractionPrompt_Implementation(AActor* Interactor) const
{
	FBotanicusInteractionPrompt Prompt;
	Prompt.TargetName = NSLOCTEXT("CarnivoreMobile", "Name", "Dionée échappée");
	if (OriginPot)
	{
		Prompt.bCanInteract = CanInteract_Implementation(Interactor);
		if (Action.Activity == EActivity::Feeding)
			Prompt.ActionText = NSLOCTEXT("CarnivoreMobile", "Chewing", "La plante mâche");
		else if (Action.Activity == EActivity::Escaping || Action.Activity == EActivity::EnteringPot)
			Prompt.ActionText = NSLOCTEXT("CarnivoreMobile", "EnteringOrLeaving", "La plante bouge");
		else
			Prompt.ActionText = OriginPot->GetCarnivoreFoodPromptForSlot(Interactor, OriginSlot, true);
	}
	return Prompt;
}

bool ABotanicusCarnivoreMobile::CanInteract_Implementation(AActor* Interactor) const
{
	return OriginPot && OriginPot->IsFeedingItemSelected(Interactor) &&
		Action.Activity != EActivity::Escaping && Action.Activity != EActivity::EnteringPot &&
		Action.Activity != EActivity::Feeding;
}

bool ABotanicusCarnivoreMobile::TryFeed(ABotanicusCharacter& Feeder)
{
	if (!HasAuthority() || !CanInteract_Implementation(&Feeder))
		return false;

	FVector FoodOrigin;
	if (!OriginPot->FeedMobileCarnivore(*this, Feeder, OriginSlot, FoodOrigin))
		return false;

	StopNavigation();
	Target.Reset();
	bHasApproach = false;
	bResolvedBite = true;
	SetActivity(EActivity::Feeding);
	const auto* Definition = OriginPot->GetMobileCarnivoreDefinition(OriginSlot);
	if (Definition && OriginPot->GetSatietyRatio(OriginSlot) >= Definition->CarnivoreAI.ReturnToPotSatietyThreshold)
		bReturningHome = true;
	const auto* VisualClass = Definition ? Definition->CarnivoreVisual.LoadSynchronous() : nullptr;
	const auto* Defaults = VisualClass ? VisualClass->GetDefaultObject<ABotanicusCarnivoreBlockout>() : nullptr;
	MealEndsAt = Action.StartedAt + (Defaults ? Defaults->GetMealDuration() : 1.5f);
	MulticastMeal(FoodOrigin);
	return true;
}

void ABotanicusCarnivoreMobile::MulticastMeal_Implementation(FVector_NetQuantize10 From)
{
	if (GetNetMode() == NM_DedicatedServer)
		return;
	UpdatePresentation();
	if (Visual)
		Visual->PlayMeal(From);
}

bool ABotanicusCarnivoreMobile::IsReachable(FVector Destination) const
{
	const auto* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	FNavLocation OnNav;
	if (!Nav || !Nav->ProjectPointToNavigation(Destination, OnNav, FVector(75., 75., 150.)))
		return false;
	auto* Path = UNavigationSystemV1::FindPathToLocationSynchronously(GetWorld(), GetNavAgentLocation(), OnNav.Location,
		const_cast<ABotanicusCarnivoreMobile*>(this));
	return Path && Path->IsValid() && !Path->IsPartial();
}

bool ABotanicusCarnivoreMobile::IsValidTarget(const ABotanicusCharacter* Player, float Radius) const
{
	return IsValid(Player) && IsValid(Player->GetController()) && Player->GetController()->IsPlayerController() &&
		FVector::DistSquared2D(Player->GetActorLocation(), OriginPot->GetActorLocation()) <= FMath::Square(Radius);
}

bool ABotanicusCarnivoreMobile::CanLandBite(const ABotanicusCharacter& Player, float Range) const
{
	const FVector Delta = Player.GetActorLocation() - GetActorLocation();
	if (Delta.SizeSquared2D() > FMath::Square(Range) || FMath::Abs(Delta.Z) > 125.f ||
		FVector::DotProduct(GetActorForwardVector(), Delta.GetSafeNormal2D()) < .40f)
		return false;

	FCollisionQueryParams Query(SCENE_QUERY_STAT(CarnivoreBiteLOS), false, this);
	FHitResult Hit;
	return !GetWorld()->LineTraceSingleByChannel(Hit, GetActorLocation() + FVector(0., 0., 19.), Player.GetActorLocation(),
		ECC_Visibility, Query) || Hit.GetActor() == &Player;
}

void ABotanicusCarnivoreMobile::StopNavigation()
{
	if (auto* AI = Cast<AAIController>(GetController()))
		AI->StopMovement();
	GetCharacterMovement()->StopMovementImmediately();
	bMoveRequested = false;
}

bool ABotanicusCarnivoreMobile::RequestMove(FVector Goal, float Speed, float Acceptance)
{
	auto* AI = Cast<AAIController>(GetController());
	if (!AI)
		return false;
	if (bMoveRequested && FVector::DistSquared2D(Goal, LastGoal) < FMath::Square(60.) &&
		AI->GetMoveStatus() == EPathFollowingStatus::Moving)
		return true;
	GetCharacterMovement()->MaxWalkSpeed = Speed;
	LastGoal = Goal;
	const auto Result = AI->MoveToLocation(Goal, Acceptance, false, true, true, false, nullptr, false);
	bMoveRequested = Result == EPathFollowingRequestResult::RequestSuccessful;
	return Result != EPathFollowingRequestResult::Failed;
}

void ABotanicusCarnivoreMobile::Think(double Now, const FBotanicusCarnivoreAISettings& Profile)
{
	const auto* Definition = OriginPot->GetMobileCarnivoreDefinition(OriginSlot);
	const auto State = OriginPot->GetCarnivoreState(OriginSlot);
	const FVector Soil = OriginPot->GetSoilSurfaceForSlot(OriginSlot);
	const bool bHungry = WantsToHunt(State.Behavior);
	bReturningHome |= State.GetRatio(Definition->Carnivorous) >= Profile.ReturnToPotSatietyThreshold;
	const bool bOutsideLeash = FVector::DistSquared2D(GetActorLocation(), Soil) > FMath::Square(Profile.MaxChaseDistance);

	if (Now >= NextProgressCheck)
	{
		NextProgressCheck = Now + .75;
		if (!bMoveRequested || FVector::DistSquared2D(ProgressLocation, GetActorLocation()) > FMath::Square(24.))
		{
			ProgressLocation = GetActorLocation();
			LastProgress = Now;
		}
		else if (Now - LastProgress >= Profile.NavigationStuckTimeout)
		{
			DeferredTarget = Target;
			ReconsiderTargetAt = Now + Profile.NavigationStuckTimeout;
			Target.Reset();
			StopNavigation();
			bHasApproach = false;
			LastProgress = Now;
		}
	}

	if (bReturningHome || bOutsideLeash)
	{
		Target.Reset();
		const auto HomeActivity = bReturningHome ? EActivity::Returning : EActivity::Searching;
		if (Action.Activity != HomeActivity)
		{
			StopNavigation();
			SetActivity(HomeActivity);
		}
		if (!bHasApproach && Now >= HomeRetryAt)
		{
			HomeRetryAt = Now + 1.5;
			const FVector Near = GetActorLocation();
			bHasApproach = FindExit(*this, Soil, ReturnApproach, &Near);
		}
		if (!bHasApproach)
			return;

		if (FVector::DistSquared2D(ReturnApproach, GetActorLocation()) < FMath::Square(42.))
		{
			StopNavigation();
			if (bReturningHome)
			{
				TransitionStart = GetActorLocation();
				TransitionEnd = Soil;
				GetCharacterMovement()->DisableMovement();
				SetActorEnableCollision(false);
				SetActivity(EActivity::EnteringPot);
			}
		}
		else if (!RequestMove(ReturnApproach, Profile.ReturnMovementSpeed, 26.f))
		{
			bHasApproach = false;
			HomeRetryAt = Now + 1.5;
		}
		return;
	}
	bHasApproach = false;

	if (!bHungry || !IsValidTarget(Target.Get(), Profile.MaxChaseDistance) || !IsReachable(Target->GetActorLocation()))
		Target.Reset();
	if (!Target.IsValid() && bHungry)
	{
		double BestDistance = FMath::Square(Profile.DetectionRadius);
		for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
		{
			auto* Candidate = Cast<ABotanicusCharacter>(It->Get() ? It->Get()->GetPawn() : nullptr);
			if (!IsValidTarget(Candidate, Profile.MaxChaseDistance) ||
				(DeferredTarget.Get() == Candidate && Now < ReconsiderTargetAt))
				continue;
			const double Distance = FVector::DistSquared2D(Candidate->GetActorLocation(), GetActorLocation());
			if (Distance < BestDistance && IsReachable(Candidate->GetActorLocation()))
			{
				Target = Candidate;
				BestDistance = Distance;
			}
		}
	}
	if (auto* Player = Target.Get())
	{
		if (Action.Activity != EActivity::Chasing)
			SetActivity(EActivity::Chasing);
		if (FVector::DistSquared2D(GetActorLocation(), Player->GetActorLocation()) < FMath::Square(Profile.AttackRange - 8.f))
		{
			StopNavigation();
			if (Now >= NextAttack)
			{
				bResolvedBite = false;
				NextAttack = Now + Profile.AttackCooldown;
				SetActivity(EActivity::Attacking);
			}
		}
		else
			RequestMove(Player->GetActorLocation(), Profile.ChaseMovementSpeed, 48.f);
		return;
	}

	if (Action.Activity != EActivity::Searching)
	{
		StopNavigation();
		SetActivity(EActivity::Searching);
	}
	// A calm or hungry plant holds close to its home. A starving plant
	// patrols only when no player can be reached.
	const auto* AI = Cast<AAIController>(GetController());
	if (bHungry && AI && AI->GetMoveStatus() == EPathFollowingStatus::Idle && Now - Action.StartedAt > 1.5)
	{
		auto* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
		FNavLocation Patrol;
		if (Nav && Nav->GetRandomReachablePointInRadius(Soil, FMath::Min(390.f, Profile.MaxChaseDistance), Patrol))
			RequestMove(Patrol.Location, Profile.SearchMovementSpeed, 32.f);
	}
}

void ABotanicusCarnivoreMobile::TickAction(double Now, const FBotanicusCarnivoreAISettings& Profile)
{
	const auto Activity = Action.Activity;
	const double Age = Now - Action.StartedAt;
	if (Activity == EActivity::Escaping || Activity == EActivity::EnteringPot)
	{
		const float Duration = Activity == EActivity::Escaping ? Profile.EscapeAnimationDuration : Profile.ReturnAnimationDuration;
		const double Alpha = FMath::SmoothStep(0., FMath::Max(.05, static_cast<double>(Duration)), Age);
		FVector Point = FMath::Lerp(TransitionStart, TransitionEnd, Alpha);
		Point.Z += FMath::Sin(Alpha * UE_PI) * 28.;
		SetActorLocation(Point);
		if (Alpha >= 1.)
		{
			if (Activity == EActivity::EnteringPot)
			{
				OriginPot->FinishCarnivoreReturn(*this, OriginSlot);
				return;
			}
			if (Now < NextThink)
				return;
			NextThink = Now + 1.;
			FVector ValidSpot;
			if (FindGroundSpot(*this, TransitionEnd, ValidSpot, 24.f))
			{
				SetActorLocation(ValidSpot);
				SetActorEnableCollision(true);
				GetCharacterMovement()->SetMovementMode(MOVE_Walking);
				SetActivity(EActivity::Searching);
				NextThink = Now + .2;
			}
			else if (FindExit(*this, OriginPot->GetSoilSurfaceForSlot(OriginSlot), ValidSpot))
			{
				TransitionStart = GetActorLocation();
				TransitionEnd = ValidSpot;
				SetActivity(EActivity::Escaping);
				NextThink = 0.;
			}
		}
		return;
	}
	if (Activity == EActivity::Feeding)
	{
		if (Now >= MealEndsAt)
		{
			SetActivity(EActivity::Searching);
			NextThink = 0.;
		}
		return;
	}
	if (Activity == EActivity::Attacking)
	{
		if (!bResolvedBite && Age >= Profile.AttackWindupDuration)
		{
			bResolvedBite = true;
			if (auto* Player = Target.Get(); IsValidTarget(Player, Profile.MaxChaseDistance) &&
				CanLandBite(*Player, Profile.AttackRange))
			{
				if (auto* PC = Cast<ABotanicusPlayerController>(Player->GetController()))
				{
					PC->ApplyCarnivoreBite(GetActorLocation(), Profile.AttackKnockbackDistance, Profile.AttackInterruptionDuration);
				}
			}
		}
		if (Age >= Profile.AttackWindupDuration + Profile.AttackDuration)
		{
			SetActivity(EActivity::Chasing);
			NextThink = 0.;
		}
		return;
	}
	if (Now >= NextThink)
	{
		NextThink = Now + FMath::Max(.2f, Profile.TargetRefreshInterval);
		Think(Now, Profile);
	}
}

void ABotanicusCarnivoreMobile::UpdateLookAndMovement(float Dt)
{
	if (auto* Player = Target.Get(); Player && GetVelocity().SizeSquared2D() < FMath::Square(10.))
	{
		const FRotator Heading(0., (Player->GetActorLocation() - GetActorLocation()).Rotation().Yaw, 0.);
		SetActorRotation(FMath::RInterpTo(GetActorRotation(), Heading, Dt, 12.f));
	}
}

void ABotanicusCarnivoreMobile::UpdatePresentation()
{
	if (!OriginPot || GetNetMode() == NM_DedicatedServer)
		return;
	if (!OriginPot->IsCarnivoreReserved(OriginSlot))
	{
		if (IsValid(Visual))
			Visual->Destroy();
		Visual = nullptr;
		return;
	}
	const auto* Definition = OriginPot->GetMobileCarnivoreDefinition(OriginSlot);
	if (!Definition)
		return;
	if (!IsValid(Visual))
	{
		if (UClass* Class = Definition->CarnivoreVisual.LoadSynchronous())
		{
			FActorSpawnParameters Spawn;
			Spawn.Owner = this;
			Spawn.ObjectFlags |= RF_Transient;
			Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			Visual = GetWorld()->SpawnActor<ABotanicusCarnivoreBlockout>(Class, GetActorTransform(), Spawn);
			if (Visual)
			{
				Visual->AttachToComponent(GetRootComponent(), FAttachmentTransformRules::SnapToTargetNotIncludingScale);
				Visual->SetActorRelativeLocation(FVector(0., 0., -CapsuleHeight + 11.f));
			}
		}
	}
	if (Visual)
	{
		const float Growth = OriginPot->GetMobileCarnivoreGrowth(OriginSlot);
		const auto& Profile = Definition->CarnivoreAI;
		const auto Behavior = OriginPot->GetCarnivoreState(OriginSlot).Behavior;
		Visual->SetPlantPresentation(Behavior, FMath::Lerp(Definition->MinimumGrowthVisualHeight, Definition->MatureGrowthVisualHeight, Growth));
		Visual->SetMobilePose(Action.Activity, GetVelocity().Size2D(), ServerSeconds(*this) - Action.StartedAt, Profile);
	}
}

void ABotanicusCarnivoreMobile::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!OriginPot)
		return;
	if (HasAuthority())
	{
		const auto* Definition = OriginPot->GetMobileCarnivoreDefinition(OriginSlot);
		if (!Definition)
			return;
		TickAction(ServerSeconds(*this), Definition->CarnivoreAI);
		if (!IsActorBeingDestroyed())
			UpdateLookAndMovement(DeltaSeconds);
	}
	if (!IsActorBeingDestroyed())
		UpdatePresentation();
}
