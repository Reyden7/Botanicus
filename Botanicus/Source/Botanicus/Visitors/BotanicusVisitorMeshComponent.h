#pragma once
#include "CoreMinimal.h"
#include "Components/SkeletalMeshComponent.h"
#include "BotanicusVisitorMeshComponent.generated.h"

class ABotanicusCashRegisterActor;
class ABotanicusVisitorCharacter;
class UMaterialInstanceDynamic;

/** Cosmetic gaze, facial poses and gestures layered over visitor locomotion. */
UCLASS()
class BOTANICUS_API UBotanicusVisitorMeshComponent : public USkeletalMeshComponent
{
    GENERATED_BODY()
public:
    virtual void FinalizeBoneTransform() override;
    void PlayFacialSpeech(const FString& Line);
    void BeginLocomotionBlend();
    UPROPERTY(EditAnywhere,Category="Visitor Presentation") bool bVisitorGazeEnabled=true;
    UPROPERTY(EditAnywhere,Category="Visitor Presentation",meta=(ClampMin="0",ClampMax="25")) float MaximumGazeYaw=18.f;
    UPROPERTY(EditAnywhere,Category="Visitor Presentation",meta=(ClampMin="0",ClampMax="15")) float MaximumGazePitch=12.f;
    UPROPERTY(EditAnywhere,Category="Visitor Presentation",meta=(ClampMin="1",ClampMax="8")) float GazeBlendSpeed=4.f;
    FRotator GetAppliedGaze() const {return CurrentGaze;}
    int32 GetScanReactionCount() const {return ScanReactions;}
    int32 GetPaymentReactionCount() const {return PaymentReactions;}
private:
    struct FMouthPose
    {
        int32 Index;
        float End;
    };

    void ApplyVisitorGaze();
    void ApplyLocomotionBlend();
    void ApplyCarryGrip(const ABotanicusVisitorCharacter& Visitor, const FVector& Up,
        const FVector& Right, const FVector& Forward);
    void SolveArmReach(int32 UpperArm, int32 Forearm, int32 Hand, int32 Finger,
        const FVector& Wrist, const FVector& JointTarget, const FVector& TouchPoint, double Weight);
    void ApplyAlienFace(ABotanicusVisitorCharacter& Visitor, double Now, float DeltaTime,
        uint32 Seed, const FVector& Up, const FVector& Right, const FVector& Forward);
    void ApplySpriteFace(ABotanicusVisitorCharacter& Visitor, double Now, float DeltaTime,
        uint32 Seed, bool bSpeaking, int32 RestingMouth, double EyeSweep, const FVector& Up,
        const FVector& Right, const FVector& Forward);
    void ApplyHeadScratch(const FVector& HeadPivot, const FVector& Up, const FVector& Right,
        const FVector& Forward, double Age);
    void RotateSubtree(int32 BoneIndex,const FQuat& Delta);

    TArray<FTransform> LocomotionBlendSource;
    TArray<FTransform> BlendedLocalPose;
    double LocomotionBlendStartedAt = 0.0;
    FString FacialSpeechLine;
    TArray<FMouthPose> SpeechPoses;
    double SpeechStartedAt = 0.0;
    double StateStartedAt = 0.0;
    int32 SpeechPoseIndex = 0;
    UPROPERTY(Transient)
    TObjectPtr<UMaterialInstanceDynamic> SpriteFaceMaterial;

    FVector2D SpriteBrowAngle = FVector2D::ZeroVector;
    int32 AppliedMouthIndex = INDEX_NONE;
    FVector2D PupilOffset = FVector2D::ZeroVector;
    FVector2D BrowLift = FVector2D::ZeroVector;
    TWeakObjectPtr<ABotanicusCashRegisterActor> VisualRegister;
    FRotator CurrentGaze=FRotator::ZeroRotator;
    double ScanAt=-100,PaymentAt=-100,NextTargetRefresh=0;
    FVector LookTarget=FVector::ZeroVector;
    bool bHasLookTarget=false,bPresentationInitialized=false;
    uint8 PreviousState=255,PreviousStage=0;
    int32 ScanReactions=0,PaymentReactions=0;
};
