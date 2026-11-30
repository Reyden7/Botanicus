#pragma once

#include "Animation/AnimNodeBase.h"
#include "BoneContainer.h"
#include "BotanicusRobotFingers.generated.h"

USTRUCT(BlueprintInternalUseOnly)
struct BOTANICUS_API FAnimNode_BotanicusRobotFingers : public FAnimNode_Base
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category="Links")
	FPoseLink Source;

	virtual void Initialize_AnyThread(const FAnimationInitializeContext& Context) override;
	virtual void CacheBones_AnyThread(const FAnimationCacheBonesContext& Context) override;
	virtual void Update_AnyThread(const FAnimationUpdateContext& Context) override;
	virtual void Evaluate_AnyThread(FPoseContext& Output) override;
	virtual bool HasPreUpdate() const override { return true; }
	virtual void PreUpdate(const UAnimInstance* AnimInstance) override;

private:
	struct FJoint
	{
		FCompactPoseBoneIndex Index{INDEX_NONE};
		FVector FlexAxis = FVector::ZeroVector;
	};
	FJoint Fingers[2][5][3];
	float Curl[5] = {};
	float Blend[2] = {};
};
