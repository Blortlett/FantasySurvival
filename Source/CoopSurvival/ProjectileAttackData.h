// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "AttackTypeData.h"

#include "ProjectileAttackData.generated.h"

class ASpellProjectile;

/**
 * The delivery that throws a bolt: the first attack type, and the only one in
 * Phase 1.
 *
 * Holds no element of its own. Which projectile class is thrown is authored
 * here, what it does when it lands comes off the rune the cast was paid for
 * with, so one asset serves every element there will ever be.
 */
UCLASS(BlueprintType)
class COOPSURVIVAL_API UProjectileAttackData : public UAttackTypeData
{
	GENERATED_BODY()

public:
	// Spawns one ProjectileClass down the caster's aim, carrying the rune's
	// damage and colour. Server only — see UAttackTypeData::Execute.
	virtual void Execute(APlayerCharacter* _Caster, URuneItemData* _Rune, float _ChargeSeconds) override;

	virtual bool RepeatsWhileHeld() const override { return bAutomatic; }

	// What a wind-up of _ChargeSeconds is worth, as a multiple of the rune's
	// damage. One here: a bolt that cannot be charged is worth the rune and
	// nothing more, so every cast of an element lands for the same amount.
	virtual float GetDamageMultiplier(float _ChargeSeconds) const { return 1.0f; }

	// The bolt. A Blueprint subclass of ASpellProjectile carries the speed,
	// lifetime, mesh and effects; this names which one.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Projectile Attack")
	TSubclassOf<ASpellProjectile> ProjectileClass;

	// How far in front of the caster's eye the bolt starts, in centimetres.
	//
	// Far enough out to clear the player's own capsule and the wand in their
	// hands. The bolt ignores its caster, so this is about where the spell
	// appears to leave from rather than about what it would otherwise hit.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Projectile Attack")
	float SpawnDistance = 80.0f;

	// Whether holding the button keeps throwing bolts. Cooldown is the whole of
	// the rate of fire, so a wand firing on automatic and one firing on single
	// clicks land the same number of bolts per second when the player clicks
	// fast enough.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Projectile Attack")
	bool bAutomatic = false;
};
