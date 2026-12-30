#include "Presentation/BotanicusHeldItemComponent.h"
#include "Growing/BotanicusWateringCanActor.h"
#include "Delivery/BotanicusBotanistBookActor.h"

#include "BotanicusCharacter.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"

namespace
{
	// Grip orientation in the character's transport frame, measured on the robot's carry pose.
	const FRotator LeftWrist(60.05, 46.32, -79.23);
	const FRotator RightWrist(-56.43, 148.97, -58.95);
}

FBotanicusHeldItemSettings UBotanicusHeldItemComponent::ResolveSettings(const FBotanicusHeldItemSettings& Catalogue) const
{
	return bOverrideCatalogueGrip || GripSettings.Profile != EBotanicusHeldItemProfile::None ? GripSettings : Catalogue;
}

void UBotanicusHeldItemComponent::Bind(ABotanicusCharacter* Character, USceneComponent& InMount,
	UPrimitiveComponent& InGeometry, USceneComponent* InLeftGrip, USceneComponent* InRightGrip,
	EBotanicusHeldItemSource InSource, const FBotanicusHeldItemSettings& Settings, bool bAllowLocal)
{
	if (!IsValid(Character) || (!bAllowLocal && Character->IsLocallyControlled()) || GetNetMode() == NM_DedicatedServer)
	{
		Unbind();
		return;
	}
	if (Carrier.Get() != Character || Mount.Get() != &InMount)
	{
		Unbind();
		Carrier = Character;
		Mount = &InMount;
		OriginalRelativeTransform = InMount.GetRelativeTransform();
		Source = InSource;
		if (Source == EBotanicusHeldItemSource::Book)
			Character->GetRobotMesh()->AddTickPrerequisiteComponent(&InGeometry);
		Character->RegisterHeldItem(this, true);
	}

	Geometry = &InGeometry;
	LeftGrip = InLeftGrip;
	RightGrip = InRightGrip;
	Source = InSource;
	SetSettings(Settings);
}

void UBotanicusHeldItemComponent::LockRightGrip()
{
	const auto* Character = Carrier.Get();
	auto* Mesh = Character ? Character->GetRobotMesh() : nullptr;
	if (!Mesh || !RightGrip.IsValid() || HasLockedRightGrip() || !Mesh->DoesSocketExist(TEXT("r-hand"))) return;
	FinalizedGripHandle = Mesh->RegisterOnBoneTransformsFinalizedDelegate(
		FOnBoneTransformsFinalizedMultiCast::FDelegate::CreateUObject(this, &UBotanicusHeldItemComponent::AlignToRightHand));
}

void UBotanicusHeldItemComponent::AlignToRightHand()
{
	const auto* Character = Carrier.Get();
	const auto* Grip = RightGrip.Get();
	auto* Presentation = Mount.Get();
	if (!Character || !Grip || !Presentation || GetOwner()->IsHidden()) return;

	// Use the evaluated wrist position. The mount keeps its upright carry rotation.
	const FVector Offset = Character->GetRobotMesh()->GetSocketLocation(TEXT("r-hand")) - Grip->GetComponentLocation();
	Presentation->AddWorldOffset(Offset);
}

void UBotanicusHeldItemComponent::Unbind()
{
	if (ABotanicusCharacter* Character = Carrier.Get())
	{
		if (FinalizedGripHandle.IsValid() && Character->GetRobotMesh())
			Character->GetRobotMesh()->UnregisterOnBoneTransformsFinalizedDelegate(FinalizedGripHandle);
		if (Source == EBotanicusHeldItemSource::Book && Geometry.IsValid())
			Character->GetRobotMesh()->RemoveTickPrerequisiteComponent(Geometry.Get());
		Character->RegisterHeldItem(this, false);
	}
	if (USceneComponent* Presentation = Mount.Get(); Presentation && GetOwner() && Presentation != GetOwner()->GetRootComponent())
		Presentation->SetRelativeTransform(OriginalRelativeTransform);
	FinalizedGripHandle.Reset();
	Carrier.Reset();
	Mount.Reset();
	ToolMotion = {};
	PreviousVelocity.Reset();
	SwayResponse = FVector::ZeroVector;
}

void UBotanicusHeldItemComponent::SetSettings(const FBotanicusHeldItemSettings& Settings)
{
	ActiveSettings = Settings;
	if (HasMount())
		UpdateMount(0.f);
}

void UBotanicusHeldItemComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	Unbind();
	Super::EndPlay(Reason);
}

FBotanicusHeldItemPose UBotanicusHeldItemComponent::UpdateMount(float DeltaSeconds)
{
	FBotanicusHeldItemPose Pose;
	const ABotanicusCharacter* Character = Carrier.Get();
	USceneComponent* Presentation = Mount.Get();
	const UPrimitiveComponent* VisualGeometry = Geometry.Get();
	if (!Character || !Presentation || !VisualGeometry || ActiveSettings.Profile == EBotanicusHeldItemProfile::None)
		return Pose;

	if (auto* Bucket = Cast<ABotanicusWateringCanActor>(GetOwner()); Bucket && Bucket->IsBucket())
		return Bucket->PresentCarriedBucket(*Character, *Presentation);

	const auto* Book = Cast<ABotanicusBotanistBookActor>(GetOwner());
	const float Reading = Book ? Book->GetReadingPoseWeight(Book->ReadingBlendIn, Book->ReadingBlendOut) : 0.f;
	const float SecondHand = Book ? Book->GetReadingPoseWeight(Book->SecondHandBlendTime, Book->SecondHandBlendTime) : 0.f;
	const EBotanicusHeldItemProfile Profile = ActiveSettings.Profile;
	Pose.FingerGrip = ActiveSettings.FingerGrip;
	if (Pose.FingerGrip == EBotanicusFingerGrip::Automatic)
		Pose.FingerGrip = Book ? EBotanicusFingerGrip::Book :
			Profile == EBotanicusHeldItemProfile::TwoHandsLarge ? EBotanicusFingerGrip::LargeSupport :
			Profile == EBotanicusHeldItemProfile::TwoHands ? EBotanicusFingerGrip::Flat : EBotanicusFingerGrip::Cylinder;
	const bool bLeft = SecondHand > 0.f || Profile != EBotanicusHeldItemProfile::RightHand;
	const bool bRight = Profile != EBotanicusHeldItemProfile::LeftHand;
	const bool bTwoHands = bLeft && bRight;
	const FTransform& Body = Character->GetMesh()->GetComponentTransform();
	const FQuat PivotRotation = Body.GetRotation() * Character->GetBaseRotationOffset().Inverse();
	const FVector PivotLocation = Body.GetLocation() - PivotRotation.RotateVector(Character->GetBaseTranslationOffset());
	const FVector Velocity = Character->GetVelocity();
	if (DeltaSeconds > UE_SMALL_NUMBER)
	{
		const FVector Acceleration = PreviousVelocity.IsSet()
			? PivotRotation.UnrotateVector((Velocity - *PreviousVelocity) / DeltaSeconds) : FVector::ZeroVector;
		const FVector Desired = FVector(-Acceleration.X, -Acceleration.Y, 0.0).GetClampedToMaxSize(1800.0) / 1800.0;
		const double Alpha = 1.0 - FMath::Exp(-ActiveSettings.CarrySwayDamping * DeltaSeconds);
		SwayResponse = FMath::Lerp(SwayResponse, Desired, Alpha);
		PreviousVelocity = Velocity;
	}
	const float ViewPitch = FRotator::NormalizeAxis(Character->GetBaseAimRotation().Pitch);
	constexpr float AimInterpolationSpeed = 18.0f;
	SmoothedAimPitch = DeltaSeconds > 0.f
		? FMath::FInterpTo(SmoothedAimPitch, ViewPitch, DeltaSeconds, AimInterpolationSpeed)
		: ViewPitch;
	const float SwayScale = 1.f - Reading;
	const double BookStep = Book ? FMath::Sin(Character->GetRobotActionTime() * 11.0) *
		FMath::Clamp(Velocity.Size2D() / 450.0, 0.0, 1.0) * SwayScale : 0.0;
	const FQuat SwayRotation = FRotator(BookStep * 7.0, 0, 0).Quaternion() *
		FQuat(FVector(-SwayResponse.Y, SwayResponse.X, 0.0).GetSafeNormal(),
			FMath::DegreesToRadians(ActiveSettings.CarrySwayMaxAngle * SwayScale) * SwayResponse.Size());

	const FTransform Current = Presentation->GetComponentTransform();
	const FVector Scale = Current.GetScale3D();
	const float AimPitch = FMath::Clamp(SmoothedAimPitch,
		-ActiveSettings.AimPitchLimit, ActiveSettings.AimPitchLimit);
	const FTransform GeometryRelative = VisualGeometry->GetComponentTransform().GetRelativeTransform(Current);
	FQuat CarryRotation = ActiveSettings.CarryRelativeRotation.Quaternion();
	FVector CarryLocation = ActiveSettings.CarryRelativeLocation;
	if (Source == EBotanicusHeldItemSource::QuickBar)
	{
		// Raise the contact points with the gaze while keeping ordinary held objects upright.
		constexpr float CarryPitchLimit = 60.0f;
		constexpr float CarryRaiseDistance = 24.0f;
		constexpr float CarryLowerDistance = 5.0f;
		const float CarryPitch = FMath::Clamp(SmoothedAimPitch, -CarryPitchLimit, CarryPitchLimit);
		const float HeightWeight = FMath::Sin(FMath::DegreesToRadians(CarryPitch));
		// Downward travel is shorter so the robot's arms can still reach a large object.
		CarryLocation.Z += HeightWeight * (HeightWeight >= 0.f ? CarryRaiseDistance : CarryLowerDistance);
	}
	if (Book)
	{
		const FRotator ReadRotation = Book->OpenGripSettings.CarryRelativeRotation + FRotator(0, 0, Book->ReadingTilt);
		CarryRotation = FQuat::Slerp(CarryRotation, ReadRotation.Quaternion(), Reading);
		CarryLocation = FMath::Lerp(CarryLocation, Book->OpenGripSettings.CarryRelativeLocation, Reading);
	}
	FQuat ItemRotation = ToolMotion.Rotation.Quaternion() * FRotator(AimPitch, 0.0, 0.0).Quaternion() * CarryRotation;
	if (ActiveSettings.bAlignToMesh)
		ItemRotation *= GeometryRelative.GetRotation().Inverse();
	const FTransform ItemFrame(ItemRotation, FVector::ZeroVector, Scale);
	const FTransform GeometryInCarryFrame = GeometryRelative * ItemFrame;
	const auto* StaticMesh = Cast<UStaticMeshComponent>(VisualGeometry);
	// BoundsScale controls rendering and shadows. Use the mesh's dimensions for contact and clearance.
	const FBox Bounds = StaticMesh && StaticMesh->GetStaticMesh()
		? StaticMesh->GetStaticMesh()->GetBoundingBox().TransformBy(GeometryInCarryFrame)
		: VisualGeometry->CalcBounds(GeometryInCarryFrame).GetBox();
	const FVector Extent = Bounds.GetExtent();

	auto GetContact = [&](bool bIsLeft, const USceneComponent* Grip)
	{
		if (ActiveSettings.bUseAuthoredGrips && Grip)
			return Grip->GetComponentTransform().GetRelativeTransform(Current) * ItemFrame;

		const double Sign = bIsLeft ? -1.0 : 1.0;
		FVector Position = Bounds.GetCenter() + FVector(-Extent.X * 0.55, Sign * Extent.Y, -Extent.Z * 0.35);
		if (ActiveSettings.bGripNearBaseCenter)
			Position = FVector(Bounds.GetCenter().X, Bounds.GetCenter().Y + Sign * FMath::Min(Extent.Y, 7.0),
				Bounds.Min.Z + 2.0);
		else if (Profile == EBotanicusHeldItemProfile::TwoHandsLarge)
			Position = FVector(Bounds.Min.X + Extent.X * 0.3, Bounds.GetCenter().Y + Sign * FMath::Min(Extent.Y, 24.0),
				Bounds.Min.Z - 0.5);
		else if (!bTwoHands)
			Position = Bounds.GetCenter() + FVector(-Extent.X * 0.35, Sign * Extent.Y * 0.60, -Extent.Z * 0.55);
		return FTransform((bIsLeft ? LeftWrist : RightWrist).Quaternion(), Position);
	};

	const FTransform Left = GetContact(true, LeftGrip.Get());
	FTransform Right = GetContact(false, RightGrip.Get());
	if (Book)
	{
		const FTransform OpenRight = Right;
		Right.Blend(GetContact(false, Book->ClosedRightHandGrip), OpenRight, Reading);
	}

	const FVector Middle = Book ? FMath::Lerp(Right.GetLocation(), (Right.GetLocation() + Left.GetLocation()) * .5, Reading)
		: (bTwoHands ? (Left.GetLocation() + Right.GetLocation()) * .5 : (bLeft ? Left.GetLocation() : Right.GetLocation()));
	FVector Offset = CarryLocation + ToolMotion.Offset - Middle;
	// A tool held alongside the hip can overlap the torso's depth without intersecting it.
	const bool bBesideTorso = !bTwoHands && (bRight
		? Offset.Y + Bounds.Min.Y >= 16.0 : Offset.Y + Bounds.Max.Y <= -16.0);
	if (!bTwoHands && ActiveSettings.bCarryAlongside)
	{
		// Vary the lateral clearance during a tilt without switching to a distant front mount.
		Offset.Y = bRight ? FMath::Max(Offset.Y, 16.0 - Bounds.Min.Y)
			: FMath::Min(Offset.Y, -16.0 - Bounds.Max.Y);
	}
	// Foliage can extend behind the stem without moving the supported base forward.
	else if (!bBesideTorso && !ActiveSettings.bGripNearBaseCenter)
		Offset.X = FMath::Max(Offset.X, 11.0 - Bounds.Min.X);
	if (const auto* Can = Cast<ABotanicusWateringCanActor>(GetOwner()))
	{
		// Keep the original offset and lateral clearance at full watering weight.
		FVector Transport = Can->TransportGripLocation - Middle;
		Transport.X = FMath::Max(Transport.X, 11.0 - Bounds.Min.X);
		Offset = FMath::Lerp(Transport, Offset, ToolMotion.WateringWeight);
		Pose.RightElbowOffset = Can->TransportElbowOffset * (1.f - ToolMotion.WateringWeight);
	}
	const FTransform Pivot(PivotRotation, PivotLocation);
	const FTransform LocalMount(SwayRotation * ItemRotation,
		Offset + SwayResponse * ActiveSettings.CarrySwayMaxOffset * SwayScale + FVector(BookStep * 3.0, 0, 0));
	const FTransform WorldMount = LocalMount * Pivot;
	Presentation->SetWorldLocationAndRotation(WorldMount.GetLocation(), WorldMount.GetRotation());
	const FTransform Frame(WorldMount.GetRotation() * ItemRotation.Inverse(), WorldMount.GetLocation());

	if (bLeft)
	{
		Pose.Left = Left * Frame;
		if (Book)
		{
			Pose.LeftInfluence = SecondHand;
			Pose.LeftLayerInfluence = SecondHand;
		}
	}
	if (bRight)
	{
		Pose.Right = Right * Frame;
		Pose.bKeepRightGrip = HasLockedRightGrip();
	}
	return Pose;
}

