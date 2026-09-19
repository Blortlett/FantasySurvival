// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "ProjectileAttackData.h"

#include "ChargedProjectileAttackData.generated.h"

/**
 * The bolt a staff throws: held to wind up, thrown on the release, and worth
 * more the longer it was held.
 *
 * Throws the same projectile as the wand's bolt through the same code — the
 * only difference is when the cast happens and what the rune's damage is
 * multiplied by on the way out.
 *
 * The wind-up is timed by the server between Server_BeginCast and
 * Server_EndCast and clamped to MaxChargeSeconds. Nothing about the charge
 * comes off the client, which is the same rule that keeps a client from naming
 * its own spell: one that could report how long it had charged could report a
 * full charge on the frame it started.
 *
 * A charge is allowed to change damage where a wand is not. A wand's multiplier
 * would be a hidden property of equipment, and two casts of one element landing
 * for different amounts would leave a player unable to say what killed them. A
 * charge is something the player did, on purpose, watching it happen — so it
 * stays legible only while it stays visible, and the wind-up effect growing
 * with the charge is part of the mechanic rather than decoration on it.
 */
UCLASS(BlueprintType)
class COOPSURVIVAL_API UChargedProjectileAttackData : public UProjectileAttackData
{
	GENERATED_BODY()

public:
	virtual float GetMaxChargeSeconds() const override { return MaxChargeSeconds; }
	virtual float GetMinChargeSeconds() const override { return MinChargeSeconds; }

	// Scales from 1 at the minimum charge to FullChargeMultiplier at the
	// maximum, so every fraction of a wind-up is worth something and the
	// difference between a short hold and a long one is one a player can feel.
	virtual float GetDamageMultiplier(float _ChargeSeconds) const override;

	// A charged bolt is thrown by the release and never by the press, so
	// holding the button is the wind-up rather than a second bolt
	virtual bool RepeatsWhileHeld() const override { return false; }

	//
	// The wind-up
	//

	// How long a full charge takes. Holding past this is worth exactly a full
	// charge — the server clamps to it — so there is no reward for holding a
	// staff out indefinitely.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Charged Projectile")
	float MaxChargeSeconds = 1.5f;

	// The shortest wind-up worth throwing. A release below this spends no runes
	// and throws nothing, so a staff cannot be clicked like a wand.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Charged Projectile")
	float MinChargeSeconds = 0.25f;

	// What the rune's damage is multiplied by at a full charge. At the minimum
	// charge the multiplier is 1, which is the rune's own number and the same
	// bolt a wand throws.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Charged Projectile")
	float FullChargeMultiplier = 3.0f;
};
