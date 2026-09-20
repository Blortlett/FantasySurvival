// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "CastMontageSet.h"
#include "EquippableItemData.h"
#include "MagicTypes.h"
#include "Sound/SoundBase.h"

#include "WandItemData.generated.h"

class UAttackTypeData;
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
};
