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
	// Server only, and called only after APlayerCharacter::Server_CastSpell has
	// re-read the selection from its own state, re-checked the cooldown and
	// spent the runes. By the time this runs the cast has been paid for, so it
	// has no refusing left to do.
	virtual void Execute(APlayerCharacter* _Caster, URuneItemData* _Rune) {}
};
