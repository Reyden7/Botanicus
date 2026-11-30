#pragma once

#include "BoneControllers/AnimNode_SkeletalControlBase.h"
#include "Engine/HitResult.h"
#include "BotanicusRobotGrounding.generated.h"

class UBotanicusSurfaceContactAudio;

USTRUCT(BlueprintInternalUseOnly)
struct BOTANICUS_API FAnimNode_BotanicusRobotGrounding : public FAnimNode_SkeletalControlBase
{
	GENERATED_BODY()

	virtual bool HasPreUpdate() const override { return true; }
	virtual void PreUpdate(const UAnimInstance* AnimInstance) override;

protected:
	virtual void InitializeBoneReferences(const FBoneContainer& RequiredBones) override;
	virtual bool IsValidToEvaluate(const USkeleton* Skeleton, const FBoneContainer& RequiredBones) override;
	virtual void EvaluateSkeletalControl_AnyThread(FComponentSpacePoseContext& Output, TArray<FBoneTransform>& OutTransforms) override;

private:
	struct FLeg
	{
		FLeg(const TCHAR* HipName, const TCHAR* KneeName, const TCHAR* FootName, const TCHAR* ToeName)
			: Hip(FName(HipName)), Knee(FName(KneeName)), Foot(FName(FootName)), Toe(FName(ToeName)) {}
		FBoneReference Hip;
		FBoneReference Knee;
		FBoneReference Foot;
		FBoneReference Toe;
		FVector AnimatedFoot = FVector::ZeroVector;
		FVector AnimatedToe = FVector::ZeroVector;
		FHitResult Ground;
		FQuat SurfaceRotation = FQuat::Identity;
		float HeightOffset = 0.f;
		float Plant = 0.f;
		bool bSwing = false;
	};
	FLeg Legs[2] = {
		{TEXT("l-leg"), TEXT("l-knee"), TEXT("l-foot"), TEXT("l-toe")},
		{TEXT("r-leg"), TEXT("r-knee"), TEXT("r-foot"), TEXT("r-toes")}
	};

	TWeakObjectPtr<UBotanicusSurfaceContactAudio> FootContactAudio;
	FBoneReference Pelvis{FName(TEXT("Pelvis"))};
	FBoneReference Spine{FName(TEXT("SpineBot"))};
	FBoneReference UpperSpine{FName(TEXT("SpineTop"))};
	FVector PreviousVelocity = FVector::ZeroVector;
	FVector LocalUp = FVector::UpVector;
	FVector2D BodyLean = FVector2D::ZeroVector;
	FVector2D Settling = FVector2D::ZeroVector;
	float PelvisOffset = 0.f;
	float GroundWeight = 0.f;
	double LastUpdate = 0.;
	double NextTrace = 0.;
	double QuietUntil = 0.;
	bool bHasPose = false;
	bool bWasFalling = false;
};
