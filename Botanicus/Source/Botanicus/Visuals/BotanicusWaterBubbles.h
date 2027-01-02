#pragma once

#include "NiagaraComponent.h"

namespace BotanicusWaterBubbles
{
	inline constexpr float Gravity = 980.f;
	inline constexpr float Drag = 0.15f;
	inline const FName SpawnRate(TEXT("User.SpawnRate"));
	inline const FName Lifetime(TEXT("User.Lifetime"));
	inline const FName Speed(TEXT("User.Speed"));
	inline const FName Direction(TEXT("User.Direction"));

	inline void Update(UNiagaraComponent& Bubbles, const FVector& Target, float Flight, float Rate)
	{
		// Invert Niagara's constant-drag integration to land the centre of the cone on the target.
		const double Travel = (1. - FMath::Exp(-Flight * static_cast<double>(Drag))) / Drag;
		const FVector TerminalVelocity(0., 0., -Gravity / Drag);
		const FVector Velocity = (Target - Bubbles.GetComponentLocation()
			- TerminalVelocity * (Flight - Travel)) / Travel;
		Bubbles.SetVariableFloat(SpawnRate, Rate);
		Bubbles.SetVariableFloat(Lifetime, Flight);
		Bubbles.SetVariableFloat(Speed, Velocity.Size());
		Bubbles.SetVariableVec3(Direction, Velocity.GetSafeNormal(UE_SMALL_NUMBER, FVector::DownVector));
		if (!Bubbles.IsActive())
			Bubbles.Activate(true);
	}
}
