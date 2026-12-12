#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "BotanicusInteractionHighlightComponent.generated.h"

class APlayerCameraManager;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UMeshComponent;

/** Cosmetic state owned by the local controller. The stencil is submitted by its camera. */
UCLASS()
class UBotanicusInteractionHighlightComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UBotanicusInteractionHighlightComponent();

	void SetTarget(AActor* Target, FName Scope, const TArray<UMeshComponent*>& SelectedMeshes);
	void Clear();
	void ApplyPostProcess(APlayerCameraManager& Camera, float DeltaTime);

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	struct FMeshStencil
	{
		TWeakObjectPtr<UMeshComponent> Mesh;
		int32 PreviousStencil = 0;
	};

	void RestoreStencil();
	bool CanRenderOutline() const;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> OutlineMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> OutlineMID;

	TWeakObjectPtr<AActor> OutlinedTarget;
	TArray<FMeshStencil> MarkedMeshes;
	FName OutlinedScope;
	int32 ActiveStencil = 0;
	float Opacity = 0.0f;
	bool bFadingOut = false;
};
