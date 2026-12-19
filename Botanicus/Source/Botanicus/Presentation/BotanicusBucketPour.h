#pragma once

#include "CoreMinimal.h"
#include "Engine/NetSerialization.h"
#include "BotanicusBucketPour.generated.h"

USTRUCT()
struct FBotanicusBucketPour
{
    GENERATED_BODY()

    static constexpr float ReleaseAt = .26f;
    static constexpr float FirstImpact = .43f;
    static constexpr float SplashEnd = .83f;
    static constexpr float Duration = 1.16f;
    static constexpr float Capacity = 1.f / 3.f;
    static constexpr float MaxHorizontalRange = 300.f;

    static double GetArcLift(const FVector& Span)
    {
        return FMath::Clamp(Span.Size() * .23, 18., 68.);
    }

    static FVector GetArcPosition(const FVector& Launch, const FVector& Span, double Lift, float Progress)
    {
        return Launch + Span * Progress + FVector::UpVector * (Lift * Progress * (1.f - Progress));
    }

    UPROPERTY() double StartedAt = -1.;
    UPROPERTY() FVector_NetQuantize10 Target = FVector::ZeroVector;
    UPROPERTY() FVector_NetQuantizeNormal Normal = FVector::UpVector;
    UPROPERTY() TObjectPtr<AActor> Surface;
    UPROPERTY() bool bHit = false;
    UPROPERTY() uint8 FillBeforeRelease = 0;

    float Age(double Now) const
    {
        return StartedAt >= 0. ? FMath::Max(0.f, static_cast<float>(Now - StartedAt)) : Duration;
    }

    float Tilt(double Now) const
    {
        const float Time = Age(Now);
        return FMath::SmoothStep(.04f, .35f, Time) * (1.f - FMath::SmoothStep(.78f, Duration, Time));
    }
};
