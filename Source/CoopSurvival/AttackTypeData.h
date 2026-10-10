// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "CastMontageSet.h"
#include "Engine/DataAsset.h"

#include "AttackTypeData.generated.h"

class APlayerCharacter;
class UCameraShakeBase;
class UNiagaraSystem;
class URuneItemData;
class USoundBase;
class UTexture2D;

/**
 * What a cast sounds and feels like, on the caster's machine and on everyone
 * else's. Read by APlayerCharacter, never by the delivery itself.
 */
USTRUCT(BlueprintType)
struct FCastFeedback
{
	GENERATED_BODY()

	// Played on a cast that goes through, on every machine
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Feedback")
	TObjectPtr<USoundBase> CastSound;

	// Played at the caster's hands on a cast that is refused: no runes left, or
	// the cooldown still running. Heard by the caster alone, since a spell that
	// never happened is nobody else's business.
	//
	// This is the whole of the answer to "why did nothing happen", so a spell
	// without one leaves the player guessing.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Feedback")
	TObjectPtr<USoundBase> FizzleSound;

	// Burst in front of the caster's view on a cast, tinted with the spell's
	// colour
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Feedback")
	TObjectPtr<UNiagaraSystem> CastEffect;

	// Colour parameter on CastEffect that the spell's colour is written into.
	// Matches ASpellProjectile::ColourParameterName by default, so the burst and
	// the bolt that follows it are the same colour without either asset being
	// told about the other.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Feedback")
	FName ColourParameterName = "SpellColour";

	// Started on the caster's camera on every cast that goes through. Scaled by
	// the charge the cast was released at, from 1 for an uncharged cast to
	// FullChargeCastShakeScale for a full one.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Feedback")
	TSubclassOf<UCameraShakeBase> CastCameraShake;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Feedback")
	float FullChargeCastShakeScale = 2.5f;

	// Degrees the caster's view snaps wider on releasing a full charge, scaled
	// down for a partial one. Taken from wherever the wind-up's zoom had got
	// to, so the release reads as the squeeze letting go.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Feedback")
	float FullChargeFOVKick = 8.0f;

	// How fast the view settles back to its resting field of view after the
	// kick. Higher is snappier.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Feedback")
	float FOVRecoverSpeed = 10.0f;

	//
	// Charge feedback
	//
	// Runs while a delivery is winding up, off the sustain state every machine
	// already has. Sounds play on every machine within earshot, because they are
	// the tell for a charged spell about to fire. Camera effects play on the
	// caster's alone.

	// Looped for the whole wind-up, normally a MetaSound
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Charge Feedback")
	TObjectPtr<USoundBase> ChargeLoopSound;

	// Float input on ChargeLoopSound that the charge is written into each
	// frame, 0 at the press and 1 at a full charge
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Charge Feedback")
	FName ChargeAlphaParameterName = "ChargeAlpha";

	// Played once, the moment the charge is full
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Charge Feedback")
	TObjectPtr<USoundBase> ChargeReadySound;

	// Looped on top of ChargeLoopSound from the moment the charge is full until
	// the wind-up ends, so a held full charge sounds different from one still
	// filling
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Charge Feedback")
	TObjectPtr<USoundBase> ChargeReadyLoopSound;

	// Seconds ChargeReadyLoopSound takes to fade in from silence
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Charge Feedback")
	float ChargeReadyLoopFadeInSeconds = 0.15f;

	// Started on the caster's camera with the wind-up and stopped with it.
	// Authored as a shake of infinite duration at the strength a full charge
	// should have — its scale follows the square of the charge, so it is barely
	// there early on and builds towards the end.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Charge Feedback")
	TSubclassOf<UCameraShakeBase> ChargeCameraShake;

	// Played once on the caster's camera when the charge is full
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Charge Feedback")
	TSubclassOf<UCameraShakeBase> ChargeReadyCameraShake;

	// Degrees the caster's view closes in by at a full charge. The world's field
	// of view only — the first person meshes keep theirs, so the scene narrows
	// and the weapon in hand does not.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Charge Feedback")
	float ChargeFOVZoom = 6.0f;

	// Whether any sound, effect or shake is set. Numbers alone are not
	// feedback — every one of them has a default.
	bool IsAuthored() const;
};

/**
 * A spell: everything about one cast, in one asset.
 *
 * Which rune pays for it, how often it can go, how it animates and sounds, and
 * — in the subclasses — what it spawns and how hard it lands. Two weapons that
 * list the same asset cast exactly the same spell, so a spell that should look
 * or hit differently on a staff than on a wand is a second asset.
 *
 * Deliveries are subclasses overriding Execute rather than an enum read by a
 * switch, matching UEquippableItemData::UsePrimary. A new kind of spell
 * arrives as a new class with fields of its own, and nothing in the casting
 * path on APlayerCharacter is touched to let it in.
 */
UCLASS(BlueprintType, Abstract)
class COOPSURVIVAL_API UAttackTypeData : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	// What the spell radial shows for this spell
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Attack Type")
	FText DisplayName;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Attack Type")
	TSoftObjectPtr<UTexture2D> Icon;

	// The rune taken out of the backpack to pay for a cast. Its colour is the
	// spell's colour. Left empty, the spell can never be cast.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Attack Type")
	TObjectPtr<URuneItemData> CostRune;

	// How many of CostRune one cast takes. Total volume of fire is however many
	// the player is carrying divided by this — there is no mana pool behind it.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Attack Type", meta = (ClampMin = "1"))
	int32 RuneCost = 1;

	// Seconds between casts. Rate of fire is this and nothing else.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Attack Type")
	float Cooldown = 0.5f;

	// The colour everything this spell puts in the world is tinted with: the
	// element of the rune it costs, or white with no rune set.
	UFUNCTION(BlueprintPure, Category = "Attack Type")
	FLinearColor GetSpellColour() const;

	//
	// Animation and feedback
	//

	// How the caster's arms move through the cast. Left empty, the cast
	// animates from the weapon's own ActionMontage played once at the moment
	// it goes out — see APlayerCharacter::PlayCastMontage.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Animation")
	FCastMontageSet CastMontages;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Feedback", meta = (ShowOnlyInnerProperties))
	FCastFeedback Feedback;

	//
	// Delivery
	//

	// Does the casting: spawns the projectile, raises the shield. Everything
	// about the spell comes off this asset.
	//
	// _ChargeSeconds is how long the button was held before this fired, zero
	// for a delivery that goes off on the press. It is measured by the server
	// between Server_BeginCast and Server_EndCast and clamped to
	// GetMaxChargeSeconds, never reported by the client, for the same reason the
	// client names no spell: a client that could report its own charge could
	// report a full one instantly.
	//
	// Server only, and called only after APlayerCharacter has re-read the
	// weapon from its own state, re-checked the cooldown and spent the runes.
	// By the time this runs the cast has been paid for, so it has no refusing
	// left to do.
	virtual void Execute(APlayerCharacter* _Caster, float _ChargeSeconds) {}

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

	// Whether this delivery lasts from the press to the release rather than
	// being over on the frame it starts.
	//
	// A wind-up is sustained by definition, so charging answers this on its
	// own. A shield has to say so itself: it goes off on the press like an
	// instant delivery and then stands there, which is a difference nothing
	// else about it reveals.
	//
	// It is what decides whether the cast animation gets its held phases or a
	// single montage at the cast moment — see FCastMontageSet.
	virtual bool IsSustained() const { return GetMaxChargeSeconds() > 0.0f; }

	// Whether the cast waits for the Spell Cast notify in the wind-up instead
	// of going off on the press.
	//
	// A shield raised on the press arrives before the gesture that raises it.
	// With this set, the press starts the wind-up and the notify placed in it
	// is what spends the runes and casts, so the barrier and the animation
	// reaching for it land together.
	//
	// Only the press is deferred. A charged delivery already casts on the
	// release and has nothing to wait for, and a delivery with this set but no
	// notify authored never casts at all.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Attack Type")
	bool bCastOnAnimNotify = false;
};
