#include "Growing/BotanicusCarnivoreMobile.h"

#include "AIController.h"
#include "BotanicusCharacter.h"
#include "BotanicusPlayerController.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Delivery/BotanicusLargeEquipmentActor.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameStateBase.h"
#include "Growing/BotanicusCarnivoreBlockout.h"
#include "Growing/BotanicusPlantPotActor.h"
#include "Navigation/PathFollowingComponent.h"
#include "NavigationPath.h"
#include "NavigationSystem.h"
#include "Net/UnrealNetwork.h"
#include "Sales/BotanicusCommercialCarnivore.h"
#include "Sales/BotanicusSalePotActor.h"

namespace
{
	using EActivity = EBotanicusCarnivoreActivity;
	using EBehavior = EBotanicusCarnivoreBehavior;
	constexpr float CapsuleRadius = 23.f;
	constexpr float CapsuleHeight = 32.f;
	enum ETransitionPoint { SoilPoint, EntryPoint, EdgePoint, GroundPoint };

	const AActor& ContainerFor(const ABotanicusPlantPotActor& Pot)
	{
		if (Pot.IsA<ABotanicusCommercialCarnivore>() && IsValid(Pot.GetOwner()))
			return *Pot.GetOwner();
		return Pot;
	}

	UPrimitiveComponent* PotShell(const ABotanicusPlantPotActor& Pot)
	{
		if (!Pot.IsA<ABotanicusCommercialCarnivore>())
			return Pot.Mesh;
		if (const auto* SalePot = Cast<ABotanicusSalePotActor>(&ContainerFor(Pot)))
			return SalePot->Mesh;
		// A display's PotVisual only blocks Visibility. Its furniture remains solid.
		return nullptr;
	}

	bool IsLandingSurface(const FHitResult& Floor, const AActor& Container)
	{
		const AActor* Surface = Floor.GetActor();
		if (Cast<ABotanicusPlaceableItemActor>(Surface) || Cast<ABotanicusLargeEquipmentActor>(Surface))
			return false;
		for (const AActor* Support = Container.GetAttachParentActor(); Support;
			Support = Support->GetAttachParentActor())
		{
			if (Surface == Support)
				return false;
		}
		return true;
	}

	struct FTransitionCollision
	{
		FTransitionCollision(const AActor& Context, const UCapsuleComponent& Capsule)
			: World(*Context.GetWorld()), Channel(Capsule.GetCollisionObjectType()),
			  Shape(Capsule.GetCollisionShape()), Query(SCENE_QUERY_STAT(CarnivoreTransition), false)
		{
			Capsule.InitSweepCollisionParams(Query, Responses);
			if (Context.IsA<ABotanicusCarnivoreMobile>())
				Query.AddIgnoredActor(&Context);
		}

		bool IsFree(FVector Location) const
		{
			return !World.OverlapBlockingTestByChannel(Location, FQuat::Identity, Channel, Shape, Query, Responses);
		}

		bool CanTraverse(FVector From, FVector To) const
		{
			return IsFree(From) && !World.SweepTestByChannel(From, To, FQuat::Identity, Channel, Shape, Query, Responses)
				&& IsFree(To);
		}

		bool Trace(FVector From, FVector To, FHitResult& Hit) const
		{
			return World.LineTraceSingleByChannel(Hit, From, To, Channel, Query, Responses);
		}

		bool FindLanding(const FHitResult& Floor, FVector& Spot) const
		{
			const auto* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(&World);
			FNavLocation OnNav;
			if (Floor.ImpactNormal.Z < .71 || !Nav ||
				!Nav->ProjectPointToNavigation(Floor.ImpactPoint, OnNav, FVector(14., 14., 24.)))
				return false;

			const FVector Lift(0., 0., Shape.GetCapsuleHalfHeight() + 3.);
			Spot = Floor.ImpactPoint + Lift;
			// A nearby polygon may be on the other side of a wall. Check the
			// capsule all the way to it, at the actual floor height.
			FVector ProjectedCenter(OnNav.Location.X, OnNav.Location.Y, Spot.Z);
			if (!CanTraverse(Spot, ProjectedCenter))
				return false;

			FHitResult ProjectedFloor;
			if (!Trace(ProjectedCenter - Lift + FVector(0., 0., 8.),
				ProjectedCenter - Lift - FVector(0., 0., 8.), ProjectedFloor) ||
				ProjectedFloor.ImpactNormal.Z < .71)
				return false;

			Spot = ProjectedFloor.ImpactPoint + Lift;
			return CanTraverse(ProjectedCenter, Spot);
		}

		const UWorld& World;
		ECollisionChannel Channel;
		FCollisionShape Shape;
		FCollisionQueryParams Query;
		FCollisionResponseParams Responses;
	};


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
	DOREPLIFETIME(ABotanicusCarnivoreMobile, ActiveEntryCapsuleRadius);
}

double ABotanicusCarnivoreMobile::ServerSeconds(const AActor& Actor)
{
	const auto* GS = Actor.GetWorld()->GetGameState();
	return GS ? GS->GetServerWorldTimeSeconds() : Actor.GetWorld()->GetTimeSeconds();
}

bool ABotanicusCarnivoreMobile::FindGroundSpot(const AActor& Context, const UCapsuleComponent& Capsule,
	FVector Near, FVector& Spot)
{
	const FTransitionCollision Collision(Context, Capsule);
	const FVector Feet = Near - FVector(0., 0., Collision.Shape.GetCapsuleHalfHeight());
	const FVector Margin(0., 0., 22.);
	const auto* Pot = Cast<ABotanicusPlantPotActor>(&Context);
	if (const auto* Mobile = Cast<ABotanicusCarnivoreMobile>(&Context))
		Pot = Mobile->GetOriginPot();
	FHitResult Floor;
	return Collision.IsFree(Near) && Collision.Trace(Feet + Margin, Feet - Margin, Floor) &&
		(!Pot || IsLandingSurface(Floor, ContainerFor(*Pot))) &&
		Collision.FindLanding(Floor, Spot) && Collision.CanTraverse(Near, Spot);
}

bool ABotanicusCarnivoreMobile::FindExit(const ABotanicusPlantPotActor& Pot, int32 Slot,
	const UCapsuleComponent& Capsule, const FBotanicusCarnivoreAISettings& Profile,
	FBotanicusCarnivoreRoute& Route, const ABotanicusCarnivoreMobile* ReturningPlant)
{
	const AActor& Container = ContainerFor(Pot);
	const FTransitionCollision Collision(ReturningPlant ? static_cast<const AActor&>(*ReturningPlant) : Pot, Capsule);
	FTransitionCollision AcrossPot = Collision;
	if (const auto* Shell = PotShell(Pot))
		AcrossPot.Query.AddIgnoredComponent(Shell);

	const double Clearance = FMath::Max(1.f, Profile.EscapeClearance);
	const double HalfHeight = Collision.Shape.GetCapsuleHalfHeight();
	const double Radius = Collision.Shape.GetCapsuleRadius();
	const double MaxDrop = FMath::Max(30.f, Profile.MaximumEscapeDropHeight);
	const FVector Soil = Pot.GetSoilSurfaceForSlot(Slot);
	const FVector AboveSoil = Soil + FVector(0., 0., HalfHeight + Clearance);
	// A planted Dionée can fit against a wall where its walking capsule cannot.
	// Use a compact capsule only for the short segment out of the pot.
	FTransitionCollision EntryCollision = AcrossPot;
	FTransitionCollision ExpansionCollision = AcrossPot;
	ExpansionCollision.Shape = FCollisionShape::MakeCapsule(FMath::Min(Radius + 1., HalfHeight), HalfHeight);
	float EntryRadius = 0.f;
	if (!AcrossPot.IsFree(AboveSoil))
	{
		for (const float RadiusScale : {.5f, .25f})
		{
			EntryCollision.Shape = FCollisionShape::MakeCapsule(Radius * RadiusScale, HalfHeight);
			if (EntryCollision.IsFree(AboveSoil))
			{
				EntryRadius = Capsule.GetUnscaledCapsuleRadius() * RadiusScale;
				break;
			}
		}
		if (EntryRadius <= 0.f)
			return false;
	}

	// An attached container supplies the shelf orientation. A pot placed on
	// top of furniture without attaching can recover it from the support hit.
	FHitResult SupportHit;
	AcrossPot.Trace(AboveSoil, Soil - FVector(0., 0., MaxDrop), SupportHit);
	const AActor* Support = Container.GetAttachParentActor();
	if (!IsValid(Support))
		Support = SupportHit.GetActor();

	TArray<FVector, TInlineAllocator<16>> Directions;
	const auto AddDirections = [&Directions](const AActor& Source)
	{
		const FRotator Heading(0., Source.GetActorRotation().Yaw, 0.);
		for (int32 Index = 0; Index < 8; ++Index)
		{
			const FVector Direction = (Heading + FRotator(0., Index * 45., 0.)).Vector();
			if (!Directions.ContainsByPredicate([&Direction](const FVector& Existing)
				{ return FVector::DotProduct(Direction, Existing) > .995; }))
				Directions.Add(Direction);
		}
	};
	AddDirections(Container);
	if (IsValid(Support) && Support != &Container)
		AddDirections(*Support);

	// Prefer the free side of the nearest vertical surface at pot height.
	FVector AwayFromWall = FVector::ZeroVector;
	double WallDistance = FMath::Max(75., Radius * 2. + Clearance);
	for (const FVector& Direction : Directions)
	{
		FHitResult Wall;
		if (AcrossPot.Trace(AboveSoil, AboveSoil + Direction * WallDistance, Wall) &&
			FMath::Abs(Wall.ImpactNormal.Z) < .35 && Wall.Distance < WallDistance)
		{
			AwayFromWall = Wall.ImpactNormal.GetSafeNormal2D();
			WallDistance = Wall.Distance;
		}
	}
	if (!AwayFromWall.IsNearlyZero())
		Directions.AddUnique(AwayFromWall);
	Directions.StableSort([&AwayFromWall](const FVector& A, const FVector& B)
	{
		return FVector::DotProduct(A, AwayFromWall) > FVector::DotProduct(B, AwayFromWall);
	});

	const double MinDistance = FMath::Max(64., 2. * Radius + Clearance);
	const double MaxDistance = FMath::Max(MinDistance, static_cast<double>(Profile.EscapeSearchRadius));
	const double Step = FMath::Max(24., Radius);
	double BestDistance = TNumericLimits<double>::Max();
	for (const FVector& Direction : Directions)
	{
		FVector ClearOfPot = AboveSoil;
		if (EntryRadius > 0.f)
		{
			bool bFoundClearance = false;
			const double EntryStep = FMath::Clamp(Clearance, 2., 6.);
			for (double Distance = EntryStep; Distance <= MinDistance; Distance += EntryStep)
			{
				const FVector Candidate = AboveSoil + Direction * Distance;
				if (!EntryCollision.CanTraverse(AboveSoil, Candidate))
					break;
				if (ExpansionCollision.IsFree(Candidate))
				{
					ClearOfPot = Candidate;
					bFoundClearance = true;
					break;
				}
			}
			if (!bFoundClearance)
				continue;
		}

		for (double Distance = MinDistance;; Distance = FMath::Min(Distance + Step, MaxDistance))
		{
			const FVector Edge = AboveSoil + Direction * Distance;
			if (!AcrossPot.CanTraverse(ClearOfPot, Edge))
				break;

			const FVector UnderEdge = Edge - FVector(0., 0., HalfHeight);
			FVector Ground;
			FHitResult Floor;
			if (Collision.Trace(UnderEdge, UnderEdge - FVector(0., 0., MaxDrop), Floor) &&
				IsLandingSurface(Floor, Container) &&
				Collision.FindLanding(Floor, Ground) && Collision.CanTraverse(Edge, Ground))
			{
				if (!ReturningPlant)
				{
					Route = {AboveSoil, ClearOfPot, Edge, Ground, EntryRadius};
					return true;
				}

				const double DistanceToPlant = FVector::DistSquared(Ground, ReturningPlant->GetActorLocation());
				if (DistanceToPlant < BestDistance && ReturningPlant->IsReachable(Ground))
				{
					BestDistance = DistanceToPlant;
					Route = {AboveSoil, ClearOfPot, Edge, Ground, EntryRadius};
				}
			}
			if (Distance == MaxDistance)
				break;
		}
	}
	return BestDistance != TNumericLimits<double>::Max();
}

void ABotanicusCarnivoreMobile::Initialize(ABotanicusPlantPotActor& Pot, int32 Slot,
	const FBotanicusCarnivoreRoute& Route, bool bRestored)
{
	check(HasAuthority());
	OriginPot = &Pot;
	OriginSlot = Slot;
	HomeRoute = Route;
	if (bRestored)
	{
		const auto SavedActivity = Pot.GetCarnivoreState(Slot).SavedActivity;
		bReturningHome = SavedActivity == EActivity::Returning || SavedActivity == EActivity::EnteringPot;
		SetActivity(bReturningHome ? EActivity::Returning : EActivity::Searching);
	}
	else
	{
		BeginTransition(EActivity::Escaping);
	}
	ProgressLocation = Route.Ground;
	LastProgress = ServerSeconds(*this);
	ForceNetUpdate();
}

FVector ABotanicusCarnivoreMobile::GetResumeLocation() const
{
	if (Action.Activity == EActivity::Escaping || Action.Activity == EActivity::EnteringPot)
		return HomeRoute.Ground;
	return GetActorLocation();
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
	Prompt.TargetName = NSLOCTEXT("CarnivoreMobile", "Name", "DionÃ©e Ã©chappÃ©e");
	if (OriginPot)
	{
		Prompt.bCanInteract = CanInteract_Implementation(Interactor);
		if (Action.Activity == EActivity::Feeding)
			Prompt.ActionText = NSLOCTEXT("CarnivoreMobile", "Chewing", "La plante mÃ¢che");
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
			HomeRetryAt = Now + FMath::Max(.5f, Profile.EscapeRetryInterval);
			bHasApproach = FindExit(*OriginPot, OriginSlot, *GetCapsuleComponent(), Profile, HomeRoute, this);
		}
		if (!bHasApproach)
			return;

		const FVector Location = GetActorLocation();
		const double Acceptance = FMath::Max(12., GetCapsuleComponent()->GetScaledCapsuleRadius() * .8);
		if (FVector::Dist2D(HomeRoute.Ground, Location) <= Acceptance &&
			FMath::Abs(HomeRoute.Ground.Z - Location.Z) <= GetCharacterMovement()->MaxStepHeight)
		{
			StopNavigation();
			if (bReturningHome)
			{
				const FTransitionCollision Collision(*this, *GetCapsuleComponent());
				if (Collision.CanTraverse(Location, HomeRoute.Ground) &&
					Collision.CanTraverse(HomeRoute.Ground, HomeRoute.Edge))
				{
					BeginTransition(EActivity::EnteringPot);
				}
				else
				{
					bHasApproach = false;
					HomeRetryAt = Now + FMath::Max(.5f, Profile.EscapeRetryInterval);
				}
			}
		}
		else if (!RequestMove(HomeRoute.Ground, Profile.ReturnMovementSpeed, Acceptance))
		{
			bHasApproach = false;
			HomeRetryAt = Now + FMath::Max(.5f, Profile.EscapeRetryInterval);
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
		if (Nav && Nav->GetRandomReachablePointInRadius(HomeRoute.Ground, FMath::Min(390.f, Profile.MaxChaseDistance), Patrol))
			RequestMove(Patrol.Location, Profile.SearchMovementSpeed, 32.f);
	}
}

void ABotanicusCarnivoreMobile::BeginTransition(EActivity Activity)
{
	StopNavigation();
	GetCharacterMovement()->DisableMovement();
	const bool bEscape = Activity == EActivity::Escaping;
	const bool bCompactEntry = bEscape && HomeRoute.EntryCapsuleRadius > 0.f;
	TransitionPoint = bEscape ? EdgePoint : GroundPoint;
	if (bCompactEntry)
		TransitionPoint = EntryPoint;
	SetEntryCapsuleRadius(bCompactEntry ? HomeRoute.EntryCapsuleRadius : 0.f);
	TransitionRetryAt = 0.;
	bRetreatingTransition = false;
	SetActivity(Activity);
}

void ABotanicusCarnivoreMobile::SetEntryCapsuleRadius(float Radius)
{
	if (ActiveEntryCapsuleRadius == Radius)
		return;
	ActiveEntryCapsuleRadius = Radius;
	OnRep_EntryCapsuleRadius();
	ForceNetUpdate();
}

void ABotanicusCarnivoreMobile::OnRep_EntryCapsuleRadius()
{
	auto* Capsule = GetCapsuleComponent();
	if (StandingCapsuleRadius <= 0.f)
		StandingCapsuleRadius = Capsule->GetUnscaledCapsuleRadius();
	Capsule->SetCapsuleRadius(ActiveEntryCapsuleRadius > 0.f ? ActiveEntryCapsuleRadius : StandingCapsuleRadius);
}

void ABotanicusCarnivoreMobile::TickTransition(double Now, float DeltaSeconds, const FBotanicusCarnivoreAISettings& Profile)
{
	if (Now < TransitionRetryAt)
		return;

	const bool bEscape = Action.Activity == EActivity::Escaping;
	const int32 Direction = bEscape != bRetreatingTransition ? 1 : -1;
	const auto AdjacentPoint = [this](int32 Step)
	{
		const int32 Point = TransitionPoint + Step;
		return Point == EntryPoint && HomeRoute.EntryCapsuleRadius <= 0.f ? Point + Step : Point;
	};
	const FVector Waypoints[] = {HomeRoute.AboveSoil, HomeRoute.ClearOfPot, HomeRoute.Edge, HomeRoute.Ground};
	const FVector Goal = Waypoints[TransitionPoint];
	const FVector Location = GetActorLocation();
	const bool bCrossingPot = TransitionPoint < EdgePoint ||
		(TransitionPoint == EdgePoint && Location.Z >= HomeRoute.Edge.Z - .5);
	const bool bEntrySegment = TransitionPoint == SoilPoint || (TransitionPoint == EntryPoint && Direction > 0);
	SetEntryCapsuleRadius(bEntrySegment ? HomeRoute.EntryCapsuleRadius : 0.f);
	auto* Capsule = GetCapsuleComponent();
	auto* Shell = bCrossingPot ? PotShell(*OriginPot) : nullptr;
	if (IgnoredPotShell.Get() != Shell)
	{
		if (auto* Previous = IgnoredPotShell.Get())
			Capsule->IgnoreComponentWhenMoving(Previous, false);
		if (Shell)
			Capsule->IgnoreComponentWhenMoving(Shell, true);
		IgnoredPotShell = Shell;
	}

	const double HorizontalDistance = FVector::Dist2D(HomeRoute.AboveSoil, HomeRoute.Edge);
	const double HorizontalDuration = FMath::Max(.05f,
		bEscape ? Profile.EscapeAnimationDuration : Profile.ReturnAnimationDuration);
	const double Speed = bCrossingPot ? HorizontalDistance / HorizontalDuration :
		FMath::Max(20.f, Direction > 0 ? Profile.EscapeDropSpeed : Profile.ReturnClimbSpeed);
	const FVector Next = FMath::VInterpConstantTo(Location, Goal, DeltaSeconds, Speed);
	FHitResult Hit;
	SetActorLocation(Next, true, &Hit);

	const bool bAtGoal = GetActorLocation().Equals(Goal, .5);
	bool bCanExpand = true;
	if (bAtGoal && TransitionPoint == EntryPoint && ActiveEntryCapsuleRadius > 0.f)
	{
		FTransitionCollision Standing(*this, *Capsule);
		Standing.Shape = FCollisionShape::MakeCapsule(StandingCapsuleRadius * Capsule->GetShapeScale(),
			Capsule->GetScaledCapsuleHalfHeight());
		if (Shell)
			Standing.Query.AddIgnoredComponent(Shell);
		bCanExpand = Standing.IsFree(GetActorLocation());
	}

	FVector Landing;
	if (Hit.bBlockingHit || !bCanExpand ||
		(bAtGoal && TransitionPoint == GroundPoint && (!FindGroundSpot(*this, *Capsule, Goal, Landing) ||
			!Landing.Equals(Goal, 6.))))
	{
		TransitionRetryAt = Now + FMath::Max(.5f, Profile.EscapeRetryInterval);
		if (!bRetreatingTransition && !bEscape && TransitionPoint == GroundPoint)
		{
			GetCharacterMovement()->SetMovementMode(MOVE_Walking);
			bHasApproach = false;
			HomeRetryAt = TransitionRetryAt;
			SetActivity(EActivity::Returning);
		}
		else if (!bRetreatingTransition)
		{
			bRetreatingTransition = true;
			TransitionPoint = AdjacentPoint(-Direction);
		}
		return;
	}
	if (!bAtGoal)
		return;

	const int32 NextPoint = AdjacentPoint(Direction);
	if (NextPoint >= SoilPoint && NextPoint <= GroundPoint)
	{
		TransitionPoint = NextPoint;
		return;
	}

	if (TransitionPoint == SoilPoint)
	{
		OriginPot->FinishCarnivoreReturn(*this, OriginSlot, !bEscape);
		return;
	}

	GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	ProgressLocation = GetActorLocation();
	LastProgress = Now;
	bHasApproach = false;
	HomeRetryAt = bRetreatingTransition ? Now + FMath::Max(.5f, Profile.EscapeRetryInterval) : Now;
	NextThink = Now + .2;
	SetActivity(bReturningHome ? EActivity::Returning : EActivity::Searching);
}

void ABotanicusCarnivoreMobile::TickAction(double Now, float DeltaSeconds, const FBotanicusCarnivoreAISettings& Profile)
{
	const auto Activity = Action.Activity;
	const double Age = Now - Action.StartedAt;
	if (Activity == EActivity::Escaping || Activity == EActivity::EnteringPot)
	{
		TickTransition(Now, DeltaSeconds, Profile);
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
				Visual->SetActorRelativeLocation(FVector(0., 0., -GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 11.f));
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
		TickAction(ServerSeconds(*this), DeltaSeconds, Definition->CarnivoreAI);
		if (!IsActorBeingDestroyed())
			UpdateLookAndMovement(DeltaSeconds);
	}
	if (!IsActorBeingDestroyed())
		UpdatePresentation();
}
