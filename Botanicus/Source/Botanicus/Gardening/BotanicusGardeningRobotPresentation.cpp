#include "Gardening/BotanicusGardeningRobot.h"
#include "Gardening/BotanicusRobotFaceComponent.h"
#include "Gardening/BotanicusWaterRobotAnimInstance.h"
#include "NiagaraComponent.h"
#include "Gardening/BotanicusGardeningRobotBase.h"
#include "Growing/BotanicusPlantPotActor.h"
#include "Growing/BotanicusAutomaticWatering.h"
#include "GameFramework/WorldSettings.h"
#include "Visuals/BotanicusReservoirVisualComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Components/StaticMeshComponent.h"
#include "Components/CapsuleComponent.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimInstance.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameStateBase.h"
#include "AIController.h"
#include "NavigationSystem.h"
#include "Engine/World.h"

void ABotanicusGardeningRobot::SetupAnimatedVisual()
{
    static const FSoftObjectPath V2Path(TEXT("/Game/Botanicus/Items/RobotAroseurV2/Robot.Robot"));
    static const FSoftObjectPath LegacyPath(TEXT("/Game/Botanicus/Items/robot_aroseur/rig.rig"));
    // An existing Blueprint or placed instance may still serialize the original mesh reference.
    bUsingV2Visual = RobotSkeletalMesh.ToSoftObjectPath() == V2Path || RobotSkeletalMesh.ToSoftObjectPath() == LegacyPath;
    const bool bV2 = bUsingV2Visual;
    auto* Asset = bV2 ? Cast<USkeletalMesh>(V2Path.TryLoad()) : RobotSkeletalMesh.LoadSynchronous();
    if (!Asset)
        return;

    auto* Visual = GetMesh();
    if (Visual->GetSkeletalMeshAsset() != Asset)
        Visual->SetSkeletalMesh(Asset);
    if (bV2)
    {
        const float V2Scale = .28f * FMath::Max(.1f, RobotSizeMultiplier);
        const FVector Feet(0, 0, -GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight());
        const FRotator Facing(0, -90, 0);
        Visual->SetRelativeTransform(FTransform(Facing, Feet, FVector(V2Scale)));
        Visual->EmptyOverrideMaterials();
        CacheInitialMeshOffset(Feet, Facing);
    }
    // Preserve the component transform authored in the Blueprint, including network smoothing's base offset.
    // A simulated proxy may already include an initial smoothing displacement in BeginPlay.
    const auto* Authored=GetLocalRole()==ROLE_SimulatedProxy ? GetClass()->GetDefaultObject<ABotanicusGardeningRobot>()->GetMesh() : Visual;
    if (!bV2) CacheInitialMeshOffset(Authored->GetRelativeLocation(),Authored->GetRelativeRotation());
    GetCharacterMovement()->SetUpdateNavAgentWithOwnersCollisions(true);
    GetCharacterMovement()->UpdateNavAgent(*GetCapsuleComponent());
    Visual->SetCollisionEnabled(ECollisionEnabled::NoCollision);Visual->SetGenerateOverlapEvents(false);Visual->SetCanEverAffectNavigation(false);
    Visual->SetVisibility(true);Visual->SetHiddenInGame(false);Visual->SetSimulatePhysics(false);
    Visual->VisibilityBasedAnimTickOption=EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
    auto Attachment=[&](FName Bone,FVector Position,FVector Scale)
    {
        const auto& Ref=Asset->GetRefSkeleton();int32 Index=Ref.FindBoneIndex(Bone);FTransform Frame=FTransform::Identity;
        if(Index>=0)
        {
            Frame=Ref.GetRefBonePose()[Index];int32 Parent=Ref.GetParentIndex(Index);
            while(Parent>=0){Frame*=Ref.GetRefBonePose()[Parent];Parent=Ref.GetParentIndex(Parent);}
        }
        return FTransform(Frame.GetRotation().Inverse(),Frame.InverseTransformPosition(Position),Scale/Frame.GetScale3D());
    };
    if (bV2)
    {
        if (Visual->GetAnimClass() != UBotanicusWaterRobotAnimInstance::StaticClass() || Visual->GetAnimationMode() != EAnimationMode::AnimationBlueprint)
            Visual->SetAnimInstanceClass(UBotanicusWaterRobotAnimInstance::StaticClass());
        static const FName TankBone(TEXT("base"));
        if (Visual->DoesSocketExist(TankBone))
        {
            if (WaterTankMount->GetAttachParent() != Visual || WaterTankMount->GetAttachSocketName() != TankBone)
                WaterTankMount->AttachToComponent(Visual, FAttachmentTransformRules::KeepRelativeTransform, TankBone);
            WaterTankMount->SetRelativeTransform(Attachment(TankBone, FVector::ZeroVector, FVector::OneVector));
            WaterTankPivot->SetRelativeTransform(FTransform(FQuat::Identity, V2ReservoirCenter, V2ReservoirScale));
            Body->SetRelativeTransform(FTransform::Identity);
            ReservoirVisual->Configure(Body, false);
            Body->SetHiddenInGame(false, true);
            Body->SetVisibility(true);
            // Show the Blueprint caps with the tank, while leaving the unused station gauge hidden.
            for (const auto& Part : ReservoirVisual->GetAttachChildren())
                if (auto* Cap = Cast<UStaticMeshComponent>(Part.Get()))
                    Cap->SetVisibility(true);
        }
        else
        {
            Body->SetVisibility(false, true);
            Body->SetHiddenInGame(true, true);
            ReservoirVisual->SetReservoirVisible(false);
        }

        // Only the particle emitter follows the hose. The existing gameplay trace keeps its fixed origin.
        static const FName HoseTip(TEXT("hose24"));
        if (Visual->DoesSocketExist(HoseTip))
            Stream->AttachToComponent(Visual, FAttachmentTransformRules::SnapToTargetNotIncludingScale, HoseTip);
        if (RobotFace)
            RobotFace->Configure(Visual, true);
        OnRep_Water();
        return;
    }
    if(auto* AnimClass=RobotAnimationBlueprint.LoadSynchronous())if(Visual->GetAnimClass()!=AnimClass)Visual->SetAnimInstanceClass(AnimClass);
    if(Visual->DoesSocketExist(ReservoirSocket))
    {
        // Only the hidden calibration mount is recomputed. The authored pivot transform is never reset.
        if(WaterTankMount->GetAttachParent()!=Visual || WaterTankMount->GetAttachSocketName()!=ReservoirSocket)
            WaterTankMount->AttachToComponent(Visual,FAttachmentTransformRules::KeepRelativeTransform,ReservoirSocket);
        WaterTankMount->SetRelativeTransform(Attachment(ReservoirSocket,FVector::ZeroVector,FVector::OneVector));
        if(Body->GetAttachParent()!=WaterTankPivot)Body->AttachToComponent(WaterTankPivot,FAttachmentTransformRules::KeepRelativeTransform);
        ReservoirVisual->Configure(Body,false);Body->SetVisibility(true,false);Body->SetHiddenInGame(false,false);
    }
    else {Body->SetVisibility(false,false);Body->SetHiddenInGame(true,false);ReservoirVisual->SetReservoirVisible(false);}
    if(Visual->DoesSocketExist(OutletSocket))
    {WaterOutlet->AttachToComponent(Visual,FAttachmentTransformRules::SnapToTargetIncludingScale,OutletSocket);WaterOutlet->SetRelativeTransform(Attachment(OutletSocket,OutletMeshSpacePosition,FVector::OneVector));}
    if(RobotFace)RobotFace->Configure(Visual);
    OnRep_Water();
}
double ABotanicusGardeningRobot::PresentationNow() const
{
    if(!GetWorld())return 0;const auto* G=GetWorld()->GetGameState();return G?G->GetServerWorldTimeSeconds():GetWorld()->GetTimeSeconds();
}
float ABotanicusGardeningRobot::AnimationDuration(const TSoftObjectPtr<UAnimSequence>& Reference) const
{
    auto* A=Reference.LoadSynchronous();return A?A->GetPlayLength()/FMath::Max(.01f,FMath::Abs(A->RateScale)):0;
}
void ABotanicusGardeningRobot::SetActivity(EBotanicusRobotActivity Activity,float Duration,float AnimationStart)
{
    if(!HasAuthority())return;
    Presentation.Activity=Activity;Presentation.StartedAt=PresentationNow();Presentation.Duration=Duration;Presentation.AnimationStart=AnimationStart;
    const double RealNow = GetWorld()->GetRealTimeSeconds();
    if (Activity == EBotanicusRobotActivity::StoppingForWater || Activity == EBotanicusRobotActivity::AimingAtPlant ||
        Activity == EBotanicusRobotActivity::PreparingWater)
    {
        const float Dilation = FMath::Max(0.01f, GetWorld()->GetWorldSettings()->GetEffectiveTimeDilation());
        WateringPhaseDeadline = RealNow + FMath::Max(FMath::Max(1.f, WateringStartTimeout), Duration / Dilation + 0.5f);
    }
    if (Activity == EBotanicusRobotActivity::Watering) LastWaterTransfer = RealNow;
    ForceNetUpdate();OnRep_Activity();
}
void ABotanicusGardeningRobot::OnRep_Activity()
{
    const auto A=Presentation.Activity;
    const bool bCentering = A == EBotanicusRobotActivity::CenteringAtDock;
    const bool bDockManeuver = bCentering || A == EBotanicusRobotActivity::StoppingAtDock ||
        A == EBotanicusRobotActivity::TurningAtDock || A == EBotanicusRobotActivity::ReversingToDock ||
        A == EBotanicusRobotActivity::LeavingDock;
    const bool bControlled = bDockManeuver || A == EBotanicusRobotActivity::WhipBump || A == EBotanicusRobotActivity::AimingAtPlant;
    SetActorTickEnabled(HasAuthority() && bControlled && A != EBotanicusRobotActivity::StoppingAtDock);
    if (HasAuthority())
    {
        auto* Movement = GetCharacterMovement();
        Movement->bOrientRotationToMovement = bCentering || (!bControlled && A != EBotanicusRobotActivity::Docked);
        if (bDockManeuver && !AvoidanceBeforeDockManeuver.IsSet())
        {
            AvoidanceBeforeDockManeuver = Movement->bUseRVOAvoidance;
            Movement->SetAvoidanceEnabled(false);
        }
        else if (!bDockManeuver && AvoidanceBeforeDockManeuver.IsSet())
        {
            Movement->SetAvoidanceEnabled(AvoidanceBeforeDockManeuver.GetValue());
            AvoidanceBeforeDockManeuver.Reset();
        }
        if (!bControlled)
            Movement->MaxWalkSpeed = Config.MovementSpeed;
        if (bControlled)
        {
            DockLastProgress = GetWorld()->GetTimeSeconds();
            DockLastPosition = GetActorLocation();
        }
    }
    if(HasActorBegunPlay())UpdateCosmetics();
}
bool ABotanicusGardeningRobot::GetDockApproach(FVector& Point) const
{
    if(!Base || !Base->IsStationAvailable())return false;
    const FVector Desired = GetDockCenterPoint(Base->ApproachLocation());
    auto* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
    FNavLocation Ground;
    if (!Nav || !Nav->ProjectPointToNavigation(Desired, Ground, FVector(35, 35, 150), &GetNavAgentPropertiesRef()))
        return false;

    const float DistanceInFront = FVector::DotProduct(Ground.Location - Base->DockLocation(), Base->DockForward());
    if (DistanceInFront < 2.f * GetCapsuleComponent()->GetScaledCapsuleRadius())
        return false;

    Point = Ground.Location;
    return true;
}
FVector ABotanicusGardeningRobot::GetDockCenterPoint(const FVector& Approach) const
{
    const FVector Forward = Base->DockForward();
    const FVector Dock = Base->DockLocation();
    const float MinimumDistance = 2.f * GetCapsuleComponent()->GetScaledCapsuleRadius() + 10.f;
    const double DistanceInFront = FMath::Max(double(MinimumDistance), FVector::DotProduct(Approach - Dock, Forward));
    FVector Center = Dock + Forward * DistanceInFront;
    Center.Z = Approach.Z;
    return Center;
}
bool ABotanicusGardeningRobot::DockLaneClear(const FVector& To) const
{
    // Check above the low charging pad. CharacterMovement still sweeps and steps over the real pad below.
    const float Lift=FMath::Min(20.f,GetCharacterMovement()->MaxStepHeight);
    FCollisionQueryParams Q(SCENE_QUERY_STAT(RobotDockLane),false,this);FHitResult H;
    const auto* C=GetCapsuleComponent();const auto Shape=FCollisionShape::MakeCapsule(C->GetScaledCapsuleRadius(),C->GetScaledCapsuleHalfHeight()-.5f);
    return !GetWorld()->SweepSingleByChannel(H,GetActorLocation()+FVector(0,0,Lift),To+FVector(0,0,Lift),FQuat::Identity,ECC_Pawn,Shape,Q);
}
void ABotanicusGardeningRobot::FailDocking()
{
    ReleaseTarget();
    GetCharacterMovement()->StopMovementImmediately();
    // A failed departure can leave the capsule seated on the pad and still able to recharge.
    const bool bOnPad = IsAtDockPosition();
    if (bOnPad)
        SetActorRotation(FRotator(0, Base->DockForward().Rotation().Yaw, 0));
    State = EBotanicusGardeningState::Blocked;
    NextSearch = GetWorld()->GetTimeSeconds() + Config.UnreachableRetrySeconds;
    SetActivity(bOnPad ? EBotanicusRobotActivity::Docked : EBotanicusRobotActivity::None);
}
void ABotanicusGardeningRobot::BeginWaterPreparation()
{
    Presentation.WateringCompletedAt=-1;
    if(auto* AI=Cast<AAIController>(GetController()))AI->StopMovement();GetCharacterMovement()->StopMovementImmediately();
    SetActivity(EBotanicusRobotActivity::StoppingForWater,bUsingV2Visual ? 0.f : StopRunDuration());
}
void ABotanicusGardeningRobot::FinishWatering(bool bReturn,bool bRetry)
{
    const auto A=Presentation.Activity;bReturnAfterFinish=bReturn;
    auto* Arm=GetWaterArmAnimation().LoadSynchronous();const float Length=Arm?Arm->GetPlayLength():0;
    const float Rate=Arm?FMath::Max(.01f,FMath::Abs(Arm->RateScale)):1;
    float Deployed = 0.f;
    if (A == EBotanicusRobotActivity::PreparingWater)
        Deployed = FMath::Clamp(float(PresentationNow() - Presentation.StartedAt) * Rate, 0.f, Length);
    else if (A == EBotanicusRobotActivity::Watering)
        Deployed = Length;
    const float Position = bUsingV2Visual ? Deployed : Length - Deployed;
    bRetryAfterFinish = bRetry;
    if (!bRetry) ReleaseTarget();
    State=EBotanicusGardeningState::SearchingPlant;
    SetActivity(EBotanicusRobotActivity::FinishingWater,Deployed/Rate,Position);
}
bool ABotanicusGardeningRobot::UpdateActivity(double Now)
{
    const auto A=Presentation.Activity;const double Age=PresentationNow()-Presentation.StartedAt;
    const bool bPrepare=A==EBotanicusRobotActivity::StoppingForWater || A==EBotanicusRobotActivity::AimingAtPlant || A==EBotanicusRobotActivity::PreparingWater;
    if(bPrepare)
    {
        FBotanicusAutomaticWateringNeed Need;
        const bool bCanContinue = CanAfford(ReturnPathLength, 0);
        if(!bEnabled || !Base || !Base->IsStationAvailable() || !Target || !BotanicusAutomaticWatering::Read(Target,TargetSlot,1.f /* species maximum */,Need) || Need.Current>=Need.Target-KINDA_SMALL_NUMBER || CurrentWater<=KINDA_SMALL_NUMBER || !bCanContinue)
        {FinishWatering(!bCanContinue || CurrentWater<=KINDA_SMALL_NUMBER);return true;}
        WaterTarget=Need.SoilPoint;
        if (!IsWithinWateringReach(WaterTarget))
        {
            RecoverWatering(TEXT("plant out of reach during preparation"));
            return true;
        }
        if (GetWorld()->GetRealTimeSeconds() >= WateringPhaseDeadline)
        {
            RecoverWatering(TEXT("watering preparation timed out"));
            return true;
        }
    }
    if(A==EBotanicusRobotActivity::StoppingForWater && Age>=Presentation.Duration)
        SetActivity(EBotanicusRobotActivity::AimingAtPlant,3);
    else if(A==EBotanicusRobotActivity::PreparingWater && Age>=Presentation.Duration)
    {
        if (!HasWaterLine(WaterTarget))
        {
            RecoverWatering(TEXT("water line blocked with arm deployed"));
            return true;
        }
        State=EBotanicusGardeningState::Watering;SetActivity(EBotanicusRobotActivity::Watering);
    }
    else if(A==EBotanicusRobotActivity::FinishingWater && Age>=Presentation.Duration)
    {
        SetActivity(EBotanicusRobotActivity::None);
        const bool bRetry = bRetryAfterFinish;
        bRetryAfterFinish = false;
        if (bRetry && bEnabled && Battery > 0) RetryWateringApproach();
        else if(bEnabled && Battery>0){if(bReturnAfterFinish)ReturnToBase();else{State=EBotanicusGardeningState::SearchingPlant;NextSearch=Now;}}
        else State=Battery<=0?EBotanicusGardeningState::Blocked:EBotanicusGardeningState::Inactive;
    }
    else if(A==EBotanicusRobotActivity::StoppingAtDock && Age>=Presentation.Duration)
    {
        if(!Base || !Base->IsStationAvailable()){FailDocking();return true;}
        SetActivity(EBotanicusRobotActivity::TurningAtDock,5);
    }
    if(A==EBotanicusRobotActivity::CenteringAtDock || A==EBotanicusRobotActivity::TurningAtDock ||
        A==EBotanicusRobotActivity::ReversingToDock || A==EBotanicusRobotActivity::LeavingDock)
    {
        if(!Base || !Base->IsStationAvailable() || Battery<=0 || !bEnabled || Age>Presentation.Duration+2){FailDocking();return true;}
    }
    return A!=EBotanicusRobotActivity::None && A!=EBotanicusRobotActivity::Watering && A!=EBotanicusRobotActivity::ApproachingDock && A!=EBotanicusRobotActivity::Docked;
}
void ABotanicusGardeningRobot::Tick(float Dt)
{
    Super::Tick(Dt);
    if(HasAuthority() && Presentation.Activity==EBotanicusRobotActivity::WhipBump){UpdateWhipBump();return;}
    if(!HasAuthority() || !Base || !Base->IsStationAvailable() || Carrier)return;
    const auto A=Presentation.Activity;
    if(A==EBotanicusRobotActivity::AimingAtPlant)
    {
        const float Yaw=(WaterTarget-GetActorLocation()).Rotation().Yaw;
        const float Next=FMath::FixedTurn(GetActorRotation().Yaw,Yaw,DockTurnSpeed*Dt);SetActorRotation(FRotator(0,Next,0));
        if (FMath::Abs(FMath::FindDeltaAngleDegrees(Next, Yaw)) <= 5.f)
        {
            SetActorRotation(FRotator(0, Yaw, 0));
            SetActivity(EBotanicusRobotActivity::PreparingWater, AnimationDuration(GetWaterArmAnimation()));
        }
        return;
    }
    const FVector Forward = Base->DockForward();
    auto TurnTo = [this, Dt](const FVector& Direction)
    {
        const float GoalYaw = Direction.Rotation().Yaw;
        const float Yaw = FMath::FixedTurn(GetActorRotation().Yaw, GoalYaw, DockTurnSpeed * Dt);
        SetActorRotation(FRotator(0, Yaw, 0));
        return FMath::Abs(FMath::FindDeltaAngleDegrees(Yaw, GoalYaw)) < 1.f;
    };

    if (A == EBotanicusRobotActivity::TurningAtDock)
    {
        if (TurnTo(Forward))
        {
            SetActorRotation(FRotator(0, Forward.Rotation().Yaw, 0));
            DockDestination = Base->DockLocation() + FVector(0, 0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
            if (!DockLaneClear(DockDestination))
            {
                FailDocking();
                return;
            }
            SetActivity(EBotanicusRobotActivity::ReversingToDock, 12.f);
        }
        return;
    }

    const bool bCentering = A == EBotanicusRobotActivity::CenteringAtDock;
    const bool bReversing = A == EBotanicusRobotActivity::ReversingToDock;
    if (!bCentering && !bReversing && A != EBotanicusRobotActivity::LeavingDock)
        return;

    auto* Movement = GetCharacterMovement();
    FVector Delta = DockDestination - GetActorLocation();
    Delta.Z = 0;
    const float Distance = Delta.Size();
    const float DistanceAlongLane = FVector::DotProduct(-Delta, Forward);
    if (bReversing && DistanceAlongLane <= DockPositionTolerance)
    {
        if (Distance > 2.f * DockPositionTolerance || !IsAtDockPosition())
        {
            FailDocking();
            return;
        }
        Movement->StopMovementImmediately();
        State = GetDockedState();
        SetActivity(EBotanicusRobotActivity::Docked);
        return;
    }

    if (Distance <= DockPositionTolerance)
    {
        Movement->StopMovementImmediately();
        if (bCentering)
        {
            // Face the station before the separate, stationary half-turn.
            if (TurnTo(-Forward))
                SetActivity(EBotanicusRobotActivity::StoppingAtDock, bUsingV2Visual ? 0.f : StopRunDuration());
        }
        else
        {
            const FVector Next = PendingDestination;
            const auto NextState = PendingState;
            SetActivity(EBotanicusRobotActivity::None);
            if (!Navigate(Next, NextState))
                FailDocking();
        }
        return;
    }

    Movement->MaxWalkSpeed = FMath::Clamp(Distance * 2.f, 8.f, FMath::Max(8.f, DockSpeed));
    AddMovementInput(bReversing ? -Forward : Delta / Distance, 1, true);
    if (FVector::Dist2D(DockDestination, DockLastPosition) > Distance + 2.f)
    {
        DockLastPosition = GetActorLocation();
        DockLastProgress = GetWorld()->GetTimeSeconds();
    }
    if (GetWorld()->GetTimeSeconds() - DockLastProgress > 3.f)
        FailDocking();
}
