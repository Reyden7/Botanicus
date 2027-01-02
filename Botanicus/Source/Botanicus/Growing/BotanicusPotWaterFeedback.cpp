#include "Growing/BotanicusPlantPotActor.h"

#include "Audio/BotanicusAudioWorldSubsystem.h"
#include "Growing/BotanicusMultiPlantPotActor.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "Growing/BotanicusBucketSurface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"
#include "Visuals/BotanicusJuiceWorldSubsystem.h"

namespace
{
constexpr float WaterAppears = 0.35f;
constexpr float FullCoverage = 0.50f;
constexpr double RippleUpdateInterval = 0.22;
constexpr double RippleDuration = 0.75;
const FName RippleTimeParameter(TEXT("Pot Last Water Impact"));
const FName RippleAspectParameter(TEXT("Pot Ripple Aspect"));
}

void ABotanicusPlantPotActor::UpdatePotWaterSurface(int32 Slot, float Moisture,
	const FVector& Centre, const FVector2D& Extent, const FVector2D& RimExtent,
	float SoilRelief, float RimHeight, bool bSquare)
{
	if (GetNetMode() == NM_DedicatedServer || !GetWorld() || !GetWorld()->IsGameWorld())
		return;

	auto* ExistingSurface = PotWaterSurfaces.Find(Slot);
	if (Moisture < WaterAppears)
	{
		if (ExistingSurface)
			(*ExistingSurface)->SetVisibility(false);
		return;
	}

	if (!ExistingSurface)
	{
		if (!PotWaterMaterial || !GetRootComponent())
			return;

		auto* Surface = BotanicusBucketSurface::Create(*GetRootComponent(), *PotWaterMaterial,
			NAME_None, bSquare);
		Surface->CreateDynamicMaterialInstance(0);
		ExistingSurface = &PotWaterSurfaces.Add(Slot, Surface);
	}

	auto* Surface = ExistingSurface->Get();
	const float Coverage = FMath::GetMappedRangeValueClamped(
		FVector2f(WaterAppears, FullCoverage), FVector2f(0.f, 1.f), Moisture);
	const float Spread = FMath::Lerp(0.06f, 1.f, FMath::Sqrt(Coverage));
	const float Rise = FMath::GetMappedRangeValueClamped(
		FVector2f(FullCoverage, 1.f), FVector2f(0.f, 1.f), Moisture);
	const float RimDepth = FMath::Max(0.16f, RimHeight - static_cast<float>(Centre.Z) - 0.18f);
	const float CoveredDepth = FMath::Min(SoilRelief + 0.22f, RimDepth);
	const float Depth = FMath::Lerp(0.16f, CoveredDepth, Coverage) + (RimDepth - CoveredDepth) * Rise;
	const FVector2D SurfaceExtent = FMath::Lerp(Extent, RimExtent, Rise);
	Surface->SetRelativeLocation(Centre + FVector(0., 0., Depth));
	Surface->SetRelativeScale3D(FVector(SurfaceExtent.X * Spread, SurfaceExtent.Y * Spread, 1.));
	Surface->SetVisibility(true);

	if (auto* Material = Cast<UMaterialInstanceDynamic>(Surface->GetMaterial(0)))
		Material->SetVectorParameterValue(RippleAspectParameter,
			FLinearColor(SurfaceExtent.X / SurfaceExtent.GetMin(), SurfaceExtent.Y / SurfaceExtent.GetMin(), 0.f));

	if (Moisture > FullCoverage)
		UpdatePotRipple(Slot, *Surface);
	else if (auto* Material = Cast<UMaterialInstanceDynamic>(Surface->GetMaterial(0)))
		Material->SetScalarParameterValue(RippleTimeParameter, -1000.f);
}

void ABotanicusPlantPotActor::RecordPotWatering(int32 Slot,
	const FBotanicusPlantDefinition& Definition, float Before, float After, float Excess)
{
	if (!HasAuthority() || (After <= Before && Excess <= 0.f))
		return;

	if (Excess > 0.f)
		SpillPotWater(Excess);

	if (After > FullCoverage)
	{
		const double Now = GetWorld()->GetTimeSeconds();
		if (!PotWaterImpactTimes.IsValidIndex(Slot))
			PotWaterImpactTimes.SetNumZeroed(Slot + 1);
		double& LastImpact = PotWaterImpactTimes[Slot];
		if (LastImpact == 0. || Now - LastImpact >= RippleUpdateInterval)
		{
			LastImpact = Now;
			OnRep_PotWaterImpactTimes();
			ForceNetUpdate();
		}
	}

	const float Ideal = FMath::Lerp(Definition.MinimumHealthyWater, Definition.MaximumHealthyWater, 0.5f);
	if (Before < Ideal && After >= Ideal && After <= Definition.MaximumHealthyWater)
		MulticastPotWateringSucceeded(GetSoilSurfaceForSlot(Slot));
}

FBox ABotanicusPlantPotActor::GetPotWaterBounds() const
{
	return Mesh->CalcBounds(Mesh->GetRelativeTransform()).GetBox();
}

FVector2D ABotanicusPlantPotActor::GetPotWaterRimRadii(const FBox& Bounds, float FillAlpha) const
{
	const FVector2D BottomRadii = GetConfiguredSoilBottomRadii();
	const FVector2D TopRadii = GetConfiguredSoilTopRadii();
	const float VolumeHeight = GetConfiguredSoilVolumeHeight();
	const float SoilHeight = GetConfiguredSoilMaximumHeight() - VolumeHeight * (1.f - FillAlpha);
	const FVector2D SoilRadii = FMath::Lerp(BottomRadii, TopRadii, FillAlpha);
	const FVector2D RimRadii = SoilRadii + (TopRadii - BottomRadii)
		* (FMath::Max(0., Bounds.Max.Z - SoilHeight) / VolumeHeight);
	const FVector Extent = Bounds.GetExtent();
	return FVector2D(
		FMath::Max(SoilRadii.X, FMath::Min(RimRadii.X, Extent.X - 0.5)),
		FMath::Max(SoilRadii.Y, FMath::Min(RimRadii.Y, Extent.Y - 0.5)));
}

void ABotanicusPlantPotActor::SpillPotWater(float Excess)
{
	PendingPotOverflow += Excess;
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now < NextPotOverflow)
		return;

	MulticastPotOverflow(PendingPotOverflow);
	NextPotOverflow = Now + 0.19;
	PendingPotOverflow = 0.f;
}

void ABotanicusPlantPotActor::MulticastPotOverflow_Implementation(float Excess)
{
	if (GetNetMode() == NM_DedicatedServer)
		return;
	if (auto* Juice = GetWorld()->GetSubsystem<UBotanicusJuiceWorldSubsystem>())
	{
		const bool bPlanter = IsA<ABotanicusMultiPlantPotActor>();
		const FBox Bounds = GetPotWaterBounds();
		const FVector2D WaterCentre = bPlanter ? FVector2D::ZeroVector : GetConfiguredSoilHorizontalOffset();
		Juice->ReceivePotOverflow(this, Bounds, WaterCentre, GetPotWaterRimRadii(Bounds, GetSoilLevel()),
			bPlanter || GetConfiguredSquareSoilProfile(), Excess);
	}
}

void ABotanicusPlantPotActor::OnRep_PotWaterImpactTimes()
{
	if (GetNetMode() == NM_DedicatedServer)
		return;
	for (const auto& Entry : PotWaterSurfaces)
		UpdatePotRipple(Entry.Key, *Entry.Value);
}

void ABotanicusPlantPotActor::UpdatePotRipple(int32 Slot, UProceduralMeshComponent& Surface)
{
	auto* Material = Cast<UMaterialInstanceDynamic>(Surface.GetMaterial(0));
	if (!Material || !PotWaterImpactTimes.IsValidIndex(Slot) || PotWaterImpactTimes[Slot] <= 0.)
		return;

	const double LocalTime = GetWorld()->GetTimeSeconds();
	const auto* GameState = GetWorld()->GetGameState();
	const double ServerTime = !HasAuthority() && GameState ? GameState->GetServerWorldTimeSeconds() : LocalTime;
	const double Age = FMath::Max(0., ServerTime - PotWaterImpactTimes[Slot]);
	Material->SetScalarParameterValue(RippleTimeParameter,
		Age < RippleDuration ? LocalTime - Age : -1000.);
}

void ABotanicusPlantPotActor::MulticastPotWateringSucceeded_Implementation(FVector_NetQuantize10 SoilPoint)
{
	if (GetNetMode() == NM_DedicatedServer)
		return;

	if (auto* Juice = GetWorld()->GetSubsystem<UBotanicusJuiceWorldSubsystem>())
		Juice->ReceiveWateringSuccess(this, SoilPoint);
	if (auto* Audio = GetWorld()->GetSubsystem<UBotanicusAudioWorldSubsystem>())
		Audio->PlaySpatialTransition(this, PotWateringSuccessSound, SoilPoint, 0.65f);
}
