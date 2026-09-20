// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "AttackTypeData.h"

#include "ShieldAttackData.generated.h"

class AShieldBarrier;

/**
 * The delivery that puts a barrier up: the utility ability both a wand and a
 * staff carry on the right button.
 *
 * Raised on the press and held until the release, so it is a delivery with a
 * standing half — the one thing OnRelease exists for. The runes are spent once,
 * when it goes up, rather than drained while it stands: a cost a player pays in
 * one go is one they can decide about, where a drain is one they discover by
 * running out.
 *
 * A wand and a staff differ here by ArcDegrees and nothing else. 90 degrees and
 * 360 degrees are two assets of this one class, because what changes between
 * them is a number rather than a behaviour.
 */
UCLASS(BlueprintType)
class COOPSURVIVAL_API UShieldAttackData : public UAttackTypeData
{
	GENERATED_BODY()

public:
	// Puts one BarrierClass up on the caster, tinted with the rune's colour.
	// Server only — see UAttackTypeData::Execute.
	virtual void Execute(APlayerCharacter* _Caster, URuneItemData* _Rune, float _ChargeSeconds) override;

	// Takes down whichever barrier this ability raised, leaving anything else
	// attached to the caster alone.
	virtual void OnRelease(APlayerCharacter* _Caster) override;

	// Raised on the press and held until the release, which is the standing
	// half nothing about an instant delivery has
	virtual bool IsSustained() const override { return true; }

	// The barrier. A Blueprint subclass of AShieldBarrier carries the radius,
	// the mesh and the effect; this names which one.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Shield Attack")
	TSubclassOf<AShieldBarrier> BarrierClass;

	// How much of the way around the caster the barrier covers, centred on the
	// direction they are facing. 360 covers everything and never has to be
	// aimed; anything less has a back to get around.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Shield Attack", meta = (ClampMin = "0.0", ClampMax = "360.0"))
	float ArcDegrees = 360.0f;

	// The longest it can stand without being re-cast, in seconds. It comes down
	// on the release, on death and on putting the weapon away as well — this is
	// only the cap on a player who does none of those.
	//
	// The only copy of this number. The animation holding its loop is ended by
	// the barrier saying it finished rather than by a duration of its own, so
	// there is nothing here for a second one to drift away from.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Shield Attack")
	float MaxDurationSeconds = 8.0f;

private:
	// Takes down whichever barriers this ability raised on _Caster.
	//
	// _bNotifyCaster is what tells them the ability is over, so it is false for
	// a re-cast replacing a barrier with another one: the button is still down
	// and the cast standing on it has not ended.
	void LowerBarriers(APlayerCharacter* _Caster, bool _bNotifyCaster) const;
};
