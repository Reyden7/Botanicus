#include "BotanicusPlayerController.h"

#include "Audio/BotanicusAudioWorldSubsystem.h"
#include "BotanicusCharacter.h"
#include "BotanicusGameMode.h"
#include "Components/CapsuleComponent.h"
#include "Delivery/BotanicusLargeEquipmentActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Growing/BotanicusPlantPotActor.h"
#include "IllegalTrade/BotanicusIllegalPlanterActor.h"
#include "QuickBar/BotanicusQuickBarComponent.h"
#include "TimerManager.h"
#include "Visuals/BotanicusPotSoilVisualActor.h"

namespace
{
struct FBucketImpact
{
    FVector Point = FVector::ZeroVector;
    FVector Normal = FVector::UpVector;
    AActor* Surface = nullptr;
    AActor* SoilOwner = nullptr;
    bool bHit = false;
};

struct FBucketSoil
{
    const ABotanicusPotSoilVisualActor* Visual;
    AActor* Owner;
};

using FBucketSoils = TArray<FBucketSoil, TInlineAllocator<16>>;

AActor* FindSoilContainer(AActor* Actor)
{
    for (int32 Depth = 0; Actor && Depth < 4; ++Depth)
    {
        if (Actor->IsA<ABotanicusPlantPotActor>() || Actor->IsA<ABotanicusIllegalPlanterActor>())
            return Actor;
        Actor = Actor->GetAttachParentActor() ? Actor->GetAttachParentActor() : Actor->GetOwner();
    }
    return nullptr;
}

FBucketImpact TraceBucketImpact(const UWorld& World, const FVector& Start, const FVector& End,
    const FCollisionQueryParams& Query, const FBucketSoils& Soils, const FVector& PlayerOrigin)
{
    double ClosestFraction = 1.;
    const FBucketSoil* Contact = nullptr;
    for (const FBucketSoil& Soil : Soils)
    {
        double Fraction;
        if (Soil.Visual->IntersectSurface(Start, End, Fraction) && Fraction <= ClosestFraction
            && FVector::DistSquared2D(FMath::Lerp(Start, End, Fraction), PlayerOrigin)
                <= FMath::Square(static_cast<double>(FBotanicusBucketPour::MaxHorizontalRange) + .001))
        {
            ClosestFraction = Fraction;
            Contact = &Soil;
        }
    }

    FHitResult Blocker;
    const bool bBlocked = World.LineTraceSingleByChannel(Blocker, Start, End, ECC_Visibility, Query);
    if (Contact)
    {
        const FVector SoilPoint = FMath::Lerp(Start, End, ClosestFraction);
        bool bSoilClear = !bBlocked || ClosestFraction <= Blocker.Time;
        // A pot's interaction hull can cover its opening. Confirm the segment
        // still reaches the soil without crossing any other object.
        if (!bSoilClear && FindSoilContainer(Blocker.GetActor()) == Contact->Owner)
        {
            FCollisionQueryParams SoilQuery = Query;
            SoilQuery.AddIgnoredActor(Contact->Owner);
            SoilQuery.AddIgnoredActor(Blocker.GetActor());
            FHitResult Obstruction;
            bSoilClear = !World.LineTraceSingleByChannel(Obstruction, Start, SoilPoint, ECC_Visibility, SoilQuery);
        }
        if (bSoilClear)
            return {SoilPoint, Contact->Visual->GetActorUpVector(), Contact->Owner, Contact->Owner, true};
    }

    if (bBlocked)
        return {Blocker.ImpactPoint, Blocker.ImpactNormal, Blocker.GetActor(), nullptr, true};
    return {};
}

FBucketImpact TraceBucketArc(const UWorld& World, const FVector& Eye, const FVector& Launch, const FBucketImpact& Destination,
    FCollisionQueryParams Query, const FBucketSoils& Soils, const FVector& PlayerOrigin)
{
    if (Destination.SoilOwner)
        Query.AddIgnoredActor(Destination.SoilOwner);

    FBucketImpact Hit = TraceBucketImpact(World, Eye, Launch, Query, Soils, PlayerOrigin);
    if (Hit.bHit)
        return Hit;

    const FVector Span = Destination.Point - Launch;
    const double Lift = FBotanicusBucketPour::GetArcLift(Span);
    constexpr int32 Steps = 12;
    FVector Previous = Launch;
    for (int32 Step = 1; Step <= Steps; ++Step)
    {
        const float Progress = static_cast<float>(Step) / Steps;
        const FVector Point = FBotanicusBucketPour::GetArcPosition(Launch, Span, Lift, Progress);
        Hit = TraceBucketImpact(World, Previous, Point, Query, Soils, PlayerOrigin);
        if (Hit.bHit)
            return Hit;
        Previous = Point;
    }
    return Destination;
}
}

bool ABotanicusPlayerController::TryPourSelectedBucket()
{
    const auto* PlayerRobot = Cast<ABotanicusCharacter>(GetPawn());
    const auto* Bar = PlayerRobot ? PlayerRobot->GetQuickBarComponent() : nullptr;
    if (!Bar || Bar->GetSelectedSlot().ItemKey != TEXT("WaterBucket")
        || IsValid(LocalQuickBarItemPreview) || IsValid(LocalLargeEquipmentPlacement))
        return false;

    if (Bar->GetSelectedWateringCanWaterLevel() > KINDA_SMALL_NUMBER
        && PlayerRobot->GetBucketPour().Age(PlayerRobot->GetRobotActionTime()) >= FBotanicusBucketPour::Duration)
        ServerPourBucket(Bar->GetSelectedSlot().InstanceId);
    return true;
}

void ABotanicusPlayerController::ServerPourBucket_Implementation(FGuid InstanceId)
{
    auto* PlayerRobot = Cast<ABotanicusCharacter>(GetPawn());
    auto* Bar = PlayerRobot ? PlayerRobot->GetQuickBarComponent() : nullptr;
    if (!Bar || AreRobotEmoteControlsLocked() || PlayerRobot->IsCarryingEquipment() || PlayerRobot->GetPresentedLakeHose()
        || PlayerRobot->IsUsingOrderComputer() || bServerFurnitureMoveModeActive
        || Bar->GetSelectedSlot().ItemKey != TEXT("WaterBucket") || Bar->GetSelectedSlot().InstanceId != InstanceId
        || PlayerRobot->GetBucketPour().Age(PlayerRobot->GetRobotActionTime()) < FBotanicusBucketPour::Duration)
        return;

    const float Fill = Bar->GetSelectedWateringCanWaterLevel();
    const float WaterUnits = Fill * FBotanicusBucketPour::Capacity;
    if (WaterUnits <= KINDA_SMALL_NUMBER)
        return;

    const FVector Origin = PlayerRobot->GetActorLocation();
    const FVector Eye = PlayerRobot->GetPawnViewLocation();
    const FRotator View = PlayerRobot->GetBaseAimRotation();
    const FVector Aim = View.Vector();
    const FVector Heading = FRotator(0, View.Yaw, 0).Vector();
    constexpr double MaxRange = FBotanicusBucketPour::MaxHorizontalRange;
    const double FeetZ = Origin.Z - PlayerRobot->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    const double EyeHeight = FMath::Max(1., Eye.Z - FeetZ);

    // Keep the 3 m radius centred on the player even when the camera is offset.
    const FVector EyeOffset(Eye.X - Origin.X, Eye.Y - Origin.Y, 0);
    const double Along = FVector::DotProduct(EyeOffset, Heading);
    const double LateralSquared = EyeOffset.SizeSquared() - FMath::Square(Along);
    const double SightReach = FMath::Max(0., FMath::Sqrt(FMath::Max(0., FMath::Square(MaxRange) - LateralSquared)) - Along);
    const double FlatView = FMath::Max(Aim.Size2D(), .01);
    const double SightLength = FMath::Min(SightReach / FlatView, MaxRange + EyeHeight);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(BotanicusBucketAim), false, PlayerRobot);
    UWorld& World = *GetWorld();
    FBucketSoils Soils;
    for (TActorIterator<ABotanicusPotSoilVisualActor> It(&World); It; ++It)
    {
        if (AActor* Container = FindSoilContainer(It->GetParentActor());
            Container && Container->GetActorEnableCollision() && !Container->IsHidden()
            && FVector::DistSquared2D(It->GetActorLocation(), Origin) <= FMath::Square(MaxRange + 500.))
            Soils.Add({*It, Container});
    }

    FBucketImpact Destination = TraceBucketImpact(World, Eye, Eye + Aim * SightLength, Query, Soils, Origin);
    if (!Destination.bHit)
    {
        const double DownSlope = FMath::Max(-Aim.Z / FlatView, EyeHeight / MaxRange);
        const FVector Ahead = Origin + Heading * (EyeHeight / DownSlope);
        Destination = TraceBucketImpact(World, FVector(Ahead.X, Ahead.Y, Eye.Z),
            FVector(Ahead.X, Ahead.Y, FeetZ - 280.), Query, Soils, Origin);
        if (!Destination.bHit)
            Destination.Point = FVector(Ahead.X, Ahead.Y, FeetZ);
    }

    const FVector Launch = Eye + Aim * 48. - FVector::UpVector * 24.;
    const FBucketImpact ImpactResult = TraceBucketArc(World, Eye, Launch, Destination, Query, Soils, Origin);
    auto* Pot = Cast<ABotanicusPlantPotActor>(ImpactResult.SoilOwner);
    auto* Planter = Cast<ABotanicusIllegalPlanterActor>(ImpactResult.SoilOwner);
    const int32 Slot = Pot ? Pot->FindWaterImpactSlot(ImpactResult.Point)
        : Planter ? Planter->FindWaterImpactSlot(ImpactResult.Point) : INDEX_NONE;

    FBotanicusBucketPour Pour;
    Pour.bHit = ImpactResult.bHit;
    Pour.Target = ImpactResult.Point;
    Pour.Normal = ImpactResult.Normal;
    Pour.Surface = ImpactResult.Surface;

    if (!Bar->ConsumeSelectedWateringCanWater(1.f))
        return;
    Pour.StartedAt = PlayerRobot->GetRobotActionTime();
    Pour.FillBeforeRelease = static_cast<uint8>(FMath::RoundToInt(Fill * 255.f));
    PlayerRobot->StartBucketPour(Pour);
    if (!Pour.bHit)
        return;

    FTimerHandle Impact;
    GetWorldTimerManager().SetTimer(Impact,
        [World = TWeakObjectPtr<UWorld>(GetWorld()), Location = ImpactResult.Point,
            WeakPot = TWeakObjectPtr<ABotanicusPlantPotActor>(Pot),
            WeakPlanter = TWeakObjectPtr<ABotanicusIllegalPlanterActor>(Planter), Slot, WaterUnits]()
        {
            if (UWorld* ImpactWorld = World.Get())
                UBotanicusAudioWorldSubsystem::Emit(ImpactWorld, TEXT("BucketSplash"), Location);
            if (Slot == INDEX_NONE)
                return;
            if (WeakPot.IsValid())
                WeakPot->ApplyWaterImpact(Slot, WaterUnits);
            else if (WeakPlanter.IsValid())
                WeakPlanter->ApplyWaterImpact(Slot, WaterUnits);
            if (World.IsValid())
                if (auto* Mode = World->GetAuthGameMode<ABotanicusGameMode>())
                    Mode->ScheduleInventoryAutosave();
        }, FBotanicusBucketPour::FirstImpact, false);
}
