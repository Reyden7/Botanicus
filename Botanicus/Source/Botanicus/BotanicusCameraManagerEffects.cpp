#include "BotanicusCameraManager.h"
#include "BotanicusLocalPlayer.h"

#include "Curves/CurveFloat.h"
#include "Environment/BotanicusGameplayPostProcessEffects.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
	const FBotanicusVisualPreferences& VisualPreferences(const APlayerController* Controller)
	{
		if (const auto* Player = Cast<UBotanicusLocalPlayer>(Controller ? Controller->GetLocalPlayer() : nullptr))
			return Player->GetVisualPreferences();

		static const FBotanicusVisualPreferences Defaults;
		return Defaults;
	}

	float EffectDuration(const FBotanicusGameplayPostProcessEffect& Effect)
	{
		return FMath::Max(0.f, Effect.FadeIn) + FMath::Max(0.f, Effect.Hold) + FMath::Max(0.f, Effect.FadeOut);
	}

	float Ease(const FBotanicusGameplayPostProcessEffect& Effect, float Alpha)
	{
		if (Alpha <= 0.f || Alpha >= 1.f)
			return FMath::Clamp(Alpha, 0.f, 1.f);

		return Effect.IntensityCurve ? FMath::Clamp(Effect.IntensityCurve->GetFloatValue(Alpha), 0.f, 1.f)
			: FMath::SmoothStep(0.f, 1.f, Alpha);
	}

	float Envelope(const FBotanicusGameplayPostProcessEffect& Effect, float Age, float EntryAlpha)
	{
		const float FadeIn = FMath::Max(0.f, Effect.FadeIn);
		const float ReleaseAt = FadeIn + FMath::Max(0.f, Effect.Hold);
		if (Age < FadeIn)
			return FMath::Lerp(EntryAlpha, 1.f, Ease(Effect, Age / FadeIn));
		if (Age < ReleaseAt)
			return 1.f;
		return Effect.FadeOut > 0.f ? 1.f - Ease(Effect, (Age - ReleaseAt) / Effect.FadeOut) : 0.f;
	}
}

void ABotanicusCameraManager::SetGameplayPostProcessIntensity(float Intensity)
{
	GameplayPostProcessIntensity = FMath::Clamp(Intensity, 0.f, 1.f);
	if (GameplayPostProcessIntensity <= 0.f)
		ClearGameplayPostProcessEffects();
}

void ABotanicusCameraManager::ClearGameplayPostProcessEffects()
{
	ActiveGameplayEffects.Reset();
	EffectPawn.Reset();
	EffectWorld.Reset();
}

void ABotanicusCameraManager::PlayGameplayPostProcessEffect(FName EffectId)
{
	if (!PCOwner || !PCOwner->IsLocalPlayerController() || GameplayPostProcessIntensity <= 0.f ||
		VisualPreferences(PCOwner).GameplayEffects <= 0.f ||
		!IsValid(PCOwner->GetPawn()) || !GetWorld() || !GameplayEffects)
		return;

	const auto* Effect = GameplayEffects->Effects.Find(EffectId);
	if (!Effect || Effect->Intensity <= 0.f || EffectDuration(*Effect) <= 0.f)
		return;

	if (EffectPawn.Get() != PCOwner->GetPawn() || EffectWorld.Get() != GetWorld())
	{
		ClearGameplayPostProcessEffects();
		EffectPawn = PCOwner->GetPawn();
		EffectWorld = GetWorld();
	}

	const double Now = GetWorld()->GetRealTimeSeconds();
	auto* Current = ActiveGameplayEffects.FindByPredicate([EffectId](const FActiveGameplayEffect& Entry)
	{
		return Entry.Id == EffectId;
	});
	if (!Current)
	{
		ActiveGameplayEffects.Add({EffectId, Now, 0.f});
		return;
	}

	const float Age = FMath::Max(0., Now - Current->StartedAt);
	const bool bActive = Age < EffectDuration(*Effect);
	if (bActive && Effect->Retrigger == EBotanicusPostProcessRetrigger::IgnoreWhileActive)
		return;

	const float EntryAlpha = bActive && Effect->Retrigger == EBotanicusPostProcessRetrigger::Refresh
		? Envelope(*Effect, Age, Current->EntryAlpha) : 0.f;
	*Current = {EffectId, Now, EntryAlpha};
}

void ABotanicusCameraManager::ApplyGameplayPostProcessEffects()
{
	if (ActiveGameplayEffects.IsEmpty())
		return;

	if (!PCOwner || !IsValid(PCOwner->GetPawn()) || PCOwner->GetPawn() != EffectPawn.Get() ||
		GetWorld() != EffectWorld.Get() || !GameplayEffects || GameplayPostProcessIntensity <= 0.f ||
		VisualPreferences(PCOwner).GameplayEffects <= 0.f)
	{
		ClearGameplayPostProcessEffects();
		return;
	}

	const double Now = GetWorld()->GetRealTimeSeconds();
	ActiveGameplayEffects.RemoveAll([this, Now](const FActiveGameplayEffect& Entry)
	{
		const auto* Effect = GameplayEffects->Effects.Find(Entry.Id);
		return !Effect || Now - Entry.StartedAt >= EffectDuration(*Effect);
	});

	const FBotanicusGameplayPostProcessEffect* Selected = nullptr;
	double Latest = 0.;
	float Weight = 0.f;
	for (const auto& Entry : ActiveGameplayEffects)
	{
		const auto& Effect = GameplayEffects->Effects.FindChecked(Entry.Id);
		const float Alpha = Envelope(Effect, FMath::Max(0., Now - Entry.StartedAt), Entry.EntryAlpha);
		const float Candidate = FMath::Clamp(Effect.Intensity, 0.f, 1.f) * Alpha * GameplayPostProcessIntensity *
			VisualPreferences(PCOwner).GameplayEffects;
		if (Candidate > 0.f && (!Selected || Effect.Priority > Selected->Priority ||
			(Effect.Priority == Selected->Priority && Entry.StartedAt >= Latest)))
		{
			Selected = &Effect;
			Latest = Entry.StartedAt;
			Weight = Candidate;
		}
	}
	if (!Selected)
		return;

	if (Selected->bUseNativeOverrides)
	{
		FPostProcessSettings Overrides = Selected->NativeOverrides;
		AddCachedPPBlend(Overrides, Weight, VTBlendOrder_Override);
	}

	const float Opacity = VisualPreferences(PCOwner).bVignette ? FMath::Clamp(Selected->EdgeOpacity, 0.f, 1.f) * Weight : 0.f;
	const float Saturation = FMath::Lerp(1.f, FMath::Clamp(Selected->SaturationMultiplier, 0.f, 2.f), Weight);
	if (!GameplayEffects->EdgeMaterial || (Opacity <= UE_SMALL_NUMBER && FMath::IsNearlyEqual(Saturation, 1.f)))
		return;

	if (!GameplayEdgeMID)
		GameplayEdgeMID = UMaterialInstanceDynamic::Create(GameplayEffects->EdgeMaterial, this);
	if (!GameplayEdgeMID)
		return;

	GameplayEdgeMID->SetVectorParameterValue(TEXT("EdgeColor"), Selected->EdgeColor);
	GameplayEdgeMID->SetScalarParameterValue(TEXT("EdgeOpacity"), Opacity);
	GameplayEdgeMID->SetScalarParameterValue(TEXT("EdgeStart"), Selected->EdgeStart);
	GameplayEdgeMID->SetScalarParameterValue(TEXT("EdgeEnd"), Selected->EdgeEnd);
	GameplayEdgeMID->SetScalarParameterValue(TEXT("SaturationMultiplier"), Saturation);

	FPostProcessSettings Overlay;
	Overlay.AddBlendable(GameplayEdgeMID, 1.f);
	AddCachedPPBlend(Overlay, 1.f, VTBlendOrder_Override);
}
