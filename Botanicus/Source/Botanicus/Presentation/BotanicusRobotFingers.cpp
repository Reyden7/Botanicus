#include "Presentation/BotanicusRobotFingers.h"

#include "Animation/AnimInstanceProxy.h"
#include "BotanicusCharacter.h"
#include "BotanicusRobotAnimInstance.h"
#include "Engine/World.h"

void FAnimNode_BotanicusRobotFingers::Initialize_AnyThread(const FAnimationInitializeContext& Context)
{
	Source.Initialize(Context);
}

void FAnimNode_BotanicusRobotFingers::CacheBones_AnyThread(const FAnimationCacheBonesContext& Context)
{
	Source.CacheBones(Context);
	for (auto& Hand : Fingers)
		for (auto& Digit : Hand)
			for (auto& Joint : Digit)
				Joint = {};
	const FBoneContainer& Bones = Context.AnimInstanceProxy->GetRequiredBones();
	TArray<FTransform> RefComponent;
	RefComponent.SetNum(Bones.GetCompactPoseNumBones());
	for (int32 Index = 0; Index < RefComponent.Num(); ++Index)
	{
		const FCompactPoseBoneIndex Bone(Index);
		const FCompactPoseBoneIndex Parent = Bones.GetParentBoneIndex(Bone);
		const FTransform RefLocal = Bones.GetRefPoseTransform(Bone);
		RefComponent[Index] = Parent.IsValid() ? RefLocal * RefComponent[Parent.GetInt()] : RefLocal;
	}

	const auto Lookup = [&](const FString& Name)
	{
		FBoneReference Reference{FName(Name)};
		Reference.Initialize(Bones);
		return Reference.IsValidToEvaluate(Bones) ? Reference.GetCompactPoseIndex(Bones) : FCompactPoseBoneIndex(INDEX_NONE);
	};
	static const TCHAR* DigitNames[] = {TEXT("thumb"), TEXT("index"), TEXT("middle"), TEXT("ring"), TEXT("pinky")};
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const TCHAR* Prefix = Side == 0 ? TEXT("l-") : TEXT("r-");
		const auto Hand = Lookup(FString(Prefix) + TEXT("hand"));
		const auto IndexBase = Lookup(FString(Prefix) + TEXT("index1"));
		const auto LittleBase = Lookup(FString(Prefix) + TEXT("pinky1"));
		if (!Hand.IsValid() || !IndexBase.IsValid() || !LittleBase.IsValid())
			continue;

		const FVector IndexLoc = RefComponent[IndexBase.GetInt()].GetLocation();
		const FVector LittleLoc = RefComponent[LittleBase.GetInt()].GetLocation();
		const FVector Forward = (IndexLoc + LittleLoc) * .5 - RefComponent[Hand.GetInt()].GetLocation();
		const FVector PalmNormal = FVector::CrossProduct(Forward, IndexLoc - LittleLoc).GetSafeNormal() * (Side == 0 ? -1. : 1.);

		for (int32 Digit = 0; Digit < 5; ++Digit)
		{
			FCompactPoseBoneIndex Chain[3] = {FCompactPoseBoneIndex(INDEX_NONE), FCompactPoseBoneIndex(INDEX_NONE), FCompactPoseBoneIndex(INDEX_NONE)};
			for (int32 Joint = 0; Joint < 3; ++Joint)
			{
				FString BoneName = FString::Printf(TEXT("%s%s%d"), Prefix, DigitNames[Digit], Joint + 1);
				Chain[Joint] = Lookup(BoneName);
				if (!Chain[Joint].IsValid() && Side == 1 && Digit == 0 && Joint == 0)
					Chain[Joint] = Lookup(BoneName + TEXT("-"));
			}
			for (int32 Joint = 0; Joint < 3; ++Joint)
			{
				const auto Index = Chain[Joint];
				if (!Index.IsValid())
					continue;
				const auto Parent = Bones.GetParentBoneIndex(Index);
				if (!Parent.IsValid())
					continue;
				const auto& Ref = RefComponent[Index.GetInt()];
				const FVector Direction = Joint < 2 && Chain[Joint + 1].IsValid() ?
					RefComponent[Chain[Joint + 1].GetInt()].GetLocation() - Ref.GetLocation() :
					Ref.GetLocation() - RefComponent[Parent.GetInt()].GetLocation();
				const FVector Axis = FVector::CrossProduct(Direction, PalmNormal).GetSafeNormal();
				Fingers[Side][Digit][Joint] = {Index, Ref.GetRotation().UnrotateVector(Axis)};
			}
		}
	}
}

void FAnimNode_BotanicusRobotFingers::PreUpdate(const UAnimInstance* Inst)
{
	const auto* Anim = Cast<UBotanicusRobotAnimInstance>(Inst);
	const auto* Owner = Cast<ABotanicusCharacter>(Inst->TryGetPawnOwner());
	if (!Anim || !Owner)
		return;

	const float Dt = Owner->GetWorld()->GetDeltaSeconds();
	const float Step = 1.f - FMath::Exp(-Anim->FingerInterpolationSpeed * Dt);
	const auto* Grip = Anim->FingerGrips.Find(Anim->ActiveFingerGrip);
	if (Grip)
	{
		const float Target[5] = {Grip->Thumb, Grip->Index, Grip->Middle, Grip->Ring, Grip->Little};
		for (int32 Digit = 0; Digit < 5; ++Digit)
			Curl[Digit] = FMath::Lerp(Curl[Digit], Target[Digit], Step);
	}
	const bool bEnabled = Grip && Anim->bFingerPosesEnabled && !Owner->IsRobotEmotePlaying();
	const bool bOpen = Anim->ActiveFingerGrip == EBotanicusFingerGrip::Open;
	const float Weights[] = {Anim->LeftHandIKAlpha, Anim->RightHandIKAlpha};
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const float Target = bEnabled ? Anim->FingerGripAlpha * (bOpen ? .14f : Weights[Side]) : 0.f;
		Blend[Side] = FMath::Lerp(Blend[Side], Target, Step);
	}
}

void FAnimNode_BotanicusRobotFingers::Update_AnyThread(const FAnimationUpdateContext& Context)
{
	Source.Update(Context);
}

void FAnimNode_BotanicusRobotFingers::Evaluate_AnyThread(FPoseContext& Output)
{
	Source.Evaluate(Output);
	static constexpr double SegmentWeight[] = {1., .82, .48};
	for (int32 Side = 0; Side < 2; ++Side)
	{
		if (Blend[Side] < .002f)
			continue;
		for (int32 Digit = 0; Digit < 5; ++Digit)
			for (int32 Segment = 0; Segment < 3; ++Segment)
			{
				const auto& Joint = Fingers[Side][Digit][Segment];
				if (!Joint.Index.IsValid() || Joint.FlexAxis.IsNearlyZero())
					continue;
				const FQuat Rest = Output.Pose.GetRefPose(Joint.Index).GetRotation();
				const FQuat Target = Rest * FQuat(Joint.FlexAxis,
					FMath::DegreesToRadians(FMath::Clamp<double>(Curl[Digit], 0., 85.) * SegmentWeight[Segment]));
				FTransform& Bone = Output.Pose[Joint.Index];
				Bone.SetRotation(FQuat::Slerp(Bone.GetRotation(), Target, Blend[Side]).GetNormalized());
			}
	}
}
