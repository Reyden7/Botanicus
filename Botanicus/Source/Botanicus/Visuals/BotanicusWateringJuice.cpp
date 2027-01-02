#include "Visuals/BotanicusJuiceWorldSubsystem.h"

#include "Audio/BotanicusAudioRelay.h"
#include "BotanicusCharacter.h"
#include "BotanicusPlayerController.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Growing/BotanicusWateringCanActor.h"
#include "Growing/BotanicusWateringCanFlow.h"
#include "Visuals/BotanicusWaterBubbles.h"
#include "ProceduralMeshComponent.h"
#include "Visuals/BotanicusJuiceSettings.h"

void UBotanicusJuiceWorldSubsystem::ReconcileWater()
{
    UpdateMotionParameters();
    UpdateNoctiflores();
    UpdateShadowPlants();
    UpdateFirePlants();
    UpdateWaterPlants();
    UpdateNormalPlants();
    UpdateIcePlants();
    const auto* Settings = GetDefault<UBotanicusJuiceSettings>();
    for (auto& Pair : Water)
        Pair.Value.bDesired = false;
    if (!Settings->bEnabled || !Settings->bWaterDrops)
        return;

    if (!AudioRelay.IsValid())
        for (TActorIterator<ABotanicusAudioRelay> It(GetWorld()); It; ++It)
        {
            AudioRelay = *It;
            break;
        }
    const FVector Listener = ListenerPosition();
    const double RangeSquared = FMath::Square(Settings->WaterDisplayDistance);
    if (AudioRelay.IsValid())
    {
        for (const auto& Entry : AudioRelay->GetWaterStates())
        {
            auto* Character = Cast<ABotanicusCharacter>(Entry.Source);
            if (!IsValid(Character) || Character->GetRobotActionItemKey() == TEXT("WaterBucket")
                || FVector::DistSquared(Listener, Character->GetActorLocation()) > RangeSquared)
                continue;
            const auto* PC = Cast<ABotanicusPlayerController>(Character->GetController());
            if (Character->IsLocallyControlled() && PC && !PC->IsJuiceWaterInputHeld())
                continue;
            Water.FindOrAdd(Character).bDesired = true;
        }
    }

    for (TActorIterator<ABotanicusCharacter> It(GetWorld()); It; ++It)
    {
        if (It->GetBucketPour().Age(It->GetRobotActionTime()) < FBotanicusBucketPour::SplashEnd
            && FVector::DistSquared(Listener, It->GetActorLocation()) <= RangeSquared)
            Water.FindOrAdd(*It).bDesired = true;
    }
}

void UBotanicusJuiceWorldSubsystem::UpdateWater(float DeltaTime)
{
    const auto* Settings = GetDefault<UBotanicusJuiceSettings>();
    const double Now = GetWorld()->GetTimeSeconds();
    for (auto It = Water.CreateIterator(); It; ++It)
    {
        auto& Visual = It.Value();
        auto* Character = Cast<ABotanicusCharacter>(It.Key().Get());
        ABotanicusWateringCanActor* Can = nullptr;
        const bool bActive = IsValid(Character) && Visual.bDesired && Settings->bEnabled && Settings->bWaterDrops;
        const bool bBucket = bActive && Character->GetBucketPour().Age(Character->GetRobotActionTime()) < FBotanicusBucketPour::Duration;
        if (bActive)
        {
            Can = Character->GetHeldWateringCan();
            if (!Can)
                Can = Cast<ABotanicusWateringCanActor>(Character->GetObservedQuickBarItem());
            if (Character->IsLocallyControlled() && !Can)
            {
                if (auto* PC = Cast<ABotanicusPlayerController>(Character->GetController()))
                    Can = PC->GetJuiceWateringCan();
            }
            else if (!Character->IsLocallyControlled() && !Can && !bBucket && Settings->bRemoteHeldCan)
            {
                if (!IsValid(Visual.RemoteCan))
                {
                    if (UClass* Class = Settings->WateringCanClass.LoadSynchronous())
                    {
                        Visual.RemoteCan = GetWorld()->SpawnActor<ABotanicusWateringCanActor>(Class);
                        if (Visual.RemoteCan)
                        {
                            Visual.RemoteCan->Tags.Add(TEXT("BotanicusJuiceRemotePreview"));
                            Visual.RemoteCan->Tags.Add(TEXT("BotanicusPlacementPreview"));
                            Visual.RemoteCan->InitializePlacedItem(TEXT("WateringCan"), 1);
                            Visual.RemoteCan->ConfigureAsLocalPreview(true);
                            Visual.RemoteCan->ConfigureAsLocalInspection();
                        }
                    }
                }
                Can = Visual.RemoteCan;
                if (Can)
                {
                    const FRotator View = Character->GetBaseAimRotation();
                    const FRotationMatrix Basis(View);
                    const float Forward = FMath::Clamp(70.f + Can->GetPlacementBoxExtent().GetAbs().GetMax() * .35f, 75.f, 130.f);
                    Can->SetActorLocationAndRotation(Character->GetPawnViewLocation() + View.Vector() * Forward
                        + Basis.GetUnitAxis(EAxis::Y) * 24.f - Basis.GetUnitAxis(EAxis::Z) * 24.f, FRotator(0, View.Yaw + 180, 0));
                }
            }
        }

        if (IsValid(Visual.RemoteCan) && Can != Visual.RemoteCan)
        {
            Visual.RemoteCan->Destroy();
            Visual.RemoteCan = nullptr;
        }
        if (!bActive)
        {
            if (Visual.Stream)
                Visual.Stream->DestroyComponent();
            if (Visual.Bubbles)
                Visual.Bubbles->DestroyComponent();
            It.RemoveCurrent();
            continue;
        }

        if (Visual.Stream && !bBucket)
        {
            Visual.Stream->DestroyComponent();
            Visual.Stream = nullptr;
            Visual.NextSplash = 0.;
        }
        if (bBucket)
        {
            if (Visual.Bubbles && Visual.Bubbles->IsActive())
                Visual.Bubbles->DeactivateImmediate();
            UpdateBucketWater(Visual, *Character, Can);
            continue;
        }
        if (!IsValid(Can) || Can->IsBucket() || Can->IsHidden())
        {
            if (Visual.Bubbles && Visual.Bubbles->IsActive())
                Visual.Bubbles->DeactivateImmediate();
            continue;
        }

        const FBotanicusWateringCanFlow Flow = FBotanicusWateringCanFlow::Make(*Character);
        const FBotanicusWateringCanContact Contact = Flow.Trace(*Character);
        if (Contact.Time < .01f)
        {
            if (Visual.Bubbles && Visual.Bubbles->IsActive())
                Visual.Bubbles->DeactivateImmediate();
            continue;
        }

        if (!Visual.Bubbles && WaterSystem)
        {
            Visual.Bubbles = CreateEffect(WaterSystem);
            if (Visual.Bubbles)
            {
                Visual.Bubbles->ComponentTags.Add(TEXT("BotanicusWaterStream"));
                ++WaterStarts;
            }
        }
        if (Visual.Bubbles)
        {
            Visual.Bubbles->SetWorldLocation(Can->GetJuiceNozzleLocation());
            const float Rate = Settings->DropsPerSecond * Flow.BubbleDensity;
            BotanicusWaterBubbles::Update(*Visual.Bubbles, Contact.Point, Contact.Time, Rate);
        }

        if (IsValid(Contact.Surface) && Settings->bSplashes && Now >= Visual.NextSplash)
        {
            const int32 Count = FMath::Clamp(FMath::RoundToInt(Settings->SplashCount * FMath::Lerp(.65f, 2.f, Flow.Strength)), 2, 12);
            SpawnBurst(Contact.Surface, Contact.Point + Contact.Normal * 1.5f, Settings->WaterTint, Count,
                Settings->DropletSize * FMath::Lerp(.60f, 1.1f, Flow.Strength), Settings->SplashLifetime,
                FMath::Lerp(35.f, 76.f, Flow.Strength), Can);
            Visual.NextSplash = Now + FMath::Max(.08f, Settings->SplashInterval);
        }
    }
}
