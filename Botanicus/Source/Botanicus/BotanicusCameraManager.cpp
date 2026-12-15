// Copyright Epic Games, Inc. All Rights Reserved.


#include "BotanicusCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "BotanicusCharacter.h"
#include "BotanicusLocalPlayer.h"
#include "BotanicusPlayerController.h"
#include "Environment/BotanicusGameplayPostProcessEffects.h"
#include "UObject/ConstructorHelpers.h"
#include "Visuals/BotanicusCartoonWorldSubsystem.h"

ABotanicusCameraManager::ABotanicusCameraManager()
{
	// set the min/max pitch
	ViewPitchMin = -70.0f;
	ViewPitchMax = 80.0f;

	static ConstructorHelpers::FObjectFinderOptional<UBotanicusGameplayPostProcessEffects> Catalog(
		TEXT("/Game/Botanicus/Data/PostProcess/DA_BotanicusGameplayPostProcessEffects.DA_BotanicusGameplayPostProcessEffects"));
	GameplayEffects = Catalog.Get();
}

void ABotanicusCameraManager::UpdateCamera(float DeltaTime)
{
	auto* Character = Cast<ABotanicusCharacter>(PCOwner ? PCOwner->GetPawn() : nullptr);
	const bool bLocalEmote = Character && Character->IsLocallyControlled() && Character->IsEmoteCameraInUse();
	if (bLocalEmote)
	{
		// Keep the cinematic view out of the engine's normal client camera updates.
		bShouldSendClientSideCameraUpdate = false;
	}
	Super::UpdateCamera(DeltaTime);

	if (bLocalEmote && GetViewTarget() == Character)
	{
		FPostProcessSettings DepthOfField;
		if (Character->BuildEmoteDepthOfField(GetCameraCacheView(), DeltaTime, DepthOfField))
			AddCachedPPBlend(DepthOfField, 1.f, VTBlendOrder_Override);
	}
	ApplyGameplayPostProcessEffects();
	if (auto* Controller = Cast<ABotanicusPlayerController>(PCOwner); Controller && Controller->IsLocalPlayerController())
	{
		if (const auto* LocalPlayer = Cast<UBotanicusLocalPlayer>(Controller->GetLocalPlayer()))
		{
			if (const auto* Cartoon = GetWorld()->GetSubsystem<UBotanicusCartoonWorldSubsystem>())
				Cartoon->ApplyToCamera(*this, *LocalPlayer, CartoonMID);
		}
		Controller->ApplyInteractionHighlightPostProcess(*this, DeltaTime);
	}
}
