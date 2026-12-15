// Copyright Epic Games, Inc. All Rights Reserved.

#include "Visitors/BotanicusVisitorManager.h"

#include "Algo/Reverse.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Visitors/BotanicusVisitorCharacter.h"
#include "Visitors/BotanicusVisitorStreet.h"
#include "Visitors/BotanicusVisitorZoneActor.h"

bool ABotanicusVisitorManager::TryStartVisitorArrival(const TArray<FVector>& Circuit, int32 CheckoutIndex,
	const TArray<FVector>& ArrivalRoute, const TArray<FVector>& DirectReturnRoute, int32 AvailableCapacity)
{
	enum EArrivalMode { Shuttle, Foot, Car, ModeCount };
	float Weights[ModeCount] = {FMath::Max(0.f, ShuttleArrivalWeight), FMath::Max(0.f, FootArrivalWeight),
		FMath::Max(0.f, CarArrivalWeight)};
	const ABotanicusVisitorStreet* Street = nullptr;
	for (TActorIterator<ABotanicusVisitorStreet> It(GetWorld()); It; ++It)
	{
		Street = *It;
		break;
	}
	if (!Street)
	{
		Weights[Foot] = 0.f;
		Weights[Car] = 0.f;
	}
	if (StreetCar.Car.IsValid())
		Weights[Car] = 0.f;

	for (int32 Attempt = 0; Attempt < ModeCount; ++Attempt)
	{
		const float TotalWeight = Weights[Shuttle] + Weights[Foot] + Weights[Car];
		if (TotalWeight <= 0.f)
			return false;

		const float Roll = FMath::FRand() * TotalWeight;
		const EArrivalMode Mode = Weights[Shuttle] > 0.f && Roll <= Weights[Shuttle] ? Shuttle
			: (Weights[Foot] > 0.f && Roll <= Weights[Shuttle] + Weights[Foot] ? Foot : Car);
		Weights[Mode] = 0.f;

		if (Mode == Shuttle)
		{
			if (TryStartShuttle(ArrivalRoute, AvailableCapacity))
				return true;
			continue;
		}

		const FVisitorOutsideAccess Access = BuildGroundAccess(*Street, ArrivalRoute, Mode == Car);
		if (Access.Arrival.IsEmpty())
			continue;

		if (Mode == Foot)
		{
			if (SpawnGroundVisitor(Access, nullptr, Circuit, CheckoutIndex, ArrivalRoute, DirectReturnRoute))
				return true;
		}
		else if (ABotanicusVisitorCar* Vehicle = Street->SpawnCar(*this))
		{
			StreetCar = {};
			StreetCar.Car = Vehicle;
			StreetCar.Access = Access;
			const float PartyRoll = FMath::FRand();
			StreetCar.PassengersRemaining = FMath::Min(AvailableCapacity, PartyRoll < .65f ? 1 : (PartyRoll < .9f ? 2 : 3));
			StreetCar.DisembarkRemaining = .75f;
			return true;
		}
	}
	return false;
}

ABotanicusVisitorManager::FVisitorOutsideAccess ABotanicusVisitorManager::BuildGroundAccess(
	const ABotanicusVisitorStreet& Street, const TArray<FVector>& ArrivalRoute, bool bByCar) const
{
	FVisitorOutsideAccess Access;
	Access.bGroundAccess = true;
	Access.FirstRoadPoint = 1;
	for (TActorIterator<ABotanicusVisitorZoneActor> It(GetWorld()); It; ++It)
	{
		if (It->GetZoneType() == EBotanicusVisitorZoneType::Parking && It->ContainsPoint2D(ArrivalRoute[0]))
		{
			const int32 FirstOutside = ArrivalRoute.IndexOfByPredicate([&It](const FVector& Point)
			{
				return !It->ContainsPoint2D(Point);
			});
			if (FirstOutside > 0)
				Access.FirstRoadPoint = FirstOutside;
			break;
		}
	}

	TArray<FVector> Walkway = Street.GetWalkway();
	if (Walkway.IsEmpty())
	{

		return Access;
	}
	Walkway.Insert(bByCar ? Street.GetDropOffPoint() : Street.GetFootEntry(), 0);

	FCollisionQueryParams Query(SCENE_QUERY_STAT(BotanicusVisitorWalkway), false, &Street);
	FCollisionObjectQueryParams GroundObjects(ECC_WorldStatic);
	for (FVector& Point : Walkway)
	{
		FHitResult Hit;
		if (!GetWorld()->LineTraceSingleByObjectType(Hit, Point + FVector(0, 0, 70), Point - FVector(0, 0, 100),
			GroundObjects, Query) || Hit.ImpactNormal.Z < .7f)
		{

			return Access;
		}
		Point.Z = Hit.ImpactPoint.Z + 90.f;
	}

	const FVector& Join = ArrivalRoute[Access.FirstRoadPoint];
	Access.Spawn = Walkway[0];
	Access.Queue = Walkway[0] + (Walkway[1] - Walkway[0]).GetClampedToMaxSize(115.0);
	Access.Arrival = Walkway;
	Access.Boarding = MoveTemp(Walkway);
	Algo::Reverse(Access.Boarding);
	Access.Boarding.Insert(Join, 0);
	Access.ParkingFront = (Join - ArrivalRoute[0]).GetSafeNormal2D();
	return Access;
}

ABotanicusVisitorCharacter* ABotanicusVisitorManager::SpawnGroundVisitor(const FVisitorOutsideAccess& Access,
	const AActor* Vehicle, const TArray<FVector>& Circuit, int32 CheckoutIndex,
	const TArray<FVector>& ArrivalRoute, const TArray<FVector>& DirectReturnRoute)
{
	const FCollisionQueryParams Query(SCENE_QUERY_STAT(BotanicusGroundPassenger), false, Vehicle);
	const FCollisionShape Capsule = FCollisionShape::MakeCapsule(46.f, 82.f);
	if (GetWorld()->OverlapAnyTestByObjectType(Access.Spawn, FQuat::Identity, FCollisionObjectQueryParams(ECC_Pawn),
		Capsule, Query) || GetWorld()->OverlapBlockingTestByChannel(Access.Spawn, FQuat::Identity, ECC_Pawn, Capsule, Query))
	{
		return nullptr;
	}
	return SpawnQueuedVisitor(Circuit, CheckoutIndex, ArrivalRoute, DirectReturnRoute, &Access);
}

int32 ABotanicusVisitorManager::UpdateStreetCar(float DeltaSeconds, bool bCanDisembark,
	const TArray<FVector>& Circuit, int32 CheckoutIndex, const TArray<FVector>& ArrivalRoute,
	const TArray<FVector>& DirectReturnRoute)
{
	ABotanicusVisitorCar* Car = StreetCar.Car.Get();
	if (!Car)
		return 0;

	if (!bCanDisembark)
		StreetCar.PassengersRemaining = 0;
	if (!Car->IsParked())
		return StreetCar.PassengersRemaining;

	StreetCar.Visitors.RemoveAll([](const auto& Visitor) { return !Visitor.IsValid(); });
	if (StreetCar.PassengersRemaining > 0)
	{
		StreetCar.DisembarkRemaining -= DeltaSeconds;
		if (StreetCar.DisembarkRemaining <= 0.f)
		{
			if (auto* Visitor = SpawnGroundVisitor(StreetCar.Access, Car, Circuit, CheckoutIndex, ArrivalRoute, DirectReturnRoute))
			{
				StreetCar.Visitors.Add(Visitor);
				--StreetCar.PassengersRemaining;
				StreetCar.DisembarkRemaining = VisitorSpawnInterval * FMath::FRandRange(.7f, 1.15f);
				StreetCar.BlockedExitTime = 0.f;
			}
			else
			{
				StreetCar.BlockedExitTime += DeltaSeconds;
				if (StreetCar.BlockedExitTime >= 12.f)
					StreetCar.PassengersRemaining = 0;
			}
		}
	}

	if (StreetCar.PassengersRemaining == 0 && StreetCar.Visitors.IsEmpty())
		Car->Depart();
	return StreetCar.PassengersRemaining;
}
