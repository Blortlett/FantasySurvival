// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"

#include "AttackTypeData.generated.h"

class APlayerCharacter;
class URuneItemData;

/**
 * The delivery half of a cast — projectile now, beam and shield later.
 *
 * A cast is a rune and an attack type chosen on the fly: the rune says what the
 * spell is made of, this says what shape it arrives in. The two are separate
 * assets so the combinations multiply — a new element works with every delivery
 * already authored, and a new delivery works with every element.
 *
 * Deliveries are subclasses overriding Execute rather than an enum read by a
 * switch, matching UEquippableItemData::UsePrimary. Beam and shield then arrive
 * as new classes with new fields of their own, and nothing in the casting path
 * on APlayerCharacter is touched to let them in.
 */
UCLASS(BlueprintType, Abstract)
class COOPSURVIVAL_API UAttackTypeData : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	// Named and pictured for the Phase 2 selection radial. Nothing reads either
	// while the selection is driven by debug keys.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Attack Type")
	FText DisplayName;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Attack Type")
	TSoftObjectPtr<UTexture2D> Icon;

	// Runes taken out of the backpack per cast, of whichever element is
	// selected. Total volume of fire is however many runes the player is
	// carrying divided by this — there is no mana pool behind it.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Attack Type")
	int32 RuneCost = 1;

	// Seconds between casts. Rate of fire is this and nothing else.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Attack Type")
	float Cooldown = 0.5f;

	// Does the casting: spawns the projectile, opens the beam, raises the
	// shield. Damage and colour come off _Rune, everything about the shape of
	// the delivery comes off this asset.
	//
	// _ChargeSeconds is how long the button was held before this fired, zero
	// for a delivery that goes off on the press. It is measured by the server
	// between Server_BeginCast and Server_EndCast and clamped to
	// GetMaxChargeSeconds, never reported by the client, for the same reason
	// the client names no spell: a client that could report its own charge
	// could report a full one instantly.
	//
	// Server only, and called only after APlayerCharacter has re-read the
	// weapon from its own state, re-checked the cooldown and spent the runes.
	// By the time this runs the cast has been paid for, so it has no refusing
	// left to do.
	virtual void Execute(APlayerCharacter* _Caster, URuneItemData* _Rune, float _ChargeSeconds) {}

	// The button coming back up, for a delivery that was still going. A shield
	// comes down here. Server only, and it is called on every release whether
	// or not anything was cast, so a delivery with no standing state ignores
	// it.
	virtual void OnRelease(APlayerCharacter* _Caster) {}

	//
	// How the button drives it
	//

	// Whether holding the button keeps casting. The Cooldown above then sets
	// the rate and nothing else does, so automatic fire needs no timing of its
	// own — it is the single-shot path asked again every frame, refused until
	// the cooldown has run.
	virtual bool RepeatsWhileHeld() const { return false; }

	// Seconds of wind-up this delivery can be charged for, and the clamp on
	// what a charge is worth.
	//
	// Zero means the delivery fires on the press and the release only reaches
	// OnRelease. Above zero means the press starts a wind-up that costs
	// nothing, and the release is what spends the runes and casts.
	//
	// A delivery cannot both repeat and charge: holding the button is the
	// input for each, so RepeatsWhileHeld is ignored while this is above zero.
	virtual float GetMaxChargeSeconds() const { return 0.0f; }

	// The shortest wind-up worth throwing. A release below this spends nothing
	// and casts nothing, so a charged delivery cannot be tapped like an instant
	// one. Meaningless while GetMaxChargeSeconds is zero.
	virtual float GetMinChargeSeconds() const { return 0.0f; }
};
