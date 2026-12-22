#include "Visuals/BotanicusSoilPourComponent.h"
#include "Delivery/BotanicusPlaceableItemActor.h"
#include "Components/StaticMeshComponent.h"
#include "Growing/BotanicusPlantPotActor.h"
#include "Growing/BotanicusMultiPlantPotActor.h"
#include "IllegalTrade/BotanicusIllegalPlanterActor.h"
#include "BotanicusCharacter.h"
#include "BotanicusPlayerController.h"
#include "Components/SkeletalMeshComponent.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "ProceduralMeshComponent.h"
#include "Materials/MaterialInterface.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"
#include "Engine/World.h"

namespace
{
    constexpr float SoilGravity = -700.0f;
    constexpr int32 MaxClumps = 132;
    constexpr double ClumpInterval = 1.0 / 178.0;
}
UBotanicusSoilPourComponent::UBotanicusSoilPourComponent()
{
    PrimaryComponentTick.bCanEverTick=false;SetIsReplicatedByDefault(true);
    PourSystem=TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(TEXT("/Game/Botanicus/VFX/Soil/NS_Botanicus_SoilPour.NS_Botanicus_SoilPour")));
    ContactSystem=TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(TEXT("/Game/Botanicus/VFX/Soil/NS_Botanicus_SoilContact.NS_Botanicus_SoilContact")));
}
void UBotanicusSoilPourComponent::BeginPlay()
{
    Super::BeginPlay();
    if (GetNetMode() != NM_DedicatedServer)
    {
        ClumpRandom.GenerateNewSeed();
        LoadedPour = PourSystem.LoadSynchronous();
        LoadedContact = ContactSystem.LoadSynchronous();
        if (LoadedPour) LoadedPour->PrecacheAssetPSOs();
        if (LoadedContact) LoadedContact->PrecacheAssetPSOs();
        StreamMaterial = LoadObject<UMaterialInterface>(nullptr,
            TEXT("/Game/Botanicus/Materials/Soil/M_BotanicusSoilWetPatchesV2.M_BotanicusSoilWetPatchesV2"));
    }
    OnRep_Pour();
}
void UBotanicusSoilPourComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{Super::GetLifetimeReplicatedProps(OutLifetimeProps);DOREPLIFETIME(ThisClass,Pour);}
void UBotanicusSoilPourComponent::Transferred(APawn* Source,int32 Slot)
{
    if(!GetOwner()->HasAuthority() || !IsValid(Source))return;
    if(Pour.Source==Source && Pour.Slot==Slot)return;
    Pour.Source=Source;Pour.Slot=Slot;GetOwner()->ForceNetUpdate();OnRep_Pour();
}
void UBotanicusSoilPourComponent::StopTransfer()
{
    if(!GetOwner()->HasAuthority() || !Pour.Source)return;
    Pour.Source=nullptr;GetOwner()->ForceNetUpdate();OnRep_Pour();
}
FVector UBotanicusSoilPourComponent::Surface() const
{
    if(auto* Planter=Cast<ABotanicusMultiPlantPotActor>(GetOwner()))return Planter->GetSoilPourTarget(Pour.Source);
    if(auto* Pot=Cast<ABotanicusPlantPotActor>(GetOwner()))return Pot->GetSoilSurfaceForSlot(Pour.Slot);
    if(auto* Pot=Cast<ABotanicusIllegalPlanterActor>(GetOwner()))return Pot->GetSoilPourTarget(Pour.Source);
    return GetOwner()->GetActorLocation();
}
FVector UBotanicusSoilPourComponent::BagMouth(const UStaticMeshComponent& Mesh, const FVector& NormalizedOffset)
{
    FVector Min, Max;
    Mesh.GetLocalBounds(Min, Max);
    return Mesh.GetComponentTransform().TransformPosition((Min + Max) * .5 + (Max - Min) * .5 * NormalizedOffset);
}

void UBotanicusSoilPourComponent::OnRep_Pour()
{
    if(GetNetMode()==NM_DedicatedServer || !HasBegunPlay() || !GetWorld())return;
    auto* Character = Cast<ABotanicusCharacter>(Pour.Source);
    if (ActionSource.Get() != Character)
    {
        if (auto* Previous = ActionSource.Get())
            Previous->SetRobotActionState(EBotanicusRobotAction::PourSoil, this, false);
        ActionSource = Character;
    }
    auto& T=GetWorld()->GetTimerManager();T.ClearTimer(CleanupTimer);
    if(IsValid(Pour.Source))
    {
        StartedAt = GetWorld()->GetTimeSeconds();
        NextClumpAt = StartedAt;
        UpdateLocal();
        T.SetTimer(UpdateTimer,this,&ThisClass::UpdateLocal,1.f/30,true);
    }
    else
    {
        if (Clumps.IsEmpty()) T.ClearTimer(UpdateTimer);
        for(auto* FX:{Stream.Get(),Contact.Get()})if(FX){FX->SetVariableFloat(TEXT("User.SpawnRate"),0);FX->SetVariableFloat(TEXT("User.DustRate"),0);FX->Deactivate();}
        T.SetTimer(CleanupTimer,this,&ThisClass::ClearVisuals,.8f,false);
    }
}
void UBotanicusSoilPourComponent::UpdateLocal()
{
    const double Now = GetWorld()->GetTimeSeconds();
    if (!IsValid(Pour.Source))
    {
        if (!GetWorld()->GetTimerManager().IsTimerActive(CleanupTimer))
        {
            ClearVisuals();
            return;
        }
        UpdateClumps(Now);
        if (Clumps.IsEmpty()) GetWorld()->GetTimerManager().ClearTimer(UpdateTimer);
        return;
    }
    auto* C=Cast<ABotanicusCharacter>(Pour.Source);FVector Mouth=Pour.Source->GetPawnViewLocation()+Pour.Source->GetActorForwardVector()*40-FVector(0,0,20);
    if(C)
    {
        if(C->IsLocallyControlled())
        {if(auto* PC=Cast<ABotanicusPlayerController>(C->GetController()))Mouth=PC->GetSoilBagMouth(BagMouthNormalizedOffset);}
        else if (const auto* Bag = C->GetObservedQuickBarItem(); Bag && Bag->GetItemKey() == TEXT("PottingSoil"))
            Mouth = BagMouth(*Bag->Mesh, BagMouthNormalizedOffset);
        else if(C->GetMesh()->DoesSocketExist(TEXT("hand_r")))Mouth=C->GetMesh()->GetSocketLocation(TEXT("hand_r"));
    }
    const FVector To=Surface();
    if (C)
        C->SetRobotActionState(EBotanicusRobotAction::PourSoil, this, true, To, true);
    const float Flight=FMath::Clamp(FVector::Dist(Mouth,To)/500.f,.16f,.65f);
    const FVector LaunchVelocity = (To - Mouth) / Flight - FVector(0, 0, SoilGravity * Flight * 0.5f);
    EmitClumps(Mouth, LaunchVelocity, Flight, Now);
    UpdateClumps(Now);
    auto Spawn=[&](TObjectPtr<UNiagaraComponent>& FX,UNiagaraSystem* System,FVector Position)
    {if(!FX && System)FX=UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(),System,Position,FRotator::ZeroRotator,FVector::OneVector,false,false,ENCPoolMethod::None);};
    Spawn(Stream,LoadedPour.Get(),Mouth);Spawn(Contact,LoadedContact.Get(),To);
    if(Stream)
    {
        Stream->SetWorldLocation(Mouth);Stream->SetVariableFloat(TEXT("User.SpawnRate"),FMath::Clamp(ParticlesPerSecond,0.f,220.f));
        Stream->SetVariableFloat(TEXT("User.Lifetime"),Flight);Stream->SetVariableFloat(TEXT("User.SizeMin"),FMath::Clamp(GrainSize,.1f,3.f)*.6f);Stream->SetVariableFloat(TEXT("User.SizeMax"),FMath::Clamp(GrainSize,.1f,3.f)*1.4f);
        Stream->SetVariableFloat(TEXT("User.Radius"), ClumpSpread);
        Stream->SetVariableLinearColor(TEXT("User.Tint"), FLinearColor(0.055f, 0.030f, 0.016f));
        Stream->SetVariableVec3(TEXT("User.Velocity"), LaunchVelocity);
        if(!Stream->IsActive())Stream->Activate(true);
    }
    if(Contact)
    {
        Contact->SetWorldLocation(To);const bool bArrived=GetWorld()->GetTimeSeconds()-StartedAt>=Flight;
        Contact->SetVariableFloat(TEXT("User.SpawnRate"), 0.0f);
        Contact->SetVariableFloat(TEXT("User.DustRate"), bArrived ? 22.0f : 0.0f);
        Contact->SetVariableFloat(TEXT("User.Radius"), 4.0f);
        Contact->SetVariableFloat(TEXT("User.DustSize"), 5.5f);
        Contact->SetVariableLinearColor(TEXT("User.DustTint"), FLinearColor(0.10f, 0.072f, 0.045f, 0.075f));
        if(!Contact->IsActive())Contact->Activate(true);
    }
}
void UBotanicusSoilPourComponent::EmitClumps(
    const FVector& Mouth, const FVector& LaunchVelocity, float Flight, double Now)
{
    if (!StreamMaterial || ClumpSpread <= 0.0f) return;

    // Limit catch-up after a frame hitch, so the stream does not release a single large burst.
    NextClumpAt = FMath::Max(NextClumpAt, Now - 4.0 * ClumpInterval);
    for (; NextClumpAt <= Now && Clumps.Num() < MaxClumps; NextClumpAt += ClumpInterval)
    {
        const float Size = ClumpRandom.FRandRange(0.45f, 1.45f);
        const FVector Scatter = ClumpRandom.VRand();
        FSoilClump& Clump = Clumps.AddDefaulted_GetRef();
        Clump.Origin = Mouth + Scatter * ClumpSpread * ClumpRandom.FRand();
        Clump.Velocity = LaunchVelocity + Scatter * ClumpRandom.FRandRange(8.0f, 34.0f);
        Clump.Scale = FVector(Size, Size * ClumpRandom.FRandRange(0.52f, 1.1f), Size * 0.75f);
        Clump.Rotation = FRotator(ClumpRandom.FRandRange(-180.0f, 180.0f),
            ClumpRandom.FRandRange(-180.0f, 180.0f), ClumpRandom.FRandRange(-180.0f, 180.0f));
        Clump.SpawnTime = NextClumpAt;
        Clump.Lifetime = Flight * ClumpRandom.FRandRange(0.83f, 1.02f);
        Clump.Tone = ClumpRandom.FRandRange(0.20f, 1.0f);
    }
}

void UBotanicusSoilPourComponent::UpdateClumps(double Now)
{
    Clumps.RemoveAllSwap([Now](const FSoilClump& Clump) { return Now - Clump.SpawnTime >= Clump.Lifetime; });
    if (Clumps.IsEmpty())
    {
        if (ClumpMesh) ClumpMesh->SetVisibility(false);
        return;
    }
    if (!ClumpMesh)
    {
        ClumpMesh = NewObject<UProceduralMeshComponent>(GetOwner());
        ClumpMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        ClumpMesh->SetCastShadow(false);
        ClumpMesh->SetMaterial(0, StreamMaterial);
        ClumpMesh->RegisterComponent();
    }

    // Isolated faceted pieces share a mesh section and a single material draw.
    static const FVector Points[] = {
        {1.0, 0.1, 0.0}, {0.1, 0.9, 0.2}, {-0.9, -0.1, 0.0}, {0.0, -0.85, -0.15},
        {0.12, -0.14, 0.9}, {-0.20, 0.10, -0.7}};
    static constexpr int32 Faces[][3] = {
        {0, 4, 1}, {1, 4, 2}, {2, 4, 3}, {3, 4, 0}, {0, 1, 5}, {1, 2, 5}, {2, 3, 5}, {3, 0, 5}};
    constexpr int32 VertexCount = MaxClumps * UE_ARRAY_COUNT(Faces) * 3;
    TArray<FVector> Vertices, Normals;
    TArray<FVector2D> UVs;
    TArray<FLinearColor> Colors;
    const TArray<FProcMeshTangent> Tangents;
    Vertices.Reserve(VertexCount);
    Normals.Reserve(VertexCount);
    UVs.Reserve(VertexCount);
    Colors.Reserve(VertexCount);

    const FVector MeshOrigin = GetOwner()->GetActorLocation();
    for (const FSoilClump& Clump : Clumps)
    {
        const double Age = Now - Clump.SpawnTime;
        const FVector Centre = Clump.Origin - MeshOrigin + Clump.Velocity * Age +
            FVector(0, 0, 0.5 * SoilGravity * Age * Age);
        const FQuat Rotation = (Clump.Rotation + FRotator(340, 210, 170) * Age).Quaternion();
        for (const auto& Face : Faces)
        {
            const FVector A = Rotation.RotateVector(Points[Face[0]] * Clump.Scale);
            const FVector B = Rotation.RotateVector(Points[Face[1]] * Clump.Scale);
            const FVector C = Rotation.RotateVector(Points[Face[2]] * Clump.Scale);
            const FVector Normal = FVector::CrossProduct(C - A, B - A).GetSafeNormal();
            Vertices.Append({Centre + A, Centre + B, Centre + C});
            Normals.Append({Normal, Normal, Normal});
            const FVector2D UV(Clump.Tone, Clump.Tone * 0.7);
            UVs.Append({UV, UV, UV});
            const FLinearColor Color(Clump.Tone, Clump.Tone, Clump.Tone, 1.0f);
            Colors.Append({Color, Color, Color});
        }
    }

    // Degenerate triangles fill inactive slots so updates can reuse the render section.
    Vertices.SetNumZeroed(VertexCount);
    Normals.SetNumZeroed(VertexCount);
    UVs.SetNumZeroed(VertexCount);
    Colors.SetNumZeroed(VertexCount);
    ClumpMesh->SetWorldLocation(MeshOrigin);
    if (ClumpMesh->GetNumSections() == 0)
    {
        TArray<int32> Triangles;
        Triangles.Reserve(VertexCount);
        for (int32 Index = 0; Index < VertexCount; ++Index) Triangles.Add(Index);
        ClumpMesh->CreateMeshSection_LinearColor(0, Vertices, Triangles, Normals, UVs, Colors, Tangents, false, false);
    }
    else
    {
        ClumpMesh->UpdateMeshSection_LinearColor(0, Vertices, Normals, UVs, Colors, Tangents, false);
    }
    ClumpMesh->SetVisibility(true);
}

void UBotanicusSoilPourComponent::ClearVisuals()
{
    if(GetWorld()){GetWorld()->GetTimerManager().ClearTimer(UpdateTimer);GetWorld()->GetTimerManager().ClearTimer(CleanupTimer);}
    for(auto* FX:{Stream.Get(),Contact.Get()})if(FX){FX->SetAutoDestroy(false);FX->DeactivateImmediate();FX->DestroyComponent();}
    Stream=nullptr;Contact=nullptr;
    Clumps.Reset();
    if (ClumpMesh)
    {
        ClumpMesh->DestroyComponent();
        ClumpMesh = nullptr;
    }
}
void UBotanicusSoilPourComponent::EndPlay(const EEndPlayReason::Type Reason)
{
    if (auto* Character = ActionSource.Get())
        Character->SetRobotActionState(EBotanicusRobotAction::PourSoil, this, false);
    ClearVisuals();
    Super::EndPlay(Reason);
}
