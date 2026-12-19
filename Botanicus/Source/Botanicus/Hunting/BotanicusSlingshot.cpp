#include "Hunting/BotanicusSlingshot.h"

#include "BotanicusGameState.h"

#include "Components/AudioComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SplineMeshComponent.h"
#include "Curves/CurveFloat.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Hunting/BotanicusSlingshotStone.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Presentation/BotanicusHeldItemComponent.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
constexpr int32 MaxTrajectoryDots = 96;
}

ABotanicusSlingshot::ABotanicusSlingshot()
{
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Body(
		TEXT("/Game/Botanicus/Carnivores/Hunting/Slignshot/lancePierre.lancePierre"));
	static ConstructorHelpers::FObjectFinderOptional<UStaticMesh> SightBody(
		TEXT("/Game/Botanicus/Carnivores/Hunting/Slignshot/v2/v2.v2"));
	SightBodyMesh = SightBody.Get();
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Palette(
		TEXT("/Game/Botanicus/Carnivores/Materials/M_Carnivore_Blockout.M_Carnivore_Blockout"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> BandPalette(
		TEXT("/Game/Botanicus/Carnivores/Hunting/M_SlingshotBand.M_SlingshotBand"));

	for (UStaticMeshComponent* Part : LegacyRifleParts)
	{
		Part->SetStaticMesh(nullptr);
		Part->SetVisibility(false);
	}
	SlingshotBodyMesh = Mesh;
	Mesh->SetStaticMesh(Body.Object);
	Mesh->SetRelativeTransform(FTransform(FRotator(0., 90., 0.)));

	const auto MakePoint = [this](const TCHAR* Name, USceneComponent* Parent, const FVector& Position)
	{
		auto* Point = CreateDefaultSubobject<USceneComponent>(Name);
		Point->SetupAttachment(Parent);
		Point->SetRelativeLocation(Position);
		return Point;
	};
	LeftBandAnchor = MakePoint(TEXT("LeftBandAnchor"), FPSWeaponPivot, FVector(0., -9., 29.8));
	RightBandAnchor = MakePoint(TEXT("RightBandAnchor"), FPSWeaponPivot, FVector(0., 9., 29.8));
	BandPullPoint = MakePoint(TEXT("BandPullPoint"), FPSWeaponPivot, FVector(0., 0., 29.8));
	ProjectileSpawnPoint = MakePoint(TEXT("ProjectileSpawnPoint"), FPSWeaponPivot, FVector(4., 0., 30.));
	HoldingHandGrip = MakePoint(TEXT("HoldingHandGrip"), FPSWeaponPivot, FVector(-.5, 0., 12.));
	PullingHandGrip = MakePoint(TEXT("PullingHandGrip"), BandPullPoint, FVector(-2., -2., 0.));
	HoldingHandGrip->SetRelativeRotation(FRotator(8., -16., -75.));
	PullingHandGrip->SetRelativeRotation(FRotator(0., 23., 88.));

	const auto MakeBand = [this](const TCHAR* Name, UStaticMesh* Shape, UMaterialInterface* Material)
	{
		auto* Band = CreateDefaultSubobject<USplineMeshComponent>(Name);
		Band->SetMobility(EComponentMobility::Movable);
		Band->SetupAttachment(FPSWeaponPivot);
		Band->SetForwardAxis(ESplineMeshAxis::Z, false);
		Band->SetStaticMesh(Shape);
		Band->SetMaterial(0, Material);
		Band->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Band->SetCanEverAffectNavigation(false);
		return Band;
	};
	LeftBand = MakeBand(TEXT("LeftBand"), Cylinder.Object, BandPalette.Object);
	RightBand = MakeBand(TEXT("RightBand"), Cylinder.Object, BandPalette.Object);

	const auto MakeStonePart = [this](const TCHAR* Name, UStaticMesh* Shape, UMaterialInterface* Material,
		const FVector& Position, const FVector& Scale)
	{
		auto* Part = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Part->SetupAttachment(BandPullPoint);
		Part->SetStaticMesh(Shape);
		Part->SetMaterial(0, Material);
		Part->SetRelativeLocation(Position);
		Part->SetRelativeScale3D(Scale);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetCanEverAffectNavigation(false);
		return Part;
	};
	StonePouch = MakeStonePart(TEXT("StonePouch"), Sphere.Object, Palette.Object,
		FVector(-1.1, 0., 0.), FVector(.031, .064, .052));
	LoadedStoneMesh = MakeStonePart(TEXT("LoadedStoneMesh"), Sphere.Object, Palette.Object,
		FVector(1., 0., 0.), FVector(.075, .065, .065));

	TrajectoryDots = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("TrajectoryDots"));
	TrajectoryDots->SetupAttachment(SceneRoot);
	TrajectoryDots->SetAbsolute(true, true, true);
	TrajectoryDots->SetStaticMesh(Sphere.Object);
	TrajectoryDots->SetVisibility(false);
	TrajectoryDots->SetOnlyOwnerSee(true);
	TrajectoryDots->SetCastShadow(false);
	TrajectoryDots->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	TrajectoryDots->SetCanEverAffectNavigation(false);

	// The slingshot's draw and support grips sit on either side of the robot's centreline.
	HeldItemGrip->GripSettings.CarryRelativeLocation = FVector(29., 0., 8.);

	FirstPersonSettings.FPSWeaponRelativeLocation = FVector(54., 17., -41.);
	FirstPersonSettings.FPSWeaponRelativeRotation = FRotator::ZeroRotator;
	FirstPersonSettings.FPSWeaponRelativeScale = FVector::OneVector;
	FirstPersonSettings.FPSLeftFingerGrip = EBotanicusFingerGrip::SmallObject;
	FirstPersonSettings.bEnableWeaponSway = false;
	FirstPersonSettings.bEnableWeaponBob = false;
	FirstPersonSettings.WeaponEquipDuration = 0.f;
	FirstPersonSettings.ShotVisualFeedbackIntensity = .3f;
	ShotCooldown = .22f;
}

void ABotanicusSlingshot::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	RestPoint = BandPullPoint->GetRelativeLocation();
	DrawBand(RestPull);
	BandPullPoint->SetRelativeLocation(RestPoint);
}

void ABotanicusSlingshot::BeginPlay()
{
	Super::BeginPlay();
	ApplyBodyMaterials();
	OriginalBodyMesh = Mesh->GetStaticMesh();
	bOriginalBodyDisallowsNanite = Mesh->IsDisallowNanite();
	for (int32 Slot = 0; Slot < Mesh->GetNumMaterials(); ++Slot)
		OriginalBodyMaterials.Add(Mesh->GetMaterial(Slot));
	if (auto* State = GetWorld()->GetGameState<ABotanicusGameState>())
		State->OnVendorProgressionChanged.AddUObject(this, &ThisClass::RefreshSightMesh);
	RefreshSightMesh();
	RestPoint = BandPullPoint->GetRelativeLocation();
	bRestPointInitialized = true;
	DrawBand(RestPull);
	if (GetNetMode() == NM_DedicatedServer)
		return;

	for (auto* Band : {LeftBand.Get(), RightBand.Get()})
		if (auto* Tint = Band->CreateDynamicMaterialInstance(0))
			Tint->SetVectorParameterValue(TEXT("Tint"), BandColor);
	if (auto* Tint = StonePouch->CreateDynamicMaterialInstance(0))
		Tint->SetVectorParameterValue(TEXT("Tint"), BandColor * .48f);
	if (auto* Tint = LoadedStoneMesh->CreateDynamicMaterialInstance(0))
		Tint->SetVectorParameterValue(TEXT("Tint"), FLinearColor(.41f, .46f, .53f));
	if (ActorHasTag(TEXT("BotanicusHuntingFirstPerson")))
	{
		auto* Material = LoadObject<UMaterialInterface>(nullptr,
			TEXT("/Game/Botanicus/Carnivores/Hunting/M_SlingshotTrajectory.M_SlingshotTrajectory"));
		if (Material)
		{
			if (auto* Tint = TrajectoryDots->CreateDynamicMaterialInstance(0, Material))
			{
				Tint->SetVectorParameterValue(TEXT("Tint"), PredictionColor);
				Tint->SetScalarParameterValue(TEXT("Opacity"), PredictionOpacity);
			}
		}
	}
}

void ABotanicusSlingshot::InitializeFirstPersonView()
{
	Super::InitializeFirstPersonView();
	TrajectoryDots->SetFirstPersonPrimitiveType(EFirstPersonPrimitiveType::None);
}

void ABotanicusSlingshot::ApplyBodyMaterials()
{
	const int32 ElasticSlot = Mesh->GetMaterialIndex(TEXT("elastic"));
	if (ElasticSlot != INDEX_NONE)
	{
		static const TCHAR* MaskPath = TEXT("/Game/Botanicus/Carnivores/Hunting/M_SlingshotHiddenSection.M_SlingshotHiddenSection");
		if (auto* Mask = LoadObject<UMaterialInterface>(nullptr, MaskPath))
			Mesh->SetMaterial(ElasticSlot, Mask);
	}
}

void ABotanicusSlingshot::RefreshSightMesh()
{
	const auto* State = GetWorld()->GetGameState<ABotanicusGameState>();
	const bool bHasSight = State && State->GetVendorLevel(EBotanicusUpgradeTrack::Hunting) >= 2 && SightBodyMesh;
	UStaticMesh* Body = bHasSight ? SightBodyMesh.Get() : OriginalBodyMesh.Get();
	if (!Body || Mesh->GetStaticMesh() == Body)
		return;

	// The sight adds a material slot. Clear the old per-slot overrides before switching.
	Mesh->EmptyOverrideMaterials();
	// The translucent sight needs the fallback mesh.
	Mesh->bDisallowNanite = bHasSight || bOriginalBodyDisallowsNanite;
	Mesh->SetStaticMesh(Body);
	if (!bHasSight)
	{
		for (int32 Slot = 0; Slot < OriginalBodyMaterials.Num(); ++Slot)
			Mesh->SetMaterial(Slot, OriginalBodyMaterials[Slot]);
	}
	ApplyBodyMaterials();
}

FVector ABotanicusSlingshot::GetPlacementBoxExtent() const
{
	return Mesh->CalcBounds(Mesh->GetRelativeTransform()).BoxExtent * GetActorScale3D().GetAbs();
}

float ABotanicusSlingshot::GetPlacementPivotToBottomOffset() const
{
	return ABotanicusPlaceableItemActor::GetPlacementPivotToBottomOffset();
}

UClass* ABotanicusSlingshot::ResolveItemClass()
{
	if (UClass* Blueprint = LoadClass<ABotanicusSlingshot>(nullptr,
		TEXT("/Game/Botanicus/Carnivores/Hunting/BP_Item_Slingshot.BP_Item_Slingshot_C"), nullptr, LOAD_NoWarn))
		return Blueprint;
	return StaticClass();
}

TSubclassOf<ABotanicusSlingshotStone> ABotanicusSlingshot::GetProjectileClass() const
{
	if (ProjectileClass)
		return ProjectileClass;
	if (UClass* Blueprint = LoadClass<ABotanicusSlingshotStone>(nullptr,
		TEXT("/Game/Botanicus/Carnivores/Hunting/BP_Slingshot_StoneProjectile.BP_Slingshot_StoneProjectile_C"), nullptr, LOAD_NoWarn))
		return Blueprint;
	return ABotanicusSlingshotStone::StaticClass();
}

const ABotanicusSlingshotStone* ABotanicusSlingshot::GetProjectileDefaults() const
{
	return GetProjectileClass()->GetDefaultObject<ABotanicusSlingshotStone>();
}

float ABotanicusSlingshot::GetChargeFraction(double HeldSeconds) const
{
	return static_cast<float>(FMath::Clamp(HeldSeconds / FMath::Max(.05f, MaxChargeTime), 0., 1.));
}

float ABotanicusSlingshot::GetShotPower(float Charge) const
{
	return PowerCurve && Charge > 0.f && Charge < 1.f
		? FMath::Clamp(PowerCurve->GetFloatValue(Charge), 0.f, 1.f) : Charge;
}

bool ABotanicusSlingshot::BuildLaunch(const FVector& Eye, const FRotator& Aim, const AActor& Shooter, float Charge,
	FVector& Start, FVector& Velocity) const
{
	const auto& Profile = FirstPersonSettings;
	const FTransform FromView(Profile.FPSWeaponRelativeRotation, Profile.FPSWeaponRelativeLocation, Profile.FPSWeaponRelativeScale);
	const FTransform FromEye(Aim, Eye);
	const FVector Origin = FromEye.TransformPosition(FromView.TransformPosition(ProjectileSpawnPoint->GetRelativeLocation()));
	const auto* Stone = GetProjectileDefaults();
	FHitResult Clearance;
	if (Stone->Sweep(*Shooter.GetWorld(), Eye, Origin, &Shooter, Clearance))
		return false;

	const float Power = GetShotPower(Charge);
	const FVector AimPoint = Eye + Aim.Vector() * 4500.;
	Start = Origin;
	Velocity = (AimPoint - Start).GetSafeNormal() * FMath::Lerp(MinimumSpeed, FMath::Max(MinimumSpeed, MaximumSpeed), Power);
	return true;
}

void ABotanicusSlingshot::DrawBand(float Pull)
{
	const FVector Center = RestPoint - FVector::ForwardVector * Pull;
	BandPullPoint->SetRelativeLocation(Center);
	const float Tension = FMath::Clamp((Pull - RestPull) / FMath::Max(1.f, MaxStretch), 0.f, 1.f);
	const float Thickness = BandThickness * FMath::Lerp(1.f, .68f, Tension) / 50.f;
	const auto Update = [Center, Thickness](USplineMeshComponent& Band, const USceneComponent& Anchor)
	{
		const FVector Start = Anchor.GetRelativeLocation();
		const FVector Tangent = Center - Start;
		Band.SetStartScale(FVector2D(Thickness), false);
		Band.SetEndScale(FVector2D(Thickness), false);
		Band.SetStartAndEnd(Start, Tangent, Center, Tangent);
	};
	Update(*LeftBand, *LeftBandAnchor);
	Update(*RightBand, *RightBandAnchor);
	FPSRightHandGrip->SetRelativeTransform(HoldingHandGrip->GetRelativeTransform());
	FPSLeftHandGrip->SetRelativeTransform(PullingHandGrip->GetRelativeTransform() * BandPullPoint->GetRelativeTransform());
	RightHandGrip->SetRelativeTransform(FPSRightHandGrip->GetRelativeTransform());
	LeftHandGrip->SetRelativeTransform(FPSLeftHandGrip->GetRelativeTransform());
}

void ABotanicusSlingshot::UpdateBand(float Charge, float DeltaSeconds, bool bReleased)
{
	if (!bRestPointInitialized)
		return;
	if (bReleased)
		RecoilTime = 0.f;
	else
		RecoilTime += DeltaSeconds;
	const float Next = Charge > 0.f ? Charge : FMath::FInterpTo(DisplayedCharge, 0.f, DeltaSeconds, ReturnSpeed);
	if (Next == 0.f && DisplayedCharge == 0.f && RecoilTime > .4f && LoadedStoneMesh->IsVisible())
		return;
	DisplayedCharge = Next;
	const float Recoil = RecoilTime < .4f ? -3.2f * FMath::Exp(-16.f * RecoilTime) * FMath::Sin(54.f * RecoilTime) : 0.f;
	LoadedStoneMesh->SetVisibility(RecoilTime >= .18f);
	DrawBand(RestPull + Next * MaxStretch + Recoil);
}

void ABotanicusSlingshot::ShowTrajectory(const FVector& Eye, const FRotator& Aim, const AActor& Shooter, float Charge)
{
	FVector Start, Velocity;
	if (!BuildLaunch(Eye, Aim, Shooter, Charge, Start, Velocity))
	{
		HideTrajectory();
		return;
	}

	const auto* Stone = GetProjectileDefaults();
	const UWorld& World = *GetWorld();
	const FVector Gravity = Stone->GetAcceleration(World);
	const double Limit = FMath::Min(Stone->GetFlightLifetime(), FMath::Lerp(.36f, PredictionDuration, Charge));
	const double Step = ABotanicusSlingshotStone::BallisticStep;
	const double Spacing = FMath::Max(10.f, PredictionDotSpacing);
	const FVector DotScale(PredictionDotRadius / 50.);
	TArray<FTransform> Dots;
	Dots.Reserve(MaxTrajectoryDots);
	FVector SegmentStart = Start;
	double UntilDot = Spacing;
	for (double Time = Step; Time <= Limit && Dots.Num() < MaxTrajectoryDots - 1; Time += Step)
	{
		FVector SegmentEnd = Start + Stone->Travel(Velocity, Gravity, Time);
		FHitResult Impact;
		const bool bHit = Stone->Sweep(*GetWorld(), SegmentStart, SegmentEnd, &Shooter, Impact);
		if (bHit)
			SegmentEnd = Impact.Location;
		const FVector Segment = SegmentEnd - SegmentStart;
		const double Length = Segment.Size();
		for (; UntilDot <= Length && Dots.Num() < MaxTrajectoryDots - 1; UntilDot += Spacing)
			Dots.Emplace(FQuat::Identity, SegmentStart + Segment * (UntilDot / Length), DotScale);
		UntilDot -= Length;
		SegmentStart = SegmentEnd;
		if (bHit)
		{
			if (bShowImpact)
				Dots.Emplace(Impact.ImpactNormal.Rotation().Quaternion(), Impact.ImpactPoint + Impact.ImpactNormal,
					DotScale * FVector(.55, 2., 2.));
			break;
		}
	}
	if (!TrajectoryDots->GetInstanceCount())
	{
		TArray<FTransform> Initial;
		Initial.Init(FTransform(FQuat::Identity, Eye, FVector::ZeroVector), MaxTrajectoryDots);
		TrajectoryDots->AddInstances(Initial, false, true);
	}
	const FTransform Hidden(FQuat::Identity, Eye, FVector::ZeroVector);
	while (Dots.Num() < MaxTrajectoryDots)
		Dots.Add(Hidden);
	TrajectoryDots->BatchUpdateInstancesTransforms(0, Dots, true, true, true);
	TrajectoryDots->SetVisibility(true);
}

void ABotanicusSlingshot::HideTrajectory()
{
	TrajectoryDots->SetVisibility(false);
}

void ABotanicusSlingshot::EndPlay(const EEndPlayReason::Type Reason)
{
	StopStretchSound();
	if (auto* State = GetWorld()->GetGameState<ABotanicusGameState>())
		State->OnVendorProgressionChanged.RemoveAll(this);
	Super::EndPlay(Reason);
}

FVector ABotanicusSlingshot::GetSoundLocation() const
{
	return BandPullPoint->GetComponentLocation();
}

void ABotanicusSlingshot::UpdateStretchSound(double StartedAt, double Now)
{
	if (StartedAt < 0.)
	{
		StopStretchSound();
		return;
	}

	const float ChargeDuration = FMath::Max(.05f, MaxChargeTime);
	const float Elapsed = FMath::Max(0.f, static_cast<float>(Now - StartedAt));
	const float FadeWindow = FMath::Min(StretchFadeOut, ChargeDuration * .25f);
	if (StartedAt != StretchStartedAt)
	{
		FadeStretchVoice();
		StretchStartedAt = StartedAt;
		if (!StretchSound || GetNetMode() == NM_DedicatedServer || Elapsed >= ChargeDuration - FadeWindow)
			return;

		const float Duration = StretchSound->GetDuration();
		const float Rate = FMath::Clamp(StretchPitch *
			(bSyncStretchToCharge && Duration > 0.f ? Duration / ChargeDuration : 1.f), .125f, 4.f);
		const float Offset = Elapsed * Rate;
		if (Duration <= 0.f || Offset < Duration)
		{
			StretchVoice = UGameplayStatics::SpawnSoundAttached(StretchSound, BandPullPoint, NAME_None,
				FVector::ZeroVector, EAttachLocation::KeepRelativeOffset, false, StretchVolume, Rate,
				Offset, SlingshotAttenuation);
		}
	}
	else if (Elapsed >= ChargeDuration - FadeWindow && StretchVoice.IsValid())
	{
		FadeStretchVoice();
	}
}

void ABotanicusSlingshot::FadeStretchVoice()
{
	if (auto* Audio = StretchVoice.Get())
	{
		if (StretchFadeOut > 0.f)
			Audio->FadeOut(StretchFadeOut, 0.f, EAudioFaderCurve::SCurve);
		else
			Audio->Stop();
	}
	StretchVoice.Reset();
}

void ABotanicusSlingshot::StopStretchSound(bool bKeepCharge)
{
	if (StretchStartedAt >= 0.)
	{
		FadeStretchVoice();
		if (!bKeepCharge)
			StretchStartedAt = -1.;
	}
}

void ABotanicusSlingshot::PlayReleaseSounds(UWorld& World, const FVector& Origin, float Power) const
{
	if (World.GetNetMode() == NM_DedicatedServer)
		return;
	if (ReleaseSound)
	{
		const float Variation = 2.f * FMath::Clamp(Power, 0.f, 1.f) - 1.f;
		UGameplayStatics::SpawnSoundAtLocation(&World, ReleaseSound, Origin, FRotator::ZeroRotator,
			ReleaseVolume * (1.f + ReleaseVolumePowerVariation * Variation),
			ReleasePitch * (1.f - ReleasePitchPowerVariation * Variation), 0.f, SlingshotAttenuation);
	}
	if (StoneLaunchSound)
		UGameplayStatics::SpawnSoundAtLocation(&World, StoneLaunchSound, Origin, FRotator::ZeroRotator,
			1.f, 1.f, 0.f, SlingshotAttenuation);
}
