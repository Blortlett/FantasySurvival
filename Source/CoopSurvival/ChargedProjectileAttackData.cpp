// Fill out your copyright notice in the Description page of Project Settings.


#include "ChargedProjectileAttackData.h"

float UChargedProjectileAttackData::GetDamageMultiplier(float _ChargeSeconds) const
{
	// A window of zero width has no fractions in it. Everything that reaches
	// here has already cleared the minimum, so the whole window is a full
	// charge.
	const float ChargeWindow = MaxChargeSeconds - MinChargeSeconds;
	if (ChargeWindow <= 0.0f) { return FullChargeMultiplier; }

	const float Progress = FMath::Clamp((_ChargeSeconds - MinChargeSeconds) / ChargeWindow, 0.0f, 1.0f);

	return FMath::Lerp(1.0f, FullChargeMultiplier, Progress);
}
