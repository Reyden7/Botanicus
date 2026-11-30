#include "Presentation/BotanicusRobotGrounding.h"
#include "Delivery/BotanicusDeliveryParcelActor.h"

#include "Audio/BotanicusSurfaceContactAudio.h"
#include "BotanicusCharacter.h"
#include "BotanicusRobotAnimInstance.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "TwoBoneIK.h"

void FAnimNode_BotanicusRobotGrounding::InitializeBoneReferences(const FBoneContainer& RequiredBones)
{
	Pelvis.Initialize(RequiredBones);
	Spine.Initialize(RequiredBones);
	UpperSpine.Initialize(RequiredBones);
	for (auto& Leg : Legs)
	{
		Leg.Hip.Initialize(RequiredBones);
		Leg.Knee.Initialize(RequiredBones);
		Leg.Foot.Initialize(RequiredBones);
		Leg.Toe.Initialize(RequiredBones);
	}
	bHasPose = false;
}

bool FAnimNode_BotanicusRobotGrounding::IsValidToEvaluate(const USkeleton*, const FBoneContainer& Bones)
{
	return Pelvis.IsValidToEvaluate(Bones) && Spine.IsValidToEvaluate(Bones) && UpperSpine.IsValidToEvaluate(Bones) &&
		Legs[0].Hip.IsValidToEvaluate(Bones) && Legs[0].Knee.IsValidToEvaluate(Bones) && Legs[0].Foot.IsValidToEvaluate(Bones) &&
		Legs[1].Hip.IsValidToEvaluate(Bones) && Legs[1].Knee.IsValidToEvaluate(Bones) && Legs[1].Foot.IsValidToEvaluate(Bones);
}

void FAnimNode_BotanicusRobotGrounding::PreUpdate(const UAnimInstance* AnimInstance)
{
	const auto* Anim = Cast<UBotanicusRobotAnimInstance>(AnimInstance);
	const auto* Pawn = Cast<ABotanicusCharacter>(AnimInstance->TryGetPawnOwner());
	USkeletalMeshComponent* Mesh = AnimInstance->GetSkelMeshComponent();
	if (!Anim || !Pawn || !Mesh || Pawn->GetNetMode() == NM_DedicatedServer)
		return;

	UWorld* World = Pawn->GetWorld();
	const double Now = World->GetTimeSeconds();
	const float Dt = LastUpdate > 0. ? FMath::Clamp(Now - LastUpdate, 0.001, 0.1) : World->GetDeltaSeconds();
	const UCharacterMovementComponent* Move = Pawn->GetCharacterMovement();
	const FVector Velocity = Move->Velocity;
	const bool bFresh = LastUpdate > 0. && Now - LastUpdate < .2;
	const bool bGrounded = Move->IsMovingOnGround();
	const bool bEmote = Pawn->IsRobotEmotePlaying();
	const bool bPrecise = Anim->HasActiveInteractionPose(*Pawn);
	const bool bHeld = Anim->bHasHeldItem || Pawn->GetCarriedParcelForAnimation();
	const FVector LocalAcceleration = bFresh ?
		Pawn->GetActorQuat().UnrotateVector((Velocity - PreviousVelocity) / Dt) : FVector::ZeroVector;
	LastUpdate = Now;
	PreviousVelocity = Velocity;

	const float MotionWeight = bEmote ? 0.f : (bGrounded ? 1.f : .2f) * (bPrecise ? .15f : bHeld ? .45f : 1.f);
	const FVector2D Normalized = FVector2D(LocalAcceleration.X, LocalAcceleration.Y) / FMath::Max(1.f, Anim->BodyLeanReferenceAcceleration);
	const FVector2D TargetLean(
		FMath::Clamp(Normalized.X, -1., 1.) * (Normalized.X >= 0. ? Anim->BodyLeanForwardMax : Anim->BodyLeanBackwardMax),
		FMath::Clamp(Normalized.Y, -1., 1.) * Anim->BodyLeanLateralMax);
	const float LeanBlend = 1.f - FMath::Exp(-Anim->BodyLeanInterpolationSpeed * Dt);
	const FVector2D Motion = TargetLean * MotionWeight;
	const FVector2D Desired = Anim->bBodyLeanEnabled ? Motion : FVector2D::ZeroVector;
	const FVector2D Counter = Anim->bSecondaryMotionEnabled ?
		(BodyLean - Motion).GetClampedToMaxSize(Anim->SecondaryMotionMaxAngle) * MotionWeight : FVector2D::ZeroVector;
	Settling = FMath::Lerp(Settling, Counter, 1.f - FMath::Exp(-Anim->SecondaryMotionInterpolationSpeed * Dt));
	BodyLean = FMath::Lerp(BodyLean, Desired, LeanBlend);

	const APlayerController* Viewer = World->GetFirstPlayerController();
	const APawn* Listener = Viewer ? Viewer->GetPawn() : nullptr;
	const double Distance = Listener ? FVector::Dist(Pawn->GetActorLocation(), Listener->GetActorLocation()) : 0.;
	const bool bVisible = Mesh->WasRecentlyRendered(.25f) && Distance < 1800.;
	if (!FootContactAudio.IsValid())
		FootContactAudio = Pawn->FindComponentByClass<UBotanicusSurfaceContactAudio>();
	UBotanicusSurfaceContactAudio* Audio = FootContactAudio.Get();
	const bool bAudio = Audio && Audio->IsRobotPoseDriven() && Anim->AreRobotFootstepsEnabled() &&
		(Pawn->IsLocallyControlled() || Distance < 1500.);
	const bool bMoving = Velocity.SizeSquared2D() >= FMath::Square(15.f);
	const bool bUseIK = Anim->bFootIKEnabled && bVisible;
	const float TargetWeight = bUseIK && bGrounded && !bEmote && bHasPose ? Anim->FootIKAlpha : 0.f;
	const float Blend = 1.f - FMath::Exp(-Anim->FootIKInterpolationSpeed * Dt);
	GroundWeight = FMath::Lerp(GroundWeight, TargetWeight, Blend);

	if (!bHasPose || bEmote || !bGrounded || (!bUseIK && !bAudio))
	{
		bWasFalling = bAudio && !bEmote && Move->IsFalling();
		for (auto& Leg : Legs)
			Leg.bSwing = false;
		PelvisOffset = FMath::Lerp(PelvisOffset, 0.f, Blend);
		NextTrace = 0.;
		return;
	}

	const bool bLanding = bWasFalling;
	bWasFalling = false;
	const FTransform MeshTransform = Mesh->GetComponentTransform();
	LocalUp = MeshTransform.InverseTransformVectorNoScale(FVector::UpVector);
	const float Floor = Pawn->GetActorLocation().Z - Pawn->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const float ZScale = FMath::Max(.01, MeshTransform.GetScale3D().GetAbsMax());
	const bool bTrace = Now >= NextTrace || bLanding;
	if (bTrace)
		NextTrace = Now + (Distance < 850. ? 1. / 35. : 1. / 18.);
	const float Range = Anim->FootIKTraceDistance;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(BotanicusRobotFoot), false, Pawn);
	Query.bReturnPhysicalMaterial = bAudio;
	Query.AddIgnoredActor(Pawn->GetCarriedParcelForAnimation());

	float Offsets[2] = {0.f, 0.f};
	for (int32 Index = 0; Index < 2; ++Index)
	{
		FLeg& Leg = Legs[Index];
		const FVector Foot = MeshTransform.TransformPosition(Leg.AnimatedFoot);
		const FVector Toe = MeshTransform.TransformPosition(Leg.AnimatedToe);
		const float Lift = FMath::Max(Toe.Z - Floor - 2.f * ZScale, Foot.Z - Floor - 9.f * ZScale);
		const float Plant = bMoving ? 1.f - FMath::SmoothStep(3.f, 13.f, Lift) : 1.f;
		Leg.Plant = FMath::Lerp(Leg.Plant, Plant, Blend);
		if (bTrace && (bUseIK || bLanding || bMoving))
		{
			const FVector At(Toe.X, Toe.Y, Floor);
			Leg.Ground = FHitResult();
			World->LineTraceSingleByChannel(Leg.Ground, At + FVector(0, 0, Range), At - FVector(0, 0, Range),
				ECC_Visibility, Query);
			if (Leg.Ground.bBlockingHit && Leg.Ground.ImpactNormal.Z < Move->GetWalkableFloorZ())
				Leg.Ground = FHitResult();
		}
		const bool bGroundHit = Leg.Ground.bBlockingHit;
		const float Offset = bGroundHit ? FMath::Clamp(Leg.Ground.ImpactPoint.Z - Floor,
			-Anim->FootIKMaxHeightOffset, Anim->FootIKMaxHeightOffset) / ZScale : 0.f;
		Leg.HeightOffset = FMath::Lerp(Leg.HeightOffset, Offset, Blend);
		Offsets[Index] = Leg.HeightOffset * Leg.Plant;

		const FVector Normal = bGroundHit ?
			MeshTransform.InverseTransformVectorNoScale(Leg.Ground.ImpactNormal).GetSafeNormal() : LocalUp;
		FQuat Alignment = FQuat::FindBetweenNormals(LocalUp, Normal);
		const double Angle = Alignment.GetAngle();
		if (Angle > UE_SMALL_NUMBER)
			Alignment = FQuat::Slerp(FQuat::Identity, Alignment,
				FMath::Min(1., FMath::DegreesToRadians(static_cast<double>(Anim->FootIKMaxRotation)) / Angle));
		Leg.SurfaceRotation = FQuat::Slerp(Leg.SurfaceRotation, Alignment, Blend);

		if (!bAudio || !bMoving || bLanding)
			Leg.bSwing = false;
		else if (Lift > 4.5f)
			Leg.bSwing = true;
		else if (Leg.bSwing && Lift < 2.8f)
		{
			Leg.bSwing = false;
			if (bGroundHit && Now >= QuietUntil)
			{
				const float Gain = (Pawn->IsCrouched() ? .72f : 1.f) *
					FMath::GetMappedRangeValueClamped(FVector2D(30., 850.), FVector2D(.83, 1.12), Velocity.Size2D());
				Audio->RobotContact(Index == 1, Leg.Ground, Gain, false);
				QuietUntil = Now + .075;
			}
		}
	}
	if (bLanding && bAudio)
	{
		const int32 Index = Legs[0].Ground.bBlockingHit ? 0 : 1;
		if (Legs[Index].Ground.bBlockingHit)
			Audio->RobotContact(Index == 1, Legs[Index].Ground, 1.13f, true);
		QuietUntil = Now + .14;
	}

	const float PelvisTarget = FMath::Clamp(FMath::Min(Offsets[0], Offsets[1]),
		-Anim->PelvisMaxOffset / ZScale, Anim->PelvisMaxOffset / ZScale) *
		Anim->PelvisAdjustmentAlpha * GroundWeight * (bHeld || bPrecise ? .25f : 1.f);
	PelvisOffset = FMath::Lerp(PelvisOffset, PelvisTarget, Blend);
}

void FAnimNode_BotanicusRobotGrounding::EvaluateSkeletalControl_AnyThread(
	FComponentSpacePoseContext& Output, TArray<FBoneTransform>& OutTransforms)
{
	const FBoneContainer& Bones = Output.Pose.GetPose().GetBoneContainer();
	const FVector PelvisShift = LocalUp * PelvisOffset;
	const auto Emit = [&](const FBoneReference& Bone, const FTransform& Transform)
	{
		OutTransforms.Emplace(Bone.GetCompactPoseIndex(Bones), Transform);
	};

	for (FLeg& Leg : Legs)
	{
		FTransform End = Output.Pose.GetComponentSpaceTransform(Leg.Foot.GetCompactPoseIndex(Bones));
		Leg.AnimatedFoot = End.GetTranslation();
		Leg.AnimatedToe = Leg.Toe.IsValidToEvaluate(Bones) ?
			Output.Pose.GetComponentSpaceTransform(Leg.Toe.GetCompactPoseIndex(Bones)).GetTranslation() : Leg.AnimatedFoot - LocalUp * 5.;
		const float Weight = GroundWeight * Leg.Plant;
		if (Weight < .002f || (FMath::Abs(Leg.HeightOffset * Weight - PelvisOffset) < .03f && Leg.SurfaceRotation.IsIdentity()))
			continue;

		FTransform Root = Output.Pose.GetComponentSpaceTransform(Leg.Hip.GetCompactPoseIndex(Bones));
		FTransform Joint = Output.Pose.GetComponentSpaceTransform(Leg.Knee.GetCompactPoseIndex(Bones));
		Root.AddToTranslation(PelvisShift);
		Joint.AddToTranslation(PelvisShift);
		End.AddToTranslation(PelvisShift);
		const FVector Line = (End.GetTranslation() - Root.GetTranslation()).GetSafeNormal();
		const FVector Along = Joint.GetTranslation() - Root.GetTranslation();
		const FVector Bend = (Along - FVector::DotProduct(Along, Line) * Line).GetSafeNormal(UE_SMALL_NUMBER, FVector::RightVector);
		const FVector Target = Leg.AnimatedFoot + LocalUp * (Leg.HeightOffset * Weight);
		AnimationCore::SolveTwoBoneIK(Root, Joint, End, Joint.GetTranslation() + Bend * 80., Target, false, 1., 1.);
		End.SetRotation((FQuat::Slerp(FQuat::Identity, Leg.SurfaceRotation, Weight) * End.GetRotation()).GetNormalized());
		Emit(Leg.Hip, Root);
		Emit(Leg.Knee, Joint);
		Emit(Leg.Foot, End);
	}
	bHasPose = true;

	if (!PelvisShift.IsNearlyZero(.01))
	{
		FTransform Pose = Output.Pose.GetComponentSpaceTransform(Pelvis.GetCompactPoseIndex(Bones));
		Pose.AddToTranslation(PelvisShift);
		Emit(Pelvis, Pose);
	}

	const auto TorsoRotation = [](FVector2D Lean)
	{
		// The reRigRobot faces component +Y. Bending forward rotates its up vector toward +Y.
		return FQuat(FVector::RightVector, FMath::DegreesToRadians(-Lean.Y)) *
			FQuat(FVector::ForwardVector, FMath::DegreesToRadians(-Lean.X));
	};
	if (!BodyLean.IsNearlyZero(.01) || !Settling.IsNearlyZero(.01))
	{
		const FTransform OldSpine = Output.Pose.GetComponentSpaceTransform(Spine.GetCompactPoseIndex(Bones));
		FTransform NewSpine = OldSpine;
		NewSpine.AddToTranslation(PelvisShift);
		NewSpine.SetRotation((TorsoRotation(BodyLean) * NewSpine.GetRotation()).GetNormalized());
		Emit(Spine, NewSpine);
		if (!Settling.IsNearlyZero(.01))
		{
			FTransform Upper = Output.Pose.GetComponentSpaceTransform(UpperSpine.GetCompactPoseIndex(Bones));
			Upper = Upper.GetRelativeTransform(OldSpine) * NewSpine;
			Upper.SetRotation((TorsoRotation(Settling) * Upper.GetRotation()).GetNormalized());
			Emit(UpperSpine, Upper);
		}
	}
	OutTransforms.Sort(FCompareBoneTransformIndex());
}
