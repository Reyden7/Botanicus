#include "Hunting/BotanicusPigeon.h"
#include "Hunting/BotanicusPigeonHitFeedback.h"

#include "BotanicusGameMode.h"
#include "BotanicusGameState.h"
#include "Components/AudioComponent.h"
#include "Components/SphereComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Growing/BotanicusCarnivorePrototype.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "NavigationData.h"
#include "NavigationSystem.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"

namespace
{
constexpr TCHAR FeathersPath[] = TEXT("/Game/Botanicus/Carnivores/Hunting/NS_Hunting_PigeonFeathers.NS_Hunting_PigeonFeathers");
constexpr TCHAR SmokePath[] = TEXT("/Game/Botanicus/Carnivores/Hunting/NS_Hunting_RoastedPigeonTransform.NS_Hunting_RoastedPigeonTransform");

const ABotanicusPigeon* GetCourierSoundProfile()
{
	const auto* PigeonClass = LoadClass<ABotanicusPigeon>(nullptr,
		TEXT("/Game/Botanicus/Carnivores/Hunting/BP_Pigeon_Blockout.BP_Pigeon_Blockout_C"));
	return PigeonClass ? PigeonClass->GetDefaultObject<ABotanicusPigeon>() : GetDefault<ABotanicusPigeon>();
}

void PlayBurst(UWorld& World, UNiagaraSystem* Override, const TCHAR* Default, const FVector& Position, bool bFeathers = false)
{
	if (World.GetNetMode() == NM_DedicatedServer)
		return;
	auto* System = Override ? Override : LoadObject<UNiagaraSystem>(nullptr, Default, nullptr, LOAD_NoWarn);
	if (!System)
		return;
	auto* Effect = UNiagaraFunctionLibrary::SpawnSystemAtLocation(&World, System, Position,
		FRotator::ZeroRotator, FVector::OneVector, true, !bFeathers);
	if (bFeathers && Effect)
	{
		Effect->SetVariableInt(TEXT("User.BurstCount"), 104);
		Effect->SetVariableFloat(TEXT("User.Size"), 22.f);
		Effect->SetVariableVec3(TEXT("User.VelocityMin"), FVector(-185., -185., -48.));
		Effect->SetVariableVec3(TEXT("User.VelocityMax"), FVector(185., 185., 170.));
		Effect->Activate(true);
	}
}
}

bool ABotanicusPigeon::IsHuntingTarget() const
{
	return State == EBotanicusPigeonState::Flying || State == EBotanicusPigeonState::Gliding ||
		State == EBotanicusPigeonState::Landing || State == EBotanicusPigeonState::Grounded ||
		State == EBotanicusPigeonState::TakingOff || State == EBotanicusPigeonState::Stunned;
}

bool ABotanicusPigeon::TryStartHuntingFall(const FVector& StoneVelocity)
{
	if (!HasAuthority() || !IsHuntingTarget() || !FlightManager.IsValid())
		return false;

	FallVelocity = GetActorForwardVector() * 110. + (StoneVelocity * .06).GetClampedToMaxSize(125.);
	FallVelocity.Z = FMath::Min(-35., FallVelocity.Z);
	FallLimitZ = FlightManager->GetActorLocation().Z - 900.;
	MeatUnits = FMath::Clamp(FlightManager->GetDropSettings().MeatUnitsPerPigeon, 1, 20);
	FallAudioStartedAt = GetWorld()->GetTimeSeconds();
	SetState(EBotanicusPigeonState::Falling);
	FlightManager->NotifyPigeonKilled(*this);
	MulticastHuntingEffect(EBotanicusPigeonState::Falling, GetActorLocation(), SelectHitCry(*GetWorld()));
	return true;
}

void ABotanicusPigeon::TickHuntingFall(float DeltaSeconds)
{
	FallElapsed += DeltaSeconds;
	if (FallElapsed > 8.f || GetActorLocation().Z < FallLimitZ)
	{
		Destroy();
		return;
	}

	const FVector Gravity(0., 0., GetWorld()->GetGravityZ() * FallGravityScale);
	const FVector Move = (FallVelocity + .5 * DeltaSeconds * Gravity) * DeltaSeconds;
	FallVelocity += Gravity * DeltaSeconds;
	const FRotator Rotation = GetActorRotation() + FallRotationPerSecond * DeltaSeconds;
	FHitResult Hit;
	SetActorLocationAndRotation(GetActorLocation() + Move, Rotation, true, &Hit);
	if (!Hit.bBlockingHit)
		return;

	if (!Hit.bStartPenetrating && Hit.ImpactNormal.Z >= .58 && FallVelocity.Z < 0.)
	{
		GroundPoint = Hit.ImpactPoint;
		SetState(EBotanicusPigeonState::Landed);
		SetActorLocationAndRotation(GroundPoint + FVector::UpVector * LandedBodyHeight,
			FRotator(LandedPose.Pitch, Rotation.Yaw + LandedPose.Yaw, LandedPose.Roll));
		MulticastHuntingEffect(EBotanicusPigeonState::Landed, GroundPoint, SelectHitCry(*GetWorld()));
		QueueHuntingTransition(LandedDelay);
		return;
	}

	if (!Hit.bStartPenetrating)
	{
		FallVelocity = FVector::VectorPlaneProject(FallVelocity, Hit.Normal) * .75;
		SetActorLocation(GetActorLocation() + Hit.Normal * .5);
	}
}

void ABotanicusPigeon::QueueHuntingTransition(float Delay)
{
	TransitionAt = GetWorld()->GetTimeSeconds() + FMath::Max(.01f, Delay);
	GetWorldTimerManager().SetTimer(TransitionTimer, this, &ABotanicusPigeon::AdvanceHuntingTransition,
		FMath::Max(.01f, Delay), false);
}

bool ABotanicusPigeon::ResolvePickupGround(FVector& OutGround) const
{
	UWorld& World = *GetWorld();
	const ABotanicusPigeonManager* Manager = FlightManager.Get();
	if (!Manager)
	{
		// A restored bird has no flight-manager reference.
		double Closest = TNumericLimits<double>::Max();
		for (TActorIterator<ABotanicusPigeonManager> It(&World); It; ++It)
		{
			const double Distance = FVector::DistSquared2D(It->GetActorLocation(), GroundPoint);
			if (Distance < Closest)
			{
				Closest = Distance;
				Manager = *It;
			}
		}
	}

	const FVector Reference = Manager ? Manager->GetActorLocation() : GroundPoint;
	const bool bOnShopRoof = Manager && Manager->IsInShopFootprint(GroundPoint, 40.) &&
		GroundPoint.Z > Reference.Z + 190.;
	const auto* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(&World);
	const auto* NavData = Nav ? Nav->GetDefaultNavDataInstance() : nullptr;
	FNavLocation Access;
	const bool bHasAccess = Manager && NavData &&
		Nav->ProjectPointToNavigation(Reference, Access, FVector(220., 220., 160.), NavData);

	const FCollisionQueryParams Query(SCENE_QUERY_STAT(BotanicusRoastedPigeonGround), false, this);
	const FCollisionObjectQueryParams Objects(ECC_TO_BITFIELD(ECC_WorldStatic) | ECC_TO_BITFIELD(ECC_WorldDynamic));
	const auto TryFloor = [&](FVector Column, double Top, double Bottom)
	{
		FHitResult Hit;
		if (!World.LineTraceSingleByObjectType(Hit, FVector(Column.X, Column.Y, Top),
			FVector(Column.X, Column.Y, Bottom), Objects, Query) || Hit.ImpactNormal.Z < .58)
			return false;

		const FVector Point = Hit.ImpactPoint;
		if (World.OverlapBlockingTestByChannel(Point + FVector(0., 0., 94.), FQuat::Identity, ECC_Pawn,
			FCollisionShape::MakeCapsule(31.f, 86.f), Query))
			return false;

		if (bHasAccess)
		{
			FNavLocation Footing;
			if (!Nav->ProjectPointToNavigation(Point, Footing, FVector(40., 40., 62.), NavData))
				return false;
			FPathFindingQuery Path(this, *NavData, Access.Location, Footing.Location);
			Path.SetAllowPartialPaths(false);
			if (!Nav->TestPathSync(Path))
				return false;
		}

		OutGround = Point;
		return true;
	};

	if (!bOnShopRoof && TryFloor(GroundPoint, GroundPoint.Z + 10., GroundPoint.Z - 24.))
		return true;

	// Search from the landing outward on the lower, walkable level.
	const double SearchTop = Reference.Z + 170.;
	const double SearchBottom = Reference.Z - 550.;
	for (double Radius = 150.; Radius <= 3300.; Radius += 150.)
	{
		for (int32 Sample = 0; Sample < 16; ++Sample)
		{
			const double Angle = Sample * (2. * UE_PI / 16.);
			const FVector Candidate = GroundPoint + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.) * Radius;
			if (bOnShopRoof && Manager->IsInShopFootprint(Candidate, 42.))
				continue;
			if (TryFloor(Candidate, SearchTop, SearchBottom))
				return true;
		}
	}

	return bHasAccess && TryFloor(Access.Location, Access.Location.Z + 18., Access.Location.Z - 70.);
}

void ABotanicusPigeon::AdvanceHuntingTransition()
{
	if (State == EBotanicusPigeonState::Landed)
	{
		FVector PickupGround;
		if (!ResolvePickupGround(PickupGround))
		{
			Destroy();
			return;
		}
		if (!PickupGround.Equals(GroundPoint, 2.))
			SetActorLocation(PickupGround + FVector::UpVector * LandedBodyHeight);
		GroundPoint = PickupGround;
		MulticastHuntingEffect(EBotanicusPigeonState::Transforming, GetActorLocation(), INDEX_NONE);
		SetState(EBotanicusPigeonState::Transforming);
		QueueHuntingTransition(SmokeSwapDelay);
		return;
	}
	if (State != EBotanicusPigeonState::Transforming)
		return;

	FVector PickupGround;
	if (!ResolvePickupGround(PickupGround))
	{
		Destroy();
		return;
	}


	TSubclassOf<ABotanicusMeatBlockout> Class = RoastedPigeonClass;
	if (!Class)
		Class = LoadClass<ABotanicusMeatBlockout>(nullptr,
			TEXT("/Game/Botanicus/Carnivores/BP_Item_Meat_Blockout.BP_Item_Meat_Blockout_C"));
	if (!Class)
		Class = ABotanicusMeatBlockout::StaticClass();

	FActorSpawnParameters Spawn;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	SetActorHiddenInGame(true);
	const FRotator Facing(0., GetActorRotation().Yaw, 0.);
	if (auto* Meat = GetWorld()->SpawnActor<ABotanicusMeatBlockout>(Class, PickupGround, Facing, Spawn))
	{
		Meat->InitializePlacedItem(BotanicusCarnivorePrototype::MeatKey(), MeatUnits);
		Meat->SetActorLocation(PickupGround + FVector::UpVector * (Meat->GetPlacementPivotToBottomOffset() + .2f));
	}
	Destroy();
	if (auto* GameMode = GetWorld()->GetAuthGameMode<ABotanicusGameMode>())
		GameMode->ScheduleInventoryAutosave();
}

bool ABotanicusPigeon::CaptureHuntingState(FBotanicusSavedHuntedPigeon& Saved) const
{
	if (State != EBotanicusPigeonState::Falling && State != EBotanicusPigeonState::Landed &&
		State != EBotanicusPigeonState::Transforming)
		return false;
	Saved.ActorClass = FSoftClassPath(GetClass());
	Saved.Transform = GetActorTransform();
	Saved.State = State;
	Saved.FallVelocity = FallVelocity;
	Saved.GroundPoint = GroundPoint;
	Saved.FallLimitZ = FallLimitZ;
	Saved.FallElapsed = FallElapsed;
	Saved.MeatUnits = MeatUnits;
	Saved.SecondsRemaining = FMath::Max(0., TransitionAt - GetWorld()->GetTimeSeconds());
	return true;
}

void ABotanicusPigeon::RestoreHuntingState(const FBotanicusSavedHuntedPigeon& Saved)
{
	check(HasAuthority());
	FallVelocity = Saved.FallVelocity;
	FallLimitZ = Saved.FallLimitZ;
	FallElapsed = Saved.FallElapsed;
	GroundPoint = Saved.GroundPoint;
	MeatUnits = FMath::Clamp(Saved.MeatUnits, 1, 20);
	if (Saved.State == EBotanicusPigeonState::Falling)
		FallAudioStartedAt = GetWorld()->GetTimeSeconds() - Saved.FallElapsed;
	SetState(Saved.State);
	if (State != EBotanicusPigeonState::Falling)
		QueueHuntingTransition(Saved.SecondsRemaining);
}

int32 ABotanicusPigeon::SelectHitCry(UWorld& World) const
{
	check(World.GetNetMode() != NM_Client);

	TArray<int32, TInlineAllocator<8>> Choices;
	for (int32 Index = 0; Index < ImpactCries.Num(); ++Index)
	{
		if (ImpactCries[Index])
			Choices.Add(Index);
	}
	if (Choices.IsEmpty())
		return INDEX_NONE;

	auto* Shop = World.GetGameState<ABotanicusGameState>();
	if (bRandomizeImpactCry && bAvoidRepeatedImpactCry && Shop && Choices.Num() > 1)
		Choices.RemoveSingle(Shop->LastHuntingPigeonCry);

	// Uniform among the eligible clips. Excluding the last clip treats all alternatives equally over time.
	const int32 Selected = bRandomizeImpactCry ? Choices[FMath::RandHelper(Choices.Num())] : Choices[0];
	if (Shop)
		Shop->LastHuntingPigeonCry = Selected;
	return Selected;
}

int32 ABotanicusPigeon::SelectCourierHitCry(UWorld& World)
{
	return GetCourierSoundProfile()->SelectHitCry(World);
}

void ABotanicusPigeon::PlayHitSound(UWorld& World, const FVector& Position, int32 CryIndex) const
{
	if (ImpactSound && World.GetNetMode() != NM_DedicatedServer)
	{
		UGameplayStatics::SpawnSoundAtLocation(&World, ImpactSound, Position, FRotator::ZeroRotator,
			ImpactVolume, ImpactPitch, 0.f, ImpactAttenuation);
	}
	PlayCry(World, Position, CryIndex);
}

void ABotanicusPigeon::PlayCry(UWorld& World, const FVector& Position, int32 CryIndex) const
{
	if (ImpactCries.IsValidIndex(CryIndex) && ImpactCries[CryIndex])
	{
		UGameplayStatics::SpawnSoundAtLocation(&World, ImpactCries[CryIndex], Position, FRotator::ZeroRotator,
			CryVolume, CryPitch, 0.f, CryAttenuation);
	}
}

void ABotanicusPigeon::PlayCourierHitEffects(UWorld& World, const FVector& Position, int32 CryIndex,
	const TArray<FBotanicusPigeonHitPart>& Parts)
{
	if (World.GetNetMode() == NM_DedicatedServer)
		return;
	const auto* Profile = GetCourierSoundProfile();
	PlayBurst(World, nullptr, FeathersPath, Position, true);
	Profile->PlayHitSound(World, Position, CryIndex);
	ABotanicusPigeonHitFeedback::Play(World, Position, Profile->HitScoreDisplay, nullptr, Parts);
}

void ABotanicusPigeon::SyncFallingSound()
{
	if (State != EBotanicusPigeonState::Falling || FallAudioStartedAt == TNumericLimits<double>::Lowest())
		return;

	const auto* GameState = GetWorld()->GetGameState();
	const double Now = GameState ? GameState->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
	StartFallingSound(static_cast<float>(FMath::Max(0., Now - FallAudioStartedAt)));
}

void ABotanicusPigeon::StartFallingSound(float ElapsedSeconds)
{
	if (bHandledFallingSound || GetNetMode() == NM_DedicatedServer)
		return;
	bHandledFallingSound = true;

	if (!FallingSound)
		return;
	const float Offset = ElapsedSeconds * FallingPitch;
	if (Offset < FallingSound->GetDuration())
	{
		FallingVoice = UGameplayStatics::SpawnSoundAttached(FallingSound, BodyCollision, NAME_None,
			FVector::ZeroVector, EAttachLocation::KeepRelativeOffset, true, FallingVolume, FallingPitch,
			Offset, FallingAttenuation);
	}
}

void ABotanicusPigeon::StopFallingSound(bool bFade)
{
	if (auto* Audio = FallingVoice.Get())
	{
		if (bFade && FallingFadeOut > 0.f)
			Audio->FadeOut(FallingFadeOut, 0.f, EAudioFaderCurve::SCurve);
		else
			Audio->Stop();
		FallingVoice.Reset();
	}
}

void ABotanicusPigeon::EndPlay(const EEndPlayReason::Type Reason)
{
	StopFallingSound(false);
	Super::EndPlay(Reason);
}

void ABotanicusPigeon::MulticastHuntingEffect_Implementation(EBotanicusPigeonState Effect,
	FVector_NetQuantize Position, int32 CryIndex)
{
	if (GetNetMode() == NM_DedicatedServer)
		return;

	if (Effect == EBotanicusPigeonState::Falling)
	{
		PlayBurst(*GetWorld(), FeatherEffect, FeathersPath, Position, true);
		ABotanicusPigeonHitFeedback::Play(*GetWorld(), Position, HitScoreDisplay, FlightVisual);
		if (FeathersSound)
			UGameplayStatics::PlaySoundAtLocation(this, FeathersSound, Position);
		PlayHitSound(*GetWorld(), Position, CryIndex);
		if (IsHuntingTarget() || State == EBotanicusPigeonState::Falling)
			StartFallingSound(0.f);
	}
	else if (Effect == EBotanicusPigeonState::Landed)
	{
		StopFallingSound(true);
		PlayCry(*GetWorld(), Position, CryIndex);
		if (LandingSound)
		{
			UGameplayStatics::SpawnSoundAtLocation(this, LandingSound, Position, FRotator::ZeroRotator,
				LandingVolume, LandingPitch, 0.f, LandingAttenuation);
		}
	}
	else if (Effect == EBotanicusPigeonState::Transforming)
	{
		PlayBurst(*GetWorld(), SmokeEffect, SmokePath, Position);
		if (TransformSound)
			UGameplayStatics::SpawnSoundAtLocation(this, TransformSound, Position, FRotator::ZeroRotator,
				1.f, 1.f, 0.f, ImpactAttenuation);
	}
}
