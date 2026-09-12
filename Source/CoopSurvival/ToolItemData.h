// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "EquippableItemData.h"
#include "Sound/SoundBase.h"

#include "ToolItemData.generated.h"

/**
 * A held item that is swung at the world rather than fired — the axe today.
 *
 * Equippable, so the meshes, sockets and montages all come from the base. What
 * this adds is what a swing costs the thing it lands on, and the sounds that
 * sell the hit. Those used to sit on APlayerCharacter, which meant one damage
 * number and one set of sounds no matter what the player was holding.
 *
 * Being this class is what routes a click to SwingAxe — see
 * APlayerCharacter::UsePrimary.
 */
UCLASS(BlueprintType)
class COOPSURVIVAL_API UToolItemData : public UEquippableItemData
{
	GENERATED_BODY()

public:
	// Taken off a tree's health per landed swing
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Tool")
	float Damage = 25.0f;

	// How far in front of the camera the swing reaches, in centimetres
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Tool")
	float Reach = 60.0f;

	// Played on every swing, hit or miss
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Tool|Sounds")
	TObjectPtr<USoundBase> SwingSound;

	// Played when a swing lands on a tree that survives it
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Tool|Sounds")
	TObjectPtr<USoundBase> HitSound;

	// Played instead of HitSound on the swing that brings the tree down
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Tool|Sounds")
	TObjectPtr<USoundBase> FellingSound;
};
