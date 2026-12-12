#include "Interaction/BotanicusInteractionHighlightComponent.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/MeshComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/Scene.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Interaction/BotanicusInteractable.h"
#include "Interaction/BotanicusInteractionHighlightSettings.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Materials/Material.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	const FName IncludeTag(TEXT("BotanicusInteractionHighlightInclude"));
	const FName ExcludeTag(TEXT("BotanicusInteractionHighlightExclude"));
	const FName DepositIndicatorTag(TEXT("BotanicusSalesDepositIndicator"));

	bool IsWorldVisual(const AActor& Actor)
	{
		return !Actor.IsHidden() &&
			!Actor.ActorHasTag(TEXT("BotanicusPlacementPreview")) &&
			!Actor.ActorHasTag(TEXT("BotanicusEquippedPreview")) &&
			!Actor.ActorHasTag(ExcludeTag);
	}

	bool IsOutlineMesh(const UMeshComponent& Mesh)
	{
		if (!Mesh.IsRegistered() || !Mesh.IsVisible() || Mesh.bHiddenInGame || !Mesh.bRenderInMainPass ||
			Mesh.ComponentHasTag(ExcludeTag) || Mesh.ComponentHasTag(DepositIndicatorTag))
		{
			return false;
		}

		// Opaque and masked slots render their geometry and cutouts natively.
		for (int32 Index = 0; Index < Mesh.GetNumMaterials(); ++Index)
		{
			const UMaterialInterface* Material = Mesh.GetMaterial(Index);
			if (!Material || !IsTranslucentBlendMode(Material->GetBlendMode()) ||
				Material->IsTranslucencyWritingCustomDepth())
			{
				return true;
			}
		}
		return false;
	}
}

UBotanicusInteractionHighlightComponent::UBotanicusInteractionHighlightComponent()
{
	static ConstructorHelpers::FObjectFinderOptional<UMaterialInterface> Material(
		TEXT("/Game/Botanicus/Materials/PostProcess/MI_BotanicusInteractionOutline.MI_BotanicusInteractionOutline"));
	OutlineMaterial = Material.Get();
}

bool UBotanicusInteractionHighlightComponent::CanRenderOutline() const
{
	const APlayerController* Controller = Cast<APlayerController>(GetOwner());
	const UGameInstance* GameInstance = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
	static const IConsoleVariable* CustomDepth = IConsoleManager::Get().FindConsoleVariable(TEXT("r.CustomDepth"));

	// A stencil marks the shared scene. Separate PIE worlds are safe, but a
	// shared-world split screen would allow one player to see another's mark.
	return OutlineMaterial && Controller && Controller->GetLocalPlayer() && GameInstance &&
		GameInstance->GetLocalPlayers().Num() == 1 && CustomDepth && CustomDepth->GetInt() == 3 &&
		GetDefault<UBotanicusInteractionHighlightSettings>()->bEnableInteractionHighlight;
}

void UBotanicusInteractionHighlightComponent::SetTarget(
	AActor* Target, FName Scope, const TArray<UMeshComponent*>& SelectedMeshes)
{
	if (!CanRenderOutline())
	{
		Clear();
		return;
	}
	if (!IsValid(Target) || !IsWorldVisual(*Target))
	{
		bFadingOut = true;
		return;
	}

	const int32 Stencil = FMath::Clamp(GetDefault<UBotanicusInteractionHighlightSettings>()->CustomStencilValue, 3, 255);
	bFadingOut = false;
	if (OutlinedTarget.Get() == Target && OutlinedScope == Scope && ActiveStencil == Stencil)
	{
		return;
	}

	// Only the new silhouette is eligible during a switch.
	Clear();
	bFadingOut = false;
	OutlinedTarget = Target;
	OutlinedScope = Scope;
	if (OutlineMID && ActiveStencil != Stencil)
	{
		OutlineMID->SetScalarParameterValue(TEXT("CustomStencilValue"), static_cast<float>(Stencil));
	}
	ActiveStencil = Stencil;

	TInlineComponentArray<UMeshComponent*> Meshes;
	Target->GetComponents(Meshes, true);
	const FName SelectionTag = Scope.IsNone() ? IncludeTag : Scope;
	const bool bExplicitSelection = Meshes.ContainsByPredicate([SelectionTag](const UMeshComponent* Mesh)
	{
		return Mesh && Mesh->ComponentHasTag(SelectionTag);
	});
	const bool bScoped = !Scope.IsNone();
	if (!bExplicitSelection && bScoped)
	{
		Meshes.Append(SelectedMeshes);
	}

	for (UMeshComponent* Mesh : Meshes)
	{
		AActor* MeshOwner = Mesh ? Mesh->GetOwner() : nullptr;
		if (!MeshOwner || !IsWorldVisual(*MeshOwner) || !IsOutlineMesh(*Mesh) || Mesh->bRenderCustomDepth)
		{
			continue;
		}
		if (bExplicitSelection ? !Mesh->ComponentHasTag(SelectionTag) :
			(bScoped ? !SelectedMeshes.Contains(Mesh) :
				(MeshOwner != Target && MeshOwner->Implements<UBotanicusInteractable>())))
		{
			continue;
		}
		// Selected subparts may also be present in the default mesh list.
		// The enabled-depth test above ensures each component is marked once.
		if (Mesh->CustomDepthStencilWriteMask != ERendererStencilMask::ERSM_Default &&
			Mesh->CustomDepthStencilWriteMask != ERendererStencilMask::ERSM_255)
		{
			continue;
		}

		MarkedMeshes.Add({Mesh, Mesh->CustomDepthStencilValue});
		Mesh->SetCustomDepthStencilValue(ActiveStencil);
		Mesh->SetRenderCustomDepth(true);
	}
}

void UBotanicusInteractionHighlightComponent::RestoreStencil()
{
	for (const FMeshStencil& State : MarkedMeshes)
	{
		if (UMeshComponent* Mesh = State.Mesh.Get(); Mesh && Mesh->CustomDepthStencilValue == ActiveStencil)
		{
			Mesh->SetRenderCustomDepth(false);
			Mesh->SetCustomDepthStencilValue(State.PreviousStencil);
		}
	}
	MarkedMeshes.Reset();
}

void UBotanicusInteractionHighlightComponent::Clear()
{
	RestoreStencil();
	OutlinedTarget.Reset();
	Opacity = 0.0f;
	bFadingOut = false;
}

void UBotanicusInteractionHighlightComponent::ApplyPostProcess(APlayerCameraManager& Camera, float DeltaTime)
{
	if (MarkedMeshes.IsEmpty())
	{
		return;
	}
	const AActor* Target = OutlinedTarget.Get();
	if (!Target || !IsWorldVisual(*Target) || !CanRenderOutline())
	{
		Clear();
		return;
	}

	const auto* Config = GetDefault<UBotanicusInteractionHighlightSettings>();
	const float Goal = bFadingOut ? 0.0f : 1.0f;
	const float Duration = bFadingOut ? Config->FadeOutDuration : Config->FadeInDuration;
	Opacity = Duration <= 0.0f ? Goal : FMath::FInterpConstantTo(Opacity, Goal, DeltaTime, 1.0f / Duration);
	if (Opacity <= 0.0f)
	{
		if (bFadingOut)
		{
			Clear();
		}
		return;
	}

	if (!OutlineMID)
	{
		OutlineMID = UMaterialInstanceDynamic::Create(OutlineMaterial, this);
		OutlineMID->SetScalarParameterValue(TEXT("CustomStencilValue"), static_cast<float>(ActiveStencil));
	}
	float Pulse = 1.0f;
	if (Config->bEnablePulse)
	{
		const float Phase = GetWorld()->GetRealTimeSeconds() * Config->PulseSpeed * 2.0f * UE_PI;
		Pulse -= (0.5f + 0.5f * FMath::Sin(Phase)) * Config->PulseIntensity;
	}
	OutlineMID->SetScalarParameterValue(TEXT("Opacity"), FMath::SmoothStep(0.0f, 1.0f, Opacity) * Pulse);
	FPostProcessSettings Settings;
	Settings.AddBlendable(OutlineMID, 1.0f);
	Camera.AddCachedPPBlend(Settings, 1.0f, VTBlendOrder_Override);
}

void UBotanicusInteractionHighlightComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	Clear();
	Super::EndPlay(EndPlayReason);
}
