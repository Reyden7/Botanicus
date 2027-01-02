// Copyright Epic Games, Inc. All Rights Reserved.

#include "BotanicusCharacter.h"
#include "Audio/BotanicusSurfaceContactAudio.h"
#include "GameFramework/SpringArmComponent.h"
#include "Components/AudioComponent.h"
#include "Presentation/BotanicusEmoteMotion.h"
#include "UObject/ConstructorHelpers.h"
#include "Animation/AnimInstance.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SpotLightComponent.h"
#include "Delivery/BotanicusDeliveryParcelActor.h"
#include "Engine/CollisionProfile.h"
#include "EnhancedInputComponent.h"
#include "InputActionValue.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Botanicus.h"
#include "BotanicusGameState.h"
#include "InputCoreTypes.h"
#include "Interaction/BotanicusInteractionComponent.h"
#include "Net/UnrealNetwork.h"
#include "QuickBar/BotanicusQuickBarComponent.h"
#include "Tools/BotanicusMultiToolComponent.h"

ABotanicusCharacter::ABotanicusCharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer.SetDefaultSubobjectClass<UBotanicusEmoteMovementComponent>(CharacterMovementComponentName))
{
	static ConstructorHelpers::FObjectFinder<UBotanicusEmoteCatalog> RobotEmotes(
		TEXT("/Game/Botanicus/UI/Emotes/DA_RobotEmotes.DA_RobotEmotes"));
	EmoteCatalog = RobotEmotes.Object;
	// Set size for collision capsule
	GetCapsuleComponent()->InitCapsuleSize(55.f, 96.0f);

	// True-FPS rotation model: mouse yaw rotates the complete character while
	// mouse pitch remains a view/head movement instead of tilting the capsule.
	bUseControllerRotationYaw = true;
	bUseControllerRotationPitch = false;
	bUseControllerRotationRoll = false;
	
	// Create the first person mesh that will be viewed only by this character's owner
	FirstPersonMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("First Person Mesh"));

	FirstPersonMesh->SetupAttachment(GetMesh());
	FirstPersonMesh->SetOnlyOwnerSee(true);
	FirstPersonMesh->FirstPersonPrimitiveType = EFirstPersonPrimitiveType::FirstPerson;
	FirstPersonMesh->SetCollisionProfileName(FName("NoCollision"));

	// Follow the movement mesh's crouch offset and network smoothing, without following its bones.
	RobotMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("RobotMesh"));
	RobotMesh->SetupAttachment(GetMesh());
	RobotMesh->SetOwnerNoSee(true);
	RobotMesh->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	RobotMesh->SetGenerateOverlapEvents(false);
	RobotMesh->SetCanEverAffectNavigation(false);
	RobotMesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;

	RobotEmoteAudio = CreateDefaultSubobject<UAudioComponent>(TEXT("RobotEmoteAudio"));
	RobotEmoteAudio->SetupAttachment(GetCapsuleComponent());
	RobotEmoteAudio->SetRelativeLocation(FVector(0., 0., 55.));
	RobotEmoteAudio->bAutoActivate = false;
	RobotEmoteAudio->bAutoDestroy = false;
	RobotEmoteAudio->bAllowSpatialization = true;
	RobotEmoteAudio->bCanPlayMultipleInstances = false;

	// Create the Camera Component	
	FirstPersonCameraComponent = CreateDefaultSubobject<UCameraComponent>(TEXT("First Person Camera"));
	FirstPersonCameraComponent->SetupAttachment(GetMesh(), FName("head"));
	FirstPersonCameraComponent->SetRelativeLocationAndRotation(FVector(-2.8f, 5.89f, 0.0f), FRotator(0.0f, 90.0f, -90.0f));
	FirstPersonCameraComponent->bUsePawnControlRotation = true;
	FirstPersonCameraComponent->bEnableFirstPersonFieldOfView = true;
	FirstPersonCameraComponent->bEnableFirstPersonScale = true;
	FirstPersonCameraComponent->FirstPersonFieldOfView = 70.0f;
	FirstPersonCameraComponent->FirstPersonScale = 0.6f;

	EmoteCameraPivot = CreateDefaultSubobject<USceneComponent>(TEXT("EmoteCameraPivot"));
	EmoteCameraPivot->SetupAttachment(GetCapsuleComponent());
	EmoteSpringArm = CreateDefaultSubobject<USpringArmComponent>(TEXT("EmoteSpringArm"));
	EmoteSpringArm->SetupAttachment(EmoteCameraPivot);
	EmoteSpringArm->SetRelativeRotation(FRotator(-6., 180., 0.));
	EmoteSpringArm->TargetArmLength = EmoteCameraDistance;
	// The local camera sweeps the full blend and checks alternate sides of obstacles.
	EmoteSpringArm->bDoCollisionTest = false;

	EmoteCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("EmoteCamera"));
	EmoteCamera->SetupAttachment(EmoteSpringArm, USpringArmComponent::SocketName);
	EmoteCamera->bAutoActivate = false;
	EmoteCamera->FieldOfView = EmoteCameraFOV;

	HeadFlashlightAim = CreateDefaultSubobject<USceneComponent>(TEXT("Head Flashlight Aim"));
	HeadFlashlightAim->SetupAttachment(FirstPersonCameraComponent);
	HeadFlashlightAim->SetUsingAbsoluteRotation(true);
	HeadFlashlight = CreateDefaultSubobject<USpotLightComponent>(TEXT("HeadFlashlight"));
	HeadFlashlight->SetupAttachment(HeadFlashlightAim);
	HeadFlashlight->SetMobility(EComponentMobility::Movable);
	HeadFlashlight->SetRelativeLocation(FVector(12.f, 0.f, 6.f));
	HeadFlashlight->SetIntensityUnits(ELightUnits::Lumens);
	HeadFlashlight->SetIntensity(450.f);
	HeadFlashlight->SetAttenuationRadius(1800.f);
	HeadFlashlight->SetInnerConeAngle(15.f);
	HeadFlashlight->SetOuterConeAngle(35.f);
	HeadFlashlight->SetLightColor(FLinearColor(1.f, 0.94f, 0.84f));
	HeadFlashlight->SetCastShadows(true);
	HeadFlashlight->SetVolumetricScatteringIntensity(0.f);
	HeadFlashlight->SetIndirectLightingIntensity(0.f);
	HeadFlashlight->SetVisibility(false);

	BotanicusInteractionComponent = CreateDefaultSubobject<UBotanicusInteractionComponent>(
		TEXT("Botanicus Interaction Component"));
	QuickBarComponent = CreateDefaultSubobject<UBotanicusQuickBarComponent>(TEXT("Quick Bar Component"));
	MultiToolComponent=CreateDefaultSubobject<UBotanicusMultiToolComponent>(TEXT("MultiTool"));

	// configure the character comps
	// The owner sees the world-space body in true first person. The local head
	// is hidden in BeginPlay to keep the camera out of the skull.
	GetMesh()->SetOwnerNoSee(false);
	GetMesh()->FirstPersonPrimitiveType = EFirstPersonPrimitiveType::WorldSpaceRepresentation;

	GetCapsuleComponent()->SetCapsuleSize(34.0f, 96.0f);

	// Configure character movement
	GetCharacterMovement()->BrakingDecelerationFalling = 1500.0f;
	GetCharacterMovement()->AirControl = 0.5f;
	GetCharacterMovement()->bOrientRotationToMovement = false;
	GetCharacterMovement()->bUseControllerDesiredRotation = false;
	GetCharacterMovement()->GetNavAgentPropertiesRef().bCanCrouch = true;
}

void ABotanicusCharacter::BeginPlay()
{
	Super::BeginPlay();

	GetCharacterMovement()->GetNavAgentPropertiesRef().bCanCrouch = true;
	DefaultMaxWalkSpeed = GetCharacterMovement()->MaxWalkSpeed;
	if (const ABotanicusGameState* GameState =
			GetWorld()
				? GetWorld()->GetGameState<ABotanicusGameState>()
				: nullptr)
	{
		CustomTimeDilation =
			1.0f /
			FMath::Max(
				1.0f,
				GameState->GetDevelopmentTimeScale());
	}
	ApplyCarryMovementMultiplier();
	ConfigureTrueFirstPersonLocalView();
	InitializeHeadFlashlight();
}

void ABotanicusCharacter::NotifyControllerChanged()
{
	ManualFlashlightOverride.Reset();
	Super::NotifyControllerChanged();
	if (!IsLocallyControlled())
		ResetEmoteCamera();
	if (QuickBarComponent)
		SetObservedQuickBarItem(QuickBarComponent->GetObservedEquippedItem());
	if (HasActorBegunPlay())
	{
		ConfigureFlashlightSampling();
	}
}

void ABotanicusCharacter::ToggleCrouching()
{
	UCharacterMovementComponent* Movement = GetCharacterMovement();
	if (!Movement || IsRobotEmotePlaying())
	{
		return;
	}
	Movement->GetNavAgentPropertiesRef().bCanCrouch = true;
	SetSprinting(false);
	if (Movement->bWantsToCrouch)
	{
		UnCrouch();
	}
	else if (bIsCrouched)
	{
		// A blocked uncrouch leaves the capsule shortened while the movement component retries.
		Movement->bWantsToCrouch = true;
	}
	else
	{
		Crouch();
	}
}

void ABotanicusCharacter::GetLifetimeReplicatedProps(
	TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(ABotanicusCharacter, ObservedTransplant, COND_SkipOwner);
	DOREPLIFETIME_CONDITION(ABotanicusCharacter, SlingshotChargeAt, COND_SkipOwner);
	DOREPLIFETIME_CONDITION(ABotanicusCharacter, SlingshotRelease, COND_SkipOwner);
	DOREPLIFETIME(ABotanicusCharacter, OrderComputer);
	DOREPLIFETIME(ABotanicusCharacter, EmoteState);
	DOREPLIFETIME(ABotanicusCharacter, BucketPour);
	DOREPLIFETIME_CONDITION(ABotanicusCharacter, bHeadFlashlightOn, COND_SkipOwner);
	DOREPLIFETIME_CONDITION(ABotanicusCharacter, FlashlightYawOverride, COND_SkipOwner);
	DOREPLIFETIME(
		ABotanicusCharacter,
		CarryMovementMultiplier);
	DOREPLIFETIME(
		ABotanicusCharacter,
		EquipmentCarryRole);
	DOREPLIFETIME(
		ABotanicusCharacter,
		HeldWateringCan);
	DOREPLIFETIME(
		ABotanicusCharacter,
		bIsSprinting);
}

void ABotanicusCharacter::SetSprinting(bool bNewSprinting)
{
	bIsSprinting = bNewSprinting && !bIsCrouched && !IsRobotEmotePlaying();
	ApplyCarryMovementMultiplier();
	if (!HasAuthority() && IsLocallyControlled())
	{
		ServerSetSprinting(bIsSprinting);
	}
	else
	{
		ForceNetUpdate();
	}
}

void ABotanicusCharacter::ServerSetSprinting_Implementation(
	bool bNewSprinting)
{
	SetSprinting(bNewSprinting);
}

ABotanicusDeliveryParcelActor* ABotanicusCharacter::GetCarriedParcelForAnimation() const
{
	ABotanicusDeliveryParcelActor* Parcel = CarriedParcelForAnimation.Get();
	return Parcel && Parcel->GetCarrier() == this ? Parcel : nullptr;
}

void ABotanicusCharacter::UpdateCarriedParcelForAnimation(ABotanicusDeliveryParcelActor* Parcel, bool bIsCarrier)
{
	if (bIsCarrier)
	{
		if (ABotanicusDeliveryParcelActor* Previous = CarriedParcelForAnimation.Get(); Previous && Previous != Parcel)
		{
			RobotMesh->RemoveTickPrerequisiteActor(Previous);
		}
		CarriedParcelForAnimation = Parcel;
		RobotMesh->AddTickPrerequisiteActor(Parcel);
	}
	else
	{
		RobotMesh->RemoveTickPrerequisiteActor(Parcel);
		if (CarriedParcelForAnimation.Get() == Parcel)
		{
			CarriedParcelForAnimation.Reset();
		}
	}
}

void ABotanicusCharacter::SetHeldWateringCan(
	ABotanicusWateringCanActor* InWateringCan)
{
	if (!HasAuthority())
	{
		return;
	}
	HeldWateringCan = InWateringCan;
	ForceNetUpdate();
}

void ABotanicusCharacter::SetCarryMovementMultiplier(
	float InMultiplier)
{
	if (!HasAuthority())
	{
		return;
	}

	CarryMovementMultiplier =
		FMath::Clamp(InMultiplier, 0.1f, 1.0f);
	ApplyCarryMovementMultiplier();
	ForceNetUpdate();
}

void ABotanicusCharacter::SetEquipmentCarryState(
	EBotanicusEquipmentCarryRole InRole,
	float InMovementMultiplier)
{
	if (!HasAuthority())
	{
		return;
	}

	const EBotanicusEquipmentCarryRole PreviousRole =
		EquipmentCarryRole;
	EquipmentCarryRole = InRole;
	CarryMovementMultiplier =
		InRole == EBotanicusEquipmentCarryRole::None
			? 1.0f
			: FMath::Clamp(
				  InMovementMultiplier,
				  0.1f,
				  1.0f);
	ApplyCarryMovementMultiplier();
	if (PreviousRole != EquipmentCarryRole)
	{
		ReceiveEquipmentCarryStateChanged(EquipmentCarryRole);
	}
	ForceNetUpdate();
}

void ABotanicusCharacter::OnRep_CarryMovementMultiplier()
{
	ApplyCarryMovementMultiplier();
}

void ABotanicusCharacter::OnRep_EquipmentCarryRole()
{
	ApplyCarryMovementMultiplier();
	ReceiveEquipmentCarryStateChanged(EquipmentCarryRole);
}

void ABotanicusCharacter::OnRep_IsSprinting()
{
	ApplyCarryMovementMultiplier();
}

void ABotanicusCharacter::ApplyCarryMovementMultiplier()
{
	UCharacterMovementComponent* Movement = GetCharacterMovement();
	if (!Movement)
	{
		return;
	}
	if (DefaultMaxWalkSpeed <= 0.0f)
	{
		DefaultMaxWalkSpeed = Movement->MaxWalkSpeed;
	}
	const float SprintMultiplier =
		bIsSprinting && !bIsCrouched
			? SprintSpeedMultiplier
			: 1.0f;
	Movement->MaxWalkSpeed =
		DefaultMaxWalkSpeed * CarryMovementMultiplier * SprintMultiplier;
	Movement->MaxWalkSpeedCrouched =
		DefaultMaxWalkSpeed * CarryMovementMultiplier *
		CrouchedSpeedMultiplier;
}

bool ABotanicusCharacter::CanJumpInternal_Implementation() const
{
	return !IsRobotEmotePlaying() && EquipmentCarryRole ==
			EBotanicusEquipmentCarryRole::None &&
		Super::CanJumpInternal_Implementation();
}

void ABotanicusCharacter::PawnClientRestart()
{
	Super::PawnClientRestart();
	if (auto* Contacts = FindComponentByClass<UBotanicusSurfaceContactAudio>())
		Contacts->ConfigureRobotPoseContacts();
	ConfigureTrueFirstPersonLocalView();
	ConfigureFlashlightSampling();
}

void ABotanicusCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UpdateObservedSlingshot(DeltaSeconds);
	UpdateHeadFlashlight(DeltaSeconds);
	UpdateRobotEmote();

	if (!IsLocallyControlled())
	{
		return;
	}

	// Blueprint defaults and EBS camera changes can overwrite inherited C++
	// component settings. Enforce the true-FPS contract at runtime.
	bUseControllerRotationYaw = true;
	bUseControllerRotationPitch = false;
	bUseControllerRotationRoll = false;
	GetCharacterMovement()->bOrientRotationToMovement = false;
	GetCharacterMovement()->bUseControllerDesiredRotation = false;
	GetCharacterMovement()->GetNavAgentPropertiesRef().bCanCrouch = true;

	if (AController* CharacterController = GetController())
	{
		const float ControlYaw =
			CharacterController->GetControlRotation().Yaw;
		FaceRotation(FRotator(0.0f, ControlYaw, 0.0f), DeltaSeconds);
	}

	const bool bShowTransplantRobot = GetRobotHeldGrip() != nullptr;
	const bool bMultiToolInView = !bShowTransplantRobot &&
		QuickBarComponent->GetSelectedSlot().ItemKey == UBotanicusMultiToolComponent::ItemKey();
	if (!SavedEmoteCameraVisibility.IsSet() && (bShowingLocalTransplantRobot != bShowTransplantRobot ||
		GetMesh()->bOwnerNoSee != (bShowTransplantRobot || bMultiToolInView) ||
		FirstPersonMesh->IsVisible() ||
		FirstPersonCameraComponent->GetAttachParent() != GetCapsuleComponent() ||
		!FirstPersonCameraComponent->bUsePawnControlRotation))
	{
		ConfigureTrueFirstPersonLocalView();
	}
	RefreshFirstPersonCrouchOffset(DeltaSeconds);
}

void ABotanicusCharacter::OnStartCrouch(
	float HalfHeightAdjust,
	float ScaledHalfHeightAdjust)
{
	Super::OnStartCrouch(HalfHeightAdjust, ScaledHalfHeightAdjust);
	SetSprinting(false);
	RefreshFirstPersonCrouchOffset();
}

void ABotanicusCharacter::OnEndCrouch(
	float HalfHeightAdjust,
	float ScaledHalfHeightAdjust)
{
	Super::OnEndCrouch(HalfHeightAdjust, ScaledHalfHeightAdjust);
	RefreshFirstPersonCrouchOffset();
}

void ABotanicusCharacter::RefreshFirstPersonCrouchOffset(float DeltaSeconds)
{
	const auto* Capsule = GetCapsuleComponent();
	if (!IsLocallyControlled() || FirstPersonCameraComponent->GetAttachParent() != Capsule)
	{
		return;
	}

	// Match the standing eye position without inheriting the animated head or its idle motion.
	const FVector StandingEyeOffset(12.0, 0.0, 58.0);
	const auto* DefaultCapsule = GetClass()->GetDefaultObject<ABotanicusCharacter>()->GetCapsuleComponent();
	const float CapsuleHeightChange = DefaultCapsule->GetUnscaledCapsuleHalfHeight() - Capsule->GetUnscaledCapsuleHalfHeight();
	CurrentCrouchCameraOffset = FMath::FInterpTo(CurrentCrouchCameraOffset,
		bIsCrouched ? CrouchedCameraOffset : 0.f, DeltaSeconds, CrouchCameraInterpolationSpeed);
	FirstPersonCameraComponent->SetRelativeLocation(StandingEyeOffset +
		FVector(0, 0, CapsuleHeightChange - CurrentCrouchCameraOffset));
}

void ABotanicusCharacter::ConfigureTrueFirstPersonLocalView()
{
	if (!IsLocallyControlled())
	{
		return;
	}

	// Keep the full body animation and use the capsule for the owner's stable view.
	bUseControllerRotationYaw = true;
	bUseControllerRotationPitch = false;
	bUseControllerRotationRoll = false;
	GetCharacterMovement()->bOrientRotationToMovement = false;
	GetCharacterMovement()->bUseControllerDesiredRotation = false;
	if (!IsEmoteCameraInUse())
	{
		// A transplant is the local held item driven by the robot's skeletal grip.
		const bool bShowTransplantRobot = GetRobotHeldGrip() != nullptr;
		const bool bMultiToolInView = !bShowTransplantRobot &&
			QuickBarComponent->GetSelectedSlot().ItemKey == UBotanicusMultiToolComponent::ItemKey();
		const auto* DefaultRobot = GetClass()->GetDefaultObject<ABotanicusCharacter>()->GetRobotMesh();
		RobotMesh->SetOwnerNoSee(bMultiToolInView || (!bShowTransplantRobot && DefaultRobot->bOwnerNoSee));
		if (bShowingLocalTransplantRobot != bShowTransplantRobot)
		{
			RobotMesh->SetVisibility(bShowTransplantRobot || DefaultRobot->IsVisible(), false);
			RobotMesh->SetHiddenInGame(!bShowTransplantRobot && DefaultRobot->bHiddenInGame, false);
			if (bShowTransplantRobot)
				RobotMesh->HideBoneByName(TEXT("head"), PBO_None);
			else
				RobotMesh->UnHideBoneByName(TEXT("head"));
			bShowingLocalTransplantRobot = bShowTransplantRobot;
		}
		GetMesh()->SetOwnerNoSee(bShowingLocalTransplantRobot || bMultiToolInView);
	}
	GetMesh()->HideBoneByName(TEXT("head"), PBO_None);
	FirstPersonMesh->SetVisibility(false, false);
	FirstPersonCameraComponent->AttachToComponent(
		GetCapsuleComponent(), FAttachmentTransformRules::KeepRelativeTransform);
	FirstPersonCameraComponent->SetRelativeRotation(FRotator::ZeroRotator);
	RefreshFirstPersonCrouchOffset();
	FirstPersonCameraComponent->bUsePawnControlRotation = true;
	FirstPersonCameraComponent->Activate(true);

	if (!bTrueFirstPersonConfigured)
	{
		bTrueFirstPersonConfigured = true;
		UE_LOG(
			LogBotanicus,
			Display,
			TEXT(
				"True FPS enforced on runtime pawn %s (class %s)."),
			*GetName(),
			*GetClass()->GetPathName());
	}
}

void ABotanicusCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{	
	// Set up action bindings
	if (UEnhancedInputComponent* EnhancedInputComponent = Cast<UEnhancedInputComponent>(PlayerInputComponent))
	{
		// Jumping
		EnhancedInputComponent->BindAction(JumpAction, ETriggerEvent::Started, this, &ABotanicusCharacter::DoJumpStart);
		EnhancedInputComponent->BindAction(JumpAction, ETriggerEvent::Completed, this, &ABotanicusCharacter::DoJumpEnd);

		// Moving
		EnhancedInputComponent->BindAction(MoveAction, ETriggerEvent::Triggered, this, &ABotanicusCharacter::MoveInput);

		// Looking/Aiming
		EnhancedInputComponent->BindAction(LookAction, ETriggerEvent::Triggered, this, &ABotanicusCharacter::LookInput);
		EnhancedInputComponent->BindAction(MouseLookAction, ETriggerEvent::Triggered, this, &ABotanicusCharacter::LookInput);

		// Botanicus is keyboard/mouse only. Binding E directly keeps the C++ foundation
		// usable before a dedicated Enhanced Input asset is authored in the editor.
		// UE 5.8 intentionally hides legacy key binding on UEnhancedInputComponent.
		// Binding through its UInputComponent base keeps this bootstrap key available
		// without requiring a binary Input Action asset.
		PlayerInputComponent->BindKey(
			EKeys::E,
			IE_Pressed,
			BotanicusInteractionComponent,
			&UBotanicusInteractionComponent::TryInteract);

		PlayerInputComponent->BindKey(EKeys::One, IE_Pressed, QuickBarComponent, &UBotanicusQuickBarComponent::SelectSlot1);
		PlayerInputComponent->BindKey(EKeys::Two, IE_Pressed, QuickBarComponent, &UBotanicusQuickBarComponent::SelectSlot2);
		PlayerInputComponent->BindKey(EKeys::Three, IE_Pressed, QuickBarComponent, &UBotanicusQuickBarComponent::SelectSlot3);
		PlayerInputComponent->BindKey(EKeys::Four, IE_Pressed, QuickBarComponent, &UBotanicusQuickBarComponent::SelectSlot4);
		PlayerInputComponent->BindKey(EKeys::Five, IE_Pressed, QuickBarComponent, &UBotanicusQuickBarComponent::SelectSlot5);
		PlayerInputComponent->BindKey(EKeys::Six, IE_Pressed, QuickBarComponent, &UBotanicusQuickBarComponent::SelectSlot6);
		PlayerInputComponent->BindKey(EKeys::Seven, IE_Pressed, QuickBarComponent, &UBotanicusQuickBarComponent::SelectSlot7);
		PlayerInputComponent->BindKey(EKeys::Eight, IE_Pressed, QuickBarComponent, &UBotanicusQuickBarComponent::SelectSlot8);
		PlayerInputComponent->BindKey(EKeys::Nine, IE_Pressed, QuickBarComponent, &UBotanicusQuickBarComponent::SelectSlot9);
		PlayerInputComponent->BindKey(EKeys::Zero, IE_Pressed, QuickBarComponent, &UBotanicusQuickBarComponent::SelectSlot10);
		PlayerInputComponent->BindKey(EKeys::MouseScrollUp, IE_Pressed, QuickBarComponent, &UBotanicusQuickBarComponent::SelectPreviousSlot);
		PlayerInputComponent->BindKey(EKeys::MouseScrollDown, IE_Pressed, QuickBarComponent, &UBotanicusQuickBarComponent::SelectNextSlot);
	}
	else
	{
		UE_LOG(LogBotanicus, Error, TEXT("'%s' Failed to find an Enhanced Input Component! This template is built to use the Enhanced Input system. If you intend to use the legacy system, then you will need to update this C++ file."), *GetNameSafe(this));
	}
}


void ABotanicusCharacter::MoveInput(const FInputActionValue& Value)
{
	// get the Vector2D move axis
	FVector2D MovementVector = Value.Get<FVector2D>();

	// pass the axis values to the move input
	DoMove(MovementVector.X, MovementVector.Y);

}

void ABotanicusCharacter::LookInput(const FInputActionValue& Value)
{
	// get the Vector2D look axis
	FVector2D LookAxisVector = Value.Get<FVector2D>();

	DoAim(LookAxisVector.X, LookAxisVector.Y);

}

void ABotanicusCharacter::DoAim(float Yaw, float Pitch)
{
	if (GetController())
	{
		AddControllerYawInput(Yaw);
		AddControllerPitchInput(Pitch);
	}
}

void ABotanicusCharacter::DoMove(float Right, float Forward)
{
	if (GetController())
	{
		if (IsRobotEmotePlaying())
		{
			if (FMath::IsNearlyZero(Forward))
				return;
			InterruptLocalRobotEmote();
			Right = 0.f;
		}
		AddMovementInput(GetActorRightVector(), Right);
		AddMovementInput(GetActorForwardVector(), Forward);
	}
}

void ABotanicusCharacter::DoJumpStart()
{
	Jump();
}

void ABotanicusCharacter::Jump()
{
	if (IsRobotEmotePlaying())
		InterruptLocalRobotEmote();
	if (!IsRobotEmotePlaying())
		Super::Jump();
}

void ABotanicusCharacter::DoJumpEnd()
{
	// pass StopJumping to the character
	StopJumping();
}
