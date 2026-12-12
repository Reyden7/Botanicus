#include "Hunting/BotanicusPigeonHitFeedback.h"

#include "Components/MeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/WidgetComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Styling/CoreStyle.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
constexpr float FlashDuration = .18f;
constexpr float ScoreDuration = .85f;
const FLinearColor ScoreColor(1.f, .77f, .045f);
const FName OpacityName(TEXT("FlashOpacity"));

bool IsVisiblePart(const UMeshComponent* Mesh, const USceneComponent& Visual)
{
	return IsValid(Mesh) && (Mesh == &Visual || Mesh->IsAttachedTo(&Visual)) && Mesh->IsVisible() &&
		!Mesh->bHiddenInGame;
}
}

ABotanicusPigeonHitFeedback::ABotanicusPigeonHitFeedback()
{
	SetReplicates(false);
	SetCanBeDamaged(false);
	PrimaryActorTick.bCanEverTick = true;

	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	ScoreWidget = CreateDefaultSubobject<UWidgetComponent>(TEXT("HitScore"));
	ScoreWidget->SetupAttachment(GetRootComponent());
	ScoreWidget->SetWidgetSpace(EWidgetSpace::World);
	ScoreWidget->SetBlendMode(EWidgetBlendMode::Transparent);
	ScoreWidget->SetDrawSize(FVector2D(210., 88.));
	ScoreWidget->SetPivot(FVector2D(.5, .5));
	ScoreWidget->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ScoreWidget->SetGenerateOverlapEvents(false);
	ScoreWidget->SetCanEverAffectNavigation(false);
	ScoreWidget->SetCastShadow(false);
}

TArray<FBotanicusPigeonHitPart> ABotanicusPigeonHitFeedback::CaptureParts(const USceneComponent& Visual, const FVector& Origin)
{
	TArray<FBotanicusPigeonHitPart> Parts;
	TInlineComponentArray<UStaticMeshComponent*> Meshes(Visual.GetOwner());
	const FTransform Frame(Origin);
	for (const UStaticMeshComponent* Mesh : Meshes)
	{
		if (IsVisiblePart(Mesh, Visual) && Mesh->GetStaticMesh())
		{
			auto& Part = Parts.AddDefaulted_GetRef();
			Part.Mesh = Mesh->GetStaticMesh();
			Part.RelativeTransform = Mesh->GetComponentTransform().GetRelativeTransform(Frame);
		}
	}
	return Parts;
}

void ABotanicusPigeonHitFeedback::Play(UWorld& World, const FVector& Origin, int32 Score,
	USceneComponent* MovingVisual, TConstArrayView<FBotanicusPigeonHitPart> FrozenParts)
{
	if (World.GetNetMode() == NM_DedicatedServer)
		return;

	FActorSpawnParameters Spawn;
	Spawn.ObjectFlags |= RF_Transient;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	auto* Effect = World.SpawnActor<ABotanicusPigeonHitFeedback>(Origin, FRotator::ZeroRotator, Spawn);
	if (!Effect)
		return;

	FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 42);
	Font.OutlineSettings.OutlineSize = 3;
	Font.OutlineSettings.OutlineColor = FLinearColor(.15f, .065f, .025f);
	Effect->ScoreWidget->SetSlateWidget(
		SNew(SOverlay)
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			SAssignNew(Effect->ScoreText, STextBlock)
			.Font(Font)
			.Text(FText::Format(NSLOCTEXT("BotanicusHunting", "PigeonHitScore", "+{0}"), FText::AsNumber(Score)))
		]);
	Effect->AttachFlash(MovingVisual, FrozenParts);
	Effect->AnimateScore();
	Effect->SetLifeSpan(ScoreDuration);
}

void ABotanicusPigeonHitFeedback::AttachFlash(USceneComponent* MovingVisual, TConstArrayView<FBotanicusPigeonHitPart> FrozenParts)
{
	auto* Base = LoadObject<UMaterialInterface>(nullptr,
		TEXT("/Game/Botanicus/Carnivores/Hunting/M_HuntingPigeonHitFlash.M_HuntingPigeonHitFlash"));
	if (!Base)
		return;

	FlashMaterial = UMaterialInstanceDynamic::Create(Base, this);
	if (IsValid(MovingVisual))
	{
		TInlineComponentArray<UMeshComponent*> Meshes(MovingVisual->GetOwner());
		for (auto* Mesh : Meshes)
		{
			if (!IsVisiblePart(Mesh, *MovingVisual))
				continue;
			PreviousOverlays.Add(Mesh->GetOverlayMaterial());
			FlashMeshes.Add(Mesh);
			Mesh->SetOverlayMaterial(FlashMaterial);
		}
	}

	// Couriers are destroyed by the order system on impact. The brief flash
	// uses their captured pose without keeping their gameplay actor alive.
	for (const auto& Part : FrozenParts)
	{
		if (!Part.Mesh)
			continue;

		auto* Mesh = NewObject<UStaticMeshComponent>(this);
		Mesh->SetupAttachment(GetRootComponent());
		Mesh->SetRelativeTransform(Part.RelativeTransform);
		Mesh->SetStaticMesh(Part.Mesh);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCanEverAffectNavigation(false);
		Mesh->SetCastShadow(false);
		for (int32 Slot = 0; Slot < Mesh->GetNumMaterials(); ++Slot)
			Mesh->SetMaterial(Slot, FlashMaterial);
		Mesh->RegisterComponent();
		FrozenMeshes.Add(Mesh);
	}
}

void ABotanicusPigeonHitFeedback::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	AnimateScore();

	if (!FlashMaterial)
		return;
	if (Age >= FlashDuration)
		ClearFlash();
	else
		FlashMaterial->SetScalarParameterValue(OpacityName, .38f * (1.f - FMath::SmoothStep(0.f, FlashDuration, Age)));
}

void ABotanicusPigeonHitFeedback::AnimateScore()
{
	const float Progress = FMath::Clamp(Age / ScoreDuration, 0.f, 1.f);
	const float Fade = 1.f - FMath::SmoothStep(.60f, 1.f, Progress);
	const float Alpha = FMath::SmoothStep(0.f, .055f, Age) * Fade;
	FLinearColor Color = ScoreColor;
	Color.A = Alpha;
	if (ScoreText)
		ScoreText->SetColorAndOpacity(FSlateColor(Color));

	const float PopScale = Age < .115f
		? FMath::Lerp(.50f, 1.26f, FMath::SmoothStep(0.f, .115f, Age))
		: FMath::Lerp(1.26f, 1.f, FMath::SmoothStep(.115f, .245f, Age));
	const double Rise = 53. * FMath::InterpEaseOut(0.f, 1.f, Progress, 1.5f);
	ScoreWidget->SetRelativeLocation(FVector(0., 0., 43. + Rise));

	const APlayerController* Observer = GetWorld()->GetFirstPlayerController();
	if (!Observer)
		return;

	FVector ViewLocation;
	FRotator ViewRotation;
	Observer->GetPlayerViewPoint(ViewLocation, ViewRotation);
	const FVector ToObserver = ViewLocation - ScoreWidget->GetComponentLocation();
	if (!ToObserver.IsNearlyZero())
		ScoreWidget->SetWorldRotation(ToObserver.Rotation());

	const double DistanceScale = FMath::Clamp(ToObserver.Size() / 1550., .62, 3.1);
	ScoreWidget->SetWorldScale3D(FVector(.60 * DistanceScale * PopScale * FMath::Lerp(.74f, 1.f, Fade)));
}

void ABotanicusPigeonHitFeedback::ClearFlash()
{
	for (int32 Index = 0; Index < FlashMeshes.Num(); ++Index)
	{
		if (auto* Mesh = FlashMeshes[Index].Get(); Mesh && Mesh->GetOverlayMaterial() == FlashMaterial)
			Mesh->SetOverlayMaterial(PreviousOverlays[Index]);
	}
	for (const auto& WeakMesh : FrozenMeshes)
	{
		if (auto* Mesh = WeakMesh.Get())
			Mesh->DestroyComponent();
	}
	FlashMeshes.Reset();
	PreviousOverlays.Reset();
	FrozenMeshes.Reset();
	FlashMaterial = nullptr;
}

void ABotanicusPigeonHitFeedback::EndPlay(const EEndPlayReason::Type Reason)
{
	ClearFlash();
	Super::EndPlay(Reason);
}
