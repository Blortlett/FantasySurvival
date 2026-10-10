// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "ItemDefinition.h"

#include "RuneItemData.generated.h"

/**
 * An element's ammunition — fire, water, earth.
 *
 * A rune is an ordinary stackable inventory item. It inherits DisplayName,
 * Icon, MaxStackSize and ItemType from the base, so it sits in the backpack and
 * on the hotbar with nothing added. Spells are paid for out of the backpack in
 * the rune each spell names — see UAttackTypeData::CostRune.
 *
 * Everything a spell does is on the spell. What the rune carries is the
 * element's colour, which every spell paid for with it is tinted by, along with
 * the altar that makes it.
 */
UCLASS(BlueprintType)
class COOPSURVIVAL_API URuneItemData : public UItemDefinition
{
	GENERATED_BODY()

public:
	// Tints the projectile, its trail, its impact, the cast burst, the barrier
	// and the altar's glow while it makes this rune.
	//
	// This is the only thing separating one element from another in flight, so
	// it is the whole of a player's warning about what is coming at them. Pick
	// colours that stay apart against snow.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Rune")
	FLinearColor ElementColour = FLinearColor::White;
};
