// Copyright Epic Games, Inc. All Rights Reserved.

#include "Visitors/BotanicusVisitorManager.h"

#include "Delivery/BotanicusDeliveryShip.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Visitors/BotanicusVisitorCharacter.h"
#include "Visitors/BotanicusVisitorShuttle.h"
#include "Visitors/BotanicusVisitorZoneActor.h"

namespace
{
constexpr int32 MaxPassengersPerShuttle = 4;
constexpr float PassengerCenterHeight = 86.f;

bool IsAirspaceFree(UWorld& World)
{
	if (ABotanicusVisitorShuttle::HasMovingShuttle(World))
		return false;

	for (TActorIterator<ABotanicusDeliveryShip> It(&World); It; ++It)
	{
		const auto Phase = It->GetPhase();
		if (Phase != EBotanicusDeliveryShipPhase::Inactive && Phase != EBotanicusDeliveryShipPhase::Finished)
			return false;
	}
	return true;
}

int32 ChooseGroupSize(int32 AvailableCapacity)
{
	// Shop traffic skews toward individuals and pairs.
	const int32 Roll = FMath::RandRange(1, 100);
	const int32 GroupSize = Roll <= 46 ? 1 : Roll <= 78 ? 2 : Roll <= 94 ? 3 : MaxPassengersPerShuttle;
	return FMath::Min(GroupSize, AvailableCapacity);
}
}

bool ABotanicusVisitorManager::TryStartShuttle(const TArray<FVector>& ArrivalRoute, int32 AvailableCapacity)
{
	UWorld& World = *GetWorld();
	if (World.GetTimeSeconds() < NextShuttleFlightAt || !IsAirspaceFree(World))
		return false;

	const ABotanicusVisitorZoneActor* Parking = nullptr;
	for (TActorIterator<ABotanicusVisitorZoneActor> It(&World); It; ++It)
	{
		if (It->GetZoneType() == EBotanicusVisitorZoneType::Parking && It->ContainsPoint2D(ArrivalRoute[0]))
		{
			Parking = *It;
			break;
		}
	}
	UStaticMesh* Mesh = ShuttleMesh.LoadSynchronous();
	if (!Parking || !Mesh)
		return false;

	const float MeshScale = FMath::Max(.1f, ShuttleMeshScale);
	const FVector HullExtent = Mesh->GetBounds().BoxExtent * MeshScale;
	const FVector ParkingSize = Parking->GetZoneExtent() * Parking->GetActorScale3D().GetAbs();
	const double BayWidth = 2.0 * HullExtent.Y + 105.0;
	const int32 BayCount = FMath::Clamp(FMath::FloorToInt((2.0 * ParkingSize.X - 50.0) / BayWidth), 0, 6);
	if (BayCount == 0 || ParkingSize.Y * 2.0 < HullExtent.X * 2.0 + 300.0)
		return false;

	const FVector Center = Parking->GetActorLocation();
	const FRotator Yaw(0, Parking->GetActorRotation().Yaw, 0);
	const FVector Row = Yaw.Vector();
	FVector Front = FRotationMatrix(Yaw).GetUnitAxis(EAxis::Y);
	const int32 FirstOutside = ArrivalRoute.IndexOfByPredicate([Parking](const FVector& Point)
	{
		return !Parking->ContainsPoint2D(Point);
	});
	const FVector& RoadOutside = ArrivalRoute[FirstOutside == INDEX_NONE ? 1 : FirstOutside];
	if (FVector::DotProduct(RoadOutside - Center, Front) < 0.0)
		Front = -Front;
	const FQuat Facing = Front.Rotation().Quaternion();
	const FVector Strip = Center + Front * (ParkingSize.Y - 100.0);
	const int32 FirstAtStrip = ArrivalRoute.IndexOfByPredicate([&](const FVector& Point)
	{
		return FVector::DotProduct(Point - Strip, Front) >= -60.0;
	});
	const int32 FirstRoadPoint = FMath::Min(FirstOutside == INDEX_NONE ? ArrivalRoute.Num() - 1 : FirstOutside,
		FirstAtStrip == INDEX_NONE ? ArrivalRoute.Num() - 1 : FirstAtStrip);
	const FVector& RoadEntry = ArrivalRoute[FirstRoadPoint];
	const FVector EntranceWalk = Strip + Row * FVector::DotProduct(RoadEntry - Strip, Row);

	const double BayDepth = FMath::Min(ParkingSize.Y * .18, ParkingSize.Y - HullExtent.X - 150.0);
	const int32 FirstBay = FMath::RandRange(0, BayCount - 1);
	for (int32 Index = 0; Index < BayCount; ++Index)
	{
		const int32 Bay = (FirstBay + Index) % BayCount;
		const double RowOffset = (Bay - (BayCount - 1) * .5) * BayWidth;
		const FVector BayCenter = Center + Row * RowOffset - Front * BayDepth;
		FHitResult Ground;
		const FCollisionQueryParams Query(SCENE_QUERY_STAT(BotanicusShuttleParking), false, Parking);
		if (!World.LineTraceSingleByChannel(Ground, BayCenter + FVector(0, 0, 55),
			BayCenter - FVector(0, 0, 165), ECC_Visibility, Query) || Ground.ImpactNormal.Z < .9
			|| FMath::Abs(Ground.ImpactPoint.Z - Center.Z) > 40.0)
			continue;

		const FVector Touchdown(BayCenter.X, BayCenter.Y, Ground.ImpactPoint.Z + HullExtent.Z + 12.0);
		const FTransform Landing(Facing, Touchdown);
		FVector Hover;
		FVector FarPoint;
		if (!ABotanicusVisitorShuttle::FindFlightPath(World, Landing, HullExtent, nullptr, Hover, FarPoint))
			continue;

		FActorSpawnParameters Params;
		Params.Owner = this;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		auto* Shuttle = World.SpawnActor<ABotanicusVisitorShuttle>(ABotanicusVisitorShuttle::StaticClass(),
			FarPoint, (Hover - FarPoint).Rotation(), Params);
		if (!Shuttle)
			return false;

		Shuttle->StartArrival(Mesh, MeshScale, Landing, Hover, FarPoint);
		FShuttleGroup& Group = Shuttles.AddDefaulted_GetRef();
		Group.Shuttle = Shuttle;
		Group.PassengerCount = ChooseGroupSize(AvailableCapacity);
		Group.PassengersRemaining = Group.PassengerCount;
		Group.BoardingPoint = BayCenter + Front * (HullExtent.X + 55.0);
		Group.BoardingPoint.Z = Ground.ImpactPoint.Z + PassengerCenterHeight;
		Group.LaneAtBay = Strip + Row * RowOffset;
		Group.LaneAtBay.Z = Group.BoardingPoint.Z;
		Group.LaneAtEntrance = EntranceWalk;
		Group.LaneAtEntrance.Z = RoadEntry.Z;
		Group.FirstRoadPoint = FirstRoadPoint;
		return true;
	}
	return false;
}

int32 ABotanicusVisitorManager::UpdateShuttles(float DeltaSeconds, bool bCanDisembark,
	const TArray<FVector>& Circuit, int32 CheckoutIndex, const TArray<FVector>& ArrivalRoute,
	const TArray<FVector>& DirectReturnRoute)
{
	UWorld& World = *GetWorld();
	const double Now = World.GetTimeSeconds();
	Shuttles.RemoveAll([](const FShuttleGroup& Group) { return !Group.Shuttle.IsValid(); });
	if (ABotanicusVisitorShuttle::HasMovingShuttle(World))
		NextShuttleFlightAt = Now + 1.5;

	int32 PendingPassengers = 0;
	for (FShuttleGroup& Group : Shuttles)
	{
		Group.Visitors.RemoveAll([](const auto& Visitor) { return !Visitor.IsValid(); });
		if (!bCanDisembark)
			Group.PassengersRemaining = 0;
		if (!Group.Shuttle->IsParked())
		{
			PendingPassengers += Group.PassengersRemaining;
			continue;
		}

		Group.DisembarkRemaining -= DeltaSeconds;
		if (Group.PassengersRemaining > 0 && Group.DisembarkRemaining <= 0.f && Group.Shuttle->CanDisembark())
		{
			if (DisembarkVisitor(Group, Circuit, CheckoutIndex, ArrivalRoute, DirectReturnRoute))
			{
				--Group.PassengersRemaining;
				Group.DisembarkRemaining = FMath::FRandRange(.7f, 1.15f) * VisitorSpawnInterval;
				Group.BlockedExitTime = 0.f;
			}
			else
			{
				// Retry a temporarily occupied hatch, then free the bay if it remains blocked.
				Group.BlockedExitTime += DeltaSeconds;
				if (Group.BlockedExitTime >= 12.f)
					Group.PassengersRemaining = 0;
			}
		}

		PendingPassengers += Group.PassengersRemaining;
		if (Group.PassengersRemaining == 0 && Group.Visitors.IsEmpty()
			&& Now >= NextShuttleFlightAt && IsAirspaceFree(World) && Group.Shuttle->TryDepart())
		{
			NextShuttleFlightAt = Now + 1.5;
		}
	}
	return PendingPassengers;
}

bool ABotanicusVisitorManager::DisembarkVisitor(FShuttleGroup& Group, const TArray<FVector>& Circuit,
	int32 CheckoutIndex, const TArray<FVector>& ArrivalRoute, const TArray<FVector>& DirectReturnRoute)
{
	const FCollisionQueryParams Query(SCENE_QUERY_STAT(BotanicusShuttleExit), false, Group.Shuttle.Get());
	if (GetWorld()->OverlapAnyTestByObjectType(Group.BoardingPoint, FQuat::Identity, FCollisionObjectQueryParams(ECC_Pawn),
		FCollisionShape::MakeCapsule(48.f, 80.f), Query))
		return false;

	const FVector Forward = (Group.LaneAtBay - Group.BoardingPoint).GetSafeNormal2D();
	const FVector Right(-Forward.Y, Forward.X, 0.0);
	const int32 Seat = Group.PassengerCount - Group.PassengersRemaining;
	const double Spread = (Seat - (Group.PassengerCount - 1) * .5) * 90.0;
	const FVector QueueDestination = Group.LaneAtBay + Right * Spread;
	const FVisitorOutsideAccess Access{Group.BoardingPoint, QueueDestination,
		{Group.LaneAtBay, Group.LaneAtEntrance},
		{Group.LaneAtEntrance, Group.LaneAtBay, Group.BoardingPoint}, Forward, Group.FirstRoadPoint};
	if (auto* Visitor = SpawnQueuedVisitor(Circuit, CheckoutIndex, ArrivalRoute, DirectReturnRoute, &Access))
	{
		Group.Visitors.Add(Visitor);
		return true;
	}
	return false;
}
