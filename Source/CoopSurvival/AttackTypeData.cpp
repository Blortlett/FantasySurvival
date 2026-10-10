// Fill out your copyright notice in the Description page of Project Settings.


#include "AttackTypeData.h"

#include "RuneItemData.h"

bool FCastFeedback::IsAuthored() const
{
	return CastSound != nullptr
		|| FizzleSound != nullptr
		|| CastEffect != nullptr
		|| CastCameraShake != nullptr
		|| ChargeLoopSound != nullptr
		|| ChargeReadySound != nullptr
		|| ChargeReadyLoopSound != nullptr
		|| ChargeCameraShake != nullptr
		|| ChargeReadyCameraShake != nullptr;
}

FLinearColor UAttackTypeData::GetSpellColour() const
{
	return IsValid(CostRune) ? CostRune->ElementColour : FLinearColor::White;
}
