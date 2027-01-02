#include "Visuals/BotanicusJuiceWorldSubsystem.h"
#include "Visuals/BotanicusJuiceSettings.h"
#include "Visuals/BotanicusPlacementJuiceSettings.h"
#include "Sales/Checkout/BotanicusCheckoutSettings.h"
#include "Visuals/BotanicusJuiceRelay.h"
#include "Growing/BotanicusPlantSubsystem.h"
#include "Visuals/BotanicusPotSoilVisualActor.h"
#include "Audio/BotanicusAudioRelay.h"
#include "BotanicusCharacter.h"
#include "BotanicusPlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/ChildActorComponent.h"
#include "Components/DecalComponent.h"
#include "Growing/BotanicusBucketSurface.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Growing/BotanicusWateringCanActor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NiagaraComponent.h"
#include "ProceduralMeshComponent.h"
#include "NiagaraSystem.h"
#include "NiagaraSystemInstanceController.h"
#include "NiagaraSystemInstance.h"
#include "NiagaraEmitterInstance.h"
#include "TimerManager.h"
#include "Audio/BotanicusAudioWorldSubsystem.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "Scalability.h"
#include "Curves/CurveFloat.h"
#include "Materials/MaterialInterface.h"
#include "Visuals/BotanicusNoctifloreSettings.h"
#include "UObject/ConstructorHelpers.h"

UBotanicusJuiceWorldSubsystem::UBotanicusJuiceWorldSubsystem()
{
	static ConstructorHelpers::FObjectFinderOptional<UMaterialInterface> WetFloor(
		TEXT("/Game/Botanicus/Materials/Effects/M_BotanicusWetFloor.M_BotanicusWetFloor"));
	WetFloorMaterial = WetFloor.Get();
	PotRunoffMaterial = BotanicusBucketSurface::LoadMaterial();
}

bool UBotanicusJuiceWorldSubsystem::DoesSupportWorldType(EWorldType::Type Type) const
{
	return Type==EWorldType::Game || Type==EWorldType::PIE;
}
void UBotanicusJuiceWorldSubsystem::OnWorldBeginPlay(UWorld& World)
{
	Super::OnWorldBeginPlay(World);
	if(World.GetNetMode()!=NM_Client) GetRelay();
	if(World.GetNetMode()==NM_DedicatedServer) return;
    CheckoutBeamMaterial=GetDefault<UBotanicusCheckoutSettings>()->BeamMaterial.LoadSynchronous();
	const auto* Placement=GetDefault<UBotanicusPlacementJuiceSettings>();
	PlacementHologramMaterial=Placement->HologramMaterial.LoadSynchronous();
    PickupCurve=Placement->PickupPopCurve.LoadSynchronous();
	PlacementFlightCurve=Placement->FlightCurve.LoadSynchronous();PlacementGrowthCurve=Placement->GrowthCurve.LoadSynchronous();PlacementBounceCurve=Placement->BounceCurve.LoadSynchronous();
	const auto* Settings=GetDefault<UBotanicusJuiceSettings>();
	MotionCatalog=Settings->MotionCatalog.LoadSynchronous();
	NoctifloreCatalog=GetDefault<UBotanicusNoctifloreSettings>()->GlowCatalog.LoadSynchronous();
	SporeSystem=GetDefault<UBotanicusNoctifloreSettings>()->SporeSystem.LoadSynchronous();
	ShadowPlantMaterial = LoadObject<UMaterialInterface>(nullptr,
		TEXT("/Game/Botanicus/VFX/Shadow/M_ShadowPlantPenumbra.M_ShadowPlantPenumbra"));
	FirePlantMaterial = LoadObject<UMaterialInterface>(nullptr,
		TEXT("/Game/Botanicus/VFX/Fire/M_FirePlantHeatPlume.M_FirePlantHeatPlume"));
	MagmoraLavaCatalog = LoadObject<UBotanicusPlantMotionCatalog>(nullptr,
		TEXT("/Game/Botanicus/VFX/Fire/DA_MagmoraLava.DA_MagmoraLava"));
	NormalPlantCatalog = LoadObject<UBotanicusPlantMotionCatalog>(nullptr,
		TEXT("/Game/Botanicus/VFX/NormalPlants/DA_NormalPlantBreeze.DA_NormalPlantBreeze"));
	NormalPollenSystem = LoadObject<UNiagaraSystem>(nullptr,
		TEXT("/Game/Botanicus/VFX/NormalPlants/NS_NormalPlantPollen.NS_NormalPlantPollen"));
	WaterPlantCatalog = LoadObject<UBotanicusPlantMotionCatalog>(nullptr,
		TEXT("/Game/Botanicus/VFX/WaterPlants/DA_WaterPlantMaterials.DA_WaterPlantMaterials"));
	WaterPlantMist = LoadObject<UMaterialInterface>(nullptr,
		TEXT("/Game/Botanicus/VFX/WaterPlants/M_WaterPlantMist.M_WaterPlantMist"));
	IceGroundMaterial = LoadObject<UMaterialInterface>(nullptr,
		TEXT("/Game/Botanicus/VFX/Ice/M_IcePlantGroundFrost.M_IcePlantGroundFrost"));
	IceSnowMaterial = LoadObject<UMaterialInterface>(nullptr,
		TEXT("/Game/Botanicus/VFX/Ice/M_IcePlantSoilSnow.M_IcePlantSoilSnow"));
	IceMistMaterial = LoadObject<UMaterialInterface>(nullptr,
		TEXT("/Game/Botanicus/VFX/Ice/M_IcePlantWhiteMist.M_IcePlantWhiteMist"));
	IceFoliageCatalog = LoadObject<UBotanicusPlantMotionCatalog>(nullptr,
		TEXT("/Game/Botanicus/VFX/Ice/DA_IceFoliageFrost.DA_IceFoliageFrost"));
	IceFlakeSystem = LoadObject<UNiagaraSystem>(nullptr,
		TEXT("/Game/Botanicus/VFX/Ice/NS_IcePlantSnowflakes.NS_IcePlantSnowflakes"));
	PlantEffectSphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	UpdateNoctiflores(); // Apply disabled/custom settings before the first rendered frame.
	UpdateMotionParameters();
	WaterSystem = Settings->WaterSystem.LoadSynchronous();
	WaterStreamMaterial=Settings->WaterStreamMaterial.LoadSynchronous();BurstSystem=Settings->BurstSystem.LoadSynchronous();
	WateringCanFlowMaterial = Settings->WateringCanFlowMaterial.LoadSynchronous();
	World.GetTimerManager().SetTimer(ReconcileTimer,this,&UBotanicusJuiceWorldSubsystem::ReconcileWater,.1f,true);
}
ABotanicusJuiceRelay* UBotanicusJuiceWorldSubsystem::GetRelay()
{
	if(Relay.IsValid()) return Relay.Get();
	for(TActorIterator<ABotanicusJuiceRelay> It(GetWorld());It;++It) {Relay=*It;return *It;}
	if(GetWorld()->GetNetMode()!=NM_Client) Relay=GetWorld()->SpawnActor<ABotanicusJuiceRelay>();
	return Relay.Get();
}
void UBotanicusJuiceWorldSubsystem::PlantSucceeded(AActor* Pot,const FVector& Position)
{
	if(IsValid(Pot) && Pot->HasAuthority())
		if(auto* Juice=Pot->GetWorld()->GetSubsystem<UBotanicusJuiceWorldSubsystem>())
			if(auto* Events=Juice->GetRelay()) Events->PlantSucceeded(Pot,Position);
}
FVector UBotanicusJuiceWorldSubsystem::SoilSurface(AActor* Pot,const FVector& Hint)
{
	if(!IsValid(Pot)) return Hint;
	TArray<UStaticMeshComponent*> Meshes;Pot->GetComponents(Meshes);
	for(auto* Mesh:Meshes) if(Mesh->GetFName()==TEXT("MultiSoil")) return FVector(Hint.X,Hint.Y,Mesh->Bounds.Origin.Z+Mesh->Bounds.BoxExtent.Z);
	TArray<UChildActorComponent*> Children;Pot->GetComponents(Children);
	for(auto* Child:Children) if(auto* Soil=Cast<ABotanicusPotSoilVisualActor>(Child->GetChildActor())) return Soil->GetSurfaceCentre();
	return Hint;
}
FVector UBotanicusJuiceWorldSubsystem::ListenerPosition() const
{
	const APlayerController* PC=GetWorld()->GetFirstPlayerController();
	return PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() : FVector::ZeroVector;
}
UNiagaraComponent* UBotanicusJuiceWorldSubsystem::CreateEffect(UNiagaraSystem* System)
{
	if(!System || GetWorld()->GetNetMode()==NM_DedicatedServer) return nullptr;
	auto* Component=NewObject<UNiagaraComponent>(GetWorld());
	Component->SetAutoActivate(false);Component->SetAutoDestroy(false);Component->SetAsset(System);
	Component->SetCastShadow(false);Component->RegisterComponentWithWorld(GetWorld());
	return Component;
}
void UBotanicusJuiceWorldSubsystem::ReceivePlant(uint32 Sequence,AActor* Pot,const FVector& Position)
{
	if(Sequence==0 || static_cast<int32>(Sequence-LastPlantSequence)<=0) return;
	LastPlantSequence=Sequence;
	const auto* S=GetDefault<UBotanicusJuiceSettings>();
	if(!S->bEnabled || !S->bPlantingBurst || S->PlantingIntensity<=0 || !IsValid(Pot) || FVector::DistSquared(ListenerPosition(),Position)>FMath::Square(S->PlantingDisplayDistance)) return;
	SpawnBurst(Pot,Position+FVector(0,0,1.5f),S->SoilTint,FMath::Clamp(FMath::RoundToInt(S->PlantingCount*S->PlantingIntensity),1,24),2.1f*S->PlantingIntensity,S->PlantingLifetime,60.f);
	++PlantBursts;
}
void UBotanicusJuiceWorldSubsystem::ReceiveWateringSuccess(AActor* Pot, const FVector& Position)
{
	const auto* Settings = GetDefault<UBotanicusJuiceSettings>();
	if (!Settings->bEnabled ||
		FVector::DistSquared(ListenerPosition(), Position) > FMath::Square(Settings->PlantingDisplayDistance))
		return;

	constexpr int32 Clusters = 4;
	for (int32 Index = 0; Index < Clusters; ++Index)
	{
		const double Angle = (Index + 0.5) * 2. * UE_DOUBLE_PI / Clusters;
		const FVector Offset(9. * FMath::Cos(Angle), 9. * FMath::Sin(Angle), 5.);
		SpawnBurst(Pot, Position + Offset, FLinearColor(0.25f, 0.95f, 0.12f), 4, 1.5f, 0.72f, 75.f);
	}
}

void UBotanicusJuiceWorldSubsystem::SpawnBurst(AActor* Surface,const FVector& Position,const FLinearColor& Tint,int32 Count,float Size,float Lifetime,float Speed,AActor* Source)
{
	if(!IsValid(Surface) || Bursts.Num()>=GetDefault<UBotanicusJuiceSettings>()->MaximumBurstComponents) return;
	auto* Component=CreateEffect(BurstSystem);if(!Component) return;
	Component->SetWorldLocation(Position);Component->SetVariableInt(TEXT("User.BurstCount"),Count);
	Component->SetVariableFloat(TEXT("User.Lifetime"),FMath::Clamp(Lifetime,.1f,.8f));
	Component->SetVariableFloat(TEXT("User.Size"),FMath::Clamp(Size,.2f,4.f));
	Component->SetVariableLinearColor(TEXT("User.Tint"),Tint);Component->SetVariableVec3(TEXT("User.Velocity"),FVector(0,0,Speed));
	Component->SetVariableVec3(TEXT("User.Gravity"),FVector(0,0,-180));Component->Activate(true);
	auto& Burst=Bursts.AddDefaulted_GetRef();Burst.Component=Component;Burst.Surface=Surface;Burst.Source=Source ? Source : Surface;Burst.ExpireAt=GetWorld()->GetTimeSeconds()+Lifetime+.15;
}
void UBotanicusJuiceWorldSubsystem::SetSoilWetness(UObject* Owner,UMaterialInstanceDynamic* Material,float Wetness,float Exponent)
{
	if(!IsValid(Owner) || !Material || !Owner->GetWorld() || Owner->GetWorld()->GetNetMode()==NM_DedicatedServer) return;
	const auto* S=GetDefault<UBotanicusJuiceSettings>();
	const float Target=FMath::Clamp(FMath::Pow(FMath::Clamp(Wetness,0.f,1.f),Exponent)*(S->bEnabled ? S->WetnessIntensity : 1.f),0.f,1.f);
	auto* Juice=Owner->GetWorld()->GetSubsystem<UBotanicusJuiceWorldSubsystem>();
	if(!Juice || !Owner->GetWorld()->HasBegunPlay() || !S->bEnabled) {if(Juice) Juice->WetnessTransitions.Remove(Material);Material->SetScalarParameterValue(TEXT("Wetness"),Target);return;}
	auto* Existing=Juice->WetnessTransitions.Find(Material);
	const float Current=Existing ? Existing->Current : Material->K2_GetScalarParameterValue(TEXT("Wetness"));
	if(FMath::IsNearlyEqual(Current,Target,.001f)) {Material->SetScalarParameterValue(TEXT("Wetness"),Target);Juice->WetnessTransitions.Remove(Material);return;}
	auto& Blend=Juice->WetnessTransitions.FindOrAdd(Material);Blend.Owner=Owner;Blend.Material=Material;Blend.Current=Current;Blend.Target=Target;
}
bool UBotanicusJuiceWorldSubsystem::IsTickable() const
{
	return Super::IsTickable() && GetWorld() && GetWorld()->GetNetMode()!=NM_DedicatedServer && (!MaturePlantReplays.IsEmpty() || !Water.IsEmpty() || !PotRunoff.IsEmpty() || !Bursts.IsEmpty() || !WetnessTransitions.IsEmpty() || !PlacementHolograms.IsEmpty() || !PlacementAnimations.IsEmpty() || !PendingPlacements.IsEmpty() || !CheckoutBeams.IsEmpty() || !PickupAnimations.IsEmpty() || !PickupHandGates.IsEmpty() || !PickupHandMasks.IsEmpty());
}
void UBotanicusJuiceWorldSubsystem::Tick(float DeltaTime)
{
    UpdateCheckoutBeams();
    UpdatePickupJuice();
	UpdatePlacementJuice(DeltaTime);
	UpdateWater(DeltaTime);const double Now=GetWorld()->GetTimeSeconds();
	UpdatePotRunoff(Now);
	UpdateMaturePlantReplays(Now);
	for(int32 I=Bursts.Num()-1;I>=0;--I) if(!Bursts[I].Surface.IsValid() || !Bursts[I].Source.IsValid() || Now>=Bursts[I].ExpireAt) {if(Bursts[I].Component) {Bursts[I].Component->DeactivateImmediate();Bursts[I].Component->DestroyComponent();}Bursts.RemoveAtSwap(I);}
	for(auto It=WetnessTransitions.CreateIterator();It;++It)
	{
		auto& Blend=It.Value();if(!Blend.Owner.IsValid() || !Blend.Material.IsValid()) {It.RemoveCurrent();continue;}
		Blend.Current=FMath::FInterpTo(Blend.Current,Blend.Target,DeltaTime,FMath::Max(.1f,GetDefault<UBotanicusJuiceSettings>()->WetnessInterpolationSpeed));
		if(FMath::IsNearlyEqual(Blend.Current,Blend.Target,.001f)) {Blend.Current=Blend.Target;Blend.Material->SetScalarParameterValue(TEXT("Wetness"),Blend.Current);It.RemoveCurrent();}
		else Blend.Material->SetScalarParameterValue(TEXT("Wetness"),Blend.Current);
	}
}
int32 UBotanicusJuiceWorldSubsystem::GetActiveWaterCount() const
{
	int32 Count = 0;
	for (const auto& Pair : Water)
	{
		const auto& Visual = Pair.Value;
		if (Visual.bDesired && ((Visual.Stream && Visual.Stream->IsVisible()) ||
			(Visual.Bubbles && Visual.Bubbles->IsActive())))
			++Count;
	}
	return Count;
}
int32 UBotanicusJuiceWorldSubsystem::GetParticleCount() const
{
	int32 Count=0;auto Add=[&Count](UNiagaraComponent* Component)
	{
		if(!Component) return;auto Controller=Component->GetSystemInstanceController();if(!Controller.IsValid()) return;
		Controller->WaitForConcurrentTickAndFinalize();
		if(auto* Instance=Controller->GetSystemInstance_Unsafe()) for(const auto& Emitter:Instance->GetEmitters()) Count+=Emitter->GetNumParticles();
	};
	for(const auto& Burst:Bursts) Add(Burst.Component);return Count;
}
void UBotanicusJuiceWorldSubsystem::Deinitialize()
{
    ClearCheckoutBeams();
    ClearPickupJuice();
	ClearPlacementJuice();
	GetWorld()->GetTimerManager().ClearTimer(ReconcileTimer);
	for (auto& Pair : Water)
	{
		if (Pair.Value.Stream) Pair.Value.Stream->DestroyComponent();
		if (Pair.Value.Bubbles) Pair.Value.Bubbles->DestroyComponent();
		if (IsValid(Pair.Value.RemoteCan)) Pair.Value.RemoteCan->Destroy();
	}
	for (auto& Runoff : PotRunoff)
	{
		Runoff.Cascade->DestroyComponent();
		if (Runoff.Drips)
			Runoff.Drips->DestroyComponent();
		Runoff.Puddle->DestroyComponent();
	}
	PotRunoff.Reset();
	for(auto& Burst:Bursts) if(Burst.Component) {Burst.Component->DeactivateImmediate();Burst.Component->DestroyComponent();}
	ClearNoctifloreSpores();NoctifloreCandidates.Reset();
	ClearShadowPlants();
	ShadowPlantCandidates.Reset();
	ClearFirePlants();
	FirePlantCandidates.Reset();
	ClearWaterPlants();
	WaterPlantCandidates.Reset();
	ClearNormalPlants();
	NormalPlantCandidates.Reset();
	ClearIcePlants();
	IcePlantCandidates.Reset();
	MaturePlantReplays.Reset();
	Water.Reset();Bursts.Reset();WetnessTransitions.Reset();Super::Deinitialize();
}

namespace
{
constexpr uint8 DeadPlantDiscardEvent = 5;
constexpr uint8 PlantUprootEvent = 6;

FVector LifecyclePosition(AActor* Pot,UStaticMeshComponent* Foliage)
{
	return IsValid(Foliage) ? Foliage->Bounds.Origin+FVector(0,0,Foliage->Bounds.BoxExtent.Z*.35f) : Pot->GetActorLocation()+FVector(0,0,35);
}
}
void UBotanicusJuiceWorldSubsystem::Growth(AActor* Pot,float Before,float After,UStaticMeshComponent* Foliage)
{
	if(!IsValid(Pot) || !Pot->HasAuthority()) return;
	// Share the established audio thresholds without emitting another sound.
	const FName Event=UBotanicusAudioWorldSubsystem::GrowthEvent(Before,After);
	const uint8 Id=Event==TEXT("Mature") ? 3 : Event==TEXT("GrowthLarge") ? 2 : Event==TEXT("GrowthYoung") ? 1 : 0;
	if(Id) if(auto* Juice=Pot->GetWorld()->GetSubsystem<UBotanicusJuiceWorldSubsystem>())
		if(auto* Events=Juice->GetRelay()) Events->Lifecycle(Pot,Id,LifecyclePosition(Pot,Foliage));
}
void UBotanicusJuiceWorldSubsystem::HarvestSucceeded(AActor* Pot,UStaticMeshComponent* Foliage)
{
	if(IsValid(Pot) && Pot->HasAuthority()) if(auto* Juice=Pot->GetWorld()->GetSubsystem<UBotanicusJuiceWorldSubsystem>())
		if(auto* Events=Juice->GetRelay()) Events->Lifecycle(Pot,4,LifecyclePosition(Pot,Foliage));
}
void UBotanicusJuiceWorldSubsystem::DeadPlantDiscarded(AActor* Pot, const FVector& Position)
{
	if (!IsValid(Pot) || !Pot->HasAuthority()) return;
	UBotanicusAudioWorldSubsystem::Emit(Pot, TEXT("DeadPlantDiscard"), Position);
	if (auto* Juice = Pot->GetWorld()->GetSubsystem<UBotanicusJuiceWorldSubsystem>())
	{
		if (auto* Events = Juice->GetRelay()) Events->Lifecycle(Pot, DeadPlantDiscardEvent, Position);
	}
}

void UBotanicusJuiceWorldSubsystem::PlantUprooted(AActor* Pot, const FVector& Position)
{
	if (!IsValid(Pot) || !Pot->HasAuthority()) return;
	if (auto* Juice = Pot->GetWorld()->GetSubsystem<UBotanicusJuiceWorldSubsystem>())
	{
		if (auto* Events = Juice->GetRelay()) Events->Lifecycle(Pot, PlantUprootEvent, Position);
	}
}

void UBotanicusJuiceWorldSubsystem::ReceiveLifecycle(uint32 Sequence,AActor* Pot,uint8 Event,const FVector& Position)
{
	if(Sequence==0 || static_cast<int32>(Sequence-LastLifecycleSequence)<=0) return;
	LastLifecycleSequence=Sequence;
	const auto* S=GetDefault<UBotanicusJuiceSettings>();
	if(!S->bEnabled || !S->bLifecycleBursts || S->TransitionIntensity<=0 || !IsValid(Pot) ||
		Event<1 || Event>PlantUprootEvent ||
		FVector::DistSquared(ListenerPosition(),Position)>FMath::Square(S->GrowthDisplayDistance)) return;
	if (Event == PlantUprootEvent)
	{
		const int32 Previous = Bursts.Num();
		SpawnBurst(Pot, Position + FVector(0, 0, 14), FLinearColor(0.21f, 0.10f, 0.045f, 0.92f),
			6, 1.7f, 0.38f, -12.0f);
		if (Bursts.Num() > Previous)
		{
			++LifecycleBursts;
			LastLifecycleEvent = Event;
		}
		return;
	}
	if (Event == DeadPlantDiscardEvent)
	{
		if (Bursts.Num() >= S->MaximumBurstComponents) return;
		if (!DeadPlantAshSystem)
		{
			DeadPlantAshSystem = LoadObject<UNiagaraSystem>(nullptr,
				TEXT("/Game/Botanicus/VFX/DeadPlant/NS_DeadPlantAsh.NS_DeadPlantAsh"));
		}
		if (auto* Component = CreateEffect(DeadPlantAshSystem))
		{
			Component->SetWorldLocation(Position + FVector(0, 0, 5));
			Component->Activate(true);
			auto& Burst = Bursts.AddDefaulted_GetRef();
			Burst.Component = Component;
			Burst.Surface = Pot;
			Burst.Source = Pot;
			Burst.ExpireAt = GetWorld()->GetTimeSeconds() + 1.0;
			++LifecycleBursts;
			LastLifecycleEvent = Event;
		}
		return;
	}
	const int32 Count=FMath::Clamp(FMath::RoundToInt((Event==1 ? S->YoungCount : Event==2 ? S->DevelopedCount : Event==3 ? S->MatureCount : S->HarvestCount)*S->TransitionIntensity),0,16);
	if(Count==0) return;
	const int32 Previous=Bursts.Num();
	SpawnBurst(Pot,Position,Event==3 ? S->MatureTint : Event==4 ? S->HarvestTint : S->GrowthTint,Count,1.3f*S->TransitionIntensity,Event==3 ? S->MatureLifetime : Event==4 ? S->HarvestLifetime : S->TransitionLifetime,Event==3 ? 32.f : 24.f);
	if(Bursts.Num()>Previous) {++LifecycleBursts;LastLifecycleEvent=Event;}
}
void UBotanicusJuiceWorldSubsystem::UpdateMotionParameters()
{
	if(!MotionCatalog || !MotionCatalog->Parameters) return;
	const auto* S=GetDefault<UBotanicusJuiceSettings>();
	const bool bEnabled=S->bEnabled && S->bOrganicMotion && (!S->bDisableMotionOnLowEffectsQuality || Scalability::GetQualityLevels().EffectsQuality>0);
	const FVector Values(bEnabled ? FMath::Clamp(S->MotionAmplitude,0.f,.75f) : 0.f,FMath::Clamp(S->MotionSpeed,.1f,2.f),FMath::Max(100.f,S->GrowthDisplayDistance));
	if(Values.Equals(CachedMotionParameters)) return;
	if(auto* Instance=GetWorld()->GetParameterCollectionInstance(MotionCatalog->Parameters))
	{
		Instance->SetScalarParameterValue(TEXT("BotanicusMotionAmplitude"),Values.X);
		Instance->SetScalarParameterValue(TEXT("BotanicusMotionSpeed"),Values.Y);
		Instance->SetScalarParameterValue(TEXT("BotanicusMotionDistance"),Values.Z);
		CachedMotionParameters=Values;
	}
}
void UBotanicusJuiceWorldSubsystem::ApplyMagmoraLava(UStaticMeshComponent& Foliage)
{
	if (!MagmoraLavaCatalog)
	{
		return;
	}
	for (int32 Index = 0; Index < Foliage.GetNumMaterials(); ++Index)
	{
		const auto* Material = MagmoraLavaCatalog->Variants.Find(Foliage.GetMaterial(Index));
		if (Material && *Material)
		{
			Foliage.SetMaterial(Index, Material->Get());
		}
	}
}

void UBotanicusJuiceWorldSubsystem::ApplyFallbackWilt(UStaticMeshComponent* Stem, UStaticMeshComponent* Foliage,
	const FVector& Base, float VisualSize, bool bDead)
{
	if (!Stem || !Foliage) return;
	const FQuat Tilt = bDead ? FRotator(51.0f, UBotanicusPlantSubsystem::GetPlantVisualYaw(VisualSize), 0.0f).Quaternion() : FQuat::Identity;
	Stem->SetRelativeRotation(Tilt);
	if (bDead)
	{
		Stem->SetRelativeLocation(Base + Tilt.RotateVector(Stem->GetRelativeLocation() - Base));
		Foliage->SetRelativeLocation(Base + Tilt.RotateVector(Foliage->GetRelativeLocation() - Base));
	}
}

bool UBotanicusJuiceWorldSubsystem::SetPlantCharred(UStaticMeshComponent* Foliage, bool bCharred, bool bWilt)
{
	if (!IsValid(Foliage) || !Foliage->GetWorld() || Foliage->GetNetMode() == NM_DedicatedServer ||
		!Foliage->GetOwner() || Foliage->GetOwner()->ActorHasTag(TEXT("BotanicusPlacementPreview")))
	{
		return false;
	}
	auto* Juice = Foliage->GetWorld()->GetSubsystem<UBotanicusJuiceWorldSubsystem>();
	if (!Juice)
	{
		return false;
	}
	if (bCharred && !Juice->CharredPlantMaterial)
	{
		Juice->CharredPlantMaterial = LoadObject<UMaterialInterface>(nullptr,
			TEXT("/Game/Botanicus/VFX/DeadPlant/M_CharredPlant.M_CharredPlant"));
	}
	UMaterialInterface* Charred = Juice->CharredPlantMaterial;
	if (bCharred && Charred)
	{
		// The charred material uses slots 0-2 for wilt strength, root height and mesh height.
		const UStaticMesh* Mesh = Foliage->GetStaticMesh();
		Foliage->SetCustomPrimitiveDataFloat(0, bWilt && Mesh ? 1.0f : 0.0f);
		if (bWilt && Mesh)
		{
			const FBox Bounds = Mesh->GetBoundingBox();
			Foliage->SetCustomPrimitiveDataFloat(1, Bounds.Min.Z);
			Foliage->SetCustomPrimitiveDataFloat(2, Bounds.GetSize().Z);
		}
	}
	bool bChanged = false;
	if (Charred)
	{
		for (int32 Index = 0; Index < Foliage->GetNumMaterials(); ++Index)
		{
			if ((Foliage->GetMaterial(Index) == Charred) != bCharred)
			{
				Foliage->SetMaterial(Index, bCharred ? Charred : nullptr);
				bChanged = true;
			}
		}
	}
	return bChanged;
}

void UBotanicusJuiceWorldSubsystem::BindFoliage(UStaticMeshComponent* Foliage,bool bAlive,bool bNoctiflore,float Growth)
{
	if(!IsValid(Foliage) || !Foliage->GetWorld() || Foliage->GetWorld()->GetNetMode()==NM_DedicatedServer || !Foliage->GetStaticMesh()) return;
	auto* Juice=Foliage->GetWorld()->GetSubsystem<UBotanicusJuiceWorldSubsystem>();
	if(!Juice || !Juice->MotionCatalog) return;
	if(bNoctiflore && bAlive) Juice->NoctifloreCandidates.FindOrAdd(Foliage);
	else Juice->NoctifloreCandidates.Remove(Foliage);
	const auto* Catalog=bNoctiflore && Juice->NoctifloreCatalog ? Juice->NoctifloreCatalog.Get() : Juice->MotionCatalog.Get();
    // Keep the live 3B/3C MID behind the hologram, instead of creating it again
    // whenever cultivation refreshes an item currently being previewed.
    FBotanicusHologramMesh* HologramCache=nullptr;
    for(auto& Pair:Juice->PlacementHolograms)
    {
        HologramCache=Pair.Value.Meshes.FindByPredicate([Foliage](const auto& R){return R.Mesh==Foliage;});
        if(HologramCache) break;
    }

	for(int32 Index=0;Index<Foliage->GetNumMaterials();++Index)
	{
		UMaterialInterface* Original=Foliage->GetStaticMesh()->GetMaterial(Index);
		const auto* Variant = Catalog->Variants.Find(Original);
		UMaterialInterface* MaterialVariant = Variant ? Variant->Get() : nullptr;
		if (Juice->NormalPlantCatalog)
		{
			const auto* BreezeVariant = Juice->NormalPlantCatalog->Variants.Find(Original);
			if (BreezeVariant && *BreezeVariant)
			{
				MaterialVariant = BreezeVariant->Get();
			}
		}
		if (Juice->WaterPlantCatalog)
		{
			const auto* WaterVariant = Juice->WaterPlantCatalog->Variants.Find(Original);
			if (WaterVariant && *WaterVariant)
			{
				MaterialVariant = WaterVariant->Get();
			}
		}
		if (Juice->IceFoliageCatalog)
		{
			const auto* FrostVariant = Juice->IceFoliageCatalog->Variants.Find(Original);
			if (FrostVariant && *FrostVariant)
			{
				MaterialVariant = FrostVariant->Get();
			}
		}
		if (!MaterialVariant)
		{
			continue;
		}
		if (Juice->MagmoraLavaCatalog)
		{
			const auto* LavaVariant = Juice->MagmoraLavaCatalog->Variants.Find(MaterialVariant);
			if (LavaVariant && *LavaVariant)
			{
				MaterialVariant = LavaVariant->Get();
			}
		}
		const bool bBehindHologram=HologramCache && HologramCache->Materials.IsValidIndex(Index);
        auto* MID=Cast<UMaterialInstanceDynamic>(bBehindHologram ? HologramCache->Materials[Index].Get() : Foliage->GetMaterial(Index));
        if(!MID || MID->Parent!=MaterialVariant)
        {
            MID=UMaterialInstanceDynamic::Create(MaterialVariant,Foliage);
            if(bBehindHologram) HologramCache->Materials[Index]=MID;else Foliage->SetMaterial(Index,MID);
        }
		if(bNoctiflore) MID->SetScalarParameterValue(TEXT("NoctGrowthStrength"),FMath::Lerp(.65f,1.f,FMath::Clamp(Growth,0.f,1.f)));
		const float Alive=bAlive ? 1.f : 0.f;
		if(MID->K2_GetScalarParameterValue(TEXT("BotanicusMotionAlive"))!=Alive) MID->SetScalarParameterValue(TEXT("BotanicusMotionAlive"),Alive);
	}
}
