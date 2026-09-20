// Fill out your copyright notice in the Description page of Project Settings.


#include "ShieldAttackData.h"

#include "PlayerCharacter.h"
#include "RuneItemData.h"
#include "ShieldBarrier.h"

void UShieldAttackData::Execute(APlayerCharacter* _Caster, URuneItemData* _Rune, float _ChargeSeconds)
{
	if (!IsValid(_Caster) || !IsValid(_Rune) || !BarrierClass) { return; }

	UWorld* World = _Caster->GetWorld();
	if (!World) { return; }

	// A second press while one is already standing re-casts rather than
	// stacking: the runes for the first are already spent, and two barriers in
	// the same place would be one a player cannot see the edge of.
	//
	// The caster is not told, because from their side nothing ended — the
	// button is still down and the barrier in front of them is still there.
	LowerBarriers(_Caster, /*bNotifyCaster=*/ false);

	// Deferred so the arc and the colour are in place before the actor first
	// replicates — a barrier that finished spawning first would reach the other
	// machines white and facing nowhere, and be corrected a frame later.
	AShieldBarrier* Barrier = World->SpawnActorDeferred<AShieldBarrier>(
		BarrierClass,
		_Caster->GetActorTransform(),
		_Caster,
		_Caster,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn
	);

	if (!IsValid(Barrier)) { return; }

	Barrier->InitialiseFromCast(_Caster, _Rune, this, ArcDegrees, MaxDurationSeconds);

	Barrier->FinishSpawning(_Caster->GetActorTransform());

	// Attached rather than moved each frame, so the arc turns with the body it
	// is protecting and the barrier follows without a tick of its own to do it.
	Barrier->AttachToActor(_Caster, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
}

void UShieldAttackData::OnRelease(APlayerCharacter* _Caster)
{
	LowerBarriers(_Caster, /*bNotifyCaster=*/ true);
}

void UShieldAttackData::LowerBarriers(APlayerCharacter* _Caster, bool _bNotifyCaster) const
{
	if (!IsValid(_Caster)) { return; }

	// The caster's attached actors are where the barrier is, rather than a
	// pointer kept here: this asset is shared by everyone holding the weapon,
	// so it cannot hold one player's barrier.
	TArray<AActor*> AttachedActors;
	_Caster->GetAttachedActors(AttachedActors);

	for (AActor* Attached : AttachedActors)
	{
		AShieldBarrier* Barrier = Cast<AShieldBarrier>(Attached);

		// Only the ones this ability raised. Another barrier on the same player
		// belongs to whichever ability put it there.
		if (IsValid(Barrier) && Barrier->GetSourceAttackType() == this)
		{
			Barrier->Lower(_bNotifyCaster);
		}
	}
}
