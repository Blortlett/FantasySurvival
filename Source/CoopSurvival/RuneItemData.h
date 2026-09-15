// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "ItemDefinition.h"

#include "RuneItemData.generated.h"

/**
 * The payload half of a cast — fire, water, earth.
 *
 * A rune is an ordinary stackable inventory item. It inherits DisplayName,
 * Icon, MaxStackSize and ItemType from the base, so it sits in the backpack and
 * on the hotbar with nothing added, and it is spent out of the backpack on
 * every cast rather than loaded into the wand.
 *
 * What it carries is what an element *is*: a damage number and a colour. The
 * two combine with an attack type to make a spell, so three runes and three
 * attack types give nine behaviours out of six assets and a fourth element
 * works with every attack type the day it is authored.
 *
 * No status effects and no knockback. An element differs by number and colour
 * alone, so a player watching a projectile land can say what hit them and how
 * hard without being told.
 */
UCLASS(BlueprintType)
class COOPSURVIVAL_API URuneItemData : public UItemDefinition
{
	GENERATED_BODY()

public:
	// Taken off whatever the spell lands on. The attack type decides how the
	// damage is delivered; this is how much of it there is.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Rune")
	float Damage = 20.0f;

	// Tints the projectile, its trail and its impact effect.
	//
	// This is the only thing separating one element from another in flight, so
	// it is the whole of a player's warning about what is coming at them. Pick
	// colours that stay apart against snow.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Rune")
	FLinearColor ProjectileColour = FLinearColor::White;
};
