#pragma once

#include "CoreMinimal.h"
#include "Components/PoseableMeshComponent.h"
#include "Delivery/BotanicusPlaceableItemActor.h"
#include "BotanicusHuntingRifle.generated.h"

struct FBotanicusItemDefinition;
struct FMinimalViewInfo;
class USkeletalMesh;

USTRUCT(BlueprintType)
struct FBotanicusHuntingFirstPersonSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category="Position")
	FVector FPSWeaponRelativeLocation = FVector(52., 15., -5.);
	UPROPERTY(EditAnywhere, Category="Position")
	FRotator FPSWeaponRelativeRotation = FRotator(-12., -3., 25.);
	UPROPERTY(EditAnywhere, Category="Position")
	FVector FPSWeaponRelativeScale = FVector(.48);

	UPROPERTY(EditAnywhere, Category="IK")
	FVector FPSRightShoulder = FVector(14., 26., -19.);
	UPROPERTY(EditAnywhere, Category="IK")
	FVector FPSLeftShoulder = FVector(27., -5., -20.);
	UPROPERTY(EditAnywhere, Category="IK")
	FVector FPSRightElbow = FVector(21., 31., -32.);
	UPROPERTY(EditAnywhere, Category="IK")
	FVector FPSLeftElbow = FVector(36., -13., -31.);
	UPROPERTY(EditAnywhere, Category="IK", meta=(ClampMin="0", ClampMax="1"))
	float FPSRightIKAlpha = 1.f;
	UPROPERTY(EditAnywhere, Category="IK", meta=(ClampMin="0", ClampMax="1"))
	float FPSLeftIKAlpha = 1.f;
	UPROPERTY(EditAnywhere, Category="IK")
	EBotanicusFingerGrip FPSRightFingerGrip = EBotanicusFingerGrip::Cylinder;
	UPROPERTY(EditAnywhere, Category="IK")
	EBotanicusFingerGrip FPSLeftFingerGrip = EBotanicusFingerGrip::LargeSupport;

	UPROPERTY(EditAnywhere, Category="Motion")
	bool bEnableWeaponSway = true;
	UPROPERTY(EditAnywhere, Category="Motion", meta=(ClampMin="0", Units="cm", EditCondition="bEnableWeaponSway"))
	float WeaponSwayMaxOffset = 1.5f;
	UPROPERTY(EditAnywhere, Category="Motion", meta=(ClampMin="0", Units="deg", EditCondition="bEnableWeaponSway"))
	float WeaponSwayMaxRotation = 2.f;
	UPROPERTY(EditAnywhere, Category="Motion", meta=(ClampMin="1", EditCondition="bEnableWeaponSway"))
	float WeaponSwayInterpolationSpeed = 19.f;
	UPROPERTY(EditAnywhere, Category="Motion")
	bool bEnableWeaponBob = true;
	UPROPERTY(EditAnywhere, Category="Motion", meta=(ClampMin="0", Units="cm", EditCondition="bEnableWeaponBob"))
	float WeaponBobAmplitude = .75f;
	UPROPERTY(EditAnywhere, Category="Motion", meta=(ClampMin="0", Units="Hz", EditCondition="bEnableWeaponBob"))
	float WeaponBobFrequency = 1.65f;
	UPROPERTY(EditAnywhere, Category="Motion", meta=(ClampMin="0"))
	float ShotVisualFeedbackIntensity = 1.f;
	UPROPERTY(EditAnywhere, Category="Motion", meta=(ClampMin="1"))
	float ShotVisualFeedbackRecoverySpeed = 19.f;

	UPROPERTY(EditAnywhere, Category="Equip", meta=(ClampMin="0", Units="s"))
	float WeaponEquipDuration = .15f;
	UPROPERTY(EditAnywhere, Category="Equip", meta=(ClampMin="0", Units="s"))
	float WeaponUnequipDuration = .10f;
};

/** The reference mesh is a T-pose at torso height. Cull against the posed limbs instead. */
UCLASS()
class UBotanicusHuntingArmsComponent : public UPoseableMeshComponent
{
	GENERATED_BODY()

public:
	TArray<int32, TInlineAllocator<6>> BoundsBones;
	virtual FBoxSphereBounds CalcBounds(const FTransform& LocalToWorld) const override;
};

UCLASS()
class BOTANICUS_API ABotanicusHuntingRifle : public ABotanicusPlaceableItemActor
{
	GENERATED_BODY()

public:
	ABotanicusHuntingRifle();
	virtual void BeginPlay() override;
	virtual FVector GetPlacementBoxExtent() const override;
	virtual float GetPlacementPivotToBottomOffset() const override;

	static FName RifleKey();
	static const FBotanicusItemDefinition* FindItem(FName ItemKey);
	float GetShotCooldown() const { return ShotCooldown; }
	float GetShotFeedbackDuration() const { return ShotFeedbackDuration; }
	const FText& GetShotFeedback(bool bHit) const { return bHit ? HitFeedback : ShotFeedback; }
	bool IsValidationPickup() const { return bValidationPickup; }

	void InitializeFirstPersonView();
	void SetFirstPersonEquipping(bool bEquip) { bFPSEquipping = bEquip; }
	void PlayFirstPersonShot();
	/** False once the holster has left the owner’s view. */
	bool UpdateFirstPersonView(const FMinimalViewInfo& View, float DeltaSeconds, const ABotanicusCharacter& Hunter);

protected:
	UPROPERTY(EditDefaultsOnly, Category="Weapon|First Person", meta=(ShowOnlyInnerProperties))
	FBotanicusHuntingFirstPersonSettings FirstPersonSettings;

	UPROPERTY(EditDefaultsOnly, Category="Weapon|First Person")
	TSoftObjectPtr<USkeletalMesh> FirstPersonArmsMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Weapon|First Person")
	TObjectPtr<USceneComponent> FPSWeaponPivot;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Weapon|First Person")
	TObjectPtr<USceneComponent> FPSRightHandGrip;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Weapon|First Person")
	TObjectPtr<USceneComponent> FPSLeftHandGrip;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Weapon|First Person")
	TObjectPtr<UBotanicusHuntingArmsComponent> FPSRobotArms;

private:
	struct FFPSFingerJoint
	{
		int32 Bone = INDEX_NONE;
		FVector FlexAxis = FVector::ZeroVector;
		int32 Digit = 0;
		double SegmentWeight = 0.;
	};
	struct FFPSArm
	{
		int32 Upper = INDEX_NONE;
		int32 Forearm = INDEX_NONE;
		int32 Hand = INDEX_NONE;
		FQuat PalmToBone = FQuat::Identity;
		FVector WristToPalm = FVector::ZeroVector;
		TArray<FFPSFingerJoint> Fingers;
	};

	void InitializeFirstPersonComponents();
	void InitializeArms();
	void PoseArms(const ABotanicusCharacter& Hunter, FVector EquipOffset);

	TArray<FTransform> ArmReferencePose;
	FFPSArm RightArm;
	FFPSArm LeftArm;
	TOptional<FRotator> PreviousViewRotation;
	FVector2D FPSSway = FVector2D::ZeroVector;
	double BobPhase = 0.;
	float BobWeight = 0.f;
	float ShotImpulse = 0.f;
	float EquipProgress = 0.f;
	bool bFPSEquipping = false;

protected:
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> LegacyRifleParts;

	UPROPERTY(EditDefaultsOnly, Category="Hunting", meta=(ClampMin="0.1", Units="s"))
	float ShotCooldown = .65f;

	UPROPERTY(EditDefaultsOnly, Category="Hunting", meta=(ClampMin="200", Units="cm"))
	float DetectionRange = 4800.f;

	UPROPERTY(EditDefaultsOnly, Category="Hunting|Feedback", meta=(ClampMin="0", Units="s"))
	float ShotFeedbackDuration = .65f;

	UPROPERTY(EditDefaultsOnly, Category="Hunting|Feedback")
	FText ShotFeedback = NSLOCTEXT("BotanicusHunting", "HuntingShot", "Tir");

	UPROPERTY(EditDefaultsOnly, Category="Hunting|Feedback")
	FText HitFeedback = NSLOCTEXT("BotanicusHunting", "PigeonHit", "Pigeon touché");

	UPROPERTY(EditInstanceOnly, Category="Hunting|Validation")
	bool bValidationPickup = false;
};

