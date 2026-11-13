// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "ItemDefinition.h"
#include "Sound/SoundBase.h"

#include "ConsumableItemData.generated.h"

/**
 * An item that is used up on the spot. Selecting its hotbar slot applies the
 * restore amounts below and takes one off the stack.
 *
 * Consumables are never held, so using one leaves the active hotbar slot alone
 * — eating an apple doesn't make you put your axe away.
 */
UCLASS(BlueprintType)
class COOPSURVIVAL_API UConsumableItemData : public UItemDefinition
{
	GENERATED_BODY()

public:
	// Added to the player's hunger. Zero means this item doesn't feed.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Consumable")
	float HungerRestore = 0.0f;

	// Total health this item restores, paid out evenly over HealDuration.
	// Zero means this item doesn't heal.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Consumable", meta = (ClampMin = "0.0"))
	float HealAmount = 0.0f;

	// Seconds the heal above is spread over. Zero heals it all at once.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Consumable", meta = (ClampMin = "0.0"))
	float HealDuration = 3.0f;

	// Played on every machine when this item is consumed
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Consumable")
	TObjectPtr<USoundBase> ConsumeSound;
};
