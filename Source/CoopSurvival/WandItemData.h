// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "CastMontageSet.h"
#include "EquippableItemData.h"
#include "MagicTypes.h"
#include "Sound/SoundBase.h"

#include "WandItemData.generated.h"

class UAttackTypeData;
class UCameraShakeBase;
class UNiagaraSystem;

/**
 * A wand or staff. Equippable, so the meshes, sockets, stance and montage all
 * come from the base and a wand is held and animated like any other item.
 *
 * What it adds is two abilities, one per mouse button: an offensive one on the
 * left and a utility one on the right. It is never loaded — the runes that pay
 * for a cast are spent out of the backpack — so a wand has no state of its own
 * and two players holding the same wand are holding the same thing.
 *
 * A staff is this class too. Everything that tells a staff from a wand lives in
 * the two attack types rather than here: hold-to-charge is a property of the
 * bolt, a 360 degree arc is a property of the shield. A staff class would add no
 * field and override no function.
 *
 * Wands carry no damage or cooldown multipliers. A cast's damage is the rune's
 * number and nothing else, so two casts of the same element always land for the
 * same amount and a player who dies to one can say what killed them. Wands
 * differ by which two abilities they grant, which is a difference a player can
 * see in kind rather than guess at in degree.
 */
UCLASS(BlueprintType)
class COOPSURVIVAL_API UWandItemData : public UEquippableItemData
{
	GENERATED_BODY()

public:
	// Left button: the offensive ability. The press casts, and the hold and the
	// release matter only for an ability that repeats or charges.
	virtual void UsePrimary(APlayerCharacter* _User) override;
	virtual void HoldPrimary(APlayerCharacter* _User) override;
	virtual void ReleasePrimary(APlayerCharacter* _User) override;

	// Right button: the utility ability, which lasts until the button comes up
	virtual void UseSecondary(APlayerCharacter* _User) override;
	virtual void ReleaseSecondary(APlayerCharacter* _User) override;

	// A wand with no utility ability authored leaves right click to the
	// sights, which is what every other equippable does with it
	virtual bool HasSecondaryUse() const override { return SecondaryAttackType != nullptr; }

	//
	// Abilities
	//

	// The two deliveries this weapon grants, one per button. Fixed rather than
	// chosen: what a weapon does is something a player learns once per weapon,
	// so there is no selection to make and nothing to validate a selection
	// against.
	//
	// Every wand accepts every rune — elements are inventory, not equipment.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Wand|Abilities")
	TObjectPtr<UAttackTypeData> PrimaryAttackType;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Wand|Abilities")
	TObjectPtr<UAttackTypeData> SecondaryAttackType;

	// Which ability a button press means. The server asks its own copy of the
	// equipped wand, so the slot is all a client's cast message has to carry.
	UFUNCTION(BlueprintPure, Category = "Wand")
	UAttackTypeData* GetAttackType(ECastSlot _Slot) const;

	//
	// Animation
	//

	// How this weapon is held through a cast that lasts — the staff's wind-up,
	// the shield being raised and lowered. One set per button, matching the two
	// abilities above.
	//
	// The animations are here rather than on the attack type because an attack
	// type is shared by every weapon that grants it and every element it can be
	// cast with, and an animation is neither of those things: a staff and a
	// wand raising the same shield are two poses on two different props. A
	// spell granted by two weapons is authored twice, because it looks
	// different in two hands.
	//
	// Left empty, the ability animates from the base ActionMontage played once
	// at the moment the cast goes out — see APlayerCharacter::BeginCastAnim.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Wand|Animation")
	FCastMontageSet PrimaryCastMontages;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Wand|Animation")
	FCastMontageSet SecondaryCastMontages;

	// Which set a button's cast animates from. Mirrors GetAttackType, so the
	// delivery and the animation for one press are looked up the same way.
	const FCastMontageSet& GetCastMontages(ECastSlot _Slot) const;

	//
	// Feedback
	//

	// Played on a cast that goes through, on every machine — the wand's own
	// noise rather than the element's.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Wand|Feedback")
	TObjectPtr<USoundBase> CastSound;

	// Played at the caster's hands on a cast that is refused: no runes left, or
	// the cooldown still running. Heard by the caster alone, since a spell that
	// never happened is nobody else's business.
	//
	// This is the whole of the answer to "why did nothing happen", so a wand
	// without one leaves the player guessing.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Wand|Feedback")
	TObjectPtr<USoundBase> FizzleSound;

	// Burst at the wand tip on a cast, tinted with the rune's colour
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Wand|Feedback")
	TObjectPtr<UNiagaraSystem> CastEffect;

	// Colour parameter on CastEffect that the rune's colour is written into.
	// Matches ASpellProjectile::ColourParameterName by default, so the burst at
	// the wand and the bolt that leaves it are the same colour without either
	// asset being told about the other.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Wand|Feedback")
	FName ColourParameterName = "SpellColour";

	// Started on the caster's camera on every cast that goes through. Scaled
	// by the charge the cast was released at, from 1 for an uncharged cast to
	// FullChargeCastShakeScale for a full one.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Wand|Feedback")
	TSubclassOf<UCameraShakeBase> CastCameraShake;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Wand|Feedback")
	float FullChargeCastShakeScale = 2.5f;

	// Degrees the caster's view snaps wider on releasing a full charge, scaled
	// down for a partial one. Taken from wherever the wind-up's zoom had got
	// to, so the release reads as the squeeze letting go.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Wand|Feedback")
	float FullChargeFOVKick = 8.0f;

	// How fast the view settles back to its resting field of view after the
	// kick. Higher is snappier.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Wand|Feedback")
	float FOVRecoverSpeed = 10.0f;

	//
	// Charge feedback
	//
	// Runs while a delivery is winding up, off the sustain state every machine
	// already has. Sounds play on every machine within earshot, because they
	// are the tell for a staff about to fire. Camera effects play on the
	// caster's alone.

	// Looped for the whole wind-up, normally a MetaSound
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Wand|Charge Feedback")
	TObjectPtr<USoundBase> ChargeLoopSound;

	// Float input on ChargeLoopSound that the charge is written into each
	// frame, 0 at the press and 1 at a full charge
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Wand|Charge Feedback")
	FName ChargeAlphaParameterName = "ChargeAlpha";

	// Played once, the moment the charge is full
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Wand|Charge Feedback")
	TObjectPtr<USoundBase> ChargeReadySound;

	// Looped on top of ChargeLoopSound from the moment the charge is full
	// until the wind-up ends, so a held full charge sounds different from one
	// still filling
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Wand|Charge Feedback")
	TObjectPtr<USoundBase> ChargeReadyLoopSound;

	// Seconds ChargeReadyLoopSound takes to fade in from silence
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Wand|Charge Feedback")
	float ChargeReadyLoopFadeInSeconds = 0.15f;

	// Started on the caster's camera with the wind-up and stopped with it.
	// Authored as a shake of infinite duration at the strength a full charge
	// should have — its scale follows the square of the charge, so it is
	// barely there early on and builds towards the end.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Wand|Charge Feedback")
	TSubclassOf<UCameraShakeBase> ChargeCameraShake;

	// Played once on the caster's camera when the charge is full
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Wand|Charge Feedback")
	TSubclassOf<UCameraShakeBase> ChargeReadyCameraShake;

	// Degrees the caster's view closes in by at a full charge. The world's
	// field of view only — the first person meshes keep theirs, so the scene
	// narrows and the staff in hand does not.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Wand|Charge Feedback")
	float ChargeFOVZoom = 6.0f;
};
