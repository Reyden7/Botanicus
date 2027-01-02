#include "Tools/BotanicusMultiToolActor.h"

#include "Animation/AnimSequence.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Camera/CameraTypes.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"

namespace
{
const FVector ToolMountInMesh(0, -27.89, -.99);
// Outermost blade vertex of the cutter in its deployed mesh pose.
const FVector CutterTipInMesh(2.55, -50.63, -1.88);
constexpr float ShovelStrokeDuration = .5f;
// These reproduce the Layout view and handle proportions of hand.blend.
const FQuat AuthoredToolRotation(-.42378765, -.48974755, .09140839, .75643635);
const FVector AuthoredHandleProportions(1.2216872, 1., .7142738);
}

bool ABotanicusMultiToolActor::PresentInView(const FMinimalViewInfo& View, const TOptional<FTransform>& TapeContact,
    float DeltaSeconds)
{
    if (!UsesSkeletalMeshAppearance() || !MultiToolSkeletalMesh->GetSkeletalMeshAsset())
        return false;

    InitializeViewArm();
    const FVector HeldProportions = TransformationOffset.GetScale3D() * HeldScale * AuthoredHandleProportions;
    if (!MultiToolSkeletalMesh->GetRelativeScale3D().Equals(HeldProportions))
        MultiToolSkeletalMesh->SetRelativeScale3D(HeldProportions);

    const double ProjectionScale = FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(View.FOV, 60.f, 115.f) * .5f));
    const float PlantPhase = UpdatePlantUse();
    const float Reach = PlantUseMode == EBotanicusMultiToolMode::Shovel
        ? FMath::SmoothStep(.05f, .42f, PlantPhase) * (1.f - FMath::SmoothStep(.55f, 1.f, PlantPhase)) : 0.f;
    const float Scoop = Reach * FMath::SmoothStep(.42f, .67f, PlantPhase);
    const FVector GripInView(FirstPersonGripOffset.X + 26.f * Reach,
        FirstPersonGripOffset.Y * ProjectionScale + 4.f * Reach,
        FirstPersonGripOffset.Z * ProjectionScale - 11.f * Reach + 11.f * Scoop);
    const FQuat CameraRotation = View.Rotation.Quaternion();
    const FQuat ScreenRotation = FQuat::FindBetweenNormals(FVector::ForwardVector, GripInView.GetSafeNormal());
    const FQuat DigRotation = FRotator(-32.f * Reach + 19.f * Scoop, 0.f, 0.f).Quaternion();
    const FQuat MeshToActor = GetActorQuat().Inverse() * MultiToolSkeletalMesh->GetComponentQuat();
    FQuat ToolRotation = (CameraRotation * ScreenRotation * DigRotation * FirstPersonOrientationOffset.Quaternion() *
        AuthoredToolRotation * MeshToActor.Inverse()).GetNormalized();
    const FVector LocalGrip = GetActorTransform().InverseTransformPosition(AnimatedRightHandGrip->GetComponentLocation());
    const FVector GripPosition = View.Location + CameraRotation.RotateVector(GripInView);
    FVector Location = GripPosition - ToolRotation.RotateVector(LocalGrip * GetActorScale3D());
    PositionAtTape(View, TapeContact, DeltaSeconds, Location, ToolRotation);
    SetActorLocationAndRotation(Location, ToolRotation);
    return true;
}

void ABotanicusMultiToolActor::PlayPlantUse(EBotanicusMultiToolMode PlantMode)
{
    if (!HasActorBegunPlay() || !UsesSkeletalMeshAppearance() || PlantUseMode != EBotanicusMultiToolMode::Neutral)
        return;

    if (PlantMode == EBotanicusMultiToolMode::Shovel || PlantMode == EBotanicusMultiToolMode::Scissors)
    {
        PlantUseMode = PlantMode;
        RefreshTransformation();
    }
}

bool ABotanicusMultiToolActor::IsDeployedInMode(EBotanicusMultiToolMode ToolMode) const
{
    const UAnimSequence* Deployment = DeploymentAnimations.FindRef(ToolMode);
    UAnimSingleNodeInstance* Player = MultiToolSkeletalMesh->GetSingleNodeInstance();
    return DisplayedMode == ToolMode && Deployment && Player && Player->GetCurrentAsset() == Deployment &&
        Player->GetCurrentTime() >= Deployment->GetPlayLength() - UE_KINDA_SMALL_NUMBER &&
        !GetWorldTimerManager().IsTimerActive(RetractionTimer);
}

float ABotanicusMultiToolActor::UpdatePlantUse()
{
    if (PlantUseMode == EBotanicusMultiToolMode::Neutral)
        return 0.f;

    const double Now = GetWorld()->GetTimeSeconds();
    UAnimSingleNodeInstance* Player = MultiToolSkeletalMesh->GetSingleNodeInstance();
    if (PlantUseStartedAt < 0.)
    {
        if (!IsDeployedInMode(PlantUseMode))
            return 0.f;

        PlantUseStartedAt = Now;
        PlantUseDuration = ShovelStrokeDuration;
        if (PlantUseMode == EBotanicusMultiToolMode::Scissors)
        {
            UAnimSequence* Cut = ScissorsCutAnimation.LoadSynchronous();
            if (Cut && Player)
            {
                Player->SetAnimationAsset(Cut, false);
                Player->SetReverse(false);
                Player->SetPosition(0.f, false);
                Player->SetPlaying(true);
                PlantUseDuration = Cut->GetPlayLength();
            }
        }
    }

    const float Phase = FMath::Clamp(static_cast<float>((Now - PlantUseStartedAt) / PlantUseDuration), 0.f, 1.f);
    if (Phase < 1.f)
        return Phase;

    if (PlantUseMode == EBotanicusMultiToolMode::Scissors && Player)
    {
        if (UAnimSequence* Deployment = DeploymentAnimations.FindRef(PlantUseMode))
        {
            Player->SetAnimationAsset(Deployment, false);
            Player->SetPosition(Deployment->GetPlayLength(), false);
            Player->SetPlaying(false);
        }
    }
    PlantUseStartedAt = -1.;
    PlantUseMode = EBotanicusMultiToolMode::Neutral;
    RefreshTransformation();
    return 0.f;
}

void ABotanicusMultiToolActor::PositionAtTape(const FMinimalViewInfo& View, const TOptional<FTransform>& TapeContact,
    float DeltaSeconds, FVector& Location, FQuat& Rotation)
{
    const bool bCutting = TapeContact.IsSet() && IsDeployedInMode(EBotanicusMultiToolMode::Cutter);
    if (bCutting)
    {
        const FVector Axis = TapeContact->GetRotation().GetForwardVector();
        const FVector Up = TapeContact->GetRotation().GetUpVector();
        if (CutterCutBlend <= 0.f)
            CutterDirectionSign = FVector::DotProduct(Axis, View.Rotation.Vector()) < 0. ? -1.f : 1.f;

        const FQuat AlongTape = FRotationMatrix::MakeFromXZ(Axis * CutterDirectionSign, Up).ToQuat();
        const FQuat MeshToActor = GetActorQuat().Inverse() * MultiToolSkeletalMesh->GetComponentQuat();
        const FQuat CutRotation = (AlongTape * FRotator(-23, 0, 72).Quaternion() *
            FRotator(0, 90, 0).Quaternion() * MeshToActor.Inverse()).GetNormalized();
        const FVector WorldTip = MultiToolSkeletalMesh->GetComponentTransform().TransformPosition(CutterTipInMesh);
        const FVector LocalTip = GetActorTransform().InverseTransformPosition(WorldTip) * GetActorScale3D();
        CutterCutPose = FTransform(CutRotation,
            TapeContact->GetLocation() + Up * 1.4 - CutRotation.RotateVector(LocalTip));
    }

    CutterCutBlend = FMath::FInterpConstantTo(CutterCutBlend, bCutting ? 1.f : 0.f, DeltaSeconds, 9.f);
    const float Blend = FMath::SmoothStep(0.f, 1.f, CutterCutBlend);
    if (Blend > 0.f)
    {
        Location = FMath::Lerp(Location, CutterCutPose.GetLocation(), Blend);
        Rotation = FQuat::Slerp(Rotation, CutterCutPose.GetRotation(), Blend);
    }
}

void ABotanicusMultiToolActor::InitializeViewArm(bool bEditorPreview)
{
    if (ViewArm->IsVisible() && ViewArm->GetSkeletalMeshAsset() == FirstPersonArmMesh.Get())
        return;

    USkeletalMesh* HandMesh = FirstPersonArmMesh.LoadSynchronous();
    if (!HandMesh)
    {
        ViewArm->SetVisibility(false);
        ViewArm->SetSkeletalMeshAsset(nullptr);
        return;
    }

    ViewArm->SetSkeletalMeshAsset(HandMesh);
    ViewArm->SetVisibility(true);
    ViewArm->SetHiddenInGame(false);
    if (!bEditorPreview)
    {
        if (UAnimSequence* Press = FirstPersonThumbPress.LoadSynchronous())
            ViewArm->OverrideAnimationData(Press, false, Mode != EBotanicusMultiToolMode::Neutral, 0.f, 1.f);
    }
}

void ABotanicusMultiToolActor::PlayThumbPress()
{
    if (ViewArm && ViewArm->GetSingleNodeInstance())
    {
        UAnimSingleNodeInstance* Player = ViewArm->GetSingleNodeInstance();
        Player->SetPosition(0.f, false);
        Player->SetPlaying(true);
    }
}

void ABotanicusMultiToolActor::ScheduleTransformationEffect(bool bRetracting, float Duration)
{
    GetWorldTimerManager().ClearTimer(TransformationEffectTimer);
    if (GetNetMode() == NM_DedicatedServer || TransformationEffect.IsNull())
        return;

    constexpr float AppearanceMarker = .05f;
    const float Delay = FMath::Min(AppearanceMarker, Duration * .4f);
    GetWorldTimerManager().SetTimer(TransformationEffectTimer,
        FTimerDelegate::CreateUObject(this, &ThisClass::PlayTransformationEffect, bRetracting), Delay, false);
}

void ABotanicusMultiToolActor::PlayTransformationEffect(bool bRetracting)
{
    if (IsHidden() || !MultiToolSkeletalMesh->IsVisible())
        return;
    UNiagaraSystem* System = TransformationEffect.LoadSynchronous();
    if (!System)
        return;

    const FVector Anchor = ToolMountInMesh + FVector(0, bRetracting ? -4. : -6., 4.);
    UNiagaraComponent* Effect = UNiagaraFunctionLibrary::SpawnSystemAttached(System, MultiToolSkeletalMesh, NAME_None,
        Anchor, FRotator::ZeroRotator, EAttachLocation::KeepRelativeOffset, true, false, ENCPoolMethod::AutoRelease, false);
    if (!Effect)
        return;

    const FVector Along = MultiToolSkeletalMesh->GetComponentTransform().TransformVectorNoScale(FVector(0, -1, 0));
    const FVector Bias = Along * (bRetracting ? -45.f : 48.f);
    const FVector Spread(bRetracting ? 15. : 26.);
    Effect->SetVariableVec3(TEXT("User.VelocityMin"), Bias - Spread);
    Effect->SetVariableVec3(TEXT("User.VelocityMax"), Bias + Spread);
    Effect->SetVariableVec3(TEXT("User.Gravity"), FVector::ZeroVector);
    Effect->SetVariableLinearColor(TEXT("User.CyanColor"), FLinearColor(.025f, .84f, 1.0f));
    Effect->SetVariableLinearColor(TEXT("User.FlashColor"), FLinearColor(.15f, .95f, 1.0f));
    Effect->SetVariableInt(TEXT("User.CyanCount"), bRetracting ? 9 : 13);
    Effect->SetVariableInt(TEXT("User.YellowCount"), 0);
    Effect->SetVariableFloat(TEXT("User.Lifetime"), bRetracting ? .15f : .19f);
    Effect->SetVariableFloat(TEXT("User.Size"), 1.45f);
    Effect->SetVariableFloat(TEXT("User.FlashSize"), bRetracting ? 6.3f : 7.5f);
    Effect->SetVariableFloat(TEXT("User.FlashLifetime"), .10f);
    Effect->Activate(true);
}
