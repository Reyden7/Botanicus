#include "Gardening/BotanicusWaterRobotAnimInstance.h"

#include "Animation/AnimInstanceProxy.h"
#include "Animation/AnimNodeBase.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimationPoseData.h"
#include "Gardening/BotanicusGardeningRobot.h"
#include "Gardening/BotanicusRobotAudioComponent.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
    constexpr float ActiveForwardSeconds = 4.f;
    constexpr float ActiveStartForwardSeconds = 1.2f;
    constexpr float ActiveLookSeconds = 1.6f;
    constexpr float WaterPoseBlendSeconds = .18f;

    float ClipRate(const UAnimSequence* Clip)
    {
        return FMath::Max(.01f, FMath::Abs(Clip->RateScale));
    }

    float LoopTime(const UAnimSequence* Clip, float Seconds, float Maximum = TNumericLimits<float>::Max())
    {
        const float Length = Clip ? FMath::Min(Clip->GetPlayLength(), Maximum) : 0.f;
        return Length > 0.f ? FMath::Fmod(Seconds * ClipRate(Clip), Length) : 0.f;
    }

    class FWaterRobotAnimProxy final : public FAnimInstanceProxy
    {
    public:
        using FAnimInstanceProxy::FAnimInstanceProxy;

        const UAnimSequence* Body = nullptr;
        const UAnimSequence* WaterHold = nullptr;
        const UAnimSequence* Wheel = nullptr;
        const UAnimSequence* BodyMotion = nullptr;
        const UAnimSequence* Look = nullptr;
        float BodyTime = 0.f;
        float WaterHoldTime = 0.f;
        float WaterHoldWeight = 0.f;
        float WheelTime = 0.f;
        int32 WheelCycles = 0;
        float BodyMotionTime = 0.f;
        float BodyMotionWeight = 0.f;
        float LookTime = 0.f;

    protected:
        virtual bool Evaluate(FPoseContext& Output) override
        {
            if (!Body)
                return false;

            auto Sample = [](const UAnimSequence* Clip, float Time, FPoseContext& Context)
            {
                FAnimationPoseData Data(Context);
                Clip->GetAnimationPose(Data, FAnimExtractContext(double(Time), false));
            };
            Sample(Body, BodyTime, Output);
            FPoseContext Layer(Output);
            if (WaterHold && WaterHoldWeight > 0.f)
            {
                Sample(WaterHold, WaterHoldTime, Layer);
                for (const FCompactPoseBoneIndex Bone : Output.Pose.ForEachBoneIndex())
                    Output.Pose[Bone].BlendWith(Layer.Pose[Bone], WaterHoldWeight);
            }

            const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
            auto BoneIndex = [&Bones](FName Name)
            {
                return Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Bones.GetPoseBoneIndexForBoneName(Name)));
            };
            if (Wheel)
            {
                static const FName WheelBone(TEXT("wheelbone"));
                const auto Index = BoneIndex(WheelBone);
                if (Index.IsValid())
                {
                    Sample(Wheel, 0.f, Layer);
                    const FQuat First = Layer.Pose[Index].GetRotation();
                    Sample(Wheel, WheelTime, Layer);
                    FQuat Rotation = Layer.Pose[Index].GetRotation() * First.Inverse();
                    if (WheelCycles > 0 && Wheel->GetPlayLength() < ActiveForwardSeconds)
                    {
                        Sample(Wheel, Wheel->GetPlayLength(), Layer);
                        FQuat Cycle = Layer.Pose[Index].GetRotation() * First.Inverse();
                        Cycle.EnforceShortestArcWith(FQuat::Identity);
                        FVector Axis;
                        double Angle;
                        Cycle.ToAxisAndAngle(Axis, Angle);
                        Rotation = Rotation * FQuat(Axis, FMath::Fmod(Angle * WheelCycles, UE_TWO_PI));
                    }
                    FTransform& Transform = Output.Pose[Index];
                    Transform.SetRotation((Rotation * Transform.GetRotation()).GetNormalized());
                }
            }

            if (BodyMotion)
            {
                static const FName BaseBone(TEXT("base"));
                const auto Index = BoneIndex(BaseBone);
                if (Index.IsValid())
                {
                    Sample(BodyMotion, BodyMotionTime, Layer);
                    Output.Pose[Index].BlendWith(Layer.Pose[Index], BodyMotionWeight);
                }
            }

            if (Look)
            {
                static const FName HeadBone(TEXT("top"));
                const auto Index = BoneIndex(HeadBone);
                if (Index.IsValid())
                {
                    Sample(Look, 0.f, Layer);
                    const FQuat Neutral = Layer.Pose[Index].GetRotation();
                    Sample(Look, LookTime, Layer);
                    const FQuat Delta = Layer.Pose[Index].GetRotation() * Neutral.Inverse();
                    FTransform& Head = Output.Pose[Index];
                    Head.SetRotation((Delta * Head.GetRotation()).GetNormalized());
                }
            }

            return true;
        }
    };
}

UBotanicusWaterRobotAnimInstance::UBotanicusWaterRobotAnimInstance()
{
    static const ConstructorHelpers::FObjectFinder<UAnimSequence> IdleClip(TEXT("/Game/Botanicus/Items/RobotAroseurV2/idle.idle"));
    static const ConstructorHelpers::FObjectFinder<UAnimSequence> ForwardClip(TEXT("/Game/Botanicus/Items/RobotAroseurV2/forward.forward"));
    static const ConstructorHelpers::FObjectFinder<UAnimSequence> BackwardClip(TEXT("/Game/Botanicus/Items/RobotAroseurV2/backward.backward"));
    static const ConstructorHelpers::FObjectFinder<UAnimSequence> StartForwardClip(TEXT("/Game/Botanicus/Items/RobotAroseurV2/startForward.startForward"));
    static const ConstructorHelpers::FObjectFinder<UAnimSequence> StartBackwardClip(TEXT("/Game/Botanicus/Items/RobotAroseurV2/startBackward.startBackward"));
    static const ConstructorHelpers::FObjectFinder<UAnimSequence> DeployClip(TEXT("/Game/Botanicus/Items/RobotAroseurV2/StartWatering.StartWatering"));
    static const ConstructorHelpers::FObjectFinder<UAnimSequence> WateringClip(TEXT("/Game/Botanicus/Items/RobotAroseurV2/watering.watering"));
    static const ConstructorHelpers::FObjectFinder<UAnimSequence> HappyClip(TEXT("/Game/Botanicus/Items/RobotAroseurV2/Happy.Happy"));
    static const ConstructorHelpers::FObjectFinder<UAnimSequence> LeftClip(TEXT("/Game/Botanicus/Items/RobotAroseurV2/headLeft.headLeft"));
    static const ConstructorHelpers::FObjectFinder<UAnimSequence> RightClip(TEXT("/Game/Botanicus/Items/RobotAroseurV2/headRight.headRight"));
    Idle = IdleClip.Object;
    Forward = ForwardClip.Object;
    Backward = BackwardClip.Object;
    StartForward = StartForwardClip.Object;
    StartBackward = StartBackwardClip.Object;
    Deploy = DeployClip.Object;
    Watering = WateringClip.Object;
    Happy = HappyClip.Object;
    HeadLeft = LeftClip.Object;
    HeadRight = RightClip.Object;
}

FAnimInstanceProxy* UBotanicusWaterRobotAnimInstance::CreateAnimInstanceProxy()
{
    return new FWaterRobotAnimProxy(this);
}

void UBotanicusWaterRobotAnimInstance::DestroyAnimInstanceProxy(FAnimInstanceProxy* Proxy)
{
    delete static_cast<FWaterRobotAnimProxy*>(Proxy);
}

void UBotanicusWaterRobotAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
    Super::NativeUpdateAnimation(DeltaSeconds);
    const auto* Robot = Cast<ABotanicusGardeningRobot>(TryGetPawnOwner());
    if (!Robot)
        return;

    const auto& Presentation = Robot->GetPresentation();
    const auto Activity = Presentation.Activity;
    const float Age = FMath::Max(0.f, float(Robot->PresentationNow() - Presentation.StartedAt));
    const bool bDeploying = Activity == EBotanicusRobotActivity::PreparingWater;
    const bool bWatering = Activity == EBotanicusRobotActivity::Watering;
    const bool bRetracting = Activity == EBotanicusRobotActivity::FinishingWater;
    const float SignedSpeed = FVector::DotProduct(Robot->GetVelocity(), Robot->GetActorForwardVector());
    const UAnimSequence* Wheel = nullptr;
    if (!bDeploying && !bWatering && !bRetracting && Activity != EBotanicusRobotActivity::WhipBump)
    {
        if (SignedSpeed > 3.f)
            Wheel = Forward;
        else if (SignedSpeed < -3.f)
            Wheel = Backward;
    }

    if (CurrentWheel != Wheel)
    {
        CurrentWheel = Wheel;
        DirectionElapsed = 0.f;
        bLooking = false;
        TimeUntilLook = FMath::FRandRange(.8f, 2.f);
    }
    else
        DirectionElapsed += DeltaSeconds;

    if (Wheel && Wheel == Forward)
    {
        if (bLooking)
        {
            LookElapsed += DeltaSeconds;
            if (LookElapsed >= ActiveLookSeconds)
            {
                bLooking = false;
                TimeUntilLook = FMath::FRandRange(2.f, 5.f);
            }
        }
        else
        {
            TimeUntilLook -= DeltaSeconds;
            if (TimeUntilLook <= 0.f)
            {
                bLooking = true;
                bLookLeft = FMath::RandBool();
                LookElapsed = 0.f;
            }
        }
    }

    auto& Proxy = GetProxyOnGameThread<FWaterRobotAnimProxy>();
    Proxy.Body = Idle;
    Proxy.BodyTime = 0.f;
    Proxy.WaterHold = nullptr;
    Proxy.Wheel = Wheel;
    Proxy.WheelTime = LoopTime(Wheel, DirectionElapsed, ActiveForwardSeconds);
    Proxy.WheelCycles = Wheel && Wheel->GetPlayLength() > 0.f ? FMath::FloorToInt(DirectionElapsed * ClipRate(Wheel) / Wheel->GetPlayLength()) : 0;
    Proxy.BodyMotion = nullptr;
    Proxy.Look = bLooking ? (bLookLeft ? HeadLeft.Get() : HeadRight.Get()) : nullptr;
    Proxy.LookTime = Proxy.Look ? FMath::Min(LookElapsed, Proxy.Look->GetPlayLength()) : 0.f;

    if (Deploy && (bDeploying || bWatering || bRetracting))
    {
        const float Length = Deploy->GetPlayLength();
        const float Progress = Age * ClipRate(Deploy);
        Proxy.Body = Deploy;
        Proxy.BodyTime = FMath::Clamp(bDeploying ? Progress : bRetracting ? Presentation.AnimationStart - Progress : Length, 0.f, Length);
        if (bWatering)
        {
            Proxy.WaterHold = Watering;
            Proxy.WaterHoldTime = LoopTime(Watering, Age);
            Proxy.WaterHoldWeight = FMath::Min(Age / WaterPoseBlendSeconds, 1.f);
            Proxy.BodyMotion = Happy;
            Proxy.BodyMotionTime = LoopTime(Happy, Age);
            Proxy.BodyMotionWeight = 1.f;
        }
        else if (bRetracting && Presentation.AnimationStart >= Length - KINDA_SMALL_NUMBER)
        {
            Proxy.WaterHold = Watering;
            Proxy.WaterHoldTime = 0.f;
            Proxy.WaterHoldWeight = 1.f - FMath::Min(Age / WaterPoseBlendSeconds, 1.f);
        }
    }
    else if (Wheel)
    {
        const auto* Start = Wheel == Forward ? StartForward.Get() : StartBackward.Get();
        if (Start)
        {
            const float Length = Wheel == Forward ? FMath::Min(Start->GetPlayLength(), ActiveStartForwardSeconds) : Start->GetPlayLength();
            const float Time = DirectionElapsed * ClipRate(Start);
            if (Time < Length)
            {
                Proxy.BodyMotion = Start;
                Proxy.BodyMotionTime = Time;
                Proxy.BodyMotionWeight = FMath::Clamp((Length - Time) / .2f, 0.f, 1.f);
            }
        }
    }
}

void UBotanicusWaterRobotAnimInstance::NativePostEvaluateAnimation()
{
    Super::NativePostEvaluateAnimation();
    if (const auto* Robot = Cast<ABotanicusGardeningRobot>(TryGetPawnOwner()); Robot && Robot->RobotAudio)
        Robot->RobotAudio->ObserveEvaluatedArmMotion();
}
