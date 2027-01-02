#pragma once

#include "CoreMinimal.h"

class ABotanicusCharacter;
class ABotanicusWateringCanActor;

struct FBotanicusWateringCanContact
{
    FVector Point = FVector::ZeroVector;
    FVector Normal = FVector::UpVector;
    AActor* Surface = nullptr;
    AActor* SoilOwner = nullptr;
    float Time = 0.f;
};

struct FBotanicusWateringCanFlow
{
    static float GetStrength(const ABotanicusWateringCanActor& Can, const FRotator& View);
    static FTransform GetViewPose(const ABotanicusWateringCanActor& Can, const FVector& Eye, const FRotator& View);
    static FBotanicusWateringCanFlow Make(const ABotanicusCharacter& Character);

    FVector At(float Time) const;
    FBotanicusWateringCanContact Trace(const ABotanicusCharacter& Character) const;

    FVector Start = FVector::ZeroVector;
    FVector Velocity = FVector::ZeroVector;
    float Gravity = 980.f;
    float Duration = 0.f;
    float Strength = 0.f;
    float BubbleDensity = 0.f;
};
