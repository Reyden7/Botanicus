#pragma once

#include "Animation/AnimInstance.h"
#include "BotanicusDeliveryShipAnimInstance.generated.h"

class UAnimSequence;

UCLASS(Transient)
class UBotanicusDeliveryShipAnimInstance : public UAnimInstance
{
    GENERATED_BODY()

public:
    void SetPose(UAnimSequence* Doors, float DoorPosition, UAnimSequence* Turbines, double FlightAge);

protected:
    virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
    virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* Proxy) override;

private:
    UPROPERTY(Transient) TObjectPtr<UAnimSequence> Doors;
    UPROPERTY(Transient) TObjectPtr<UAnimSequence> Turbines;
    float DoorPosition = 0.f;
    double FlightAge = 0.0;
};
