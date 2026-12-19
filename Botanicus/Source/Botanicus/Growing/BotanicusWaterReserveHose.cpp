#include "Growing/BotanicusWaterReserveActor.h"
#include "BotanicusCharacter.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "Growing/BotanicusWaterSource.h"
#include "Hunting/BotanicusHuntingRifle.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/SkeletalMesh.h"
#include "TwoBoneIK.h"
#include "TimerManager.h"

namespace
{
    constexpr float HoseRadius = 2.5;
    constexpr float HoseClearance = 4.5;
    constexpr float SampleSpacing = 24;
    constexpr int32 MaxHosePoints = 1024;
    constexpr int32 HoseBendSegments = 8;
    constexpr int32 HoseLeadSegments = 10;
    constexpr float HoseDropDuration = .55f;
    constexpr float HoseBendStrengths[] = {1.f, .6f, .3f};

    float RouteLength(const TArray<FVector_NetQuantize10>& Points)
    {
        float Length = 0;
        for (int32 Index = 1; Index < Points.Num(); ++Index)
            Length += FVector::Distance(Points[Index - 1], Points[Index]);
        return Length;
    }

    bool ClearSpan(const UWorld& World, const FVector& Start, const FVector& End,
        const FCollisionQueryParams& Query, float Radius = HoseRadius)
    {
        return Start.Equals(End, 0.1) || !World.SweepTestByChannel(
            Start, End, FQuat::Identity, ECC_Visibility, FCollisionShape::MakeSphere(Radius), Query);
    }

    struct FHoseBend
    {
        FVector Start, Corner, End;

        FVector Evaluate(float Alpha) const
        {
            return FMath::Lerp(FMath::Lerp(Start, Corner, Alpha), FMath::Lerp(Corner, End, Alpha), Alpha);
        }
    };

    FHoseBend MakeHoseBend(const FVector& Previous, const FVector& Corner, const FVector& Next, uint8 Bend)
    {
        const auto Trim = [Corner, Bend](const FVector& Point)
        {
            const FVector Offset = Point - Corner;
            // Each bend uses less than half of either span so adjacent bends cannot overlap.
            const double Reach = FMath::Min(48.0, Offset.Length() * .48) * HoseBendStrengths[Bend - 1];
            return Corner + Offset.GetSafeNormal() * Reach;
        };
        return {Trim(Previous), Corner, Trim(Next)};
    }

    uint8 FindHoseBend(const UWorld& World, const FVector& Previous, const FVector& Corner, const FVector& Next,
        const FCollisionQueryParams& Query)
    {
        const FVector Incoming = (Corner - Previous).GetSafeNormal();
        const FVector Outgoing = (Next - Corner).GetSafeNormal();
        const double Alignment = FVector::DotProduct(Incoming, Outgoing);
        if (Incoming.IsNearlyZero() || Outgoing.IsNearlyZero() || Alignment > .997 || Alignment < -.985)
            return 0;

        for (uint8 Strength = 1; Strength <= UE_ARRAY_COUNT(HoseBendStrengths); ++Strength)
        {
            const FHoseBend Bend = MakeHoseBend(Previous, Corner, Next, Strength);
            if (Bend.Start.Equals(Corner, 1.5) || Bend.End.Equals(Corner, 1.5))
                break;

            FVector Last = Bend.Start;
            bool bClear = true;
            for (int32 Segment = 1; Segment <= HoseBendSegments; ++Segment)
            {
                const FVector Point = Bend.Evaluate(static_cast<float>(Segment) / HoseBendSegments);
                if (!ClearSpan(World, Last, Point, Query, HoseRadius + .2f))
                {
                    bClear = false;
                    break;
                }
                Last = Point;
            }
            if (bClear)
                return Strength;
        }
        return 0;
    }

    template <typename PointType>
    void ValidateHoseBends(const UWorld& World, const TArray<PointType>& Points, const FCollisionQueryParams& Query,
        int32 FirstCorner, TArray<uint8>& Bends)
    {
        Bends.SetNumZeroed(Points.Num(), EAllowShrinking::No);
        if (Bends.IsEmpty())
            return;

        Bends.Last() = 0;
        for (int32 Index = FirstCorner; Index + 1 < Points.Num(); ++Index)
            Bends[Index] = FindHoseBend(World, Points[Index - 1], Points[Index], Points[Index + 1], Query);
    }

    template <typename PointType>
    void BuildRoundedHoseRoute(const TArray<PointType>& Points, const TArray<uint8>& Bends, TArray<FVector>& Route)
    {
        Route.Reset(Points.Num());
        for (int32 Index = 0; Index < Points.Num(); ++Index)
        {
            const FVector Point = Points[Index];
            const uint8 Strength = Bends.IsValidIndex(Index) ? Bends[Index] : 0;
            if (Strength)
            {
                const FHoseBend Bend = MakeHoseBend(Points[Index - 1], Point, Points[Index + 1], Strength);
                for (int32 Segment = 0; Segment <= HoseBendSegments; ++Segment)
                    Route.Add(Bend.Evaluate(static_cast<float>(Segment) / HoseBendSegments));
            }
            else if (Route.IsEmpty() || !Route.Last().Equals(Point, 0.05))
            {
                Route.Add(Point);
            }
        }
    }

    FTransform HoseSegment(const FVector& Start, const FVector& End, float Diameter)
    {
        const FVector Delta = End - Start;
        return FTransform(FRotationMatrix::MakeFromZ(Delta).ToQuat(), (Start + End) * 0.5,
            FVector(Diameter * 0.01, Diameter * 0.01, Delta.Length() * 0.01));
    }
}

FVector ABotanicusWaterReserveActor::GetSupplyHoseJoint() const
{
    const FVector Outward = SkeletalMeshVisual->GetComponentTransform().TransformVectorNoScale(-FVector::RightVector);
    return GetSupplyConnectionLocation() + Outward * 12.0;
}

FVector ABotanicusWaterReserveActor::GetLakeHosePickupLocation() const
{
    if (!HasLooseLakeHose())
        return GetSupplyConnectionLocation();

    const FVector Rear = Hose.Points.Last();
    const FVector Direction = (Rear - Hose.Points[Hose.Points.Num() - 2]).GetSafeNormal2D();
    return Rear + (Direction.IsNearlyZero() ? GetActorForwardVector() : Direction) * 10;
}

FTransform ABotanicusWaterReserveActor::GetLakeHoseHandGrip(const APawn& Holder) const
{
    const FRotator Look = Holder.GetViewRotation().GetNormalized();
    const FRotationMatrix View(Look);
    const FVector Position = Holder.GetPawnViewLocation() + View.GetScaledAxis(EAxis::X) * 55
        + View.GetScaledAxis(EAxis::Y) * 20 - View.GetScaledAxis(EAxis::Z) * 15;
    const FQuat CarryFrame = FRotator(FMath::Clamp(Look.Pitch, -35.0, 40.0) * 0.45, Look.Yaw, 0.0).Quaternion();
    const FQuat Wrist = FRotator(-56.43, 148.97, -58.95).Quaternion();
    return FTransform(CarryFrame * Wrist, Position);
}

bool ABotanicusWaterReserveActor::TakeLakeHose(APawn& Holder)
{
    if (!HasAuthority() || !IsRealStation() || !UsesLakeWater() || Hose.Holder)
        return false;

    const FBotanicusLakeHose Previous = Hose;
    if (!HasLooseLakeHose())
    {
        Hose = FBotanicusLakeHose();
        Hose.Points.Add(GetSupplyHoseJoint());
    }
    Hose.Holder = &Holder;
    Hose.DroppedAt = -1.0;
    UpdateHoseDeployment(true);
    if (Hose.Tail.IsEmpty())
    {
        Hose = Previous;
        UpdateSupplyHose();
        return false;
    }

    GetWorldTimerManager().SetTimer(HoseTimer, FTimerDelegate::CreateUObject(this, &ThisClass::UpdateHoseDeployment, false),
        0.04f, true);
    ForceNetUpdate();
    return true;
}

void ABotanicusWaterReserveActor::ReleaseLakeHose(const APawn& Holder)
{
    if (HasAuthority() && IsLakeHoseHeldBy(Holder))
        DropLakeHose();
}

void ABotanicusWaterReserveActor::DropLakeHose()
{
    GetWorldTimerManager().ClearTimer(HoseTimer);
    APawn* Holder = Hose.Holder.Get();
    // Keep the paid-out hose on the last reachable surface, with its coupling at the free end.
    if (!Hose.Points.IsEmpty() && !Hose.Tail.IsEmpty() && Hose.Points.Num() < MaxHosePoints
        && !Hose.Points.Last().Equals(Hose.Tail[0], 0.1))
    {
        Hose.Points.Add(Hose.Tail[0]);
    }
    if (IsValid(Holder) && Hose.Points.Num() > 1)
    {
        const FRotator View = Holder->GetViewRotation();
        Hose.DropAxis = FRotator(FMath::Clamp(View.Pitch, -35.0, 40.0), View.Yaw, 0.0).Vector();
        const FVector Tip = Hose.Tail.IsEmpty() ? GetLakeHoseHandGrip(*Holder).GetLocation() : FVector(Hose.Tail.Last());
        Hose.DropRear = Tip - FVector(Hose.DropAxis) * 8.0;
        Hose.DroppedAt = GetFaucetServerTime();
    }
    Hose.Tail.Reset();
    Hose.Holder = nullptr;
    Hose.bBlocked = false;
    UpdateSupplyHose();
    ForceNetUpdate();
}

void ABotanicusWaterReserveActor::ResetLakeHose()
{
    GetWorldTimerManager().ClearTimer(HoseTimer);
    Hose = FBotanicusLakeHose();
    UpdateSupplyHose();
    ForceNetUpdate();
}

void ABotanicusWaterReserveActor::UpdateHoseDeployment(bool bTakingHose)
{
    APawn* Holder = Hose.Holder;
    if (!IsValid(Holder) || !Holder->GetController() || Hose.Points.IsEmpty())
    {
        DropLakeHose();
        return;
    }

    Hose.bBlocked = true;
    Hose.Tail.Reset();
    UWorld& World = *GetWorld();
    FCollisionQueryParams Query(SCENE_QUERY_STAT(BotanicusLakeHose), true, this);
    Query.AddIgnoredActor(Holder);
    const FVector FeetSearch = Holder->GetActorLocation();
    FHitResult Hit;
    if (!World.LineTraceSingleByChannel(Hit, FeetSearch, FeetSearch - FVector::UpVector * 200, ECC_Visibility, Query)
        || Hit.ImpactNormal.Z < 0.45f)
    {
        UpdateSupplyHose();
        return;
    }

    // Test the whole deployed route so cutting back to an older segment reels in the loop.
    const FVector Ground = Hit.ImpactPoint + FVector::UpVector * HoseClearance;
    bool bRewound = false;
    if (!bTakingHose)
    {
        constexpr float RewindRadius = 28;
        constexpr float MinRewindLength = 8;
        int32 RewindSegment = INDEX_NONE;
        FVector RewindPoint;
        // Advancing from the current end never reels in its immediate neighbour.
        double Nearest = FMath::Min(FMath::Square(RewindRadius), FVector::DistSquared(Hose.Points.Last(), Ground) - 36.0);
        float LengthAfterSegment = 0;
        for (int32 Index = Hose.Points.Num() - 1; Index > 0; --Index)
        {
            const FVector Start = Hose.Points[Index - 1];
            const FVector End = Hose.Points[Index];
            const FVector Closest = FMath::ClosestPointOnSegment(Ground, Start, End);
            const double DistanceSquared = FVector::DistSquared(Closest, Ground);
            if (DistanceSquared <= Nearest && LengthAfterSegment + FVector::Distance(Closest, End) >= MinRewindLength
                && ClearSpan(World, Closest, Ground, Query))
            {
                RewindSegment = Index;
                RewindPoint = Closest;
                Nearest = DistanceSquared;
            }
            LengthAfterSegment += FVector::Distance(Start, End);
        }
        if (RewindSegment != INDEX_NONE)
        {
            Hose.Points.SetNum(RewindSegment, EAllowShrinking::No);
            if (!Hose.Points.Last().Equals(RewindPoint, 0.1))
                Hose.Points.Add(RewindPoint);
            bRewound = true;
        }
    }

    const FVector Anchor = Hose.Points.Last();
    const float Distance = FVector::Distance(Anchor, Ground);
    const float MaxSpan = bTakingHose || Hose.Points.Num() == 1 ? 300.0f : 95.0f;
    if (Distance > MaxSpan)
    {
        UpdateSupplyHose();
        return;
    }

    TArray<FVector, TInlineAllocator<3>> NewPoints;
    if (!ClearSpan(World, Anchor, Ground, Query))
    {
        // A short drape over a floor step is possible, but only through free space.
        const float HeightChange = FMath::Abs(Anchor.Z - Ground.Z);
        const float StepTop = FMath::Max(Anchor.Z, Ground.Z) + HoseClearance;
        const FVector AboveAnchor(Anchor.X, Anchor.Y, StepTop);
        const FVector AboveGround(Ground.X, Ground.Y, StepTop);
        if (HeightChange < 3 || HeightChange > 45
            || !ClearSpan(World, Anchor, AboveAnchor, Query)
            || !ClearSpan(World, AboveAnchor, AboveGround, Query)
            || !ClearSpan(World, AboveGround, Ground, Query))
        {
            UpdateSupplyHose();
            return;
        }
        NewPoints.Add(AboveAnchor);
        NewPoints.Add(AboveGround);
    }
    NewPoints.Add(Ground);

    const FVector Hand = GetLakeHoseHandGrip(*Holder).GetLocation();
    const FVector Sag = (Ground + Hand) * 0.5 - FVector::UpVector * FMath::Clamp((Hand.Z - Ground.Z) * 0.2, 0.0, 12.0);
    const bool bSagClear = ClearSpan(World, Ground, Sag, Query) && ClearSpan(World, Sag, Hand, Query);
    FHitResult HandHit;
    const bool bHandBlocked = !bSagClear && World.SweepSingleByChannel(HandHit, Ground, Hand,
        FQuat::Identity, ECC_Visibility, FCollisionShape::MakeSphere(HoseRadius), Query);
    const FVector Tip = bHandBlocked ? FMath::Lerp(Ground, HandHit.Location, 0.99) : Hand;

    float Length = RouteLength(Hose.Points);
    FVector Previous = Anchor;
    for (const FVector& Point : NewPoints)
    {
        Length += FVector::Distance(Previous, Point);
        Previous = Point;
    }
    Length += bSagClear ? FVector::Distance(Ground, Sag) + FVector::Distance(Sag, Hand) : FVector::Distance(Ground, Tip);
    if (Length > MaxLakeHoseLength || Hose.Points.Num() + NewPoints.Num() + 2 > MaxHosePoints)
    {
        UpdateSupplyHose();
        return;
    }

    if (!bRewound && (Distance >= SampleSpacing || NewPoints.Num() > 1))
    {
        for (const FVector& Point : NewPoints)
            Hose.Points.Add(Point);
    }
    Hose.Tail.Add(Ground);
    if (bSagClear)
        Hose.Tail.Add(Sag);
    Hose.Tail.Add(Tip);
    Hose.bBlocked = bHandBlocked;
    UpdateSupplyHose();
}

bool ABotanicusWaterReserveActor::ConnectToLake(const ABotanicusWaterSource& Lake, APawn& Holder, const FVector& LakeHit)
{
    if (!HasAuthority() || !IsLakeHoseHeldBy(Holder) || !Lake.IsLake())
        return false;

    UpdateHoseDeployment();
    if (Hose.Tail.IsEmpty())
        return false;

    FVector Center, Extent;
    Lake.GetActorBounds(true, Center, Extent);
    FVector End = LakeHit + (Center - LakeHit).GetSafeNormal2D() * 8;
    End.Z = Center.Z + Extent.Z + HoseClearance;
    const FVector Bank = Hose.Tail[0];
    FCollisionQueryParams Query(SCENE_QUERY_STAT(BotanicusLakeHoseConnect), true, this);
    Query.AddIgnoredActor(&Holder);
    Query.AddIgnoredActor(&Lake);
    if (FVector::DistSquared(Bank, End) > FMath::Square(300.0))
        return false;

    // Let the last span drape over the lip of the bank instead of running through it.
    TArray<FVector_NetQuantize10> Lead;
    Lead.Add(Hose.Points.Last());
    if (!Lead.Last().Equals(Bank, 0.1))
        Lead.Add(Bank);
    if (!ClearSpan(*GetWorld(), Bank, End, Query))
    {
        for (float Rise = 12.0f; Rise <= 96.0f; Rise += 12.0f)
        {
            const float Height = FMath::Max(Bank.Z, End.Z) + Rise;
            const FVector AboveBank(Bank.X, Bank.Y, Height);
            const FVector AboveWater(End.X, End.Y, Height);
            if (ClearSpan(*GetWorld(), Bank, AboveBank, Query)
                && ClearSpan(*GetWorld(), AboveBank, AboveWater, Query)
                && ClearSpan(*GetWorld(), AboveWater, End, Query))
            {
                Lead.Add(AboveBank);
                Lead.Add(AboveWater);
                break;
            }
        }
        if (Lead.Last().Equals(Bank, 0.1))
            return false;
    }
    Lead.Add(End);
    if (RouteLength(Hose.Points) + RouteLength(Lead) > MaxLakeHoseLength || Hose.Points.Num() + Lead.Num() - 1 > MaxHosePoints)
        return false;

    Hose.Points.Append(Lead.GetData() + 1, Lead.Num() - 1);
    ValidateHoseBends(*GetWorld(), Hose.Points, Query, 1, Hose.ConnectedBends);
    Hose.Tail.Reset();
    Hose.Holder = nullptr;
    Hose.bConnected = true;
    GetWorldTimerManager().ClearTimer(HoseTimer);
    UpdateSupplyHose();
    ForceNetUpdate();
    return true;
}

void ABotanicusWaterReserveActor::RestoreSupply(float Water, bool bConnected, const FVector& OldEnd, const TArray<FVector>& SavedRoute)
{
    StoredWater = FMath::Clamp(Water, 0.f, WaterCapacity);
    bSupplyInitialized = true;
    Hose = FBotanicusLakeHose();
    if (UsesLakeWater() && (bConnected || SavedRoute.Num() >= 2))
    {
        if (SavedRoute.Num() >= 2 && SavedRoute.Num() <= MaxHosePoints)
        {
            for (const FVector& Point : SavedRoute)
                Hose.Points.Add(Point);
        }
        else if (SavedRoute.IsEmpty() && !OldEnd.IsNearlyZero())
        {
            // Keep a legacy connection only if its old direct route is still clear.
            Hose.Points.Add(GetSupplyHoseJoint());
            Hose.Points.Add(OldEnd + FVector::UpVector * HoseClearance);
        }

        FCollisionQueryParams Query(SCENE_QUERY_STAT(BotanicusLakeHoseRestore), true, this);
        // The hose ends at the lake itself. Water collision is not an obstacle to that fitting.
        if (bConnected && !Hose.Points.IsEmpty())
        {
            for (TActorIterator<ABotanicusWaterSource> It(GetWorld()); It; ++It)
            {
                FVector Center, Extent;
                It->GetActorBounds(true, Center, Extent);
                if (It->IsLake() && FBox::BuildAABB(Center, Extent + FVector(16)).IsInside(Hose.Points.Last()))
                {
                    Query.AddIgnoredActor(*It);
                    break;
                }
            }
        }
        bool bClear = Hose.Points.Num() >= 2 && Hose.Points[0].Equals(GetSupplyHoseJoint(), 3.0)
            && RouteLength(Hose.Points) <= MaxLakeHoseLength + 1.0;
        for (int32 Index = 1; bClear && Index < Hose.Points.Num(); ++Index)
        {
            bClear = !Hose.Points[Index].ContainsNaN()
                && ClearSpan(*GetWorld(), Hose.Points[Index - 1], Hose.Points[Index], Query);
        }
        Hose.bConnected = bClear && bConnected;
        if (Hose.bConnected)
            ValidateHoseBends(*GetWorld(), Hose.Points, Query, 1, Hose.ConnectedBends);
        if (!bClear)
            Hose.Points.Reset();
    }
    UpdateSupplyVisual();
    UpdateSupplyHose();
}

TArray<FVector> ABotanicusWaterReserveActor::GetSavedHoseRoute() const
{
    TArray<FVector> Route(Hose.Points);
    if (Hose.Holder && !Route.IsEmpty() && !Hose.Tail.IsEmpty() && Route.Num() < MaxHosePoints
        && !Route.Last().Equals(Hose.Tail[0], 0.1))
    {
        Route.Add(Hose.Tail[0]);
    }
    return Route;
}

void ABotanicusWaterReserveActor::SupplyTransformUpdated(USceneComponent*, EUpdateTransformFlags, ETeleportType)
{
    if (HasAuthority() && !Hose.Points.IsEmpty() && !Hose.Points[0].Equals(GetSupplyHoseJoint(), 2.0))
    {
        ResetLakeHose();
        return;
    }
    UpdateSupplyHose();
}

void ABotanicusWaterReserveActor::UpdateHoseHolderPresentation()
{
    auto* Holder = Cast<ABotanicusCharacter>(Hose.Holder.Get());
    if (PresentedHoseHolder.Get() != Holder)
    {
        DestroyLocalHoseArm();
        if (auto* Previous = PresentedHoseHolder.Get())
            Previous->SetPresentedLakeHose(this, false);
        PresentedHoseHolder = Holder;
        if (Holder)
            Holder->SetPresentedLakeHose(this, true);
    }
}

void ABotanicusWaterReserveActor::CreateLocalHoseArm(ABotanicusCharacter& Holder)
{
    if (LocalHoseArm || !HoseArmsMesh)
        return;

    const FReferenceSkeleton& Skeleton = HoseArmsMesh->GetRefSkeleton();
    const int32 Upper = Skeleton.FindBoneIndex(TEXT("r-arm"));
    const int32 Forearm = Skeleton.FindBoneIndex(TEXT("r-forearm"));
    const int32 Hand = Skeleton.FindBoneIndex(TEXT("r-hand"));
    const int32 Left = Skeleton.FindBoneIndex(TEXT("l-arm"));
    const int32 IndexBase = Skeleton.FindBoneIndex(TEXT("r-index1"));
    const int32 PinkyBase = Skeleton.FindBoneIndex(TEXT("r-pinky1"));
    if (Upper == INDEX_NONE || Forearm == INDEX_NONE || Hand == INDEX_NONE || Left == INDEX_NONE
        || IndexBase == INDEX_NONE || PinkyBase == INDEX_NONE)
    {
        return;
    }

    LocalHoseArm = NewObject<UBotanicusHuntingArmsComponent>(&Holder, TEXT("HoseFirstPersonArm"));
    LocalHoseArm->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    LocalHoseArm->SetGenerateOverlapEvents(false);
    LocalHoseArm->SetCanEverAffectNavigation(false);
    LocalHoseArm->SetOnlyOwnerSee(true);
    LocalHoseArm->SetCastShadow(false);
    LocalHoseArm->SetSkinnedAssetAndUpdate(HoseArmsMesh);
    LocalHoseArm->BoundsBones = {Upper, Forearm, Hand};
    LocalHoseArm->RegisterComponent();

    const auto& LocalPose = Skeleton.GetRefBonePose();
    TArray<FTransform> Reference;
    Reference.SetNum(LocalPose.Num());
    for (int32 Bone = 0; Bone < LocalPose.Num(); ++Bone)
    {
        const int32 Parent = Skeleton.GetParentIndex(Bone);
        Reference[Bone] = Parent == INDEX_NONE ? LocalPose[Bone] : LocalPose[Bone] * Reference[Parent];
    }

    const FTransform& RefHand = Reference[Hand];
    const FVector Index = Reference[IndexBase].GetLocation();
    const FVector Pinky = Reference[PinkyBase].GetLocation();
    const FVector Palm = (Index + Pinky) * 0.5 - RefHand.GetLocation();
    const FVector Normal = FVector::CrossProduct(Palm, Index - Pinky).GetSafeNormal();
    const FQuat PalmBasis = FRotationMatrix::MakeFromXZ(Palm, Normal).ToQuat();
    const FQuat ContactRotation = FRotationMatrix::MakeFromXZ(FVector::ForwardVector, -FVector::RightVector).ToQuat();
    const FQuat Wrist = (ContactRotation * PalmBasis.Inverse() * RefHand.GetRotation()).GetNormalized();
    const FVector WristToPalm = RefHand.GetRotation().UnrotateVector(Palm * 0.54 + Normal * 1.15);
    const FVector Shoulder(12, 27, -28);
    const FVector PalmTarget(52, 18, -15);
    const FVector WristTarget = PalmTarget - Wrist.RotateVector(WristToPalm);
    const FVector UpperAxis = Reference[Forearm].GetLocation() - Reference[Upper].GetLocation();
    const FVector LowerAxis = RefHand.GetLocation() - Reference[Forearm].GetLocation();
    const FVector RestElbow = Shoulder + FVector(0.52, 0.18, -0.82).GetSafeNormal() * UpperAxis.Size();
    const FVector RestWrist = RestElbow + FVector(0.98, -0.12, 0.13).GetSafeNormal() * LowerAxis.Size();
    FVector SolvedElbow, SolvedWrist;
    AnimationCore::SolveTwoBoneIK(Shoulder, RestElbow, RestWrist, FVector(22, 32, -40),
        WristTarget, SolvedElbow, SolvedWrist, false, 1.0, 1.0);

    const FQuat UpperDelta = FQuat::FindBetweenVectors(UpperAxis, SolvedElbow - Shoulder);
    const FQuat LowerDelta = FQuat::FindBetweenVectors(LowerAxis, SolvedWrist - SolvedElbow);
    const FTransform PosedUpper(UpperDelta * Reference[Upper].GetRotation(), Shoulder, Reference[Upper].GetScale3D());
    const FTransform PosedForearm(LowerDelta * Reference[Forearm].GetRotation(), SolvedElbow, Reference[Forearm].GetScale3D());
    const FTransform PosedHand(Wrist, SolvedWrist, RefHand.GetScale3D());
    auto& Bones = LocalHoseArm->BoneSpaceTransforms;
    Bones[Upper] = PosedUpper.GetRelativeTransform(Reference[Skeleton.GetParentIndex(Upper)]);
    Bones[Forearm] = PosedForearm.GetRelativeTransform(PosedUpper);
    Bones[Hand] = PosedHand.GetRelativeTransform(PosedForearm);
    LocalHosePalm = SolvedWrist + Wrist.RotateVector(WristToPalm);
    Bones[Left].SetScale3D(FVector::ZeroVector);

    // Curl the right fingers about their own flex axes around the coupling.
    constexpr const TCHAR* Digits[] = { TEXT("thumb"), TEXT("index"), TEXT("middle"), TEXT("ring"), TEXT("pinky") };
    constexpr double Curl[] = {20, 34, 39, 44, 46};
    constexpr double Weight[] = {1.0, 0.82, 0.48};
    for (int32 Digit = 0; Digit < UE_ARRAY_COUNT(Digits); ++Digit)
    {
        int32 Chain[3];
        for (int32 Joint = 0; Joint < 3; ++Joint)
            Chain[Joint] = Skeleton.FindBoneIndex(*FString::Printf(TEXT("r-%s%d"), Digits[Digit], Joint + 1));
        if (Digit == 0 && Chain[0] == INDEX_NONE)
            Chain[0] = Skeleton.FindBoneIndex(TEXT("r-thumb1-"));
        for (int32 Joint = 0; Joint < 3; ++Joint)
        {
            const int32 Bone = Chain[Joint];
            if (Bone == INDEX_NONE)
                continue;
            const FTransform& Ref = Reference[Bone];
            const FVector Along = Joint < 2 && Chain[Joint + 1] != INDEX_NONE
                ? Reference[Chain[Joint + 1]].GetLocation() - Ref.GetLocation()
                : Ref.GetLocation() - Reference[Skeleton.GetParentIndex(Bone)].GetLocation();
            const FVector Flex = Ref.GetRotation().UnrotateVector(FVector::CrossProduct(Along, Normal).GetSafeNormal());
            Bones[Bone].SetRotation((LocalPose[Bone].GetRotation()
                * FQuat(Flex, FMath::DegreesToRadians(Curl[Digit] * Weight[Joint]))).GetNormalized());
        }
    }

    LocalHoseArm->MarkRefreshTransformDirty();
    LocalHoseArm->RefreshBoneTransforms();
}

void ABotanicusWaterReserveActor::DestroyLocalHoseArm()
{
    if (IsValid(LocalHoseArm))
        LocalHoseArm->DestroyComponent();
    LocalHoseArm = nullptr;
}

void ABotanicusWaterReserveActor::UpdateHoseEndVisual(float DeltaSeconds)
{
    const bool bHeld = IsValid(Hose.Holder.Get());
    const bool bShow = IsRealStation() && UsesLakeWater() && !Hose.Points.IsEmpty() && (bHeld || HasLooseLakeHose());
    HoseNozzle->SetVisibility(bShow, true);
    if (!bShow)
    {
        HoseNozzleLead->SetVisibility(false);
        VisualHoseHolder.Reset();
        PresentedHoseDropAt = -1.0;
        HoseTension = 0.f;
        bAnimatingHoseDrop = false;
        return;
    }
    if (!bHeld)
    {
        UpdateDroppedHoseVisual();
        return;
    }

    if (VisualHoseHolder.Get() != Hose.Holder.Get())
        HoseTension = 0.f;
    VisualHoseHolder = Hose.Holder.Get();
    PresentedHoseDropAt = -1.0;
    bAnimatingHoseDrop = false;

    const APawn& Holder = *Hose.Holder;
    auto* Character = Cast<ABotanicusCharacter>(Hose.Holder.Get());
    const USkeletalMeshComponent* Hands = Character ? Character->GetMesh() : nullptr;
    static const FName RightHand(TEXT("r-hand"));
    if (Character && (!Hands || !Hands->DoesSocketExist(RightHand)))
        Hands = Character->GetRobotMesh();

    FVector Grip = Hands && Hands->DoesSocketExist(RightHand)
        ? Hands->GetSocketLocation(RightHand) : GetLakeHoseHandGrip(Holder).GetLocation();
    FVector Axis = FRotator(FMath::Clamp(Holder.GetViewRotation().Pitch, -35.0, 40.0),
        Holder.GetViewRotation().Yaw, 0.0).Vector();
    const auto* Controller = Cast<APlayerController>(Holder.GetController());
    const bool bFirstPerson = Character && Character->IsLocallyControlled() && Controller
        && Controller->PlayerCameraManager && Controller->GetViewTarget() == Character && !Character->IsEmoteCameraInUse();
    if (bFirstPerson)
    {
        CreateLocalHoseArm(*Character);
        if (LocalHoseArm)
        {
            const FMinimalViewInfo& View = Controller->PlayerCameraManager->GetCameraCacheView();
            Axis = View.Rotation.Vector();
            LocalHoseArm->SetVisibility(true);
            LocalHoseArm->SetWorldLocationAndRotation(View.Location, View.Rotation);
            Grip = LocalHoseArm->GetComponentTransform().TransformPosition(LocalHosePalm);
        }
    }
    else if (LocalHoseArm)
    {
        LocalHoseArm->SetVisibility(false);
    }
    const FVector Rear = Grip - Axis * 8;
    HoseNozzle->SetWorldTransform(HoseSegment(Rear, Grip + Axis * 12, 7.5));

    const FVector Anchor = Hose.Tail.IsEmpty() ? FVector(Hose.Points.Last()) : FVector(Hose.Tail[0]);
    const bool bAtLastPoint = Anchor.Equals(Hose.Points.Last(), 5.0) && Hose.Points.Num() > 1;
    const FVector Previous = bAtLastPoint ? Hose.Points[Hose.Points.Num() - 2] : Hose.Points.Last();
    const FVector PullDirection = (Anchor - Previous).GetSafeNormal2D(UE_SMALL_NUMBER, (Rear - Anchor).GetSafeNormal2D());
    const float PullSpeed = FVector::DotProduct(Holder.GetVelocity(), PullDirection);
    const float MovementTension = FMath::GetMappedRangeValueClamped(FVector2f(50.f, 385.f), FVector2f(0.f, 1.f), PullSpeed);
    const float ReachTension = FMath::GetMappedRangeValueClamped(
        FVector2f(105.f, 175.f), FVector2f(0.f, 1.f), static_cast<float>(FVector::Distance(Anchor, Rear)));
    HoseTension = FMath::FInterpTo(HoseTension, FMath::Max(MovementTension, ReachTension), DeltaSeconds, 8.f);
    DrawHoseLead(Anchor, Rear, FMath::Lerp(30.f, 2.f, HoseTension), &Holder);
    HoseDropVisualRear = Rear;
    HoseDropVisualAxis = Axis;
}

void ABotanicusWaterReserveActor::UpdateDroppedHoseVisual()
{
    const FVector Rest = Hose.Points.Last();
    const FVector RestAxis = (GetLakeHosePickupLocation() - Rest).GetSafeNormal(UE_SMALL_NUMBER, GetActorForwardVector());
    const float Age = Hose.DroppedAt >= 0.0 ? FMath::Max(0.0, GetFaucetServerTime() - Hose.DroppedAt) : HoseDropDuration;
    bAnimatingHoseDrop = Age < HoseDropDuration;
    if (!bAnimatingHoseDrop)
    {
        VisualHoseHolder.Reset();
        HoseNozzleLead->SetVisibility(false);
        HoseNozzle->SetWorldTransform(HoseSegment(Rest, Rest + RestAxis * 20.0, 7.5));
        return;
    }

    if (PresentedHoseDropAt != Hose.DroppedAt)
    {
        PresentedHoseDropAt = Hose.DroppedAt;
        // Start from the grip each player actually saw, with the replicated pose as a fallback.
        if (!VisualHoseHolder.IsValid())
        {
            HoseDropVisualRear = Hose.DropRear;
            HoseDropVisualAxis = Hose.DropAxis;
        }
    }

    const float Alpha = Age / HoseDropDuration;
    const float Drift = FMath::SmoothStep(0.f, .85f, Alpha);
    const float Fall = FMath::SmoothStep(0.f, 1.f, Alpha);
    FVector Rear = FMath::Lerp(HoseDropVisualRear, Rest, Drift);
    Rear.Z = FMath::Lerp(HoseDropVisualRear.Z, Rest.Z, Fall);
    Rear = DrawHoseLead(Rest, Rear, FMath::Lerp(8.f, 30.f, Fall), VisualHoseHolder.Get());

    const float Tilt = FMath::SmoothStep(0.f, .8f, Alpha);
    const FVector StartAxis = HoseDropVisualAxis.GetSafeNormal(UE_SMALL_NUMBER, RestAxis);
    const FQuat DropRotation = FQuat::FindBetweenNormals(StartAxis, RestAxis);
    const FVector Axis = FQuat::Slerp(FQuat::Identity, DropRotation, Tilt).RotateVector(StartAxis);
    HoseNozzle->SetWorldTransform(HoseSegment(Rear, Rear + Axis * 20.0, 7.5));
}

FVector ABotanicusWaterReserveActor::DrawHoseLead(const FVector& Anchor, const FVector& Tip, float Sag,
    const APawn* IgnoredHolder)
{
    FCollisionQueryParams Query(SCENE_QUERY_STAT(BotanicusHoseLead), true, this);
    Query.AddIgnoredActor(IgnoredHolder);
    TArray<FTransform> Segments;
    Segments.Reserve(HoseLeadSegments);

    const auto BuildSpan = [&](const FVector& End, float Droop)
    {
        Segments.Reset();
        FVector Last = Anchor;
        for (int32 Segment = 1; Segment <= HoseLeadSegments; ++Segment)
        {
            const float Along = static_cast<float>(Segment) / HoseLeadSegments;
            const FVector Point = FMath::Lerp(Anchor, End, Along) - FVector::UpVector * (4.f * Along * (1.f - Along) * Droop);
            if (Droop > 0.f && !ClearSpan(*GetWorld(), Last, Point, Query))
                return false;
            Segments.Add(HoseSegment(Last, Point, 2 * HoseRadius));
            Last = Point;
        }
        return true;
    };

    FVector End = Tip;
    const float SafeSag = FMath::Min(Sag, static_cast<float>(FMath::Max(0.0, Tip.Z - Anchor.Z) * .23));
    if (SafeSag < .5f || (!BuildSpan(Tip, SafeSag) && !BuildSpan(Tip, SafeSag * .4f)))
    {
        FHitResult Hit;
        if (GetWorld()->SweepSingleByChannel(Hit, Anchor, Tip, FQuat::Identity, ECC_Visibility,
            FCollisionShape::MakeSphere(HoseRadius), Query))
        {
            End = Hit.Location;
        }
        if (Anchor.Equals(End, .2))
        {
            HoseNozzleLead->SetVisibility(false);
            return Anchor;
        }
        BuildSpan(End, 0.f);
    }

    if (HoseNozzleLead->GetInstanceCount() == HoseLeadSegments)
        HoseNozzleLead->BatchUpdateInstancesTransforms(0, Segments, true, true);
    else
        HoseNozzleLead->AddInstances(Segments, false, true, false);
    HoseNozzleLead->SetVisibility(true);
    return End;
}

void ABotanicusWaterReserveActor::BuildLooseHoseRoute(TArray<FVector>& Route)
{
    TArray<FVector> Guides;
    Guides.Reserve(Hose.Points.Num() + 1);
    for (const FVector& Point : Hose.Points)
        Guides.Add(Point);
    if (!Hose.Tail.IsEmpty() && !Guides.Last().Equals(Hose.Tail[0], .05))
        Guides.Add(Hose.Tail[0]);

    // Only the section changed by the hand or by rewinding needs new collision checks.
    int32 Shared = 0;
    while (Shared < Guides.Num() && Shared < LooseHoseGuides.Num() && Guides[Shared] == LooseHoseGuides[Shared])
        ++Shared;
    if (Shared != Guides.Num() || Shared != LooseHoseGuides.Num())
    {
        FCollisionQueryParams Query(SCENE_QUERY_STAT(BotanicusLooseHoseBend), true, this);
        Query.AddIgnoredActor(Hose.Holder.Get());
        ValidateHoseBends(*GetWorld(), Guides, Query, FMath::Max(1, Shared - 1), LooseHoseBends);
        LooseHoseGuides = MoveTemp(Guides);
    }
    BuildRoundedHoseRoute(LooseHoseGuides, LooseHoseBends, Route);
}

void ABotanicusWaterReserveActor::UpdateSupplyHose()
{
    if (Hose.bConnected)
        BuildRoundedHoseRoute(Hose.Points, Hose.ConnectedBends, RoundedLakeRoute);
    else
        RoundedLakeRoute.Reset();
    RefreshLakeFlowRoute();
    if (GetNetMode() == NM_DedicatedServer)
        return;

    UpdateHoseHolderPresentation();
    UpdateHoseEndVisual();
    const bool bShow = IsRealStation() && UsesLakeWater() && (Hose.bConnected || Hose.Holder || HasLooseLakeHose())
        && !Hose.Points.IsEmpty();
    SupplyHoseCollar->SetVisibility(bShow);
    SupplyHose->ClearInstances();
    SupplyHoseJoints->ClearInstances();
    if (!bShow)
        return;

    TArray<FVector> LooseRoute;
    if (!Hose.bConnected)
        BuildLooseHoseRoute(LooseRoute);
    const TArray<FVector>& Route = Hose.bConnected ? RoundedLakeRoute : LooseRoute;
    SupplyHoseCollar->SetWorldTransform(HoseSegment(GetSupplyConnectionLocation(), Route[0], 6.0f));
    TArray<FTransform> Segments;
    TArray<FTransform> Joints;
    Segments.Reserve(Route.Num() - 1);
    Joints.Reserve(Route.Num() - 1);
    for (int32 Index = 1; Index < Route.Num(); ++Index)
    {
        Segments.Add(HoseSegment(Route[Index - 1], Route[Index], 2 * HoseRadius));
        Joints.Emplace(FQuat::Identity, Route[Index], FVector(2 * HoseRadius * 0.01));
    }
    SupplyHose->AddInstances(Segments, false, true, false);
    SupplyHoseJoints->AddInstances(Joints, false, true, false);
}
