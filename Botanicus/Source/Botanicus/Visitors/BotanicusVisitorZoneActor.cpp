// Copyright Epic Games, Inc. All Rights Reserved.

#include "Visitors/BotanicusVisitorZoneActor.h"
#include "Sales/BotanicusCashRegisterActor.h"
#include "Visitors/BotanicusVisitorShuttle.h"
#include "Engine/StaticMeshActor.h"
#include "EngineUtils.h"
#include "TimerManager.h"

#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

ABotanicusVisitorZoneActor::ABotanicusVisitorZoneActor()
{
	bReplicates = true;
	SetReplicateMovement(true);
	bAlwaysRelevant = true;

	ZoneBounds = CreateDefaultSubobject<UBoxComponent>(
		TEXT("VisitorZoneBounds"));
	SetRootComponent(ZoneBounds);
	ZoneBounds->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	ZoneVisual = CreateDefaultSubobject<UStaticMeshComponent>(
		TEXT("VisitorZoneVisual"));
	ZoneVisual->SetupAttachment(ZoneBounds);
	ZoneVisual->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> PlaneFinder(
		TEXT("/Engine/BasicShapes/Plane.Plane"));
	if (PlaneFinder.Succeeded())
	{
		ZoneVisual->SetStaticMesh(PlaneFinder.Object);
	}

	ZoneLabel = CreateDefaultSubobject<UTextRenderComponent>(
		TEXT("VisitorZoneLabel"));
	ZoneLabel->SetupAttachment(ZoneBounds);
	ZoneLabel->SetRelativeLocation(FVector(0.0f, 0.0f, 35.0f));
	ZoneLabel->SetHorizontalAlignment(EHTA_Center);
	ZoneLabel->SetVerticalAlignment(EVRTA_TextCenter);
	ZoneLabel->SetWorldSize(24.0f);
	ZoneLabel->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	RefreshVisuals();
}

void ABotanicusVisitorZoneActor::BeginPlay()
{
	Super::BeginPlay();
	DynamicMaterial = nullptr;
	RefreshVisuals();

	if (ZoneType == EBotanicusVisitorZoneType::Parking)
	{
		// The Fab ship placed on the parking is the editor preview of the runtime shuttle.
		for (TActorIterator<AStaticMeshActor> It(GetWorld()); It; ++It)
		{
			const UStaticMesh* Mesh = It->GetStaticMeshComponent()->GetStaticMesh();
			if (Mesh && Mesh->GetPathName() == ABotanicusVisitorShuttle::GetDefaultMeshPath() &&
				ContainsPoint2D(It->GetActorLocation()))
			{
				It->SetActorHiddenInGame(true);
				It->SetActorEnableCollision(false);
			}
		}
	}

	if (HasAuthority())
	{
		SnapToUnderlyingGround();
        if(bFollowCheckoutRegister && ZoneType==EBotanicusVisitorZoneType::Checkout)
            GetWorldTimerManager().SetTimer(CheckoutAreaTimer,this,&ThisClass::RefreshCheckoutArea,.25f,true,.1f);
	}
}

void ABotanicusVisitorZoneActor::OnConstruction(
	const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	DynamicMaterial = nullptr;
	RefreshVisuals();
}

void ABotanicusVisitorZoneActor::GetLifetimeReplicatedProps(
	TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ABotanicusVisitorZoneActor, ZoneType);
	DOREPLIFETIME(ABotanicusVisitorZoneActor, BoxExtent);
}

void ABotanicusVisitorZoneActor::InitializeZone(
	EBotanicusVisitorZoneType InZoneType,
	const FVector& InBoxExtent)
{
	if (!HasAuthority())
	{
		return;
	}
	ZoneType = InZoneType;
	BoxExtent = FVector(
		FMath::Max(50.0f, InBoxExtent.X),
		FMath::Max(50.0f, InBoxExtent.Y),
		FMath::Max(2.0f, InBoxExtent.Z));
	DynamicMaterial = nullptr;
	RefreshVisuals();
	ForceNetUpdate();
}

bool ABotanicusVisitorZoneActor::ContainsPoint2D(
	const FVector& WorldPoint) const
{
	const FVector LocalPoint =
		GetActorTransform().InverseTransformPosition(WorldPoint);
	return FMath::Abs(LocalPoint.X) <= BoxExtent.X &&
		FMath::Abs(LocalPoint.Y) <= BoxExtent.Y;
}

void ABotanicusVisitorZoneActor::OnRep_ZoneConfiguration()
{
	DynamicMaterial = nullptr;
	RefreshVisuals();
}

void ABotanicusVisitorZoneActor::RefreshVisuals()
{
	if (ZoneBounds)
	{
		ZoneBounds->SetBoxExtent(BoxExtent);
	}
	if (ZoneVisual)
	{
		ZoneVisual->SetRelativeLocation(FVector(0.0f, 0.0f, 0.25f));
		ZoneVisual->SetRelativeScale3D(
			FVector(
				BoxExtent.X / 50.0f,
				BoxExtent.Y / 50.0f,
				1.0f));
		ZoneVisual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}

	FLinearColor ZoneColor = FLinearColor::White;
	FText Label;
	switch (ZoneType)
	{
	case EBotanicusVisitorZoneType::Parking:
		ZoneColor = FLinearColor(0.08f, 0.35f, 0.85f, 1.0f);
		Label = FText::FromString(TEXT("PARKING PNJ"));
		break;
	case EBotanicusVisitorZoneType::SalesArea:
		ZoneColor = FLinearColor(0.12f, 0.8f, 0.3f, 1.0f);
		Label = FText::FromString(TEXT("ESPACE VENTE PNJ"));
		break;
	case EBotanicusVisitorZoneType::Checkout:
		ZoneColor = FLinearColor(0.95f, 0.55f, 0.05f, 1.0f);
		Label = FText::FromString(TEXT("CAISSE PNJ"));
		break;
	}

	if (ZoneVisual && !DynamicMaterial &&
		!HasAnyFlags(RF_ClassDefaultObject) &&
		GetWorld() && GetWorld()->IsGameWorld())
	{
		UMaterialInterface* BaseMaterial =
			ZoneVisual->GetMaterial(0);
		DynamicMaterial =
			UMaterialInstanceDynamic::Create(BaseMaterial, this);
		if (DynamicMaterial)
		{
			DynamicMaterial->SetVectorParameterValue(
				TEXT("Color"),
				ZoneColor);
			ZoneVisual->SetMaterial(0, DynamicMaterial);
		}
	}
	if (ZoneLabel)
	{
		ZoneLabel->SetText(Label);
		ZoneLabel->SetTextRenderColor(ZoneColor.ToFColor(true));
	}
}

void ABotanicusVisitorZoneActor::SnapToUnderlyingGround()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	FCollisionQueryParams QueryParams(
		SCENE_QUERY_STAT(BotanicusVisitorZoneGround),
		false,
		this);
	FHitResult GroundHit;
	const FVector Location = GetActorLocation();
	if (World->LineTraceSingleByChannel(
			GroundHit,
			Location + FVector(0.0f, 0.0f, 1.0f),
			Location - FVector(0.0f, 0.0f, 1000.0f),
			ECC_Visibility,
			QueryParams))
	{
		SetActorLocation(
			FVector(Location.X, Location.Y, GroundHit.ImpactPoint.Z),
			false,
			nullptr,
			ETeleportType::TeleportPhysics);
		ForceNetUpdate();
	}
}

void ABotanicusVisitorZoneActor::EndPlay(const EEndPlayReason::Type Reason)
{
    GetWorldTimerManager().ClearTimer(CheckoutAreaTimer);
    Super::EndPlay(Reason);
}
void ABotanicusVisitorZoneActor::RefreshCheckoutArea()
{
    if(!HasAuthority() || !bFollowCheckoutRegister || ZoneType!=EBotanicusVisitorZoneType::Checkout)return;
    if(!CheckoutRegister.IsValid())
    {
        double Best=FMath::Square(1000.);
        for(TActorIterator<ABotanicusCashRegisterActor> It(GetWorld());It;++It)
        {
            if(!It->GetIsReplicated() || It->ActorHasTag(TEXT("BotanicusPlacementPreview")) || It->ActorHasTag(TEXT("BotanicusEquippedPreview")))continue;
            const double D=FVector::DistSquared2D(GetActorLocation(),It->GetActorLocation());
            if(D<Best){Best=D;CheckoutRegister=*It;}
        }
    }
    const auto* Cash=CheckoutRegister.Get();if(!Cash)return;
    FVector Centre=Cash->GetActorLocation()+Cash->GetActorForwardVector()*80.f;Centre.Z=GetActorLocation().Z;
    const FRotator Facing(0,Cash->GetActorRotation().Yaw,0);
    const FVector Extent(120,100,BoxExtent.Z);
    const bool Changed=!GetActorLocation().Equals(Centre,.1) || !GetActorRotation().Equals(Facing,.1) || !GetActorScale3D().Equals(FVector::OneVector,.001) || !BoxExtent.Equals(Extent,.01);
    if(!Changed)return;
    BoxExtent=Extent;SetActorScale3D(FVector::OneVector);SetActorLocationAndRotation(Centre,Facing);
    RefreshVisuals();ForceNetUpdate();
}
