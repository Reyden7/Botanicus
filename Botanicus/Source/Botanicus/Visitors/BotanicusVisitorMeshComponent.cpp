#include "Visitors/BotanicusVisitorMeshComponent.h"
#include "Visitors/BotanicusVisitorCharacter.h"
#include "Sales/BotanicusCashRegisterActor.h"
#include "Sales/Checkout/BotanicusCheckoutScanner.h"
#include "GameFramework/GameStateBase.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "TwoBoneIK.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"

namespace
{
    // The Alien1 and Lavande atlases use the same mouth order.
    enum EMouthIndex : int32
    {
        Neutral, Smile, Frown, OpenA, OpenE, RoundO, RoundU, ClosedM
    };
}

void UBotanicusVisitorMeshComponent::PlayFacialSpeech(const FString& Line)
{
    if (Line == FacialSpeechLine || GetNetMode() == NM_DedicatedServer)
    {
        return;
    }
    FacialSpeechLine = Line;
    SpeechPoses.Reset();
    SpeechPoseIndex = 0;
    if (Line.IsEmpty() || GetBoneIndex(TEXT("Mouth")) == INDEX_NONE)
    {
        return;
    }

    float Duration = 0.f;
    auto AddPose = [&](int32 Index, float Hold)
    {
        Duration += Hold;
        if (!SpeechPoses.IsEmpty() && SpeechPoses.Last().Index == Index)
        {
            SpeechPoses.Last().End = Duration;
        }
        else
        {
            SpeechPoses.Add({Index, Duration});
        }
    };

    const FString Lower = Line.ToLower();
    const FString WideVowels = TEXT("aàâäiîïy");
    const FString MidVowels = TEXT("eéèêë");
    for (int32 I = 0; I < Lower.Len(); ++I)
    {
        const TCHAR Letter = Lower[I];
        if (Letter == TEXT('o') && Lower.IsValidIndex(I + 1) && Lower[I + 1] == TEXT('u'))
        {
            AddPose(RoundU, .13f);
            ++I;
        }
        else if (WideVowels.Contains(FString::Chr(Letter)))
        {
            AddPose(OpenA, .12f);
        }
        else if (MidVowels.Contains(FString::Chr(Letter)))
        {
            AddPose(OpenE, .115f);
        }
        else if (Letter == TEXT('o') || Letter == TEXT('ô'))
        {
            AddPose(RoundO, .125f);
        }
        else if (Letter == TEXT('u') || Letter == TEXT('ù') || Letter == TEXT('û'))
        {
            AddPose(RoundU, .12f);
        }
        else if (Letter == TEXT('m') || Letter == TEXT('p') || Letter == TEXT('b'))
        {
            AddPose(ClosedM, .08f);
        }
        else if (FChar::IsAlnum(Letter))
        {
            AddPose(OpenE, .052f);
        }
        else
        {
            AddPose(Neutral, FChar::IsWhitespace(Letter) ? .045f : .11f);
        }
    }

    const float Scale = Duration > 3.1f ? 3.1f / Duration : 1.f;
    for (FMouthPose& Pose : SpeechPoses)
    {
        Pose.End *= Scale;
    }
    SpeechStartedAt = GetWorld()->GetTimeSeconds();
}

void UBotanicusVisitorMeshComponent::FinalizeBoneTransform()
{
    // Before the engine flips the pose buffers: the authored animation and its
    // cached local pose remain untouched. No component/actor Tick is introduced.
    if (bNeedToFlipSpaceBaseBuffers)
    {
        ApplyLocomotionBlend();
        ApplyVisitorGaze();
    }
    Super::FinalizeBoneTransform();
}

void UBotanicusVisitorMeshComponent::BeginLocomotionBlend()
{
    if (!GetWorld())
    {
        return;
    }
    const TArray<FTransform> AuthoredPose = GetBoneSpaceTransforms();
    LocomotionBlendSource = BlendedLocalPose.IsEmpty() ? AuthoredPose : MoveTemp(BlendedLocalPose);
    LocomotionBlendStartedAt = GetWorld()->GetTimeSeconds();
}

void UBotanicusVisitorMeshComponent::ApplyLocomotionBlend()
{
    if (LocomotionBlendSource.IsEmpty() || !GetWorld() || !GetSkeletalMeshAsset())
    {
        return;
    }

    auto& Pose = GetEditableComponentSpaceTransforms();
    constexpr double BlendSeconds = .18;
    const double Age = GetWorld()->GetTimeSeconds() - LocomotionBlendStartedAt;
    if (Age >= BlendSeconds || Pose.Num() != LocomotionBlendSource.Num())
    {
        LocomotionBlendSource.Reset();
        BlendedLocalPose.Reset();
        return;
    }

    const float Weight = FMath::SmoothStep(0.0, BlendSeconds, Age);
    const FReferenceSkeleton& Skeleton = GetSkeletalMeshAsset()->GetRefSkeleton();
    BlendedLocalPose.SetNumUninitialized(Pose.Num());
    for (int32 Bone = 0; Bone < Pose.Num(); ++Bone)
    {
        const int32 Parent = Skeleton.GetParentIndex(Bone);
        const FTransform Local = Parent == INDEX_NONE ? Pose[Bone] : Pose[Bone].GetRelativeTransform(Pose[Parent]);
        BlendedLocalPose[Bone].Blend(LocomotionBlendSource[Bone], Local, Weight);
    }
    for (int32 Bone = 0; Bone < Pose.Num(); ++Bone)
    {
        const int32 Parent = Skeleton.GetParentIndex(Bone);
        Pose[Bone] = Parent == INDEX_NONE ? BlendedLocalPose[Bone] : BlendedLocalPose[Bone] * Pose[Parent];
    }
}

void UBotanicusVisitorMeshComponent::RotateSubtree(int32 BoneIndex,const FQuat& Delta)
{
    auto& Pose=GetEditableComponentSpaceTransforms();
    if(!Pose.IsValidIndex(BoneIndex) || !GetSkeletalMeshAsset()) return;
    const auto& Skeleton=GetSkeletalMeshAsset()->GetRefSkeleton();
    const FVector Pivot=Pose[BoneIndex].GetTranslation();
    for(int32 I=BoneIndex;I<Pose.Num();++I)
    {
        if(I!=BoneIndex && !Skeleton.BoneIsChildOf(I,BoneIndex)) continue;
        Pose[I].SetTranslation(Pivot+Delta.RotateVector(Pose[I].GetTranslation()-Pivot));
        Pose[I].SetRotation((Delta*Pose[I].GetRotation()).GetNormalized());
    }
}

void UBotanicusVisitorMeshComponent::ApplyVisitorGaze()
{
    auto* Visitor=Cast<ABotanicusVisitorCharacter>(GetOwner());
    UWorld* World=GetWorld();
    if(!Visitor || !World || World->GetNetMode()==NM_DedicatedServer || !bVisitorGazeEnabled || !GetSkeletalMeshAsset()) return;
    int32 HeadIndex=GetBoneIndex(TEXT("head"));
    const bool bAlienFace = HeadIndex == INDEX_NONE;
    if (bAlienFace)
    {
        HeadIndex = GetBoneIndex(TEXT("Face"));
    }
    auto& Pose=GetEditableComponentSpaceTransforms();
    if(!Pose.IsValidIndex(HeadIndex)) return; // Skeleton/LOD without head: authored pose only.
    const auto* GS=World->GetGameState();
    const double Now=GS ? GS->GetServerWorldTimeSeconds() : World->GetTimeSeconds();
    const auto State=Visitor->VisitorState;
    const uint8 Stage=Visitor->CheckoutStage;
    const bool bStateChanged=PreviousState!=static_cast<uint8>(State);
    const uint32 Seed = GetTypeHash(Visitor->GetCheckoutCustomerId());
    if (bStateChanged)
    {
        StateStartedAt = Now;
    }
    if(bPresentationInitialized)
    {
        if(Stage==2 && PreviousStage==0 && (State==EBotanicusVisitorState::Paying || PreviousState==static_cast<uint8>(EBotanicusVisitorState::Paying)))
        {ScanAt=Now;++ScanReactions;}
        if(State==EBotanicusVisitorState::Leaving && PreviousState==static_cast<uint8>(EBotanicusVisitorState::Paying) && Stage==2)
        {PaymentAt=Now;++PaymentReactions;}
    }
    bPresentationInitialized=true;PreviousState=static_cast<uint8>(State);PreviousStage=Stage;
    if(bStateChanged) NextTargetRefresh=0;
    if(Now>=NextTargetRefresh)
    {
        NextTargetRefresh=Now+.18;bHasLookTarget=false;
        if(State==EBotanicusVisitorState::Inspecting || State==EBotanicusVisitorState::Approaching)
        {LookTarget=Visitor->PresentationFocus;bHasLookTarget=!LookTarget.IsNearlyZero();}
        else if(State==EBotanicusVisitorState::Paying || State==EBotanicusVisitorState::SelfCheckout || Now-PaymentAt<.45)
        {
            if(!VisualRegister.IsValid())
            {
                double Best=FMath::Square(450.);
                for(TActorIterator<ABotanicusCashRegisterActor> It(World);It;++It)
                {
                    const double Distance=FVector::DistSquared2D(Visitor->GetActorLocation(),It->GetActorLocation());
                    if(Distance<Best) {Best=Distance;VisualRegister=*It;}
                }
            }
            auto* Cash=VisualRegister.Get();
            const double Phase=(Seed%600)*.01; // Stagger attention changes between customers.
            const uint32 Choice=HashCombine(Seed,GetTypeHash(FMath::FloorToInt((Now+Phase)/6.)))%3;
            if(Now-PaymentAt<.45 && Cash && Cash->GetReceipt().CustomerId==Visitor->GetCheckoutCustomerId())
            {LookTarget=Cash->GetReceipt().PaymentAnchor.GetLocation();bHasLookTarget=true;}
            else if(Choice==0 && Visitor->bCarryingPlant)
            {LookTarget=Visitor->GetCheckoutPlantLocation();bHasLookTarget=true;}
            else if(Choice==1 && Cash)
            {
                auto* Tool=Cash->GetDockScanner();auto* Cashier=Tool ? Tool->GetCarrier() : nullptr;
                LookTarget=Cashier ? Cashier->GetPawnViewLocation() : Cash->GetActorLocation()-Cash->GetActorForwardVector()*85+FVector(0,0,145);
                bHasLookTarget=true;
            }
        }
    }
    FRotator Desired=FRotator::ZeroRotator;
    const bool bStationary=Visitor->GetVelocity().SizeSquared2D()<FMath::Square(30.f);
    if(bHasLookTarget && (bStationary || Now-PaymentAt<.45 || State==EBotanicusVisitorState::Approaching))
    {
        const FVector HeadWorld=GetComponentTransform().TransformPosition(Pose[HeadIndex].GetTranslation());
        const FRotator Aim=Visitor->GetActorTransform().InverseTransformVectorNoScale(LookTarget-HeadWorld).Rotation();
        Desired.Yaw=FMath::Clamp(FRotator::NormalizeAxis(Aim.Yaw),-MaximumGazeYaw,MaximumGazeYaw);
        Desired.Pitch=FMath::Clamp(Aim.Pitch,-MaximumGazePitch,MaximumGazePitch);
    }
    if (bAlienFace)
    {
        const double Phase = (Seed % 1000) * .013;
        const double LookCycle = (Now + Phase) * (bStationary ? 1.05 : 1.65);
        if (!bHasLookTarget)
        {
            Desired.Yaw = FMath::Sin(LookCycle) * (bStationary ? 10.0 : 7.0);
            Desired.Pitch = FMath::Sin(LookCycle * .63) * 2.0;
        }
        else if (State == EBotanicusVisitorState::Inspecting)
        {
            Desired.Yaw = FMath::Clamp(Desired.Yaw + 2.5 * FMath::Sin(LookCycle),
                -static_cast<double>(MaximumGazeYaw), static_cast<double>(MaximumGazeYaw));
            Desired.Roll = 3.0 * FMath::Sin(LookCycle * .85);
        }
    }
    const double ScanAge=Now-ScanAt;
    if(ScanAge>=0 && ScanAge<.32) Desired.Pitch-=3.f*FMath::Sin(PI*ScanAge/.32);
    const float DeltaTime = FMath::Clamp(World->GetDeltaSeconds(), 0.f, .05f);
    CurrentGaze=FMath::RInterpTo(CurrentGaze,Desired,DeltaTime,GazeBlendSpeed);
    const FVector Up=GetComponentTransform().InverseTransformVectorNoScale(Visitor->GetActorUpVector());
    const FVector Right=GetComponentTransform().InverseTransformVectorNoScale(Visitor->GetActorRightVector());
    const FVector Forward = GetComponentTransform().InverseTransformVectorNoScale(Visitor->GetActorForwardVector());
    auto Delta = [&](float Weight)
    {
        return FQuat(Up, FMath::DegreesToRadians(CurrentGaze.Yaw * Weight)) *
            FQuat(Right, FMath::DegreesToRadians(-CurrentGaze.Pitch * Weight)) *
            FQuat(Forward, FMath::DegreesToRadians(CurrentGaze.Roll * Weight));
    };
    const int32 NeckIndex=GetBoneIndex(TEXT("neck_01"));
    const bool bNeck=Pose.IsValidIndex(NeckIndex);
    if(bNeck) RotateSubtree(NeckIndex,Delta(.3f));
    RotateSubtree(HeadIndex,Delta(bNeck ? .7f : 1.f));

    if (bAlienFace)
    {
        ApplyAlienFace(*Visitor, Now, DeltaTime, Seed, Up, Right, Forward);
        if (Visitor->bCarryingPlant && Visitor->AlienCarryWalkAnimation)
        {
            ApplyCarryGrip(*Visitor, Up, Right, Forward);
        }
        else if (!Visitor->UsesSpriteFace() && State == EBotanicusVisitorState::Inspecting && bStationary)
        {
            const double ScratchDelay = .9 + (Seed % 60) * .01;
            ApplyHeadScratch(Pose[HeadIndex].GetTranslation(), Up, Right, Forward,
                Now - StateStartedAt - ScratchDelay);
        }
    }
}

void UBotanicusVisitorMeshComponent::ApplyAlienFace(ABotanicusVisitorCharacter& Visitor,
    double Now, float DeltaTime, uint32 Seed, const FVector& Up, const FVector& Right,
    const FVector& Forward)
{
    const auto State = Visitor.VisitorState;
    const bool bInspecting = State == EBotanicusVisitorState::Inspecting;
    const bool bQueueing = State == EBotanicusVisitorState::Queued || State == EBotanicusVisitorState::CheckoutQueue;
    const bool bPaying = State == EBotanicusVisitorState::Paying || State == EBotanicusVisitorState::SelfCheckout;
    const bool bRecentPayment = Now - PaymentAt < 1.1;
    const bool bScanReaction = Now - ScanAt < .75;
    const double SpeechAge = GetWorld()->GetTimeSeconds() - SpeechStartedAt;
    while (SpeechPoses.IsValidIndex(SpeechPoseIndex) && SpeechAge >= SpeechPoses[SpeechPoseIndex].End)
    {
        ++SpeechPoseIndex;
    }
    const bool bSpeaking = SpeechPoses.IsValidIndex(SpeechPoseIndex);
    const bool bRejecting = bInspecting && Visitor.CurrentInspectionScore < Visitor.MinimumAcceptableScore;
    const int32 RestingMouth = bRecentPayment || (bPaying && Visitor.CheckoutStage > 0) ? Smile :
        bRejecting ? Frown : Neutral;
    const double Phase = Now + (Seed % 1000) * .021;
    const double LookStep = FMath::FloorToDouble(Phase * (bQueueing ? 1.25 : 1.85));
    const double EyeSweep = FMath::Sin(LookStep * 2.399963);
    if (Visitor.UsesSpriteFace())
    {
        ApplySpriteFace(Visitor, Now, DeltaTime, Seed, bSpeaking, RestingMouth, EyeSweep, Up, Right, Forward);
        return;
    }

    const int32 Mouth = bSpeaking ? SpeechPoses[SpeechPoseIndex].Index : RestingMouth;
    if (Mouth != AppliedMouthIndex)
    {
        Visitor.SetMouthIndex(Mouth);
        AppliedMouthIndex = Mouth;
    }

    const FVector2D DesiredPupils(
        FMath::Clamp(CurrentGaze.Yaw * .105 + EyeSweep * (bQueueing ? 1.7 : .95), -2.6, 2.6),
        FMath::Clamp(CurrentGaze.Pitch * .085 + FMath::Sin(LookStep * 1.6) * .50, -1.5, 1.5));
    PupilOffset = FMath::Vector2DInterpTo(PupilOffset, DesiredPupils, DeltaTime, 11.f);

    const double ExpressionLift = bScanReaction || bRecentPayment ? 4.0 : bSpeaking ? 2.5 : bInspecting ? 1.9 : .6;
    const double Asymmetry = FMath::Sin(Phase * 2.6) * (bInspecting ? 2.0 : .65);
    const FVector2D DesiredBrows(ExpressionLift + Asymmetry, ExpressionLift - Asymmetry);
    BrowLift = FMath::Vector2DInterpTo(BrowLift, DesiredBrows, DeltaTime, 7.f);

    auto& Pose = GetEditableComponentSpaceTransforms();
    const FVector PupilShift = Right * PupilOffset.X + Up * PupilOffset.Y;
    const int32 LeftPupil = GetBoneIndex(TEXT("Pupil_L"));
    const int32 RightPupil = GetBoneIndex(TEXT("Pupil_R"));
    if (Pose.IsValidIndex(LeftPupil))
    {
        Pose[LeftPupil].AddToTranslation(PupilShift);
    }
    if (Pose.IsValidIndex(RightPupil))
    {
        Pose[RightPupil].AddToTranslation(PupilShift);
    }

    const int32 LeftBrow = GetBoneIndex(TEXT("Eyebrow_L"));
    const int32 RightBrow = GetBoneIndex(TEXT("Eyebrow_R"));
    if (Pose.IsValidIndex(LeftBrow))
    {
        Pose[LeftBrow].AddToTranslation(Up * BrowLift.X);
        RotateSubtree(LeftBrow, FQuat(Forward, FMath::DegreesToRadians(Asymmetry * 1.6)));
    }
    if (Pose.IsValidIndex(RightBrow))
    {
        Pose[RightBrow].AddToTranslation(Up * BrowLift.Y);
        RotateSubtree(RightBrow, FQuat(Forward, FMath::DegreesToRadians(Asymmetry * 1.6)));
    }
}

void UBotanicusVisitorMeshComponent::ApplySpriteFace(ABotanicusVisitorCharacter& Visitor,
    double Now, float DeltaTime, uint32 Seed, bool bSpeaking, int32 RestingMouth, double EyeSweep, const FVector& Up,
        const FVector& Right, const FVector& Forward)
{
    if (!SpriteFaceMaterial)
    {
        const int32 Slot = GetMaterialIndex(TEXT("M_Face_Mouth"));
        if (Slot == INDEX_NONE)
        {
            return;
        }
        SpriteFaceMaterial = Cast<UMaterialInstanceDynamic>(GetMaterial(Slot));
        if (!SpriteFaceMaterial)
        {
            SpriteFaceMaterial = CreateDynamicMaterialInstance(Slot);
        }
        if (!SpriteFaceMaterial)
        {
            return;
        }
        AppliedMouthIndex = INDEX_NONE;
    }

    const double Age = FMath::Max(0.0, Now - Visitor.VisitorExpression.StartedAt);
    const double Weight = FMath::SmoothStep(0.0, .24, Age);
    const double Asymmetry = FMath::Sin((Now + (Seed % 1000) * .021) * 2.3) * .0014;
    FVector2D DesiredPupils(FMath::Clamp(CurrentGaze.Yaw * -.00048 + EyeSweep * .006, -.018, .018),
        FMath::Clamp(CurrentGaze.Pitch * .00042, -.010, .010));
    FVector2D DesiredBrows(.001 + Asymmetry, .001 - Asymmetry);
    FVector2D DesiredAngles = FVector2D::ZeroVector;
    int32 Mouth = bSpeaking ? SpeechPoses[SpeechPoseIndex].Index : RestingMouth;
    switch (Visitor.VisitorExpression.Expression)
    {
    case EBotanicusVisitorExpression::Joy:
        if (Age < 2.0)
        {
            const double Lift = Weight * (1.0 - FMath::SmoothStep(1.35, 2.0, Age));
            const double Bounce = FMath::Sin(Age * 9.0) * .0018;
            DesiredBrows += FVector2D(.011 + Bounce, .009 + Bounce) * Lift;
            DesiredAngles = FVector2D(.13, -.09) * Lift;
            DesiredPupils.Y += .006 * Lift;
            Mouth = Smile;
        }
        break;
    case EBotanicusVisitorExpression::Impatient:
        DesiredBrows -= FVector2D(.011, .010) * Weight;
        DesiredAngles = FVector2D(-.36, .34) * Weight;
        DesiredPupils.Y -= .004 * Weight;
        Mouth = Frown;
        break;
    case EBotanicusVisitorExpression::Disappointed:
        DesiredBrows -= FVector2D(.005, .006) * Weight;
        DesiredAngles = FVector2D(.31, -.28) * Weight;
        DesiredPupils.Y -= .010 * Weight;
        Mouth = Frown;
        break;
    default:
        break;
    }

    PupilOffset = FMath::Vector2DInterpTo(PupilOffset, DesiredPupils, DeltaTime, 11.f);
    BrowLift = FMath::Vector2DInterpTo(BrowLift, DesiredBrows, DeltaTime, 7.f);
    SpriteBrowAngle = FMath::Vector2DInterpTo(SpriteBrowAngle, DesiredAngles, DeltaTime, 7.f);
    if (Visitor.bRoseAppearance)
    {
        auto& Pose = GetEditableComponentSpaceTransforms();
        const FVector EyeShift = -Right * (PupilOffset.X * 75.0) + Up * (PupilOffset.Y * 80.0);
        const FName Pupils[] = { TEXT("Pupil_L"), TEXT("Pupil_R"), TEXT("Pupil_Up") };
        const FName Eyebrows[] = { TEXT("Eyebrow_L"), TEXT("Eyebrow_R"), TEXT("Eyebrow_Up") };
        const double CenterLift = (BrowLift.X + BrowLift.Y) * 0.5;
        const double Lifts[] = { BrowLift.X, BrowLift.Y, CenterLift + Asymmetry * .5 };
        const double Angles[] = { SpriteBrowAngle.X, SpriteBrowAngle.Y, Asymmetry * 30.0 };
        for (int32 Index = 0; Index < UE_ARRAY_COUNT(Pupils); ++Index)
        {
            const int32 Pupil = GetBoneIndex(Pupils[Index]);
            if (Pose.IsValidIndex(Pupil))
            {
                Pose[Pupil].AddToTranslation(EyeShift);
            }
            const int32 Brow = GetBoneIndex(Eyebrows[Index]);
            if (Pose.IsValidIndex(Brow))
            {
                Pose[Brow].AddToTranslation(Up * (Lifts[Index] * 66.0));
                RotateSubtree(Brow, FQuat(Forward, Angles[Index] * .7));
            }
        }
    }
    else
    {
        SpriteFaceMaterial->SetVectorParameterValue(TEXT("FaceLook"),
            FLinearColor(PupilOffset.X, PupilOffset.Y, 0.f, 0.f));
        SpriteFaceMaterial->SetVectorParameterValue(TEXT("FaceBrows"),
            FLinearColor(BrowLift.X, BrowLift.Y, SpriteBrowAngle.X, SpriteBrowAngle.Y));
    }
    if (Mouth != AppliedMouthIndex)
    {
        Visitor.SetMouthIndex(Mouth);
        AppliedMouthIndex = Mouth;
    }
}

void UBotanicusVisitorMeshComponent::ApplyHeadScratch(const FVector& HeadPivot, const FVector& Up,
    const FVector& Right, const FVector& Forward, double Age)
{
    constexpr double ReachTime = .42;
    constexpr double ScratchTime = .68;
    constexpr double LowerTime = .48;
    if (Age <= 0.0 || Age >= ReachTime + ScratchTime + LowerTime)
    {
        return;
    }

    const double Reach = FMath::SmoothStep(0.0, ReachTime, Age);
    const double Lower = FMath::SmoothStep(ReachTime + ScratchTime,
        ReachTime + ScratchTime + LowerTime, Age);
    const double Weight = Reach * (1.0 - Lower);
    const double RubAge = FMath::Clamp((Age - ReachTime) / ScratchTime, 0.0, 1.0);
    const double Rub = FMath::Sin(RubAge * 4.0 * PI) * FMath::Sin(RubAge * PI);
    // Component-space offsets for the Alien1 rig, before the visitor's mesh scale.
    const FVector Contact = HeadPivot + Right * 46.0 + Up * (83.0 + 4.0 * Rub) + Forward * 31.0;
    const FVector Wrist = Contact + Right * 8.0 - Up * 32.0 - Forward * 8.0;
    const int32 Arm = GetBoneIndex(TEXT("Arm_R"));
    const auto& Pose = GetEditableComponentSpaceTransforms();
    if (Pose.IsValidIndex(Arm))
    {
        const FVector ElbowTarget = Pose[Arm].GetTranslation() + Right * 85.0 + Forward * 35.0 + Up * 12.0;
        SolveArmReach(Arm, GetBoneIndex(TEXT("Forearm_R")), GetBoneIndex(TEXT("Hand_R")),
            GetBoneIndex(TEXT("Major_1_R")), Wrist, ElbowTarget, Contact, Weight);
    }
}

void UBotanicusVisitorMeshComponent::ApplyCarryGrip(const ABotanicusVisitorCharacter& Visitor,
    const FVector& Up, const FVector& Right, const FVector& Forward)
{
    const UStaticMeshComponent* Pot = Visitor.CarriedPotVisual;
    const UStaticMesh* PotMesh = Pot ? Pot->GetStaticMesh() : nullptr;
    if (!PotMesh || !Pot->IsVisible())
    {
        return;
    }

    const FBox PotBounds = PotMesh->GetBoundingBox().TransformBy(Pot->GetRelativeTransform());
    const FTransform& MeshToWorld = GetComponentTransform();
    const double PotRadius = FMath::Clamp(PotBounds.GetExtent().Y, 8.0, 26.0);
    const FVector PotCentre = MeshToWorld.InverseTransformPosition(
        Visitor.GetActorTransform().TransformPosition(PotBounds.GetCenter()));
    const double Units = 1.0 / MeshToWorld.GetScale3D().GetAbsMax();

    auto Grip = [&](double Side, FName UpperArm, FName Forearm, FName Hand, FName Finger)
    {
        const FVector Out = Right * Side;
        const FVector Touch = PotCentre + (Out * PotRadius + Up * 3.0) * Units;
        const FVector Wrist = Touch + (Out * 4.0 - Forward * 9.0 - Up * 2.0) * Units;
        const FVector ElbowTarget = Wrist + (Out * 28.0 - Forward * 10.0 - Up * 18.0) * Units;
        SolveArmReach(GetBoneIndex(UpperArm), GetBoneIndex(Forearm), GetBoneIndex(Hand),
            GetBoneIndex(Finger), Wrist, ElbowTarget, Touch, .88);
    };
    Grip(-1.0, TEXT("Arm_L"), TEXT("Forearm_L"), TEXT("Hand_L"), TEXT("Major_1_L"));
    Grip(1.0, TEXT("Arm_R"), TEXT("Forearm_R"), TEXT("Hand_R"), TEXT("Major_1_R"));
}

void UBotanicusVisitorMeshComponent::SolveArmReach(int32 UpperArm, int32 Forearm, int32 Hand,
    int32 Finger, const FVector& Wrist, const FVector& JointTarget, const FVector& TouchPoint, double Weight)
{
    auto& Pose = GetEditableComponentSpaceTransforms();
    if (!Pose.IsValidIndex(UpperArm) || !Pose.IsValidIndex(Forearm) ||
        !Pose.IsValidIndex(Hand) || !Pose.IsValidIndex(Finger))
    {
        return;
    }

    const FVector ShoulderPosition = Pose[UpperArm].GetTranslation();
    const FVector ElbowPosition = Pose[Forearm].GetTranslation();
    const FVector HandPosition = Pose[Hand].GetTranslation();
    FVector SolvedElbow, SolvedHand;
    AnimationCore::SolveTwoBoneIK(ShoulderPosition, ElbowPosition, HandPosition, JointTarget,
        FMath::Lerp(HandPosition, Wrist, Weight), SolvedElbow, SolvedHand, false, 1.0, 1.0);

    RotateSubtree(UpperArm, FQuat::FindBetweenVectors(ElbowPosition - ShoulderPosition,
        SolvedElbow - ShoulderPosition));
    RotateSubtree(Forearm, FQuat::FindBetweenVectors(Pose[Hand].GetTranslation() - SolvedElbow,
        SolvedHand - SolvedElbow));

    const FVector CurrentFingerDirection = Pose[Finger].GetTranslation() - Pose[Hand].GetTranslation();
    const FVector FingerTarget = TouchPoint - Pose[Hand].GetTranslation();
    RotateSubtree(Hand, FQuat::Slerp(FQuat::Identity,
        FQuat::FindBetweenVectors(CurrentFingerDirection, FingerTarget), Weight));
}
