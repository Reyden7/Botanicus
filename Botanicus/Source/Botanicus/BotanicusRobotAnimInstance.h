#pragma once

#include "CoreMinimal.h"
#include "Presentation/BotanicusHeldItemProfile.h"
#include "Presentation/BotanicusEmoteCatalog.h"
#include "Animation/AnimInstance.h"
#include "Curves/CurveFloat.h"
#include "Presentation/BotanicusRobotInteraction.h"
#include "BotanicusRobotAnimInstance.generated.h"

class ABotanicusCharacter;
class ABotanicusDeliveryParcelActor;
class UBotanicusHeldItemComponent;
class UAnimSequence;
struct FBotanicusHeldItemPose;
class USkeletalMeshComponent;
class UBotanicusMultiToolComponent;
class UCharacterMovementComponent;
struct FAnimNode_BotanicusRobotGrounding;
struct FAnimNode_BotanicusRobotFingers;

UENUM(BlueprintType)
enum class ERobotAirPose : uint8
{
	Ground,
	Jump,
	Falling,
	Landing
};

UENUM(BlueprintType)
enum class ERobotGroundPose : uint8
{
	Locomotion,
	RelaxedIdle,
	ObservationIdle,
	TurnLeft,
	TurnRight
};

UCLASS(Transient, Blueprintable)
class BOTANICUS_API UBotanicusRobotAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

	friend struct FAnimNode_BotanicusRobotGrounding;
	friend struct FAnimNode_BotanicusRobotFingers;

public:
	const FBotanicusFingerCurl* FindFingerGrip(EBotanicusFingerGrip Grip) const { return FingerGrips.Find(Grip); }
	bool AreRobotFootstepsEnabled() const { return bRobotFootstepsEnabled; }

	UBotanicusRobotAnimInstance();

	virtual void NativeInitializeAnimation() override;
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
	virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* Proxy) override;

	UFUNCTION(BlueprintPure, Category = "Locomotion", meta = (BlueprintThreadSafe))
	bool WantsAirPose(ERobotAirPose Pose) const { return AirPose == Pose; }

	UFUNCTION(BlueprintPure, Category = "Locomotion", meta = (BlueprintThreadSafe))
	bool WantsGroundPose(ERobotGroundPose Pose, bool bInvert) const { return (GroundPose == Pose) != bInvert; }

protected:
	UPROPERTY(BlueprintReadOnly, Transient, Category = "Locomotion")
	float Speed = 0.0f;

	UPROPERTY(BlueprintReadOnly, Transient, Category = "Locomotion")
	float Direction = 0.0f;

	UPROPERTY(BlueprintReadOnly, Transient, Category = "Locomotion")
	FVector Velocity = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Transient, Category = "Locomotion")
	FVector Acceleration = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Transient, Category = "Locomotion")
	bool bIsMoving = false;

	UPROPERTY(BlueprintReadOnly, Transient, Category = "Locomotion")
	bool bIsAccelerating = false;

	UPROPERTY(BlueprintReadOnly, Transient, Category = "Locomotion")
	bool bIsInAir = false;

	UPROPERTY(BlueprintReadOnly, Transient, Category = "Locomotion")
	bool bIsSprinting = false;

	UPROPERTY(BlueprintReadOnly, Transient, Category = "Locomotion")
	float LocomotionPlayRate = 1.0f;

	UPROPERTY(BlueprintReadOnly, Transient, Category="Locomotion|Crouch")
	bool bIsCrouched = false;

	UPROPERTY(BlueprintReadOnly, Transient, Category="Locomotion|Crouch")
	float CrouchPoseAlpha = 0.f;

	UPROPERTY(BlueprintReadOnly, Transient, Category="Locomotion|Crouch")
	float CrouchSpeed = 0.f;

	UPROPERTY(BlueprintReadOnly, Transient, Category="Locomotion|Crouch")
	float CrouchPlaybackRate = 1.f;

	UPROPERTY(EditDefaultsOnly, Category="Locomotion|Crouch", meta=(ClampMin="0", Units="s"))
	float CrouchBlendInDuration = .15f;

	UPROPERTY(EditDefaultsOnly, Category="Locomotion|Crouch", meta=(ClampMin="0", Units="s"))
	float CrouchBlendOutDuration = .15f;

	UPROPERTY(EditDefaultsOnly, Category="Locomotion|Crouch", meta=(ClampMin="0.1"))
	float CrouchAnimationPlayRate = 1.f;

	float CrouchBlend = 0.f;

	UPROPERTY(EditDefaultsOnly, Category = "Locomotion|Gait", meta = (ClampMin = "0", Units = "cm/s"))
	float MovingThreshold = 3.0f;

	UPROPERTY(EditDefaultsOnly, Category="Character Animation|Foot IK")
	bool bFootIKEnabled = true;
	UPROPERTY(EditDefaultsOnly, Category="Character Animation|Foot IK", meta=(ClampMin="0", ClampMax="1"))
	float FootIKAlpha = 1.f;
	UPROPERTY(EditDefaultsOnly, Category="Character Animation|Foot IK", meta=(ClampMin="5", Units="cm"))
	float FootIKTraceDistance = 37.f;
	UPROPERTY(EditDefaultsOnly, Category="Character Animation|Foot IK", meta=(ClampMin="1"))
	float FootIKInterpolationSpeed = 20.f;
	UPROPERTY(EditDefaultsOnly, Category="Character Animation|Foot IK", meta=(ClampMin="0", Units="cm"))
	float FootIKMaxHeightOffset = 20.f;
	UPROPERTY(EditDefaultsOnly, Category="Character Animation|Foot IK", meta=(ClampMin="0", ClampMax="45", Units="deg"))
	float FootIKMaxRotation = 19.f;
	UPROPERTY(EditDefaultsOnly, Category="Character Animation|Foot IK", meta=(ClampMin="0", ClampMax="1"))
	float PelvisAdjustmentAlpha = .45f;
	UPROPERTY(EditDefaultsOnly, Category="Character Animation|Foot IK", meta=(ClampMin="0", Units="cm"))
	float PelvisMaxOffset = 8.f;

	UPROPERTY(EditDefaultsOnly, Category="Character Animation|Body Lean")
	bool bBodyLeanEnabled = true;
	UPROPERTY(EditDefaultsOnly, Category="Character Animation|Body Lean", meta=(ClampMin="0", Units="deg"))
	float BodyLeanForwardMax = 5.f;
	UPROPERTY(EditDefaultsOnly, Category="Character Animation|Body Lean", meta=(ClampMin="0", Units="deg"))
	float BodyLeanBackwardMax = 3.f;
	UPROPERTY(EditDefaultsOnly, Category="Character Animation|Body Lean", meta=(ClampMin="0", Units="deg"))
	float BodyLeanLateralMax = 5.f;
	UPROPERTY(EditDefaultsOnly, Category="Character Animation|Body Lean", meta=(ClampMin="1"))
	float BodyLeanInterpolationSpeed = 12.f;
	UPROPERTY(EditDefaultsOnly, Category="Character Animation|Body Lean", meta=(ClampMin="1"))
	float BodyLeanReferenceAcceleration = 1450.f;

	UPROPERTY(EditDefaultsOnly, Category="Character Animation|Secondary Motion")
	bool bSecondaryMotionEnabled = true;
	UPROPERTY(EditDefaultsOnly, Category="Character Animation|Secondary Motion", meta=(ClampMin="0", Units="deg"))
	float SecondaryMotionMaxAngle = 1.25f;
	UPROPERTY(EditDefaultsOnly, Category="Character Animation|Secondary Motion", meta=(ClampMin="1"))
	float SecondaryMotionInterpolationSpeed = 9.f;

	UPROPERTY(EditDefaultsOnly, Category="Character Animation|Hand Grip")
	bool bFingerPosesEnabled = true;
	UPROPERTY(EditDefaultsOnly, Category="Character Animation|Hand Grip", meta=(ClampMin="0", ClampMax="1"))
	float FingerGripAlpha = .85f;
	UPROPERTY(EditDefaultsOnly, Category="Character Animation|Hand Grip", meta=(ClampMin="1"))
	float FingerInterpolationSpeed = 16.f;
	UPROPERTY(EditDefaultsOnly, Category="Character Animation|Hand Grip")
	TMap<EBotanicusFingerGrip, FBotanicusFingerCurl> FingerGrips;

	UPROPERTY(EditDefaultsOnly, Category="Character Animation|Footsteps")
	bool bRobotFootstepsEnabled = true;

	UPROPERTY(EditDefaultsOnly, Category="Character Animation|Idle")
	bool bIdleVariationsEnabled = true;

	EBotanicusFingerGrip ActiveFingerGrip = EBotanicusFingerGrip::Open;

	// Multipliers on the playback rates configured for each sample in BS_Robot_Locomotion.
	UPROPERTY(EditDefaultsOnly, Category = "Locomotion|Gait", meta = (ClampMin = "0.25", ClampMax = "2.0"))
	float WalkPlayRate = 1.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Locomotion|Gait", meta = (ClampMin = "0.25", ClampMax = "2.0"))
	float RunPlayRate = 1.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Locomotion|Turn", meta = (ClampMin = "15.0", ClampMax = "120.0", Units = "Degrees"))
	float TurnThreshold = 55.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Locomotion|Turn", meta = (ClampMin = "45.0", Units = "DegreesPerSecond"))
	float TurnSpeed = 180.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Locomotion|Turn", meta = (ClampMin = "0.25", Units = "s"))
	float MinimumTurnDuration = 0.40f;

	// Authored yaw of Turn_right over normalized time. Turn_Left is its mirrored counterpart.
	UPROPERTY(EditDefaultsOnly, Category = "Locomotion|Turn")
	FRuntimeFloatCurve AuthoredTurnYaw;

	UPROPERTY(EditDefaultsOnly, Category = "Character Animation|Idle", meta = (ClampMin = "1.0", Units = "s"))
	float IdleVariationMinDelay = 8.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Character Animation|Idle", meta = (ClampMin = "1.0", Units = "s"))
	float IdleVariationMaxDelay = 20.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Character Animation|Idle", meta = (ClampMin = "0.25", ClampMax = "2.0"))
	float IdleVariationPlayRate = 1.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Locomotion|Airborne", meta = (ClampMin = "0", Units = "s"))
	float JumpLiftTime = 0.80f;

	UPROPERTY(EditDefaultsOnly, Category = "Locomotion|Airborne", meta = (ClampMin = "0", Units = "s"))
	float JumpApexTime = 1.12f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Locomotion|Airborne", meta = (ClampMin = "0", Units = "s"))
	float FallingPoseTime = 1.33f;

	UPROPERTY(EditDefaultsOnly, Category = "Locomotion|Airborne")
	FRuntimeFloatCurve AuthoredJumpLift;

	UPROPERTY(EditDefaultsOnly, Category = "Locomotion|Airborne", meta = (ClampMin = "0", Units = "s"))
	float LandingContactTime = 0.45f;

	UPROPERTY(EditDefaultsOnly, Category = "Locomotion|Airborne", meta = (ClampMin = "0", Units = "s"))
	float LandingRecoveryTime = 1.18f;

	UPROPERTY(EditDefaultsOnly, Category = "Locomotion|Airborne", meta = (ClampMin = "0.12", Units = "s"))
	float LandingDuration = 0.34f;

	UPROPERTY(EditDefaultsOnly, Category = "Locomotion|Airborne", meta = (ClampMin = "0.12", Units = "s"))
	float MovingLandingDuration = 0.18f;

	UPROPERTY(EditDefaultsOnly, Category = "Locomotion|Look", meta = (ClampMin = "0", ClampMax = "70", Units = "Degrees"))
	float HeadYawLimit = 45.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Locomotion|Look", meta = (ClampMin = "0", ClampMax = "70", Units = "Degrees"))
	float HeadPitchUpLimit = 30.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Locomotion|Look", meta = (ClampMin = "0", ClampMax = "70", Units = "Degrees"))
	float HeadPitchDownLimit = 25.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Locomotion|Look", meta = (ClampMin = "0.1"))
	float HeadInterpolationSpeed = 7.0f;

	UPROPERTY(BlueprintReadOnly, Transient, Category = "Locomotion|Debug")
	ERobotAirPose AirPose = ERobotAirPose::Ground;

	UPROPERTY(BlueprintReadOnly, Transient, Category = "Locomotion|Debug")
	ERobotGroundPose GroundPose = ERobotGroundPose::Locomotion;

	UPROPERTY(BlueprintReadOnly, Transient, Category = "Locomotion|Airborne")
	float JumpTime = 0.0f;

	UPROPERTY(BlueprintReadOnly, Transient, Category = "Locomotion|Airborne")
	FVector JumpTranslation = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Transient, Category = "Locomotion|Airborne")
	FVector FallingTranslation = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Transient, Category = "Locomotion|Airborne")
	float LandingTime = 0.0f;

	UPROPERTY(BlueprintReadOnly, Transient, Category = "Locomotion|Idle")
	float IdleVariationTime = 0.0f;

	UPROPERTY(BlueprintReadOnly, Transient, Category = "Locomotion|Turn")
	float TurnTime = 0.0f;

	UPROPERTY(BlueprintReadOnly, Transient, Category = "Locomotion|Turn")
	FRotator TurnClipCorrection = FRotator::ZeroRotator;

	UPROPERTY(BlueprintReadOnly, Transient, Category = "Locomotion|Turn")
	FRotator BodyRotation = FRotator::ZeroRotator;

	UPROPERTY(BlueprintReadOnly, Transient, Category = "Locomotion|Look")
	FRotator NeckRotation = FRotator::ZeroRotator;

	UPROPERTY(BlueprintReadOnly, Transient, Category = "Locomotion|Look")
	FRotator SkullRotation = FRotator::ZeroRotator;

	UPROPERTY(BlueprintReadOnly, Transient, Category="Locomotion|Box")
	bool bIsCarryingBox = false;

	UPROPERTY(EditDefaultsOnly, Category="Locomotion|Interaction")
	TMap<EBotanicusRobotAction, FBotanicusRobotActionProfile> ActionProfiles;

	UPROPERTY(EditDefaultsOnly, Category="Locomotion|Interaction|Computer")
	TObjectPtr<UAnimSequence> ButtonPressAnimation;

	UPROPERTY(EditDefaultsOnly, Category="Locomotion|Interaction|Computer", meta=(ClampMin="0.01"))
	float ButtonPressPlayRate = 2.5f;

	/** Source clip times in seconds. An End Time of zero uses the full clip. */
	UPROPERTY(EditDefaultsOnly, Category="Locomotion|Interaction|Computer", meta=(ClampMin="0", Units="s"))
	float ButtonPressStartTime = .52f;

	UPROPERTY(EditDefaultsOnly, Category="Locomotion|Interaction|Computer", meta=(ClampMin="0", Units="s"))
	float ButtonPressEndTime = 2.65f;

	UPROPERTY(BlueprintReadOnly, Transient, Category="Locomotion|Interaction")
	EBotanicusRobotAction RobotAction = EBotanicusRobotAction::None;

	UPROPERTY(BlueprintReadOnly, Transient, Category="Locomotion|Interaction")
	float RobotActionAlpha = 0.f;

	UPROPERTY(BlueprintReadOnly, Transient, Category="Locomotion|Box")
	bool bIsInspectingBox = false;

	/** Hand effector positions in robot mesh component space. */
	UPROPERTY(BlueprintReadOnly, Transient, Category="Locomotion|Box")
	FVector LeftHandIKTarget = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Transient, Category="Locomotion|Box")
	FVector RightHandIKTarget = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Transient, Category="Locomotion|Box")
	float CarryPoseAlpha = 0.0f;

	UPROPERTY(BlueprintReadOnly, Transient, Category="Locomotion|Held Item")
	float LeftHeldPoseAlpha = 0.0f;

	UPROPERTY(BlueprintReadOnly, Transient, Category="Locomotion|Held Item")
	float RightHeldPoseAlpha = 0.0f;

	UPROPERTY(BlueprintReadOnly, Transient, Category="Locomotion|Box")
	float HandIKAlpha = 0.0f;

	UPROPERTY(BlueprintReadOnly, Transient, Category="Locomotion|Box")
	float LeftHandIKAlpha = 0.0f;

	UPROPERTY(BlueprintReadOnly, Transient, Category="Locomotion|Box")
	float RightHandIKAlpha = 0.0f;

	UPROPERTY(BlueprintReadOnly, Transient, Category="Locomotion|Box")
	FVector LeftElbowIKTarget = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Transient, Category="Locomotion|Box")
	FVector RightElbowIKTarget = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Transient, Category="Locomotion|Box")
	FRotator LeftWristIKRotation = FRotator::ZeroRotator;

	UPROPERTY(BlueprintReadOnly, Transient, Category="Locomotion|Box")
	FRotator RightWristIKRotation = FRotator::ZeroRotator;

	UPROPERTY(EditDefaultsOnly, Category="Locomotion|Box", meta=(ClampMin="0.01", Units="s"))
	float CarryPoseBlendInDuration = 0.08f;

	UPROPERTY(EditDefaultsOnly, Category="Locomotion|Box", meta=(ClampMin="0.01", Units="s"))
	float CarryPoseBlendOutDuration = 0.10f;

	UPROPERTY(EditDefaultsOnly, Category="Locomotion|Box", meta=(ClampMin="0.01", Units="s"))
	float HandIKBlendDuration = 0.08f;

	/** Damping for wrist and contact changes. The active position target follows the carton every frame. */
	UPROPERTY(EditDefaultsOnly, Category="Locomotion|Box", meta=(ClampMin="1"))
	float HandIKInterpolationSpeed = 38.0f;

	/** Fraction of the natural arm length before the IK starts to release. */
	UPROPERTY(EditDefaultsOnly, Category="Locomotion|Box", meta=(ClampMin="0.80", ClampMax="1.0"))
	float MaxArmStretch = 1.0f;

	UPROPERTY(EditDefaultsOnly, Category="Locomotion|Box", meta=(Units="cm"))
	FVector LeftElbowDirection = FVector(34.0, 8.0, -28.0);

	UPROPERTY(EditDefaultsOnly, Category="Locomotion|Box", meta=(Units="cm"))
	FVector RightElbowDirection = FVector(-34.0, 8.0, -28.0);

	UPROPERTY(EditDefaultsOnly, Category="Locomotion|Box", meta=(ClampMin="0", ClampMax="120", Units="Degrees"))
	float WristRotationLimit = 68.0f;

	UPROPERTY(EditDefaultsOnly, Category="Locomotion|Box", meta=(ClampMin="90", ClampMax="170", Units="Degrees"))
	float MaxElbowFlexion = 150.0f;

private:
	void UpdateAirPose(const UCharacterMovementComponent& CharacterMovement, float DeltaSeconds);
	void UpdateGroundPose(const ABotanicusCharacter& Owner, float ActorYaw, float DeltaSeconds);
	void UpdateLookPose(const ABotanicusCharacter& Owner, float DeltaSeconds);
	bool HasActiveInteractionPose(const ABotanicusCharacter& Owner) const;
	void AdvanceTurn(float DeltaSeconds);
	void ResetIdleVariation();
	void ResetBoxCarry();
	void InitializeRobotActionProfiles();
	FBotanicusRobotToolMotion UpdateRobotAction(const ABotanicusCharacter& Owner, UBotanicusHeldItemComponent* Grip,
		bool bBox, float DeltaSeconds);
	void ApplyRobotActionHands(const ABotanicusCharacter& Owner, FBotanicusHeldItemPose& Pose) const;
	FBotanicusRobotActionCue ActiveRobotCue;
	TWeakObjectPtr<UBotanicusHeldItemComponent> RobotActionMount;
	TWeakObjectPtr<UAnimMontage> InteractionMontage;
	void UpdateRobotEmoteMontage(const ABotanicusCharacter& Owner);
	TWeakObjectPtr<UAnimMontage> EmoteMontage;
	TOptional<uint16> EmoteRevision;
	FVector RobotActionDirection = FVector::ForwardVector;
	bool bApplyRobotActionHands = false;
	void UpdateBoxCarryState(const ABotanicusDeliveryParcelActor* Parcel, float DeltaSeconds);
	void UpdateHandTargets(const ABotanicusDeliveryParcelActor* Parcel, const FBotanicusHeldItemPose& Held, float DeltaSeconds);
	bool bHasHeldItem = false;

	struct FCarryArm
	{
		int32 Upper = INDEX_NONE;
		int32 Forearm = INDEX_NONE;
		int32 Hand = INDEX_NONE;
		FQuat ParentSpaceWrist = FQuat::Identity;
		float ReachWeight = 0.0f;
		float GripActivation = 0.0f;
		bool bHasTarget = false;
		bool bUnder = false;
	};

	void UpdateCarryArm(const USkeletalMeshComponent& Mesh, const TOptional<FTransform>& Grip,
		const TOptional<FTransform>& AlternateGrip, bool bLeft, bool bKeepGrip, const FVector& ElbowDirection,
		const FQuat& RestWrist, FCarryArm& Arm, FVector& Target, FVector& Elbow,
		FRotator& Wrist, float& Weight, float DeltaSeconds);

	FCarryArm LeftArm;
	FCarryArm RightArm;

	TWeakObjectPtr<ABotanicusCharacter> Character;
	TWeakObjectPtr<UCharacterMovementComponent> Movement;
	TWeakObjectPtr<UBotanicusMultiToolComponent> MultiTool;
	FRandomStream IdleRandom;
	bool bHasIdleSeed = false;
	bool bHasFacing = false;
	bool bWasIdleEligible = false;
	float BodyYaw = 0.0f;
	float TurnStartYaw = 0.0f;
	float TurnAngle = 0.0f;
	float TurnElapsed = 0.0f;
	float TurnCooldownRemaining = 0.0f;
	float IdleDelayRemaining = 0.0f;
	float AirborneDuration = 0.0f;
	float TakeoffVelocity = 0.0f;
	float LandingProgress = 0.0f;
	float LookYaw = 0.0f;
	float LookPitch = 0.0f;
};
