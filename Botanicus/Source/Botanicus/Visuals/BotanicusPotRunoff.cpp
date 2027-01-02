#include "Visuals/BotanicusJuiceWorldSubsystem.h"

#include "Components/DecalComponent.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"
#include "Visuals/BotanicusJuiceSettings.h"

namespace
{
constexpr float RunoffStop = 0.46f;
constexpr float ResidualDripsEnd = 2.45f;
constexpr float PuddleDrainStarts = 4.f;
constexpr float PuddleGone = 9.f;
constexpr double MeshInterval = 1. / 24.;

UProceduralMeshComponent* MakeWaterMesh(UWorld& World, UMaterialInterface& Material, const FVector& Origin)
{
	auto* Mesh = NewObject<UProceduralMeshComponent>(&World);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetCanEverAffectNavigation(false);
	Mesh->SetCastShadow(false);
	Mesh->SetReceivesDecals(false);
	Mesh->SetWorldLocation(Origin);
	Mesh->SetMaterial(0, &Material);
	Mesh->RegisterComponentWithWorld(&World);
	return Mesh;
}

struct FRunoffMesh
{
	TArray<FVector> Vertices;
	TArray<int32> Triangles;
	TArray<FVector> Normals;
	TArray<FVector2D> UVs;

	void Add(const FVector& Position, const FVector& Normal, const FVector2D& UV)
	{
		Vertices.Add(Position);
		Normals.Add(Normal);
		UVs.Add(UV);
	}

	void Submit(UProceduralMeshComponent& Mesh) const
	{
		const FProcMeshSection* Section = Mesh.GetProcMeshSection(0);
		if (Section && Section->ProcVertexBuffer.Num() == Vertices.Num() && Section->ProcIndexBuffer.Num() == Triangles.Num())
			Mesh.UpdateMeshSection_LinearColor(0, Vertices, Normals, UVs, {}, {});
		else
			Mesh.CreateMeshSection_LinearColor(0, Vertices, Triangles, Normals, UVs, {}, {}, false);
		Mesh.SetVisibility(!Triangles.IsEmpty());
	}
};

void DrawCascades(FBotanicusPotRunoffVisual& Visual, double Now, float Age)
{
	FRunoffMesh Data;
	constexpr int32 Rows = 9;
	const float Tail = FMath::SmoothStep(0.23f, RunoffStop, Age);
	const float FlowWidth = FMath::Lerp(0.75f, 1.28f, Visual.Flow);
	const double Time = FMath::Fmod(Now, 80.);
	for (int32 Index = 0; Index < Visual.Sites.Num(); ++Index)
	{
		const auto& Site = Visual.Sites[Index];
		FVector Centres[Rows];
		Centres[0] = Site.Entry;
		Centres[1] = Site.InnerLip;
		Centres[2] = Site.OuterLip;
		const FVector Landing = Site.Foot + FVector::UpVector * 0.7;
		for (int32 Row = 3; Row < Rows; ++Row)
		{
			const float Along = static_cast<float>(Row - 2) / (Rows - 3);
			const double Phase = Along * 16. - Time * 17. + Index * 1.67;
			const float Arc = FMath::Sin(Along * PI);
			Centres[Row] = FMath::Lerp(Site.OuterLip, Landing, FMath::Pow(Along, 1.32f))
				+ Site.Outward * ((1.2f + 0.55f * FMath::Sin(Phase)) * Arc)
				+ Site.Across * (0.45f * FMath::Sin(Phase) * Arc);
		}

		const int32 Start = Data.Vertices.Num();
		for (int32 Row = 0; Row < Rows; ++Row)
		{
			const float Along = static_cast<float>(Row) / (Rows - 1);
			const float Pulse = FMath::Sin(Along * 16. - Time * 17. + Index * 1.67);
			const float Profile = Row == 0 ? 0.63f : FMath::Lerp(1.0f, 0.54f, Along);
			const float Width = Site.HalfWidth * FlowWidth * (1.f - Tail) * Profile * (1.f + 0.14f * Pulse);
			const FVector Tangent = Centres[FMath::Min(Row + 1, Rows - 1)] - Centres[FMath::Max(Row - 1, 0)];
			const FVector Normal = FVector::CrossProduct(Tangent, Site.Across).GetSafeNormal();
			for (int32 Side = 0; Side < 2; ++Side)
				Data.Add(Centres[Row] + Site.Across * (Side == 0 ? -Width : Width) - Visual.Anchor,
					Normal, FVector2D(Side, Along));
			if (Row > 0)
			{
				const int32 A = Start + (Row - 1) * 2;
				Data.Triangles.Append({A, A + 1, A + 2, A + 1, A + 3, A + 2});
			}
		}
	}
	Data.Submit(*Visual.Cascade);
}

void DrawResidualDrips(FBotanicusPotRunoffVisual& Visual, double Now)
{
	Visual.Drops.RemoveAllSwap([Now](const FBotanicusPotDrip& Drop)
	{
		return Now - Drop.StartedAt >= Drop.Flight;
	});

	FRunoffMesh Data;
	constexpr int32 Sides = 6;
	for (const auto& Drop : Visual.Drops)
	{
		const auto& Site = Visual.Sites[Drop.Site];
		const float Age = (Now - Drop.StartedAt) / Drop.Flight;
		const float Along = FMath::Lerp(Drop.StartAlong, 1.f, FMath::Pow(Age, 1.6f));
		const FVector Centre = FMath::Lerp(Site.OuterLip, Site.Foot, Along) - Visual.Anchor
			+ FVector::UpVector * Drop.Radius;
		const float Height = Drop.Radius * FMath::Lerp(1.3f, 2.1f, Age);
		const int32 Top = Data.Vertices.Num();
		Data.Add(Centre + FVector::UpVector * Height, FVector::UpVector, FVector2D(0.5, 0.1));
		for (int32 Ring = 0; Ring < 2; ++Ring)
		{
			const float Z = Ring == 0 ? Height * 0.28f : -Height * 0.32f;
			const float Radius = Drop.Radius * (Ring == 0 ? 0.69f : 1.f);
			for (int32 Side = 0; Side < Sides; ++Side)
			{
				const double Angle = 2. * UE_DOUBLE_PI * Side / Sides;
				const FVector Radial(FMath::Cos(Angle), FMath::Sin(Angle), 0.);
				Data.Add(Centre + Radial * Radius + FVector::UpVector * Z,
					(Radial + FVector::UpVector * (Ring == 0 ? 0.38 : -0.22)).GetSafeNormal(),
					FVector2D(0.5 + 0.45 * Radial.X, Ring == 0 ? 0.3 : 0.7));
			}
		}
		const int32 Bottom = Data.Vertices.Num();
		Data.Add(Centre - FVector::UpVector * Height * 0.58, FVector::DownVector, FVector2D(0.5, 0.9));
		for (int32 Side = 0; Side < Sides; ++Side)
		{
			const int32 A = Top + 1 + Side;
			const int32 B = Top + 1 + (Side + 1) % Sides;
			const int32 C = A + Sides;
			const int32 D = B + Sides;
			Data.Triangles.Append({Top, B, A, A, B, C, B, D, C, Bottom, C, D});
		}
	}
	Data.Submit(*Visual.Drips);
}

FVector OnGround(const FBotanicusPotRunoffSite& Site, const FVector& Location)
{
	const FVector Flat(Location.X - Site.Foot.X, Location.Y - Site.Foot.Y, 0.);
	return Site.Foot + Flat + FVector::UpVector
		* (0.32 - FVector::DotProduct(Flat, Site.Normal) / Site.Normal.Z);
}

void DrawPuddle(FBotanicusPotRunoffVisual& Visual, float Volume, float Retained = 1.f)
{
	FRunoffMesh Data;
	const float Reach = FMath::Lerp(5.f, 24.f, Volume);
	const float UVScale = FMath::Max(12.f, Visual.RimRadius + Reach);
	const int32 Count = Visual.Sites.Num();
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const auto& A = Visual.Sites[Index];
		const auto& B = Visual.Sites[(Index + 1) % Count];
		if (A.Normal.IsNearlyZero() || B.Normal.IsNearlyZero() ||
			FMath::Abs(OnGround(A, B.Foot).Z - B.Foot.Z) > 5.)
			continue;
		const int32 First = Data.Vertices.Num();
		// Adjacent sectors share the same ground samples. An incompatible floor height breaks the sheet.
		const FVector Middle = (OnGround(A, Visual.Anchor) + OnGround(B, Visual.Anchor)) * 0.5;
		for (const FVector& Point : {Middle,
			OnGround(A, A.Foot + A.Outward * Reach * A.EdgeShape),
			OnGround(B, B.Foot + B.Outward * Reach * B.EdgeShape)})
		{
			const FVector Local = FMath::Lerp(Middle, Point, FMath::Sqrt(Retained)) - Visual.Anchor;
			Data.Add(Local, (A.Normal + B.Normal).GetSafeNormal(),
				FVector2D(0.5 + Local.X / (2. * UVScale), 0.5 + Local.Y / (2. * UVScale)));
		}
		Data.Triangles.Append({First, First + 2, First + 1});
	}
	Data.Submit(*Visual.Puddle);
}
}

void UBotanicusJuiceWorldSubsystem::ReceivePotOverflow(AActor* Pot, const FBox& LocalBounds,
	const FVector2D& WaterCentre, const FVector2D& WaterRadii, bool bSquare, float Excess)
{
	const auto* Settings = GetDefault<UBotanicusJuiceSettings>();
	if (!IsValid(Pot) || !PotRunoffMaterial || !Settings->bEnabled ||
		FVector::DistSquared(ListenerPosition(), Pot->GetActorLocation()) > FMath::Square(Settings->WaterDisplayDistance))
		return;

	UWorld& World = *GetWorld();
	const double Now = World.GetTimeSeconds();
	const FTransform Transform = Pot->GetActorTransform();
	const FVector Centre = LocalBounds.GetCenter();
	const FVector Extent = LocalBounds.GetExtent();
	const FVector Anchor = Transform.TransformPosition(Centre);
	auto* Visual = PotRunoff.FindByPredicate([Pot, &Anchor](const FBotanicusPotRunoffVisual& Entry)
	{
		return Entry.Pot == Pot && FVector::DistSquared(Entry.Anchor, Anchor) < FMath::Square(14.);
	});
	if (!Visual)
	{
		Visual = &PotRunoff.AddDefaulted_GetRef();
		Visual->Pot = Pot;
		Visual->Anchor = Anchor;
		Visual->Cascade = MakeWaterMesh(World, *PotRunoffMaterial, Anchor);
		Visual->Puddle = MakeWaterMesh(World, *PotRunoffMaterial, Anchor);
		Visual->Cascade->ComponentTags.Add(TEXT("BotanicusPotCascade"));
		Visual->Puddle->ComponentTags.Add(TEXT("BotanicusPotPuddle"));
		Visual->Puddle->CreateDynamicMaterialInstance(0);
	}
	const float PreviousAge = static_cast<float>(Now - Visual->LastPour);
	Visual->Volume = FMath::Min(1.f, Visual->Volume * (1.f - FMath::SmoothStep(PuddleDrainStarts, PuddleGone, PreviousAge))
		+ FMath::Clamp(Excess * 3.f, 0.08f, 0.75f));
	Visual->Flow = FMath::Clamp(Excess * 7.f, 0.f, 1.f);
	Visual->LastPour = Now;
	Visual->NextDrip = Now + RunoffStop;
	Visual->Drops.Reset();
	if (Visual->Drips)
		Visual->Drips->SetVisibility(false);
	Visual->NextMeshUpdate = Now + MeshInterval;
	Visual->Sites.Reset();
	Visual->RimRadius = 0.f;

	FCollisionQueryParams Query(SCENE_QUERY_STAT(BotanicusPotRunoff), false, Pot);
	TArray<AActor*> Attached;
	Pot->GetAttachedActors(Attached, true, true);
	Query.AddIgnoredActors(Attached);
	FCollisionObjectQueryParams Objects;
	Objects.AddObjectTypesToQuery(ECC_WorldStatic);
	Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
	constexpr int32 Sides = 12;
	FVector GroundSum = FVector::ZeroVector;
	FVector NormalSum = FVector::ZeroVector;
	int32 GroundHits = 0;
	for (int32 Index = 0; Index < Sides; ++Index)
	{
		const double Angle = (Index + 0.5) * 2. * UE_DOUBLE_PI / Sides;
		FVector2D Profile(FMath::Cos(Angle), FMath::Sin(Angle));
		FVector2D Tangent(-Profile.Y * Extent.X, Profile.X * Extent.Y);
		if (bSquare)
		{
			// Three outlets per wall, with a tangent along that wall rather than across its corner.
			constexpr int32 SitesPerWall = Sides / 4;
			const double WallAngle = (Index / SitesPerWall) * UE_DOUBLE_PI * 0.5;
			const FVector2D WallNormal(FMath::Cos(WallAngle), FMath::Sin(WallAngle));
			Tangent = FVector2D(-WallNormal.Y, WallNormal.X);
			const double AlongWall = (2. * ((Index % SitesPerWall) + 0.5) / SitesPerWall) - 1.;
			Profile = WallNormal + Tangent * AlongWall;
		}
		const FVector OuterPoint(Centre.X + Profile.X * Extent.X, Centre.Y + Profile.Y * Extent.Y, LocalBounds.Max.Z);
		const FVector2D InnerRadii(
			FMath::Min(WaterRadii.X, Extent.X - 0.4), FMath::Min(WaterRadii.Y, Extent.Y - 0.4));
		const FVector InnerPoint(WaterCentre.X + Profile.X * InnerRadii.X,
			WaterCentre.Y + Profile.Y * InnerRadii.Y, LocalBounds.Max.Z);
		const FVector Inner = Transform.TransformPosition(InnerPoint);
		const FVector Outer = Transform.TransformPosition(OuterPoint);
		auto& Site = Visual->Sites.AddDefaulted_GetRef();
		Site.Across = Transform.TransformVector(FVector(Tangent, 0.)).GetSafeNormal2D();
		Site.Outward = FVector::CrossProduct(Site.Across, FVector::UpVector);
		const FVector Up = Transform.GetUnitAxis(EAxis::Z);
		// Raise the sheet inside the opening, cross the crown above the rim, then descend outside.
		Site.Entry = Inner - Site.Outward * 2.1 - Up * 0.18;
		Site.InnerLip = Inner - Site.Outward * 0.90 + Up * 0.52;
		Site.OuterLip = Outer + Site.Outward * 1.6 + Up * 0.42;
		Site.EdgeShape = 0.9f + 0.15f * FMath::Sin(3. * Angle + 0.4) + 0.06f * FMath::Cos(7. * Angle);
		Visual->RimRadius = FMath::Max(Visual->RimRadius, static_cast<float>(FVector::Dist2D(Anchor, Site.OuterLip)));

		const FVector DropStart = Site.OuterLip + Site.Outward * 2.2;
		FHitResult Hit;
		if (World.LineTraceSingleByObjectType(Hit, DropStart, DropStart - FVector(0., 0., 350.), Objects, Query)
			&& Hit.ImpactNormal.Z > 0.6)
		{
			Site.Foot = Hit.ImpactPoint;
			Site.Normal = Hit.ImpactNormal;
			GroundSum += Site.Foot;
			NormalSum += Site.Normal;
			++GroundHits;
		}
		else
		{
			Site.Foot = DropStart - FVector(0., 0., 36.);
		}
	}
	for (int32 Index = 0; Index < Sides; ++Index)
	{
		const auto& Previous = Visual->Sites[(Index + Sides - 1) % Sides];
		auto& Site = Visual->Sites[Index];
		const auto& Next = Visual->Sites[(Index + 1) % Sides];
		Site.HalfWidth = FMath::Clamp(FMath::Min(
			FVector::Dist2D(Site.OuterLip, Previous.OuterLip), FVector::Dist2D(Site.OuterLip, Next.OuterLip)) * .34, 1.2, 12.);
	}

	DrawCascades(*Visual, Now, 0.f);
	DrawPuddle(*Visual, Visual->Volume);
	if (auto* Material = Cast<UMaterialInstanceDynamic>(Visual->Puddle->GetMaterial(0)))
		Material->SetScalarParameterValue(TEXT("Pot Last Water Impact"), static_cast<float>(Now));

	if (WetFloorMaterial && GroundHits > 0)
	{
		const FVector Normal = NormalSum.GetSafeNormal();
		const FVector Ground = GroundSum / GroundHits + Normal * 0.45;
		if (!IsValid(Visual->WetMark))
			Visual->WetMark = UGameplayStatics::SpawnDecalAtLocation(&World, WetFloorMaterial,
				FVector(2.5, 1., 1.), Ground, (-Normal).Rotation());
		if (Visual->WetMark)
		{
			const float WetRadius = Visual->RimRadius + FMath::Lerp(9.f, 28.f, Visual->Volume);
			Visual->WetMark->SetWorldScale3D(FVector(1., WetRadius, WetRadius));
			Visual->WetMark->SetFadeOut(8.f, 6.f, false);
		}
	}
}

void UBotanicusJuiceWorldSubsystem::UpdatePotRunoff(double Now)
{
	for (int32 Index = PotRunoff.Num() - 1; Index >= 0; --Index)
	{
		auto& Visual = PotRunoff[Index];
		const float Age = static_cast<float>(Now - Visual.LastPour);
		if (Age >= PuddleGone)
		{
			Visual.Cascade->DestroyComponent();
			if (Visual.Drips)
				Visual.Drips->DestroyComponent();
			Visual.Puddle->DestroyComponent();
			PotRunoff.RemoveAtSwap(Index);
			continue;
		}
		if (Now < Visual.NextMeshUpdate)
			continue;
		Visual.NextMeshUpdate = Now + MeshInterval;
		if (Age < RunoffStop && Visual.Pot.IsValid())
			DrawCascades(Visual, Now, Age);
		else if (Visual.Cascade->IsVisible())
			Visual.Cascade->SetVisibility(false);
		if (Age >= RunoffStop && Age < ResidualDripsEnd && Now >= Visual.NextDrip &&
			Visual.Pot.IsValid() && GetDefault<UBotanicusJuiceSettings>()->bWaterDrops)
		{
			if (!Visual.Drips)
			{
				Visual.Drips = MakeWaterMesh(*GetWorld(), *PotRunoffMaterial, Visual.Anchor);
				Visual.Drips->ComponentTags.Add(TEXT("BotanicusPotDrips"));
			}
			const auto& Site = Visual.Sites[Visual.DripSite];
			const float ThinOut = FMath::SmoothStep(RunoffStop, ResidualDripsEnd, Age);
			const float StartAlong = FMath::Lerp(0.05f, 0.29f, ThinOut);
			const float DropHeight = FMath::Max(0., (Site.OuterLip.Z - Site.Foot.Z) * (1.f - StartAlong));
			const float Flight = FMath::Clamp(FMath::Sqrt(DropHeight / 130.f), 0.22f, 0.75f);
			Visual.Drops.Add({Visual.DripSite, Now, Flight, StartAlong, FMath::Lerp(0.82f, 0.48f, ThinOut)});
			Visual.DripSite = (Visual.DripSite + 5) % Visual.Sites.Num();
			Visual.NextDrip = Now + FMath::Lerp(0.13f, 0.35f, ThinOut);
		}
		if (Visual.Drips && !Visual.Drops.IsEmpty())
			DrawResidualDrips(Visual, Now);
		if (Age >= PuddleDrainStarts)
			DrawPuddle(Visual, Visual.Volume, 1.f - FMath::SmoothStep(PuddleDrainStarts, PuddleGone, Age));
	}
}
