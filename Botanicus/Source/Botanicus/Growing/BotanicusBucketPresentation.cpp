#include "Growing/BotanicusWateringCanActor.h"

#include "BotanicusCharacter.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Hunting/BotanicusHuntingRifle.h"
#include "TwoBoneIK.h"

namespace
{
const FName RightUpper(TEXT("r-arm"));
const FName RightForearm(TEXT("r-forearm"));
const FName RightHand(TEXT("r-hand"));
const FName LeftUpper(TEXT("l-arm"));
const FName LeftForearm(TEXT("l-forearm"));
const FName LeftHand(TEXT("l-hand"));
}

FVector ABotanicusWateringCanActor::GetBucketMeshGrip() const
{
    const FBox Bounds = Mesh->GetStaticMesh()->GetBoundingBox();
    return FVector(Bounds.GetCenter().X, 0.f, Bounds.Max.Z - 15.f);
}

FVector ABotanicusWateringCanActor::GetBucketSideGrip(bool bLeft, float Tilt) const
{
    const FBox B = Mesh->GetStaticMesh()->GetBoundingBox();
    const float Side = bLeft ? -1.f : 1.f;
    const FVector Rim(B.GetCenter().X - B.GetExtent().X * .43,
        B.GetCenter().Y + Side * B.GetExtent().Y * .91, B.Min.Z + B.GetSize().Z * .61);
    const FVector PourSupport(B.GetCenter().X - B.GetExtent().X * .35,
        B.GetCenter().Y - B.GetExtent().Y * .75, B.Min.Z + B.GetSize().Z * .23);
    return FMath::Lerp(Rim, bLeft ? PourSupport : GetBucketMeshGrip(), Tilt);
}

FTransform ABotanicusWateringCanActor::GetBucketMountAtGrip(const USceneComponent& Mount, const FVector& Grip,
    const FVector& MeshGrip, const FQuat& Rotation) const
{
    const FTransform MeshToMount = Mesh->GetComponentTransform().GetRelativeTransform(Mount.GetComponentTransform());
    const FVector LocalGrip = MeshToMount.TransformPosition(MeshGrip) * Mount.GetComponentScale();
    return FTransform(Rotation, Grip - Rotation.RotateVector(LocalGrip));
}

FBotanicusHeldItemPose ABotanicusWateringCanActor::PresentCarriedBucket(const ABotanicusCharacter& Character, USceneComponent& Mount)
{
    const USkeletalMeshComponent* Body = Character.GetRobotMesh();
    if (!Mesh || !Mesh->GetStaticMesh() || !Body || !Body->DoesSocketExist(RightUpper))
        return {};

    const float Tilt = Character.GetBucketPour().Tilt(Character.GetRobotActionTime());
    const FQuat Facing = Character.GetActorQuat();
    const FVector Shoulder = Body->GetSocketLocation(RightUpper);
    const FVector LeftShoulder = Body->GetSocketLocation(LeftUpper);
    const FVector Elbow = Body->GetSocketLocation(RightForearm);
    const double Reach = FVector::Distance(Shoulder, Elbow) + FVector::Distance(Elbow, Body->GetSocketLocation(RightHand));
    const FVector Carry = (Shoulder + LeftShoulder) * .5 + Facing.RotateVector(FVector(32, 13, -32));
    const FVector Lift = Shoulder + Facing.RotateVector(FVector(.88, .34, -.33).GetSafeNormal() * (Reach * .90));
    const FVector Grip = FMath::Lerp(Carry, Lift, Tilt);
    const FQuat BucketRotation = Facing * FRotator(-102.f * Tilt, 0, 0).Quaternion();
    const FTransform Posed = GetBucketMountAtGrip(Mount, Grip, GetBucketSideGrip(false, Tilt), BucketRotation);
    Mount.SetWorldLocationAndRotation(Posed.GetLocation(), BucketRotation);
    UpdateHeldBucketWater(Character);

    FBotanicusHeldItemPose Pose;
    Pose.FingerGrip = EBotanicusFingerGrip::Cylinder;
    Pose.Right = FTransform(Facing * FRotator(-37 + 14 * Tilt, 146, -68).Quaternion(), Grip);
    Pose.bKeepRightGrip = true;

    const FVector LeftGrip = Mesh->GetComponentTransform().TransformPosition(GetBucketSideGrip(true, Tilt));
    Pose.Left = FTransform(Facing * FRotator(-34 + 19 * Tilt, 29, 66).Quaternion(), LeftGrip);
    Pose.bKeepLeftGrip = Tilt < .55f;
    return Pose;
}

void ABotanicusWateringCanActor::CreateBucketViewArms()
{
    if (BucketViewArm)
        return;

    auto* Asset = LoadObject<USkeletalMesh>(nullptr,
        TEXT("/Game/Botanicus/Carnivores/Hunting/SK_Robot_HuntingArms.SK_Robot_HuntingArms"));
    if (!Asset)
        return;

    const FReferenceSkeleton& Skeleton = Asset->GetRefSkeleton();
    const auto& LocalPose = Skeleton.GetRefBonePose();
    BucketViewReference.SetNum(LocalPose.Num());
    for (int32 Bone = 0; Bone < LocalPose.Num(); ++Bone)
    {
        const int32 Parent = Skeleton.GetParentIndex(Bone);
        BucketViewReference[Bone] = Parent == INDEX_NONE ? LocalPose[Bone] : LocalPose[Bone] * BucketViewReference[Parent];
    }

    for (const bool bLeft : {false, true})
    {
        auto& Arm = bLeft ? BucketViewLeft : BucketViewRight;
        Arm.Upper = Skeleton.FindBoneIndex(bLeft ? LeftUpper : RightUpper);
        Arm.Forearm = Skeleton.FindBoneIndex(bLeft ? LeftForearm : RightForearm);
        Arm.Hand = Skeleton.FindBoneIndex(bLeft ? LeftHand : RightHand);
        const int32 IndexBase = Skeleton.FindBoneIndex(bLeft ? TEXT("l-index1") : TEXT("r-index1"));
        const int32 PinkyBase = Skeleton.FindBoneIndex(bLeft ? TEXT("l-pinky1") : TEXT("r-pinky1"));
        if (Arm.Upper < 0 || Arm.Forearm < 0 || Arm.Hand < 0 || IndexBase < 0 || PinkyBase < 0)
            return;

        const FTransform& Hand = BucketViewReference[Arm.Hand];
        const FVector Index = BucketViewReference[IndexBase].GetLocation();
        const FVector Pinky = BucketViewReference[PinkyBase].GetLocation();
        const FVector Palm = (Index + Pinky) * .5 - Hand.GetLocation();
        Arm.PalmNormal = FVector::CrossProduct(Palm, Index - Pinky).GetSafeNormal();
        Arm.PalmBasis = FRotationMatrix::MakeFromXZ(Palm, Arm.PalmNormal).ToQuat();
        Arm.PalmOffset = Hand.GetRotation().UnrotateVector(Palm * .54 + Arm.PalmNormal * 1.15);
    }

    BucketViewArm = NewObject<UBotanicusHuntingArmsComponent>(this, TEXT("BucketFirstPersonArm"));
    BucketViewArm->SetupAttachment(GetRootComponent());
    BucketViewArm->SetAbsolute(true, true, true);
    BucketViewArm->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    BucketViewArm->SetCanEverAffectNavigation(false);
    BucketViewArm->SetCastShadow(false);
    BucketViewArm->SetSkinnedAssetAndUpdate(Asset);
    BucketViewArm->BoundsBones = {BucketViewRight.Upper, BucketViewRight.Forearm, BucketViewRight.Hand,
        BucketViewLeft.Upper, BucketViewLeft.Forearm, BucketViewLeft.Hand};
    AddInstanceComponent(BucketViewArm);
    BucketViewArm->RegisterComponent();

    auto& Bones = BucketViewArm->BoneSpaceTransforms;
    for (const bool bLeft : {false, true})
    {
        const auto& Arm = bLeft ? BucketViewLeft : BucketViewRight;
        for (const TCHAR* Finger : {TEXT("index"), TEXT("middle"), TEXT("ring"), TEXT("pinky")})
        {
            for (int32 Joint = 1; Joint <= 3; ++Joint)
            {
                const int32 Bone = Skeleton.FindBoneIndex(*FString::Printf(TEXT("%s-%s%d"), bLeft ? TEXT("l") : TEXT("r"), Finger, Joint));
                if (Bone == INDEX_NONE)
                    continue;
                const FTransform& Ref = BucketViewReference[Bone];
                const FVector Along = Ref.GetLocation() - BucketViewReference[Skeleton.GetParentIndex(Bone)].GetLocation();
                const FVector Flex = Ref.GetRotation().UnrotateVector(FVector::CrossProduct(Along, Arm.PalmNormal).GetSafeNormal());
                const float Curl = (58.f - Joint * 9.f) * (bLeft ? -1.f : 1.f);
                Bones[Bone].SetRotation(LocalPose[Bone].GetRotation() * FQuat(Flex, FMath::DegreesToRadians(Curl)));
            }
        }
    }
}

FVector ABotanicusWateringCanActor::PoseBucketViewHand(const FBucketViewHand& Arm, bool bLeft, const FVector& PalmTarget, float Tilt)
{
    const auto& Skeleton = BucketViewArm->GetSkinnedAsset()->GetRefSkeleton();
    const auto& Upper = BucketViewReference[Arm.Upper];
    const auto& Forearm = BucketViewReference[Arm.Forearm];
    const auto& Hand = BucketViewReference[Arm.Hand];
    const float Side = bLeft ? -1.f : 1.f;
    const FVector Shoulder(13, Side * 27, -23);
    const FVector UpperAxis = Forearm.GetLocation() - Upper.GetLocation();
    const FVector LowerAxis = Hand.GetLocation() - Forearm.GetLocation();
    const FVector RestElbow = Shoulder + FVector(.65, Side * .05, -.76).GetSafeNormal() * UpperAxis.Size();
    const FVector RestWrist = RestElbow + FVector::ForwardVector * LowerAxis.Size();
    const FVector PalmForward = FMath::Lerp(FVector(.88, -Side * .20, -.43), FVector(.86, 0, -.5), Tilt);
    const FQuat Contact = FRotationMatrix::MakeFromXZ(PalmForward, -FVector::RightVector).ToQuat();
    const FQuat Wrist = (Contact * Arm.PalmBasis.Inverse() * Hand.GetRotation()).GetNormalized();
    FVector Elbow, HandPoint;
    AnimationCore::SolveTwoBoneIK(Shoulder, RestElbow, RestWrist, FVector(24, Side * 35, -53),
        PalmTarget - Wrist.RotateVector(Arm.PalmOffset), Elbow, HandPoint, false, 1., 1.);
    const FTransform PosedUpper(FQuat::FindBetweenVectors(UpperAxis, Elbow - Shoulder) * Upper.GetRotation(),
        Shoulder, Upper.GetScale3D());
    const FTransform PosedForearm(FQuat::FindBetweenVectors(LowerAxis, HandPoint - Elbow) * Forearm.GetRotation(),
        Elbow, Forearm.GetScale3D());
    auto& Bones = BucketViewArm->BoneSpaceTransforms;
    Bones[Arm.Upper] = PosedUpper.GetRelativeTransform(BucketViewReference[Skeleton.GetParentIndex(Arm.Upper)]);
    Bones[Arm.Forearm] = PosedForearm.GetRelativeTransform(PosedUpper);
    Bones[Arm.Hand] = FTransform(Wrist, HandPoint, Hand.GetScale3D()).GetRelativeTransform(PosedForearm);
    return HandPoint + Wrist.RotateVector(Arm.PalmOffset);
}

void ABotanicusWateringCanActor::PresentBucketInView(const ABotanicusCharacter& Character, const FVector& Camera, const FRotator& View)
{
    if (!Mesh || !Mesh->GetStaticMesh())
        return;

    const FBotanicusBucketPour& Pour = Character.GetBucketPour();
    const double Now = Character.GetRobotActionTime();
    const float Age = Pour.Age(Now);
    const float Tilt = Pour.Tilt(Now);
    const float ClearView = FMath::SmoothStep(.08f, FBotanicusBucketPour::ReleaseAt, Age)
        * (1.f - FMath::SmoothStep(FBotanicusBucketPour::FirstImpact + .10f, .94f, Age));
    const FQuat ViewFrame = View.Quaternion();
    const FQuat Facing = FRotator(0, View.Yaw, 0).Quaternion();
    const FQuat Rotation = Facing * FRotator(-108.f * Tilt, 0, 0).Quaternion();
    const FVector PalmTarget = FMath::Lerp(FVector(48, 14, -32), FVector(64, 18, -15), Tilt)
        + FVector(-9, 29, 13) * ClearView;
    FVector Grip = Camera + ViewFrame.RotateVector(PalmTarget);

    if (!Character.IsEmoteCameraInUse())
        CreateBucketViewArms();
    if (BucketViewArm)
        Grip = Camera + ViewFrame.RotateVector(PoseBucketViewHand(BucketViewRight, false, PalmTarget, Tilt));

    const FTransform Posed = GetBucketMountAtGrip(*GetRootComponent(), Grip, GetBucketSideGrip(false, Tilt), Rotation);
    SetActorLocationAndRotation(Posed.GetLocation(), Rotation);
    UpdateHeldBucketWater(Character);
    if (BucketViewArm)
    {
        const FVector LeftGrip = Mesh->GetComponentTransform().TransformPosition(GetBucketSideGrip(true, Tilt));
        const FVector LeftPalm = FMath::Lerp(ViewFrame.UnrotateVector(LeftGrip - Camera), FVector(26, -36, -46), ClearView);
        PoseBucketViewHand(BucketViewLeft, true, LeftPalm, Tilt);
        BucketViewArm->SetVisibility(!Character.IsEmoteCameraInUse());
        BucketViewArm->SetWorldLocationAndRotation(Camera, View);
        BucketViewArm->MarkRefreshTransformDirty();
        BucketViewArm->RefreshBoneTransforms();
    }
}
