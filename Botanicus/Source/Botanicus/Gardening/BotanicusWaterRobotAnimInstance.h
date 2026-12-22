#pragma once

#include "Animation/AnimInstance.h"
#include "BotanicusWaterRobotAnimInstance.generated.h"

class UAnimSequence;

UCLASS(Transient)
class UBotanicusWaterRobotAnimInstance : public UAnimInstance
{
    GENERATED_BODY()

public:
    UBotanicusWaterRobotAnimInstance();
    virtual void NativeUpdateAnimation(float DeltaSeconds) override;
    virtual void NativePostEvaluateAnimation() override;

protected:
    virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
    virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* Proxy) override;

private:
    // The clips share the imported V2 skeleton.
    UPROPERTY() TObjectPtr<UAnimSequence> Idle;
    UPROPERTY() TObjectPtr<UAnimSequence> Forward;
    UPROPERTY() TObjectPtr<UAnimSequence> Backward;
    UPROPERTY() TObjectPtr<UAnimSequence> Watering;
    UPROPERTY() TObjectPtr<UAnimSequence> HeadLeft;
    UPROPERTY() TObjectPtr<UAnimSequence> HeadRight;

    UPROPERTY() TObjectPtr<UAnimSequence> StartForward;
    UPROPERTY() TObjectPtr<UAnimSequence> StartBackward;
    UPROPERTY() TObjectPtr<UAnimSequence> Deploy;
    UPROPERTY() TObjectPtr<UAnimSequence> Happy;

    const UAnimSequence* CurrentWheel = nullptr;
    float DirectionElapsed = 0.f;
    float TimeUntilLook = 0.f;
    float LookElapsed = 0.f;
    bool bLooking = false;
    bool bLookLeft = false;
};
