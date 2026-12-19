#include "Growing/BotanicusWaterReserveActor.h"
#include "BotanicusCharacter.h"
#include "Visuals/BotanicusReservoirVisualComponent.h"
#include "Growing/BotanicusWateringCanActor.h"
#include "Growing/BotanicusWaterSource.h"
#include "BotanicusPlayerController.h"
#include "BotanicusGameMode.h"
#include "Audio/BotanicusAudioWorldSubsystem.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Visuals/BotanicusJuiceSettings.h"
#include "Visuals/BotanicusPlacementJuiceSettings.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Components/AudioComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/GameStateBase.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NiagaraComponent.h"
#include "ProceduralMeshComponent.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundWave.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
constexpr float LakeTankScale = .24f;
const FVector LakeTankOffset(0, 0, -37.95);
const FVector LakeSpout(0, 292, 232);
const FVector LakeFaucetHandle(0, 246, 278);
// Centre of the outer face of the inlet fitting in the imported skeletal mesh.
const FVector LakeSupplyConnection(-.4, -663.1, 13.45);
const FBox LakeTankInterior(FVector(-174, -174, 13), FVector(174, 174, 770));
}

ABotanicusWaterReserveActor::ABotanicusWaterReserveActor()
{
    PrimaryActorTick.TickGroup = TG_PostUpdateWork;
    static ConstructorHelpers::FObjectFinderOptional<USkeletalMesh> LakeTank(
        TEXT("/Game/Botanicus/Items/itemsMesh/petiteReserve/petiteReserveRig.petiteReserveRig"));
    static ConstructorHelpers::FObjectFinderOptional<UAnimSequence> FaucetSequence(
        TEXT("/Game/Botanicus/Items/itemsMesh/petiteReserve/Open_close.Open_close"));
    static ConstructorHelpers::FObjectFinderOptional<UMaterialInterface> HoseMaterial(
        TEXT("/Game/Botanicus/Items/itemsMesh/petiteReserve/tuyaux.tuyaux"));
    static ConstructorHelpers::FObjectFinderOptional<UMaterialInterface> LakePlastic(
        TEXT("/Game/Botanicus/Items/itemsMesh/petiteReserve/MI_PetiteReserve_Plastique.MI_PetiteReserve_Plastique"));
    static ConstructorHelpers::FObjectFinderOptional<UMaterialInterface> HoseCoupling(
        TEXT("/Game/Botanicus/Items/itemsMesh/petiteReserve/metal.metal"));
    static ConstructorHelpers::FObjectFinderOptional<USkeletalMesh> HoseArms(
        TEXT("/Game/Botanicus/Carnivores/Hunting/SK_Robot_HuntingArms.SK_Robot_HuntingArms"));
    HoseArmsMesh = HoseArms.Get();
    LakeTankMesh = LakeTank.Get();
    LakeShellMaterial = LakePlastic.Get();
    LakeFaucetAnimation = FaucetSequence.Get();
    ReservoirVisual=CreateDefaultSubobject<UBotanicusReservoirVisualComponent>(TEXT("ReservoirVisual"));ReservoirVisual->SetupAttachment(SceneRoot);
    ReserveText=CreateDefaultSubobject<UTextRenderComponent>(TEXT("Reserve Label"));ReserveText->SetupAttachment(SceneRoot);
    ReserveText->SetVisibility(false);ReserveText->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    FillZone=CreateDefaultSubobject<UBoxComponent>(TEXT("Refill Zone"));FillZone->SetupAttachment(SceneRoot);
    FillZone->SetCollisionEnabled(ECollisionEnabled::NoCollision);FillZone->SetCanEverAffectNavigation(false);
    FaucetOutlet=CreateDefaultSubobject<USceneComponent>(TEXT("FaucetOutlet"));FaucetOutlet->SetupAttachment(SceneRoot);
    FaucetOutlet->SetRelativeLocation(FVector(95,0,130));FaucetOutlet->bEditableWhenInherited=true;
    FaucetInteraction=CreateDefaultSubobject<UBoxComponent>(TEXT("Faucet Interaction"));FaucetInteraction->SetupAttachment(FaucetOutlet);
    FaucetInteraction->SetBoxExtent(FVector(10));FaucetInteraction->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    FaucetInteraction->SetCollisionResponseToAllChannels(ECR_Ignore);FaucetInteraction->SetCollisionResponseToChannel(ECC_Visibility,ECR_Block);
    FaucetInteraction->SetGenerateOverlapEvents(false);FaucetInteraction->SetCanEverAffectNavigation(false);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Plane(TEXT("/Engine/BasicShapes/Plane.Plane"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    auto Visual=[&](FName Name,UStaticMesh* Asset)
    {
        auto* C=CreateDefaultSubobject<UStaticMeshComponent>(Name);C->SetupAttachment(FillZone);C->SetStaticMesh(Asset);
        C->ComponentTags.Add(TEXT("BotanicusInteractionHighlightExclude"));
        C->SetCollisionEnabled(ECollisionEnabled::NoCollision);C->SetCanEverAffectNavigation(false);C->SetCastShadow(false);C->SetVisibility(false);return C;
    };
    ZoneFloor=Visual(TEXT("Refill Area"),Plane.Object);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    SupplyHose = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Lake Hose Segments"));
    SupplyHoseJoints = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Lake Hose Joints"));
    SupplyHoseCollar = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Lake Hose Connector"));
    HoseNozzle = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Lake Hose Hand Nozzle"));
    HoseNozzleLead = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Lake Hose Flexible Lead"));
    for (UStaticMeshComponent* Segment : {static_cast<UStaticMeshComponent*>(SupplyHose.Get()),
        static_cast<UStaticMeshComponent*>(SupplyHoseJoints.Get()), SupplyHoseCollar.Get(),
        HoseNozzle.Get(), static_cast<UStaticMeshComponent*>(HoseNozzleLead.Get())})
    {
        Segment->SetupAttachment(SceneRoot);
        Segment->SetStaticMesh(Segment == SupplyHoseJoints ? Sphere.Object : Cylinder.Object);
        Segment->SetMaterial(0, HoseMaterial.Get());
        Segment->ComponentTags.Add(TEXT("BotanicusInteractionHighlightExclude"));
        Segment->SetCanEverAffectNavigation(false);
        Segment->SetAbsolute(true, true, true);
        Segment->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Segment->SetVisibility(Segment == SupplyHose || Segment == SupplyHoseJoints);
    }
    LakeFlowMesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Lake Hose Flow"));
    LakeFlowMesh->SetupAttachment(SceneRoot);
    LakeFlowMesh->SetAbsolute(true, true, true);
    LakeFlowMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    LakeFlowMesh->SetCanEverAffectNavigation(false);
    LakeFlowMesh->ComponentTags.Add(TEXT("BotanicusInteractionHighlightExclude"));

    static ConstructorHelpers::FObjectFinderOptional<USoundWave> LakeGlug(
        TEXT("/Game/Botanicus/Audio/Sounds/SW_LakeHoseGlug.SW_LakeHoseGlug"));
    static ConstructorHelpers::FObjectFinderOptional<USoundAttenuation> LakeGlugAttenuation(
        TEXT("/Game/Botanicus/Audio/Settings/ATT_ReserveRefill.ATT_ReserveRefill"));
    LakePulseAudio = CreateDefaultSubobject<UAudioComponent>(TEXT("Lake Hose Glug"));
    LakePulseAudio->SetupAttachment(SceneRoot);
    LakePulseAudio->SetAbsolute(true, true, true);
    LakePulseAudio->bAutoActivate = false;
    LakePulseAudio->SetSound(LakeGlug.Get());
    LakePulseAudio->SetAttenuationSettings(LakeGlugAttenuation.Get());

    for (int32 Index = 0; Index < 2; ++Index)
    {
        auto* Ring = CreateDefaultSubobject<UStaticMeshComponent>(Index == 0 ? TEXT("Hose Rear Ferrule") : TEXT("Hose Front Ferrule"));
        Ring->SetupAttachment(HoseNozzle);
        Ring->SetStaticMesh(Cylinder.Object);
        Ring->SetMaterial(0, HoseCoupling.Get());
        Ring->SetRelativeLocation(FVector(0, 0, Index == 0 ? -35 : 35));
        Ring->SetRelativeScale3D(FVector(1.19, 1.19, 0.18));
        Ring->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Ring->SetCanEverAffectNavigation(false);
        Ring->ComponentTags.Add(TEXT("BotanicusInteractionHighlightExclude"));
        Ring->SetVisibility(false);
    }
    for(int32 I=0;I<4;++I)ZoneBorder.Add(Visual(*FString::Printf(TEXT("Refill Border %d"),I),Cube.Object));
    Stream=CreateDefaultSubobject<UNiagaraComponent>(TEXT("Refill Stream"));Stream->SetupAttachment(FaucetOutlet);
    Splash=CreateDefaultSubobject<UNiagaraComponent>(TEXT("Refill Splash"));Splash->SetupAttachment(SceneRoot);
    for(auto* FX:{Stream.Get(),Splash.Get()}){FX->bAutoActivate=false;FX->SetAutoDestroy(false);FX->SetCastShadow(false);FX->SetCanEverAffectNavigation(false);}
}
void ABotanicusWaterReserveActor::BuildZone()
{
    ZoneHalfSize=ZoneHalfSize.ComponentMax(FVector(10));
    float Bottom=0;
    if(Mesh && Mesh->GetStaticMesh())Bottom=Mesh->GetStaticMesh()->GetBoundingBox().TransformBy(Mesh->GetRelativeTransform()).Min.Z;
    FVector Offset=ZoneOffset;
    FRotator ZoneRotation=FRotator::ZeroRotator;
    if (UsesLakeWater() && LakeTankMesh)
    {
        const auto Visual = SkeletalMeshVisual->GetRelativeTransform();
        const FVector Spout = Visual.TransformPosition(LakeSpout);
        FaucetOutlet->SetRelativeLocation(Spout);
        FaucetInteraction->SetRelativeLocation(Visual.TransformPosition(LakeFaucetHandle) - Spout);
        Offset = Spout + FVector(0, 12, 0);
        Offset.Z = 0;
    }
    else if(Mesh && Mesh->GetStaticMesh() && Mesh->GetStaticMesh()->GetPathName()==TEXT("/Game/Botanicus/Items/itemsMesh/ReservoirEau/cuve_d_eau.cuve_d_eau"))
    {
        // Calibrated on the actual spout, not ActorForwardVector (the old blockout used +X).
        // Transform through the visual mesh so authored mesh rotation/translation is respected.
        Offset=Mesh->GetRelativeTransform().TransformPosition(FVector(FillZoneLocalOffset.X,FillZoneLocalOffset.Y,0));
        Offset.Z=FillZoneLocalOffset.Z;
        ZoneRotation.Yaw=Mesh->GetRelativeRotation().Yaw;
        FVector Outlet=FaucetOutlet->GetRelativeLocation();
        Outlet.X=Offset.X;Outlet.Y=Offset.Y; // Keep the existing outlet height and flow behaviour.
        FaucetOutlet->SetRelativeLocation(Outlet);
    }
    FillZone->SetRelativeLocation(FVector(Offset.X,Offset.Y,Bottom+Offset.Z+ZoneHalfSize.Z));
    FillZone->SetRelativeRotation(ZoneRotation);FillZone->SetBoxExtent(ZoneHalfSize);
    ZoneFloor->SetRelativeLocation(FVector(0,0,-ZoneHalfSize.Z+1));ZoneFloor->SetRelativeScale3D(FVector(ZoneHalfSize.X/50,ZoneHalfSize.Y/50,1));
    for(int32 I=0;I<4;++I)
    {
        const bool X=I<2;const float Side=I%2 ? 1.f:-1.f;
        ZoneBorder[I]->SetRelativeLocation(FVector(X ? Side*ZoneHalfSize.X:0,X ? 0:Side*ZoneHalfSize.Y,-ZoneHalfSize.Z+1.2f));
        ZoneBorder[I]->SetRelativeScale3D(FVector(X ? .012f:ZoneHalfSize.X/50,X ? ZoneHalfSize.Y/50:.012f,.006f));
    }
    if(ReserveText)ReserveText->SetVisibility(false);
}
void ABotanicusWaterReserveActor::ApplyItemDefinition()
{
    Super::ApplyItemDefinition();
    const bool bLakeVisual = UsesLakeWater() && LakeTankMesh;
    if (bLakeVisual)
    {
        // Keep the body collider compact. The hose and faucet are part of the rig.
        Mesh->SetRelativeLocation(LakeCollisionOffset);
        if (SkeletalMeshVisual->GetSkeletalMeshAsset() != LakeTankMesh)
        {
            SkeletalMeshVisual->SetSkeletalMeshAsset(LakeTankMesh);
            SkeletalMeshVisual->SetRelativeLocation(LakeTankOffset);
            SkeletalMeshVisual->SetRelativeScale3D(FVector(LakeTankScale));
            if (LakeFaucetAnimation && GetNetMode() != NM_DedicatedServer)
            {
                SkeletalMeshVisual->SetAnimationMode(EAnimationMode::AnimationSingleNode);
                SkeletalMeshVisual->SetAnimation(LakeFaucetAnimation);
                if (auto* Player = SkeletalMeshVisual->GetSingleNodeInstance())
                    Player->SetLooping(false);
            }
        }
        Mesh->SetVisibility(false);
        SkeletalMeshVisual->SetVisibility(true);
        UpdateFaucetAnimation();
    }
    if(FillZone)BuildZone();
    if (ReservoirVisual && bLakeVisual)
    {
        constexpr int32 ShellSlots[] = {0}; // Keep the original blue plastic on the ribs (bleuC).
        ReservoirVisual->ConfigureVolume(SkeletalMeshVisual, LakeTankInterior, LakeShellMaterial, ShellSlots);
        ReservoirVisual->SetReservoirVisible(!ActorHasTag(TEXT("BotanicusPlacementPreview")));
    }
    else if(ReservoirVisual && Mesh && Mesh->GetStaticMesh() && Mesh->GetStaticMesh()->GetPathName()==TEXT("/Game/Botanicus/Items/itemsMesh/ReservoirEau/cuve_d_eau.cuve_d_eau"))
    {ReservoirVisual->Configure(Mesh,true);}
    else if(ReservoirVisual)ReservoirVisual->SetReservoirVisible(false);
    if (HasAuthority() && IsRealStation() && !bSupplyInitialized && !GetItemKey().IsNone())
    {
        bSupplyInitialized = true;
        StoredWater = UsesLakeWater() ? 0.f : WaterCapacity;
    }
    UpdateSupplyVisual();
    UpdateSupplyHose();
}
void ABotanicusWaterReserveActor::OnConstruction(const FTransform& Transform){Super::OnConstruction(Transform);BuildZone();}
bool ABotanicusWaterReserveActor::IsRealStation() const
{
    return GetIsReplicated() && !ActorHasTag(TEXT("BotanicusPlacementPreview")) && !ActorHasTag(TEXT("BotanicusEquippedPreview"));
}
void ABotanicusWaterReserveActor::BeginPlay()
{
    Super::BeginPlay();BuildZone();if(!IsRealStation())return;
    SceneRoot->TransformUpdated.AddUObject(this, &ThisClass::SupplyTransformUpdated);
    if(GetNetMode()!=NM_DedicatedServer)
    {
        const auto* S=GetDefault<UBotanicusJuiceSettings>();Stream->SetAsset(S->WaterSystem.LoadSynchronous());Splash->SetAsset(S->BurstSystem.LoadSynchronous());
        if(auto* M=GetDefault<UBotanicusPlacementJuiceSettings>()->HologramMaterial.LoadSynchronous())
        {
            ZoneMaterial=UMaterialInstanceDynamic::Create(M,this);BorderMaterial=UMaterialInstanceDynamic::Create(M,this);
            for(auto* MID:{ZoneMaterial.Get(),BorderMaterial.Get()})
            {
                MID->SetVectorParameterValue(TEXT("BodyTint"),FLinearColor(.07f,.7f,.2f));MID->SetVectorParameterValue(TEXT("RimTint"),FLinearColor(.2f,.9f,.35f));
                MID->SetScalarParameterValue(TEXT("FresnelIntensity"),.15f);MID->SetScalarParameterValue(TEXT("Emission"),.65f);
            }
            ZoneMaterial->SetScalarParameterValue(TEXT("Opacity"),.16f);BorderMaterial->SetScalarParameterValue(TEXT("Opacity"),.55f);
            ZoneFloor->SetMaterial(0,ZoneMaterial);for(UStaticMeshComponent* C:ZoneBorder)C->SetMaterial(0,BorderMaterial);
        }
    }
    LastTransferTime=GetWorld()->GetTimeSeconds();GetWorldTimerManager().SetTimer(StationTimer,this,&ThisClass::UpdateStation,.1f,true);
    OnRep_Station();
}
FVector ABotanicusWaterReserveActor::GetDockGroundLocation() const
{
    return FillZone->GetComponentTransform().TransformPosition(FVector(0,0,-ZoneHalfSize.Z));
}
bool ABotanicusWaterReserveActor::ContainsCan(const ABotanicusWateringCanActor* Can) const
{
    if(!IsValid(Can) || !Can->GetIsReplicated() || Can->GetCarrier() || Can->GetAttachParentActor() || !Can->GetActorEnableCollision())return false;
    if(Can->ActorHasTag(TEXT("BotanicusPlacementPreview")) || Can->ActorHasTag(TEXT("BotanicusEquippedPreview")))return false;
    const FVector P=FillZone->GetComponentTransform().InverseTransformPosition(Can->GetActorLocation());
    return FMath::Abs(P.X)<=ZoneHalfSize.X && FMath::Abs(P.Y)<=ZoneHalfSize.Y && FMath::Abs(P.Z)<=ZoneHalfSize.Z;
}
bool ABotanicusWaterReserveActor::AcceptPlacement(ABotanicusWateringCanActor* Can)
{
    if(!IsValid(Can) || !Can->HasAuthority())return false;
    ABotanicusWaterReserveActor* Best=nullptr;double Distance=MAX_dbl;
    for(TActorIterator<ABotanicusWaterReserveActor> It(Can->GetWorld());It;++It)
    {
        if(!It->IsRealStation() || It->State.Can || !It->ContainsCan(Can))continue;
        const double D=FVector::DistSquared(It->GetDockGroundLocation(),Can->GetActorLocation());if(D<Distance){Best=*It;Distance=D;}
    }
    return Best && Best->TryDock(Can,true);
}
bool ABotanicusWaterReserveActor::TryDock(ABotanicusWateringCanActor* Can,bool bSnap)
{
    if(!HasAuthority() || !IsRealStation() || State.Can || !ContainsCan(Can) || Can->GetRefillStation())return false;
    if(bSnap)
    {
        // Preserve the existing placement pivot and world floor height. Only centre an already validated placement inside this slot.
        FVector P=GetDockGroundLocation();P.Z=Can->GetActorLocation().Z;
        // Centring under the faucet must preserve the yaw chosen in the hologram.
        const FRotator Rotation(0,Can->GetActorRotation().Yaw,0);
        bool Clear=false;
        if(Can->Mesh && Can->Mesh->GetStaticMesh())
        {
            const FTransform Pose(Rotation,P,Can->GetActorScale3D());
            const FBox Bounds=Can->Mesh->GetStaticMesh()->GetBoundingBox().TransformBy(Can->Mesh->GetRelativeTransform()*Pose);
            FCollisionQueryParams Q(SCENE_QUERY_STAT(RefillSafeAlignment),false,Can);
            // Do not carry a validated edge placement onto a different floor height.
            FHitResult Floor;
            const FVector Foot=FVector(P.X,P.Y,Bounds.Min.Z);
            const bool SameFloor=GetWorld()->LineTraceSingleByChannel(Floor,Foot+FVector(0,0,20),Foot-FVector(0,0,20),ECC_Visibility,Q) &&
                Floor.ImpactNormal.Z>=.7f && FMath::Abs(Foot.Z-Floor.ImpactPoint.Z-3.f)<=4.f;
            Clear=SameFloor && !GetWorld()->OverlapBlockingTestByChannel(Bounds.GetCenter(),FQuat::Identity,ECC_Pawn,FCollisionShape::MakeBox((Bounds.GetExtent()-FVector(.5f,.5f,2.f)).ComponentMax(FVector(1))),Q);
        }
        // An occupied canonical pose never overrides the validated placement; the stream follows the actual fill target instead.
        if(Clear){Can->SetActorLocationAndRotation(P,Rotation,false,nullptr,ETeleportType::TeleportPhysics);Can->ForceNetUpdate();}
    }
    State.Can=Can;Can->SetRefillStation(this);
    CanTransformHandle=Can->GetRootComponent()->TransformUpdated.AddUObject(this,&ThisClass::CanTransformUpdated);
    ForceNetUpdate();OnRep_Station();return true;
}
void ABotanicusWaterReserveActor::CanTransformUpdated(USceneComponent*,EUpdateTransformFlags,ETeleportType)
{
    if(HasAuthority() && State.Can && !ContainsCan(State.Can))ReleaseCan(State.Can);
}
void ABotanicusWaterReserveActor::ReleaseCan(ABotanicusWateringCanActor* Can)
{
    if(!HasAuthority() || State.Can!=Can)return;
    SetOpen(false);
    if(IsValid(Can))
    {
        Can->GetRootComponent()->TransformUpdated.Remove(CanTransformHandle);Can->SetRefillStation(nullptr);
    }
    CanTransformHandle.Reset();State.Can=nullptr;ForceNetUpdate();OnRep_Station();
}
bool ABotanicusWaterReserveActor::RequestFaucet(ABotanicusWateringCanActor* ExpectedCan,bool bOpen)
{
    if(!HasAuthority() || !IsRealStation() || bEnding)return false;
    if(bOpen==State.bOpen)return true;
    if(bOpen && (!State.Can || State.Can!=ExpectedCan || !ContainsCan(State.Can) || State.Can->IsFull() || StoredWater <= KINDA_SMALL_NUMBER))return false;
    SetOpen(bOpen);return true;
}
void ABotanicusWaterReserveActor::SetOpen(bool bOpen)
{
    if(State.bOpen==bOpen)return;
    if (UsesLakeWater() && LakeFaucetAnimation)
    {
        const double Now = GetFaucetServerTime();
        State.FaucetStartPosition = GetFaucetAnimationPosition(Now);
        State.FaucetStartedAt = Now;
    }
    State.bOpen=bOpen;LastTransferTime=GetWorld()->GetTimeSeconds();
    if(bOpen){++State.OpenCount;UBotanicusAudioWorldSubsystem::Emit(this,TEXT("FaucetOpen"),FaucetOutlet->GetComponentLocation());}
    else if(bWaterChanged)
    {
        bWaterChanged=false;if(auto* GM=GetWorld()->GetAuthGameMode<ABotanicusGameMode>())GM->ScheduleInventoryAutosave();
    }
    ForceNetUpdate();OnRep_Station();
}
void ABotanicusWaterReserveActor::UpdateStation()
{
    if(!IsRealStation() || bEnding)return;
    if(HasAuthority())
    {
        const double Now=GetWorld()->GetTimeSeconds();const float Delta=FMath::Clamp(float(Now-LastTransferTime),0.f,.15f);LastTransferTime=Now;
        if (State.bOpen && StoredWater <= KINDA_SMALL_NUMBER)
            SetOpen(false);
        if (!UsesLakeWater() && StoredWater < WaterCapacity)
        {
            StoredWater = FMath::Min(WaterCapacity, StoredWater + Delta * .6f);
            UpdateSupplyVisual();
        }
        if(State.Can && !ContainsCan(State.Can))ReleaseCan(State.Can);
        if(!State.Can)
        {
            TArray<FOverlapResult> Hits;FCollisionQueryParams Q(SCENE_QUERY_STAT(RefillSlot),false,this);
            GetWorld()->OverlapMultiByObjectType(Hits,FillZone->GetComponentLocation(),FillZone->GetComponentQuat(),FCollisionObjectQueryParams(FCollisionObjectQueryParams::AllObjects),
                FCollisionShape::MakeBox(FillZone->GetScaledBoxExtent()),Q);
            for(const auto& Hit:Hits)if(auto* Can=Cast<ABotanicusWateringCanActor>(Hit.GetActor());Can && TryDock(Can,false))break;
        }
        if (IsFaucetReadyToFlow())
        {
            if(!State.Can || State.Can->IsFull())SetOpen(false);
            else
            {
                const float Capacity = State.Can->GetItemKey() == TEXT("WaterBucket") ? 1.f / 3.f : 1.f;
                const float Transfer = WithdrawStoredWater(FMath::Min(.4f * Delta, (1.f - State.Can->GetWaterLevel()) * Capacity));
                bWaterChanged |= State.Can->AddWater(Transfer / Capacity);
                if (State.Can->IsFull() || StoredWater <= KINDA_SMALL_NUMBER)
                    SetOpen(false);
            }
        }
    }
    UpdateCosmetics();
}
float ABotanicusWaterReserveActor::WithdrawStoredWater(float Requested)
{
    if (!HasAuthority() || !IsRealStation())
        return 0.f;
    const float Taken = FMath::Clamp(Requested, 0.f, StoredWater);
    StoredWater -= Taken;
    UpdateSupplyVisual();
    return Taken;
}

void ABotanicusWaterReserveActor::UpdateSupplyVisual()
{
    if (ReservoirVisual)
        ReservoirVisual->SetFillFraction(StoredWater / WaterCapacity);
}

FVector ABotanicusWaterReserveActor::GetSupplyConnectionLocation() const
{
    return UsesLakeWater() && LakeTankMesh
        ? SkeletalMeshVisual->GetComponentTransform().TransformPosition(LakeSupplyConnection)
        : GetActorLocation() + FVector(0, 0, 8);
}

double ABotanicusWaterReserveActor::GetFaucetServerTime() const
{
    const auto* GameState = GetWorld()->GetGameState();
    return GameState ? GameState->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
}

float ABotanicusWaterReserveActor::GetFaucetAnimationPosition(double Now) const
{
    const float Elapsed = FMath::Max(0., Now - State.FaucetStartedAt);
    const float Position = State.FaucetStartPosition + (State.bOpen ? Elapsed : -Elapsed);
    return FMath::Clamp(Position, 0.f, LakeFaucetAnimation->GetPlayLength());
}

bool ABotanicusWaterReserveActor::IsFaucetReadyToFlow() const
{
    return State.bOpen && (!UsesLakeWater() || !LakeFaucetAnimation ||
        GetFaucetAnimationPosition(GetFaucetServerTime()) >= LakeFaucetAnimation->GetPlayLength());
}

void ABotanicusWaterReserveActor::UpdateFaucetAnimation()
{
    if (!UsesLakeWater() || !LakeFaucetAnimation || GetNetMode() == NM_DedicatedServer)
        return;

    if (auto* Player = SkeletalMeshVisual->GetSingleNodeInstance())
    {
        const float Position = GetFaucetAnimationPosition(GetFaucetServerTime());
        Player->SetPosition(Position, false);
        Player->SetReverse(!State.bOpen);
        Player->SetPlaying(State.bOpen ? Position < Player->GetLength() : Position > 0.f);
    }
}

void ABotanicusWaterReserveActor::OnRep_Station()
{
    UpdateFaucetAnimation();
    UpdateCosmetics();
}
void ABotanicusWaterReserveActor::UpdateCosmetics()
{
    if(GetNetMode()==NM_DedicatedServer || !IsRealStation() || bEnding)return;
    auto* PC=Cast<ABotanicusPlayerController>(GetWorld()->GetFirstPlayerController());
    const bool Area=PC && PC->WantsRefillZone(this);
    ZoneFloor->SetVisibility(Area);ZoneFloor->SetOverlayMaterial(nullptr);ZoneFloor->SetRenderCustomDepth(false);
    for(UStaticMeshComponent* C:ZoneBorder){C->SetVisibility(Area);C->SetOverlayMaterial(nullptr);C->SetRenderCustomDepth(false);}
    const bool Active=IsFaucetReadyToFlow() && State.Can && ContainsCan(State.Can) && PC && PC->GetPawn() &&
        FVector::DistSquared(PC->GetPawn()->GetActorLocation(),GetActorLocation())<FMath::Square(1800.f);
    if(!Active){StopCosmetics();return;}
    const FVector Start=FaucetOutlet->GetComponentLocation(),Target=State.Can->GetFillTargetLocation();
    const FVector Gravity(0,0,-580);const float Flight=FMath::Clamp(FVector::Dist(Start,Target)/350.f,.12f,.5f);
    Stream->SetWorldLocation(Start);Stream->SetVariableVec3(TEXT("User.Velocity"),(Target-Start-.5f*Gravity*Flight*Flight)/Flight);
    Stream->SetVariableVec3(TEXT("User.Gravity"),Gravity);Stream->SetVariableFloat(TEXT("User.Lifetime"),Flight);
    Stream->SetVariableFloat(TEXT("User.Size"),.9f);Stream->SetVariableFloat(TEXT("User.SpawnRate"),90);
    Stream->SetVariableLinearColor(TEXT("User.Tint"),FLinearColor(.16f,.62f,.92f,.7f));
    if(!Stream->IsActive())Stream->Activate(true);
    const double Now=GetWorld()->GetTimeSeconds();
    if(Now-LastSplashTime>.25)
    {
        LastSplashTime=Now;Splash->DeactivateImmediate();Splash->SetWorldLocation(Target);
        Splash->SetVariableInt(TEXT("User.BurstCount"),2);Splash->SetVariableFloat(TEXT("User.Lifetime"),.18f);Splash->SetVariableFloat(TEXT("User.Size"),.6f);
        Splash->SetVariableLinearColor(TEXT("User.Tint"),FLinearColor(.16f,.62f,.92f,.65f));Splash->SetVariableVec3(TEXT("User.Velocity"),FVector(0,0,25));Splash->SetVariableVec3(TEXT("User.Gravity"),FVector(0,0,-180));Splash->Activate(true);
    }
    if(!FlowVoice.IsValid())if(auto* Audio=GetWorld()->GetSubsystem<UBotanicusAudioWorldSubsystem>())FlowVoice=Audio->StartRefillLoop(this,Start);
    if(FlowVoice.IsValid())FlowVoice->SetWorldLocation(Start);
}
void ABotanicusWaterReserveActor::StopCosmetics()
{
    Stream->DeactivateImmediate();Splash->DeactivateImmediate();
    if(FlowVoice.IsValid()){FlowVoice->Stop();FlowVoice.Reset();}
}
void ABotanicusWaterReserveActor::ConfigureAsLocalPreview(bool bIsValid)
{
    GetWorldTimerManager().ClearTimer(StationTimer);ReservoirVisual->SetReservoirVisible(false);
    Super::ConfigureAsLocalPreview(bIsValid);ReserveText->SetVisibility(false);ZoneFloor->SetVisibility(false);for(UStaticMeshComponent* C:ZoneBorder)C->SetVisibility(false);
    FaucetInteraction->SetCollisionEnabled(ECollisionEnabled::NoCollision);StopCosmetics();
}
void ABotanicusWaterReserveActor::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (Hose.bConnected)
        UpdateLakeFlow();
    if ((Hose.Holder || bAnimatingHoseDrop) && GetNetMode() != NM_DedicatedServer)
        UpdateHoseEndVisual(DeltaSeconds);
}

void ABotanicusWaterReserveActor::EndPlay(const EEndPlayReason::Type Reason)
{
    bEnding=true;GetWorldTimerManager().ClearTimer(StationTimer);
    GetWorldTimerManager().ClearTimer(HoseTimer);
    LakePulseAudio->Stop();
    DestroyLocalHoseArm();
    if (auto* Character = PresentedHoseHolder.Get())
        Character->SetPresentedLakeHose(this, false);
    SceneRoot->TransformUpdated.RemoveAll(this);
    if(HasAuthority() && State.Can)ReleaseCan(State.Can);
    StopCosmetics();Super::EndPlay(Reason);
}
void ABotanicusWaterReserveActor::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ABotanicusWaterReserveActor, State);
    DOREPLIFETIME(ABotanicusWaterReserveActor, StoredWater);
    DOREPLIFETIME(ABotanicusWaterReserveActor, Hose);
}

ABotanicusWateringCanActor* ABotanicusWaterReserveActor::GetDockedCan() const {return State.Can;}
