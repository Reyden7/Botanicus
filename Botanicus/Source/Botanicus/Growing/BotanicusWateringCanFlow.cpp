#include "Growing/BotanicusWateringCanFlow.h"

#include "BotanicusCharacter.h"
#include "Containers/StaticArray.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Growing/BotanicusPlantPotActor.h"
#include "Growing/BotanicusWateringCanActor.h"
#include "IllegalTrade/BotanicusIllegalPlanterActor.h"
#include "Visuals/BotanicusJuiceSettings.h"
#include "Visuals/BotanicusPotSoilVisualActor.h"

namespace
{
constexpr float LevelFlowStrength = .21f;
}

float FBotanicusWateringCanFlow::GetStrength(const FVector& Aim)
{
    const float Tilt = FMath::SmoothStep(.04f, .87f, static_cast<float>(-Aim.Z));
    const float Lift = FMath::SmoothStep(.05f, .43f, static_cast<float>(Aim.Z));
    return FMath::Lerp(LevelFlowStrength, 1.f, Tilt) * (1.f - Lift);
}

FTransform FBotanicusWateringCanFlow::GetViewPose(const ABotanicusWateringCanActor& Can, const FVector& Eye, const FRotator& View)
{
    const FRotationMatrix Basis(View);
    const double Distance = FMath::Clamp(70. + Can.GetPlacementBoxExtent().GetAbs().GetMax() * .35, 75., 130.);
    const FVector Position = Eye + View.Vector() * Distance + Basis.GetUnitAxis(EAxis::Y) * 24. - Basis.GetUnitAxis(EAxis::Z) * 24.;
    const float PourTilt = GetStrength(View.Vector()) * 20.f;
    const FQuat Rotation = View.Quaternion() * FRotator(PourTilt, 180., 0.).Quaternion();

    // Pivot around the rose so the new pitch keeps the established outlet position.
    const FVector NozzleOffset = Can.GetFlowNozzlePose().GetLocation();
    const FQuat OutletBasis = FRotator(PourTilt, View.Yaw + 180., 0.).Quaternion();
    const FVector Outlet = Position + OutletBasis.RotateVector(NozzleOffset);
    return FTransform(Rotation, Outlet - Rotation.RotateVector(NozzleOffset));
}

FBotanicusWateringCanFlow FBotanicusWateringCanFlow::Make(const ABotanicusCharacter& Character)
{
    FBotanicusWateringCanFlow Flow;
    const auto* Settings = GetDefault<UBotanicusJuiceSettings>();
    const FRotator View = Character.GetBaseAimRotation();
    Flow.Strength = GetStrength(View.Vector());
    if (Flow.Strength <= .005f)
        return Flow;

    const FVector Eye = Character.GetPawnViewLocation();
    const auto* Class = Settings->WateringCanClass.LoadSynchronous();
    const auto* Can = Class ? Class->GetDefaultObject<ABotanicusWateringCanActor>() : nullptr;
    if (!Can)
        return Flow;

    const FTransform Nozzle = Can->GetFlowNozzlePose() * GetViewPose(*Can, Eye, View);
    const FVector Direction = Nozzle.GetUnitAxis(EAxis::X);
    Flow.Start = Nozzle.GetLocation();
    Flow.Gravity = FMath::Max(1.f, -Character.GetWorld()->GetGravityZ());
    const float MaxHorizontalRange = FMath::Max(.1f, Can->WateringCanMaxReachMeters) * 100.f;

    // The strongest projection is halfway through the camera's downward range.
    // Tipping farther keeps the volume high while water falls close to the rose.
    const float DownAngle = static_cast<float>(-FRotator::NormalizeAxis(View.Pitch));
    const float OpenWeight = FMath::SmoothStep(12.f, 31.f, DownAngle);
    const float RangeWeight = OpenWeight * (1.f - FMath::SmoothStep(31.f, 59.f, DownAngle));
    const float PeakSpeed = MaxHorizontalRange / .49f;
    const float DripSpeed = FMath::Min(PeakSpeed, 18.f + 14.f * Flow.Strength);
    Flow.Velocity = Direction * FMath::Lerp(DripSpeed, PeakSpeed, RangeWeight);
    Flow.Duration = FMath::Min(.85f, MaxHorizontalRange / FMath::Max(1.f, static_cast<float>(Flow.Velocity.Size2D())));
    return Flow;
}

FVector FBotanicusWateringCanFlow::At(float Time) const
{
    return Start + Velocity * Time - FVector::UpVector * (.5f * Gravity * FMath::Square(Time));
}

FBotanicusWateringCanContact FBotanicusWateringCanFlow::Trace(const ABotanicusCharacter& Character) const
{
    FBotanicusWateringCanContact Contact;
    if (Duration <= 0.f)
        return Contact;

    const UWorld& World = *Character.GetWorld();
    FCollisionQueryParams Query(SCENE_QUERY_STAT(BotanicusWateringCanFlow), false, &Character);
    FHitResult Hit;
    if (World.LineTraceSingleByChannel(Hit, Character.GetPawnViewLocation(), Start, ECC_Visibility, Query))
        return {Hit.ImpactPoint, Hit.ImpactNormal, Hit.GetActor()};

    constexpr int32 Steps = 16;
    const float StepTime = Duration / Steps;
    TStaticArray<FVector, Steps + 1> Samples;
    for (int32 Index = 0; Index <= Steps; ++Index)
        Samples[Index] = At(Index * StepTime);

    Contact.Time = Duration;
    Contact.Point = Samples[Steps];
    for (TActorIterator<ABotanicusPotSoilVisualActor> It(&World); It; ++It)
    {
        if (FVector::DistSquared2D(It->GetActorLocation(), Start) > FMath::Square(400.))
            continue;

        AActor* Owner = It->GetParentActor();
        if (!IsValid(Owner) || Owner->IsHidden() || !Owner->GetActorEnableCollision() ||
            (!Owner->IsA<ABotanicusPlantPotActor>() && !Owner->IsA<ABotanicusIllegalPlanterActor>()))
            continue;

        for (int32 Index = 1; Index <= Steps && (Index - 1) * StepTime < Contact.Time; ++Index)
        {
            double Fraction;
            if (It->IntersectSurface(Samples[Index - 1], Samples[Index], Fraction))
            {
                const float Time = (Index - 1 + Fraction) * StepTime;
                if (Time <= Contact.Time)
                    Contact = {FMath::Lerp(Samples[Index - 1], Samples[Index], Fraction), It->GetActorUpVector(), Owner, Owner, Time};
                break;
            }
        }
    }

    FVector From = Start;
    for (int32 Index = 1; Index <= Steps && (Index - 1) * StepTime < Contact.Time; ++Index)
    {
        const float Time = FMath::Min(Index * StepTime, Contact.Time);
        const FVector To = Time < Contact.Time ? Samples[Index] : Contact.Point;
        bool bBlocked = World.LineTraceSingleByChannel(Hit, From, To, ECC_Visibility, Query);
        // The targeted soil can sit inside the pot's simple collision hull.
        // Leave every other object in the visibility trace.
        if (bBlocked && Contact.SoilOwner && (Hit.GetActor() == Contact.SoilOwner ||
            (Hit.GetActor() && Hit.GetActor()->GetAttachParentActor() == Contact.SoilOwner)))
        {
            Query.AddIgnoredActor(Contact.SoilOwner);
            Query.AddIgnoredActor(Hit.GetActor());
            bBlocked = World.LineTraceSingleByChannel(Hit, From, To, ECC_Visibility, Query);
        }
        if (bBlocked)
            return {Hit.ImpactPoint, Hit.ImpactNormal, Hit.GetActor(), nullptr, FMath::Lerp((Index - 1) * StepTime, Time, Hit.Time)};
        From = To;
    }
    return Contact;
}
