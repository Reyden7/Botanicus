#include "Delivery/BotanicusDeliveryShipAnimInstance.h"

#include "Animation/AnimInstanceProxy.h"
#include "Animation/AnimNodeBase.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimationPoseData.h"

namespace
{
    void SampleSequence(const UAnimSequence& Clip, double Time, FPoseContext& Context)
    {
        FAnimationPoseData Data(Context);
        Clip.GetAnimationPose(Data, FAnimExtractContext(Time, false));
    }
}

class FBotanicusDeliveryShipAnimProxy final : public FAnimInstanceProxy
{
public:
    using FAnimInstanceProxy::FAnimInstanceProxy;

    const UAnimSequence* Doors = nullptr;
    const UAnimSequence* Turbines = nullptr;
    float DoorPosition = 0.f;
    double FlightAge = 0.0;

protected:
    virtual bool Evaluate(FPoseContext& Output) override
    {
        if (!Doors)
            return false;

        SampleSequence(*Doors, DoorPosition, Output);
        const double Length = Turbines ? Turbines->GetPlayLength() : 0.0;
        if (Length <= 0.0)
            return true;

        const double Elapsed = FlightAge * FMath::Abs(Turbines->RateScale);
        const double Cycles = FMath::FloorToDouble(Elapsed / Length);
        FPoseContext Start(Output);
        FPoseContext End(Output);
        FPoseContext Current(Output);
        SampleSequence(*Turbines, 0.0, Start);
        SampleSequence(*Turbines, Length, End);
        SampleSequence(*Turbines, FMath::Fmod(Elapsed, Length), Current);

        static const FName TurbineBones[] = {TEXT("turbine_l"), TEXT("turbine_r")};
        const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
        for (const FName Name : TurbineBones)
        {
            const auto Index = Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Bones.GetPoseBoneIndexForBoneName(Name)));
            if (!Index.IsValid())
                continue;

            // The imported clip stops partway through a turn. Carry that rotation across repeats.
            const FQuat First = Start.Pose[Index].GetRotation();
            const FQuat Cycle = End.Pose[Index].GetRotation() * First.Inverse();
            FVector Axis;
            double Angle;
            Cycle.ToAxisAndAngle(Axis, Angle);
            const FQuat Accumulated(Axis, FMath::Fmod(Angle * Cycles, UE_TWO_PI));
            const FQuat Rotation = Current.Pose[Index].GetRotation() * First.Inverse() * Accumulated * First;
            Output.Pose[Index].SetRotation(Rotation.GetNormalized());
        }
        return true;
    }
};

void UBotanicusDeliveryShipAnimInstance::SetPose(UAnimSequence* InDoors, float Position, UAnimSequence* InTurbines, double Age)
{
    Doors = InDoors;
    Turbines = InTurbines;
    DoorPosition = Position;
    FlightAge = Age;

    auto& Proxy = GetProxyOnGameThread<FBotanicusDeliveryShipAnimProxy>();
    Proxy.Doors = Doors;
    Proxy.Turbines = Turbines;
    Proxy.DoorPosition = DoorPosition;
    Proxy.FlightAge = FlightAge;
}

FAnimInstanceProxy* UBotanicusDeliveryShipAnimInstance::CreateAnimInstanceProxy()
{
    return new FBotanicusDeliveryShipAnimProxy(this);
}

void UBotanicusDeliveryShipAnimInstance::DestroyAnimInstanceProxy(FAnimInstanceProxy* Proxy)
{
    delete static_cast<FBotanicusDeliveryShipAnimProxy*>(Proxy);
}
