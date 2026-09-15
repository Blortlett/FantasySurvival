// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "EquippableItemData.h"
#include "Sound/SoundBase.h"

#include "WandItemData.generated.h"

class UAttackTypeData;
class UNiagaraSystem;

/**
 * A wand or staff. Equippable, so the meshes, sockets, stance and montage all
 * come from the base and a wand is held and animated like any other item.
 *
 * What it adds is reach: which deliveries the player can get at while holding
 * it. It is never loaded — the runes that pay for a cast are spent out of the
 * backpack — so a wand has no state of its own and two players holding the same
 * wand are holding the same thing.
 *
 * Wands carry no damage or cooldown multipliers. A cast's damage is the rune's
 * number and nothing else, so two casts of the same element always land for the
 * same amount and a player who dies to one can say what killed them. Wands
 * differ by which attack types they grant, which is a difference a player can
 * see in kind rather than guess at in degree.
 */
UCLASS(BlueprintType)
class COOPSURVIVAL_API UWandItemData : public UEquippableItemData
{
	GENERATED_BODY()

public:
	// A click casts the selected rune through the selected attack type
	virtual void UsePrimary(APlayerCharacter* _User) override;

	// What this wand can do. The server checks a requested attack type against
	// this list before accepting it as the player's selection, so a wand that
	// grants only one delivery is the whole of the restriction.
	//
	// Every wand allows projectile in Phase 1, and every wand accepts every
	// rune — elements are inventory, not equipment.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Wand")
	TArray<TObjectPtr<UAttackTypeData>> AllowedAttackTypes;

	// Whether _AttackType is one this wand grants. Asked on the server when a
	// selection arrives, and safe to ask on a client that wants to grey out
	// what it cannot pick.
	UFUNCTION(BlueprintPure, Category = "Wand")
	bool AllowsAttackType(const UAttackTypeData* _AttackType) const;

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
