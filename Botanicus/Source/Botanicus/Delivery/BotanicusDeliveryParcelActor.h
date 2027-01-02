// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Delivery/BotanicusParcelPackaging.h"
#include "Interaction/BotanicusInteractableActor.h"
#include "Engine/NetSerialization.h"
#include "BotanicusDeliveryParcelActor.generated.h"

class UNiagaraSystem;
class USoundBase;
class UAudioComponent;
class USoundAttenuation;
class UBoxComponent;
class UPhysicalMaterial;
class UTextRenderComponent;
class UAnimSequence;
class UMaterialInterface;
class UStaticMeshComponent;
class UMeshComponent;

/** Cosmetic playback sample, published only when the accepted tape coverage advances. */
USTRUCT()
struct FBotanicusParcelCuttingAudio
{
	GENERATED_BODY()

	UPROPERTY()
	double ProgressAt = -1.0;
	UPROPERTY()
	float ActiveWindow = 0.f;
	UPROPERTY()
	float SpeedRatio = 1.f;
};

USTRUCT()
struct FBotanicusParcelCutContact
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<APawn> Cutter;

	UPROPERTY()
	FVector_NetQuantize10 Location = FVector::ZeroVector;
};

/** Third-person carry adjustments for a measured size of carton. */
USTRUCT(BlueprintType)
struct FBotanicusParcelCarryProfile
{
	GENERATED_BODY()

	/** Added to RobotCarryOffset. X is the clearance from the chest to the rear of the box. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Carry", meta=(Units="cm"))
	FVector CarryRelativeLocation = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Carry")
	FRotator CarryRelativeRotation = FRotator::ZeroRotator;

	/** Offsets relative to the existing grip components, in their dimension-normalized parent frame. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Carry|Hands")
	FVector LeftGripOffset = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Carry|Hands")
	FVector RightGripOffset = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Carry|Hands")
	FRotator LeftWristOffset = FRotator::ZeroRotator;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Carry|Hands")
	FRotator RightWristOffset = FRotator::ZeroRotator;

	/** X ahead of the rear edge, Y spacing from the middle, Z below the base, in cm. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Carry|Hands", meta=(Units="cm"))
	FVector UnderGripPosition = FVector(6.0, 16.0, 1.0);

	/** Wrist rotations in the label-facing frame when supporting the box from below. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Carry|Hands")
	FRotator LeftUnderWristRotation = FRotator(25.0, 48.0, -107.0);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Carry|Hands")
	FRotator RightUnderWristRotation = FRotator(-24.0, 145.0, -30.0);

	/** Added to the corresponding elbow pole direction in robot component space. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Carry|Elbows", meta=(Units="cm"))
	FVector LeftElbowOffset = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Carry|Elbows", meta=(Units="cm"))
	FVector RightElbowOffset = FVector::ZeroVector;
};

/** Replicated delivery carton opened by tracing a cutter along its tape. */
UCLASS()
class BOTANICUS_API ABotanicusDeliveryParcelActor
	: public ABotanicusInteractableActor
{
	GENERATED_BODY()

public:
	ABotanicusDeliveryParcelActor();

	virtual void GetLifetimeReplicatedProps(
		TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void OnConstruction(const FTransform& Transform) override;

	static UClass* ResolveParcelClass(const UWorld& World, FName ItemId, int32 Count,
		const FBotanicusParcelPackaging& SavedPackaging = {});
	FTransform GetLabelLocalTransform() const;
	virtual void Tick(float DeltaSeconds) override;
	virtual void OnRep_ReplicatedMovement() override;
	virtual FBotanicusInteractionPrompt
		GetInteractionPrompt_Implementation(
			AActor* Interactor) const override;
	virtual void Interact_Implementation(AActor* Interactor) override;

	void InitializeParcel(FName InItemKey, int32 InQuantity);
	/** Server-only: Chaos moves the actor root, including its saved/replicated transform. */
	void StartDeliveryPhysics(bool bAddInitialSpin = true);
	void StopDeliveryPhysics();
	bool TryBeginCarry(APawn* Pawn);
	void EndCarry(const FTransform& DropTransform);
	void SetCarriedInspectionOrientation(const FRotator& RelativeRotation);
	void SetCarriedPlacementPreview(bool bPreview);
	bool IsCarriedPlacementPreview() const { return bCarriedPlacementPreview; }
	FQuat GetDefaultCarryRotation() const;
	const FBotanicusParcelCarryProfile& GetCarryProfile() const;
	FTransform GetHandGripTransform(bool bLeftHand, bool bUnder, const FBotanicusParcelCarryProfile& Profile) const;
	FTransform UpdateCarrySway(const APawn& Pawn, const FQuat& PivotRotation, float DeltaSeconds, bool bEnabled);
	APawn* GetCarrier() const { return Carrier; }
	const FTransform& GetParcelSaveTransform() const;
	FTransform GetParcelPresentation() const;
	FVector GetLabelNormalInParcelSpace() const;
	void SetLocalParcelPresentation(const FTransform& Pose);
	void ResetLocalParcelPresentation();
	bool IsParcelHologramMesh(const UMeshComponent* Component) const;
	bool IsParcelHologramSlot(const UMeshComponent* Component, int32 Slot) const;
	void RestoreParcelState(
		FName InItemKey,
		int32 InQuantity,
		uint16 InCutCoverageMask,
		bool bInOpened,
		const FBotanicusParcelPackaging& InPackaging = FBotanicusParcelPackaging());
	void BeginCutting(AActor* Interactor);
	/** Same tape band used by UpdateCutterTrace; no proximity-only preparation. */
	bool IsCuttingAreaHit(const FHitResult& Hit) const;
	TOptional<FTransform> GetTapeCutPresentation(const APlayerController& Controller) const;
	bool IsBeingCutBy(const AActor* User) const;
	void EndCutting(AActor* Interactor);
	FName GetItemKey() const { return ItemKey; }
	int32 GetQuantity() const { return Quantity; }
	uint16 GetCutCoverageMask() const { return CutCoverageMask; }
	bool IsOpened() const { return bOpened; }
	float GetCutProgress() const
	{
		return static_cast<float>(CountCutSegments()) /
			static_cast<float>(TapeSegmentCount);
	}
	FVector GetParcelHalfExtent() const { return ParcelHalfExtent; }

	const FBotanicusParcelPackaging& GetPackaging() const { return Packaging; }

	const FGuid& GetOpeningVisualId() const { return OpeningVisualId; }
	UAnimSequence* GetOpeningAnimation() const { return OpeningAnimation; }
	double GetOpeningStartedAt() const { return OpeningStartedAt; }
	float GetOpeningDuration() const { return OpeningDuration; }
	/** Presentation handoff only: the authoritative inventory actor remains intact. */
	void HandOffOpeningVisual();

private:
    UPROPERTY(EditAnywhere,Category="Botanicus|Parcel|Impact") TSoftObjectPtr<USoundBase> DeliveryImpactSound;
    UPROPERTY(EditAnywhere,Category="Botanicus|Parcel|Impact") TSoftObjectPtr<USoundAttenuation> DeliveryImpactAttenuation;
    UPROPERTY(EditAnywhere,Category="Botanicus|Parcel|Impact",meta=(ClampMin="0",ClampMax="1")) float DeliveryImpactVolume=.55f;
    UPROPERTY(EditAnywhere,Category="Botanicus|Parcel|Impact",meta=(ClampMin="0",Units="cm/s")) float MinimumDeliveryImpactSpeed=150;
    bool bDeliveryImpactArmed=false;
    double DeliveryImpactArmedAt=0;
    UFUNCTION() void OnDeliveryHit(UPrimitiveComponent* Component,AActor* OtherActor,UPrimitiveComponent* OtherComponent,
        FVector NormalImpulse,const FHitResult& Hit);
    UFUNCTION(NetMulticast,Unreliable) void MulticastDeliveryImpact(FVector_NetQuantize Position,float Pitch,double StartedAt);
	UPROPERTY(Transient) TObjectPtr<UNiagaraSystem> PreloadedConfetti;
	UPROPERTY(ReplicatedUsing=OnRep_ParcelState) FGuid OpeningVisualId;
	UPROPERTY(ReplicatedUsing=OnRep_ParcelState) double OpeningStartedAt = -1;
	UPROPERTY(Replicated) float OpeningDuration = .5f;
	bool bOpeningVisualReplaced = false;
	UFUNCTION()
	void OnDeliveryBodySleep(UPrimitiveComponent* Component, FName BoneName);
	UFUNCTION()
	void OnDeliveryBodyWake(UPrimitiveComponent* Component, FName BoneName);

	/** Unscaled collision root; visual mesh scale must not scale its siblings. */
	UPROPERTY(VisibleAnywhere, Category="Botanicus|Parcel|Physics")
	TObjectPtr<UBoxComponent> DeliveryBody;
	UPROPERTY()
	TObjectPtr<UPhysicalMaterial> DeliveryPhysicalMaterial;

	void RefreshParcelAppearance(bool bPlayOpeningAnimation = true);
	void RefreshAnimatedCarton(bool bPlayOpeningAnimation, bool bModelChanged);
	bool ApplyParcelPackaging();
	void RefreshParcelLabel();
	UFUNCTION() void OnRep_Carrier(APawn* PreviousCarrier);

	UPROPERTY(ReplicatedUsing=OnRep_Carrier)
	TObjectPtr<APawn> Carrier;
	UPROPERTY(Replicated)
	FRotator CarriedInspectionRelativeRotation = FRotator::ZeroRotator;
	UPROPERTY(Replicated)
	bool bHasCarriedInspectionOrientation = false;

	// Mirrors the carrier's placement UI mode for observers only.
	UPROPERTY(Replicated)
	bool bCarriedPlacementPreview = false;
	FTransform PickupTransform;
	TOptional<FTransform> VisualHomeTransform;
	TOptional<FTransform> LocalParcelPresentation;
	void RefreshParcelVisualAttachment();
	void ApplyLocalParcelPresentation();
	void RefreshHandGripFrame();
	void UpdateRemoteCarryPose(float DeltaSeconds);
	TOptional<FQuat> SmoothedInspectionRelativeRotation;
	TOptional<FVector> PreviousCarryVelocity;
	FVector CarrySwayResponse = FVector::ZeroVector;

	/** Normalizes the grip children to the closed carton dimensions and label-facing basis. */
	UPROPERTY(VisibleAnywhere, Category="Botanicus|Parcel|Grip")
	TObjectPtr<USceneComponent> HandGripFrame;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Botanicus|Parcel|Grip", meta=(AllowPrivateAccess="true"))
	TObjectPtr<USceneComponent> LeftHandGrip;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Botanicus|Parcel|Grip", meta=(AllowPrivateAccess="true"))
	TObjectPtr<USceneComponent> RightHandGrip;

	/** Third-person carry offset in cm. X adds clearance in front of the chest to the box depth. */
	UPROPERTY(EditDefaultsOnly, Category="Botanicus|Parcel|Grip")
	FVector RobotCarryOffset = FVector(17.0, 0.0, 6.0);

	/** Profiles use the largest scaled dimension of the closed carton. */
	UPROPERTY(EditDefaultsOnly, Category="Botanicus|Parcel|Carry", meta=(ClampMin="1", Units="cm"))
	float SmallCarryMaxSize = 50.0f;

	UPROPERTY(EditDefaultsOnly, Category="Botanicus|Parcel|Carry", meta=(ClampMin="1", Units="cm"))
	float MediumCarryMaxSize = 82.0f;

	UPROPERTY(EditDefaultsOnly, Category="Botanicus|Parcel|Carry")
	FBotanicusParcelCarryProfile SmallCarryProfile;

	UPROPERTY(EditDefaultsOnly, Category="Botanicus|Parcel|Carry")
	FBotanicusParcelCarryProfile MediumCarryProfile;

	UPROPERTY(EditDefaultsOnly, Category="Botanicus|Parcel|Carry")
	FBotanicusParcelCarryProfile LargeCarryProfile;

	UPROPERTY(EditDefaultsOnly, Category="Botanicus|Parcel|Carry|Sway", meta=(ClampMin="0", Units="cm"))
	float CarrySwayMaxOffset = 2.5f;

	UPROPERTY(EditDefaultsOnly, Category="Botanicus|Parcel|Carry|Sway", meta=(ClampMin="0", Units="deg"))
	float CarrySwayMaxAngle = 4.0f;

	UPROPERTY(EditDefaultsOnly, Category="Botanicus|Parcel|Carry|Sway", meta=(ClampMin="1"))
	float CarrySwayDamping = 24.0f;

	static FBotanicusParcelPackaging ResolvePackaging(const UWorld& World, FName ItemId, int32 Count);

	UPROPERTY(VisibleAnywhere, Category="Botanicus|Parcel|Label")
	TObjectPtr<USceneComponent> LabelPivot;
	UPROPERTY(VisibleAnywhere, Category="Botanicus|Parcel|Label")
	TObjectPtr<UStaticMeshComponent> LabelSurface;
#if WITH_EDITORONLY_DATA
	UPROPERTY(EditAnywhere, Category="Botanicus|Parcel|Label")
	FName LabelPreviewItemId;
	UPROPERTY(EditDefaultsOnly, Category="Botanicus|Parcel|Label")
	EBotanicusParcelShape LabelPreviewShape = EBotanicusParcelShape::Square;
#endif
	FName LastLabelItemId;
	int32 LastLabelQuantity = 0;
	UPROPERTY(ReplicatedUsing=OnRep_ParcelState)
	FBotanicusParcelPackaging Packaging;
	EBotanicusParcelShape AppliedShape = EBotanicusParcelShape::Automatic;
	float AppliedMassKg = 0.f;
	UPROPERTY(Replicated)
	FBotanicusParcelCuttingAudio CuttingAudio;

	UPROPERTY(ReplicatedUsing=OnRep_CutContact)
	FBotanicusParcelCutContact CutContact;
	UFUNCTION()
	void OnRep_CutContact();
	void SetCutContact(APawn* Cutter, const FVector& Contact = FVector::ZeroVector);
	TWeakObjectPtr<class ABotanicusCharacter> CutActionCharacter;
	UPROPERTY(Transient)
	TObjectPtr<USoundBase> LoadedCuttingTapeSound;
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> CuttingVoice;
	float CuttingVoiceGain = 0.f;
	float CuttingVoicePitch = 1.f;
	bool bCuttingVoicePaused = false;
	double GetCuttingAudioTime() const;
	void RecordCuttingAudioProgress(int32 AddedSegments);
	void UpdateCuttingAudio(float DeltaSeconds);

	void UpdateCutterTrace();
	bool TraceCuttingArea(const APlayerController& Controller, FHitResult& Hit) const;
	void MarkTapeSegment(int32 SegmentIndex);
	int32 CountCutSegments() const;
	bool ReleaseContents(AActor* Interactor);
	void SendInteractorMessage(
		AActor* Interactor,
		const FString& Message) const;

	UFUNCTION()
	void OnRep_ParcelState();

	UPROPERTY(ReplicatedUsing=OnRep_ParcelState)
	FName ItemKey = NAME_None;

	UPROPERTY(ReplicatedUsing=OnRep_ParcelState)
	int32 Quantity = 1;

	UPROPERTY(ReplicatedUsing=OnRep_ParcelState)
	uint16 CutCoverageMask = 0;

	UPROPERTY(ReplicatedUsing=OnRep_ParcelState)
	bool bOpened = false;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UTextRenderComponent> InteractionIndicator;

	UPROPERTY(VisibleAnywhere)
	TArray<TObjectPtr<UStaticMeshComponent>> TapeSegments;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> LeftFlap;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> RightFlap;

	/** Imported animation played once when the tape has been completely cut. */
	UPROPERTY(VisibleAnywhere, Category="Botanicus|Parcel|Appearance")
	TObjectPtr<UAnimSequence> OpeningAnimation;

	/** Stylised cardboard material applied to the imported carton mesh. */
	UPROPERTY(VisibleAnywhere, Category="Botanicus|Parcel|Appearance")
	TObjectPtr<UMaterialInterface> CardboardMaterial;

	/** Thin red adhesive material used by the cuttable tape segments. */
	UPROPERTY(VisibleAnywhere, Category="Botanicus|Parcel|Appearance")
	TObjectPtr<UMaterialInterface> TapeMaterial;

	TWeakObjectPtr<class ABotanicusCharacter> ActiveCutter;
	FVector ParcelHalfExtent = FVector(27.5f, 22.5f, 17.5f);
	float LastCutLocalX = 0.0f;
	bool bHasLastCutSample = false;
	bool bLastRenderedOpenedState = false;

	static constexpr int32 TapeSegmentCount = 16;
	static constexpr float TapeSurfaceOffset = .055f;
};
