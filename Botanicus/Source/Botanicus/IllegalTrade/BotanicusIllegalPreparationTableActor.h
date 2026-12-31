// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Delivery/BotanicusLargeEquipmentActor.h"
#include "BotanicusIllegalPreparationTableActor.generated.h"

UENUM(BlueprintType)
enum class EBotanicusIllegalPreparationStage : uint8
{
	Empty,
	Flower,
	Leaves,
	Packed,
	Bagging
};

USTRUCT(BlueprintType)
struct BOTANICUS_API FBotanicusIllegalPreparationState
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Preparation")
	FName FlowerItemKey = NAME_None;

	UPROPERTY(BlueprintReadOnly, Category="Preparation")
	EBotanicusIllegalPreparationStage Stage = EBotanicusIllegalPreparationStage::Empty;

	UPROPERTY(BlueprintReadOnly, Category="Preparation")
	float CutSeconds = 0.0f;
};

UCLASS(Blueprintable)
class BOTANICUS_API ABotanicusIllegalPreparationTableActor : public ABotanicusLargeEquipmentActor
{
	GENERATED_BODY()

public:
	ABotanicusIllegalPreparationTableActor();

	static FName TableItemKey() { return TEXT("IllegalPreparationTable"); }
	static FName EmptyPouchItemKey() { return TEXT("IllegalPlantPouchEmpty"); }
	static constexpr float PouchHoldSeconds = 0.35f;
	static constexpr float CutHoldSeconds = 2.0f;

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual FBotanicusInteractionPrompt GetInteractionPrompt_Implementation(AActor* Interactor) const override;
	virtual void Interact_Implementation(AActor* Interactor) override;

	bool IsActiveSpotAimedAt(const FVector& ViewLocation, const FVector& ViewDirection, float Range) const;
	void AdvancePreparation(AActor* Interactor, EBotanicusIllegalPreparationStage ExpectedStage);

	const FBotanicusIllegalPreparationState& GetPreparationState() const { return PreparationState; }
	FBotanicusIllegalPreparationState GetPreparationStateForSave() const;
	void RestorePreparationState(const FBotanicusIllegalPreparationState& State);
	bool IsFlowerFalling() const { return FlowerFallDuration > 0.0f; }
	bool BeginCutting(class ABotanicusCharacter* Character);
	void CancelCutting(const ABotanicusCharacter* Character);
	float GetCutProgress() const;
	void StopLocalCutPresentation();

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Preparation")
	TObjectPtr<USceneComponent> WorkTop;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Preparation")
	TObjectPtr<USceneComponent> LeavesTop;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Preparation")
	TObjectPtr<USceneComponent> PouchTop;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Preparation")
	TObjectPtr<UStaticMeshComponent> PlacementZone;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Preparation")
	TObjectPtr<UStaticMeshComponent> FlowerHologram;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Preparation")
	TObjectPtr<UStaticMeshComponent> Workpiece;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Preparation")
	TSoftObjectPtr<UStaticMesh> CutLeavesMesh;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Preparation", meta=(ClampMin="1.0"))
	float CutLeafLength = 7.5f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Preparation")
	TSoftObjectPtr<UStaticMesh> ScissorHalfMesh;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Preparation")
	TSoftObjectPtr<class USoundBase> CuttingSound;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Preparation")
	TSoftObjectPtr<USoundBase> LeafPackingSound;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Preparation")
	TSoftObjectPtr<USoundBase> PouchPickupSound;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Preparation")
	TSoftObjectPtr<UStaticMesh> NoctiflorePreparationMesh;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Preparation")
	TSoftObjectPtr<UMaterialInterface> HiddenLeafMaterial;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Preparation", meta=(ClampMin="0.01"))
	float WorkpieceScale = 1.0f;

	UFUNCTION(BlueprintImplementableEvent, Category="Preparation")
	void OnPreparationStageChanged(EBotanicusIllegalPreparationStage Stage);

private:
	void RefreshPlacementGuide();
	void RefreshWorkpiece();
	void StartFlowerDrop();
	void UpdateCutLeaves(float Progress, bool bSettleLeaves = false);
	void UpdateAttachedLeaves(float Progress);
	void PauseCutting();
	void ClearCuttingHold();
	void UpdateCutPresentation(float Progress);
	FVector GetLeafCutPoint(float Progress, FVector* OutRadial = nullptr) const;
	void UpdateBaggingPresentation(float Elapsed);
	void UpdatePouchOpening(float Opening);
	float GetBaggingElapsed() const;
	double GetPreparationTime() const;

	UPROPERTY(VisibleAnywhere, Category="Preparation")
	TObjectPtr<class UProceduralMeshComponent> PouchFilm;

	struct FPouchFilmSection
	{
		TArray<FVector> RestPositions;
		TArray<float> LipWeights;
	};
	TWeakObjectPtr<UStaticMesh> PouchFilmSource;
	TArray<FPouchFilmSection> PouchFilmSections;
	TArray<FVector> PouchFilmVertices;
	float PouchFilmOpening = -1.0f;
	int32 NextLeafPackingSound = 0;

	UFUNCTION(NetMulticast, Unreliable)
	void MulticastPouchPickup();

	UPROPERTY(Replicated)
	double BaggingStartedAt = -1.0;
	float BaggingElapsed = 0.0f;
	FTransform PouchRestTransform;
	FVector CutLeafVisualScale = FVector::OneVector;

	UPROPERTY(VisibleAnywhere, Category="Preparation")
	TObjectPtr<USceneComponent> ScissorPivot;

	UPROPERTY(VisibleAnywhere, Category="Preparation")
	TObjectPtr<UStaticMeshComponent> ScissorBladeLeft;

	UPROPERTY(VisibleAnywhere, Category="Preparation")
	TObjectPtr<UStaticMeshComponent> ScissorBladeRight;

	UPROPERTY(VisibleAnywhere, Category="Preparation")
	TObjectPtr<class UAudioComponent> CuttingAudio;

	bool bCutPresentationActive = false;

	UPROPERTY(Replicated)
	TObjectPtr<class APlayerState> ActiveCuttingPlayer;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> FallingLeaves;
	TArray<double> LeafReleaseTimes;
	int32 HiddenLeafGroups = 0;

	UPROPERTY(Replicated)
	double CuttingStartedAt = -1.0;
	float CuttingElapsed = 0.0f;
	TWeakObjectPtr<ABotanicusCharacter> CuttingCharacter;
	TWeakObjectPtr<AController> CuttingController;

	UFUNCTION()
	void OnRep_PreparationState(FBotanicusIllegalPreparationState Previous);

	UPROPERTY(VisibleAnywhere, Category="Preparation")
	TObjectPtr<class UBoxComponent> PlacementAim;

	FVector FlowerRestLocation = FVector::ZeroVector;
	float FlowerFallDuration = 0.0f;
	float FlowerFallElapsed = 0.0f;

	UPROPERTY(ReplicatedUsing=OnRep_PreparationState)
	FBotanicusIllegalPreparationState PreparationState;
};
