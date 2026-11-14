// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "AttackTypeData.h"

#include "ProjectileAttackData.generated.h"

class ASpellProjectile;

/**
 * A spell that throws a bolt.
 *
 * One asset per bolt a player can tell apart: Fire Bolt and Earth Bolt are two
 * of these, each naming its own projectile Blueprint and its own damage. What
 * the bolt looks like in flight lives on that Blueprint; how hard it lands, and
 * whether it splashes, lives here.
 */
UCLASS(BlueprintType)
class COOPSURVIVAL_API UProjectileAttackData : public UAttackTypeData
{
	GENERATED_BODY()

public:
	// Spawns one ProjectileClass down the caster's aim, carrying this spell's
	// damage and splash. Server only — see UAttackTypeData::Execute.
	virtual void Execute(APlayerCharacter* _Caster, float _ChargeSeconds) override;

	virtual bool RepeatsWhileHeld() const override { return bAutomatic; }

	// What a wind-up of _ChargeSeconds is worth, as a multiple of Damage. One
	// here: a bolt that cannot be charged lands for its Damage and nothing more,
	// so every cast of the spell lands for the same amount.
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

	//
	// Damage
	//

	// Taken off whatever the bolt hits directly, times the charge multiplier
	// for a spell that charges
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Damage", meta = (ClampMin = "0.0"))
	float Damage = 20.0f;

	// Whether the impact also hurts everything around it
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Damage")
	bool bSplash = false;

	// Centimetres from the impact that splash reaches, falling off to nothing
	// at the edge
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Damage", meta = (EditCondition = "bSplash", ClampMin = "0.0"))
	float SplashRadius = 300.0f;

	// Splash at the very centre, as a fraction of the direct hit's damage. The
	// actor hit directly takes the direct hit and no splash on top of it.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Damage", meta = (EditCondition = "bSplash", ClampMin = "0.0", ClampMax = "1.0"))
	float SplashDamageFraction = 0.5f;

	// What the caster takes of their own splash, as a fraction of what anyone
	// else standing there would. Above zero so a point blank blast has a price.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Damage", meta = (EditCondition = "bSplash", ClampMin = "0.0", ClampMax = "1.0"))
	float SelfSplashFraction = 0.5f;

	// Whether the splash also reaches building pieces. Off by default, so a
	// spell has to be authored as a raiding spell before it can hurt a base.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Damage", meta = (EditCondition = "bSplash"))
	bool bSplashDamagesStructures = false;

	// Splash on a building piece at the very centre, as a fraction of the direct
	// hit's damage. Separate from SplashDamageFraction so raiding is tuned
	// without changing what the same blast does to a player.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Damage", meta = (EditCondition = "bSplash && bSplashDamagesStructures", ClampMin = "0.0", ClampMax = "1.0"))
	float StructureSplashFraction = 0.5f;
};
