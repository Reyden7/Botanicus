#include "Growing/BotanicusWaterSource.h"

#include "Preparation/BotanicusComputerActor.h"
#include "EngineUtils.h"

ABotanicusWaterSource::ABotanicusWaterSource()
{
	InteractionName = NSLOCTEXT("BotanicusWater", "WellName", "Puits");
}

bool ABotanicusWaterSource::CanPlaceWell(UWorld& World, const FVector& Position, const AActor* Ignore)
{
	bool bNearShop = false;
	for (TActorIterator<ABotanicusComputerActor> It(&World); It; ++It)
	{
		if (FVector::DistSquared2D(It->GetActorLocation(), Position) <= FMath::Square(2100.f))
		{
			bNearShop = true;
			break;
		}
	}
	FCollisionQueryParams Query(SCENE_QUERY_STAT(OutdoorWell), false, Ignore);
	return bNearShop && !World.LineTraceTestByChannel(Position + FVector(0,0,90),
		Position + FVector(0,0,1800), ECC_Visibility, Query);
}

bool ABotanicusWaterSource::CanInteract_Implementation(AActor* Interactor) const
{
	return !bLake && Super::CanInteract_Implementation(Interactor);
}
