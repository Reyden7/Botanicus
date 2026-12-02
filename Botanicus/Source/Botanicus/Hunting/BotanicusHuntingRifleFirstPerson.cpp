#include "Hunting/BotanicusHuntingRifle.h"

#include "BotanicusCharacter.h"
#include "BotanicusRobotAnimInstance.h"
#include "Camera/CameraTypes.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "TwoBoneIK.h"

FBoxSphereBounds UBotanicusHuntingArmsComponent::CalcBounds(const FTransform& LocalToWorld) const
{
	FBox PosedArms(ForceInit);
	const auto& Bones = GetComponentSpaceTransforms();
	for (const int32 Bone : BoundsBones)
	{
		if (Bones.IsValidIndex(Bone))
			PosedArms += Bones[Bone].GetLocation();
	}

	// Expand for the gauntlet profiles and fingertips beyond the wrists.
	return PosedArms.IsValid ? FBoxSphereBounds(PosedArms.ExpandBy(13.)).TransformBy(LocalToWorld)
		: Super::CalcBounds(LocalToWorld);
}

void ABotanicusHuntingRifle::InitializeFirstPersonComponents()
{
	FPSWeaponPivot = CreateDefaultSubobject<USceneComponent>(TEXT("FPSWeaponPivot"));
	FPSWeaponPivot->SetupAttachment(SceneRoot);
	FPSWeaponPivot->bEditableWhenInherited = false;

	FPSRightHandGrip = CreateDefaultSubobject<USceneComponent>(TEXT("FPSRightHandGrip"));
	FPSRightHandGrip->SetupAttachment(FPSWeaponPivot);
	FPSRightHandGrip->SetRelativeLocationAndRotation(FVector(-8., 7., -16.),
		FRotationMatrix::MakeFromXZ(FVector(1., -.1, -.16), -FVector::RightVector).Rotator());

	FPSLeftHandGrip = CreateDefaultSubobject<USceneComponent>(TEXT("FPSLeftHandGrip"));
	FPSLeftHandGrip->SetupAttachment(FPSWeaponPivot);
	FPSLeftHandGrip->SetRelativeLocationAndRotation(FVector(22., -2., -13.6),
		FRotationMatrix::MakeFromXZ(FVector(1., .30, .13), FVector::UpVector).Rotator());

	FPSRobotArms = CreateDefaultSubobject<UBotanicusHuntingArmsComponent>(TEXT("FPSRobotArms"));
	FPSRobotArms->SetupAttachment(SceneRoot);
	FPSRobotArms->SetVisibility(false);
	FPSRobotArms->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FPSRobotArms->SetGenerateOverlapEvents(false);
	FPSRobotArms->SetCanEverAffectNavigation(false);
	FPSRobotArms->SetOnlyOwnerSee(true);
	FPSRobotArms->SetCastShadow(false);
	FPSRobotArms->SetFirstPersonPrimitiveType(EFirstPersonPrimitiveType::FirstPerson);

	FirstPersonArmsMesh = TSoftObjectPtr<USkeletalMesh>(FSoftObjectPath(
		TEXT("/Game/Botanicus/Carnivores/Hunting/SK_Robot_HuntingArms.SK_Robot_HuntingArms")));
}

void ABotanicusHuntingRifle::InitializeFirstPersonView()
{
	// This actor is a rendering-only instance. Its root is moved with the view
	// while the weapon, grip markers and arms all share the camera frame.
	SetReplicates(false);
	SetActorScale3D(FVector::OneVector);
	SetActorEnableCollision(false);
	SetActorTickEnabled(false);
	SetActorHiddenInGame(true);
	TInlineComponentArray<UPrimitiveComponent*> Parts(this);
	for (auto* Part : Parts)
	{
		Part->SetOnlyOwnerSee(true);
		Part->SetCastShadow(false);
		Part->SetFirstPersonPrimitiveType(EFirstPersonPrimitiveType::FirstPerson);
	}
	InitializeArms();
}

void ABotanicusHuntingRifle::InitializeArms()
{
	auto* Arms = FirstPersonArmsMesh.LoadSynchronous();
	if (!Arms)
		return;

	const FReferenceSkeleton& Skeleton = Arms->GetRefSkeleton();
	const auto& LocalPose = Skeleton.GetRefBonePose();
	ArmReferencePose.SetNum(LocalPose.Num());
	for (int32 Bone = 0; Bone < LocalPose.Num(); ++Bone)
	{
		const int32 Parent = Skeleton.GetParentIndex(Bone);
		ArmReferencePose[Bone] = Parent == INDEX_NONE ? LocalPose[Bone] : LocalPose[Bone] * ArmReferencePose[Parent];
	}

	const auto SetupArm = [&](bool bLeft, FFPSArm& Arm)
	{
		const FString Prefix = bLeft ? TEXT("l-") : TEXT("r-");
		const auto FindBone = [&](const FString& Suffix) { return Skeleton.FindBoneIndex(FName(Prefix + Suffix)); };
		Arm.Upper = FindBone(TEXT("arm"));
		Arm.Forearm = FindBone(TEXT("forearm"));
		Arm.Hand = FindBone(TEXT("hand"));
		const int32 IndexBase = FindBone(TEXT("index1"));
		const int32 PinkyBase = FindBone(TEXT("pinky1"));
		if (Arm.Upper == INDEX_NONE || Arm.Forearm == INDEX_NONE || Arm.Hand == INDEX_NONE ||
			IndexBase == INDEX_NONE || PinkyBase == INDEX_NONE)
			return false;

		const FTransform& Hand = ArmReferencePose[Arm.Hand];
		const FVector IndexPoint = ArmReferencePose[IndexBase].GetLocation();
		const FVector PinkyPoint = ArmReferencePose[PinkyBase].GetLocation();
		const FVector Palm = (IndexPoint + PinkyPoint) * .5 - Hand.GetLocation();
		const FVector Normal = FVector::CrossProduct(Palm, IndexPoint - PinkyPoint).GetSafeNormal() * (bLeft ? -1. : 1.);
		const FQuat PalmBasis = FRotationMatrix::MakeFromXZ(Palm, Normal).ToQuat();
		Arm.PalmToBone = PalmBasis.Inverse() * Hand.GetRotation();
		Arm.WristToPalm = Hand.GetRotation().UnrotateVector(Palm * .54 + Normal * 1.15);

		static const TCHAR* Digits[] = { TEXT("thumb"), TEXT("index"), TEXT("middle"), TEXT("ring"), TEXT("pinky") };
		static constexpr double SegmentWeight[] = { 1., .82, .48 };
		for (int32 Digit = 0; Digit < UE_ARRAY_COUNT(Digits); ++Digit)
		{
			int32 Chain[3];
			for (int32 Segment = 0; Segment < 3; ++Segment)
			{
				const FString Name = FString::Printf(TEXT("%s%d"), Digits[Digit], Segment + 1);
				Chain[Segment] = FindBone(Name);
				if (Chain[Segment] == INDEX_NONE && !bLeft && Digit == 0 && Segment == 0)
					Chain[Segment] = FindBone(Name + TEXT("-"));
			}
			for (int32 Segment = 0; Segment < 3; ++Segment)
			{
				const int32 Bone = Chain[Segment];
				if (Bone == INDEX_NONE)
					continue;
				const int32 Parent = Skeleton.GetParentIndex(Bone);
				const FTransform& Joint = ArmReferencePose[Bone];
				const FVector Axis = Segment < 2 && Chain[Segment + 1] != INDEX_NONE
					? ArmReferencePose[Chain[Segment + 1]].GetLocation() - Joint.GetLocation()
					: Joint.GetLocation() - ArmReferencePose[Parent].GetLocation();
				const FVector Flex = FVector::CrossProduct(Axis, Normal).GetSafeNormal();
				Arm.Fingers.Add({Bone, Joint.GetRotation().UnrotateVector(Flex), Digit, SegmentWeight[Segment]});
			}
		}
		return true;
	};

	if (!SetupArm(false, RightArm) || !SetupArm(true, LeftArm))
		return;

	FPSRobotArms->BoundsBones = {RightArm.Upper, RightArm.Forearm, RightArm.Hand, LeftArm.Upper, LeftArm.Forearm, LeftArm.Hand};
	FPSRobotArms->SetSkinnedAssetAndUpdate(Arms);
	FPSRobotArms->SetVisibility(true);
}

void ABotanicusHuntingRifle::PoseArms(const ABotanicusCharacter& Hunter, FVector EquipOffset)
{
	if (!FPSRobotArms->IsVisible() || FPSRobotArms->BoneSpaceTransforms.Num() != ArmReferencePose.Num())
		return;
	const FReferenceSkeleton& Skeleton = FPSRobotArms->GetSkinnedAsset()->GetRefSkeleton();
	const auto& LocalPose = Skeleton.GetRefBonePose();
	const auto* Anim = Cast<UBotanicusRobotAnimInstance>(Hunter.GetRobotMesh()->GetAnimInstance());
	if (!Anim)
		Anim = GetDefault<UBotanicusRobotAnimInstance>();

	const auto Solve = [&](const FFPSArm& Arm, const USceneComponent& Grip, FVector Shoulder, FVector ElbowHint,
		float IKAlpha, EBotanicusFingerGrip FingerGrip, double Side)
	{
		const auto& RefUpper = ArmReferencePose[Arm.Upper];
		const auto& RefElbow = ArmReferencePose[Arm.Forearm];
		const auto& RefHand = ArmReferencePose[Arm.Hand];
		const FVector UpperAxis = RefElbow.GetLocation() - RefUpper.GetLocation();
		const FVector LowerAxis = RefHand.GetLocation() - RefElbow.GetLocation();
		const FVector RestUpper = FVector(.52, Side * .18, -.82).GetSafeNormal() * UpperAxis.Size();
		const FVector RestLower = FVector(.98, -Side * .12, .13).GetSafeNormal() * LowerAxis.Size();
		Shoulder += EquipOffset;
		ElbowHint += EquipOffset;

		const FTransform Contact = Grip.GetRelativeTransform() * FPSWeaponPivot->GetRelativeTransform();
		const FQuat Wrist = (Contact.GetRotation() * Arm.PalmToBone).GetNormalized();
		const FVector WristTarget = Contact.GetLocation() - Wrist.RotateVector(Arm.WristToPalm);
		const double Weight = FMath::Clamp(IKAlpha, 0.f, 1.f);
		FVector SolvedElbow, SolvedWrist;
		AnimationCore::SolveTwoBoneIK(Shoulder, Shoulder + RestUpper, Shoulder + RestUpper + RestLower,
			ElbowHint, FMath::Lerp(Shoulder + RestUpper + RestLower, WristTarget, Weight),
			SolvedElbow, SolvedWrist, false, 1., 1.);

		const FQuat UpperDelta = FQuat::FindBetweenVectors(UpperAxis, SolvedElbow - Shoulder);
		const FQuat LowerDelta = FQuat::FindBetweenVectors(LowerAxis, SolvedWrist - SolvedElbow);
		const FTransform Upper((UpperDelta * RefUpper.GetRotation()).GetNormalized(), Shoulder, RefUpper.GetScale3D());
		const FTransform Forearm((LowerDelta * RefElbow.GetRotation()).GetNormalized(), SolvedElbow, RefElbow.GetScale3D());
		const FQuat RestWrist = (LowerDelta * RefHand.GetRotation()).GetNormalized();
		const FTransform Hand(FQuat::Slerp(RestWrist, Wrist, Weight).GetNormalized(), SolvedWrist, RefHand.GetScale3D());

		auto& Bones = FPSRobotArms->BoneSpaceTransforms;
		Bones[Arm.Upper] = Upper.GetRelativeTransform(ArmReferencePose[Skeleton.GetParentIndex(Arm.Upper)]);
		Bones[Arm.Forearm] = Forearm.GetRelativeTransform(Upper);
		Bones[Arm.Hand] = Hand.GetRelativeTransform(Forearm);

		if (const auto* Curl = Anim->FindFingerGrip(FingerGrip))
		{
			const float Angles[] = {Curl->Thumb, Curl->Index, Curl->Middle, Curl->Ring, Curl->Little};
			for (const auto& Joint : Arm.Fingers)
			{
				Bones[Joint.Bone] = LocalPose[Joint.Bone];
				const double Angle = FMath::DegreesToRadians(Angles[Joint.Digit] * Joint.SegmentWeight * Weight);
				Bones[Joint.Bone].SetRotation((Bones[Joint.Bone].GetRotation() * FQuat(Joint.FlexAxis, Angle)).GetNormalized());
			}
		}
	};

	const auto& Profile = FirstPersonSettings;
	Solve(RightArm, *FPSRightHandGrip, Profile.FPSRightShoulder, Profile.FPSRightElbow, Profile.FPSRightIKAlpha, Profile.FPSRightFingerGrip, 1.);
	Solve(LeftArm, *FPSLeftHandGrip, Profile.FPSLeftShoulder, Profile.FPSLeftElbow, Profile.FPSLeftIKAlpha, Profile.FPSLeftFingerGrip, -1.);
	FPSRobotArms->MarkRefreshTransformDirty();
	FPSRobotArms->RefreshBoneTransforms();
}

void ABotanicusHuntingRifle::PlayFirstPersonShot()
{
	if (bFPSEquipping)
		ShotImpulse = 1.f;
}

bool ABotanicusHuntingRifle::UpdateFirstPersonView(const FMinimalViewInfo& View, float DeltaSeconds, const ABotanicusCharacter& Hunter)
{
	const auto& Profile = FirstPersonSettings;
	const float Duration = bFPSEquipping ? Profile.WeaponEquipDuration : Profile.WeaponUnequipDuration;
	EquipProgress = Duration > UE_SMALL_NUMBER
		? FMath::FInterpConstantTo(EquipProgress, bFPSEquipping ? 1.f : 0.f, DeltaSeconds, 1.f / Duration)
		: (bFPSEquipping ? 1.f : 0.f);
	if (!bFPSEquipping && EquipProgress <= 0.f)
		return false;

	FVector2D DesiredSway = FVector2D::ZeroVector;
	if (Profile.bEnableWeaponSway && PreviousViewRotation.IsSet() && DeltaSeconds > UE_SMALL_NUMBER)
	{
		DesiredSway = FVector2D(
			FMath::FindDeltaAngleDegrees(View.Rotation.Yaw, PreviousViewRotation->Yaw),
			FMath::FindDeltaAngleDegrees(PreviousViewRotation->Pitch, View.Rotation.Pitch))
			/ FMath::Max(1., 440. * DeltaSeconds);
		DesiredSway = DesiredSway.GetClampedToMaxSize(1.);
	}
	PreviousViewRotation = View.Rotation;
	FPSSway = FMath::Lerp(FPSSway, DesiredSway, 1. - FMath::Exp(-Profile.WeaponSwayInterpolationSpeed * DeltaSeconds));

	const double Speed = Hunter.GetVelocity().Size2D();
	const float BobTarget = Profile.bEnableWeaponBob && Hunter.GetCharacterMovement()->IsMovingOnGround()
		? FMath::Clamp(Speed / 900., 0., 1.) : 0.;
	BobWeight = FMath::FInterpTo(BobWeight, BobTarget, DeltaSeconds, 13.f);
	BobPhase += 2. * UE_PI * Profile.WeaponBobFrequency * DeltaSeconds * FMath::Clamp(Speed / 600., .25, 1.5);
	const double Bob = BobWeight * Profile.WeaponBobAmplitude;
	const double Kick = ShotImpulse * Profile.ShotVisualFeedbackIntensity;
	ShotImpulse *= FMath::Exp(-Profile.ShotVisualFeedbackRecoverySpeed * DeltaSeconds);

	const float Lowered = 1.f - FMath::SmoothStep(0.f, 1.f, EquipProgress);
	const FVector EquipOffset = FVector(-6., 1., -30.) * Lowered;
	const FVector LocalOffset = Profile.FPSWeaponRelativeLocation + EquipOffset +
		FVector(-2.2 * Kick, FPSSway.X * Profile.WeaponSwayMaxOffset + FMath::Sin(BobPhase) * Bob * .7,
			FPSSway.Y * Profile.WeaponSwayMaxOffset + FMath::Cos(2. * BobPhase) * Bob);
	const FRotator Rotation = Profile.FPSWeaponRelativeRotation +
		FRotator(-15. * Lowered - FPSSway.Y * Profile.WeaponSwayMaxRotation + Kick * 2.5,
			FPSSway.X * Profile.WeaponSwayMaxRotation, FMath::Sin(BobPhase) * Bob * .6);

	SetActorLocationAndRotation(View.Location, View.Rotation, false, nullptr, ETeleportType::TeleportPhysics);
	FPSWeaponPivot->SetRelativeTransform(FTransform(Rotation, LocalOffset, Profile.FPSWeaponRelativeScale));
	PoseArms(Hunter, EquipOffset);
	if (IsHidden())
		SetActorHiddenInGame(false);
	return true;
}

