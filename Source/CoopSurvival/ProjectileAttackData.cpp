// Fill out your copyright notice in the Description page of Project Settings.


#include "ProjectileAttackData.h"

#include "PlayerCharacter.h"
#include "RuneItemData.h"
#include "SpellProjectile.h"

void UProjectileAttackData::Execute(APlayerCharacter* _Caster, URuneItemData* _Rune, float _ChargeSeconds)
{
	if (!IsValid(_Caster) || !IsValid(_Rune) || !ProjectileClass) { return; }

	UWorld* World = _Caster->GetWorld();
	if (!World) { return; }

	// Aimed off the caster's view rather than off the wand's muzzle. The
	// server's copy of the body lags the client's camera and the held mesh lags
	// the body, so a bolt launched down the mesh's forward vector goes
	// somewhere the player was not looking. GetBaseAimRotation is the rotation
	// the movement code already keeps in step between the two machines.
	const FRotator AimRotation = _Caster->GetBaseAimRotation();
	const FVector SpawnLocation = _Caster->GetPawnViewLocation() + (AimRotation.Vector() * SpawnDistance);

	FActorSpawnParameters SpawnParameters;
	SpawnParameters.Owner = _Caster;
	SpawnParameters.Instigator = _Caster;

	// The muzzle sits inside the caster's own capsule at close quarters, and a
	// bolt that refused to spawn there would make casting against a wall fail
	// silently. It ignores its caster once it exists, so letting it overlap on
	// the first frame costs nothing.
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	// Deferred so the rune's damage and colour are in place before the actor
	// first replicates — a bolt that finished spawning first would reach the
	// other machines white and be tinted a frame later.
	ASpellProjectile* Projectile = World->SpawnActorDeferred<ASpellProjectile>(
		ProjectileClass,
		FTransform(AimRotation, SpawnLocation),
		_Caster,
		_Caster,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn
	);

	if (!IsValid(Projectile)) { return; }

	Projectile->InitialiseFromCast(_Caster, _Rune, GetDamageMultiplier(_ChargeSeconds));

	Projectile->FinishSpawning(FTransform(AimRotation, SpawnLocation));
}
