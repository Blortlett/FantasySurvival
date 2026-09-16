// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "EquippableItemData.h"

#include "HammerItemData.generated.h"

/**
 * The hammer — what upgrades a piece that is already standing.
 *
 * A click walks the piece under the cursor one rung up its asset's tier chain
 * and charges for the rung it landed on. It does not place anything and it
 * cannot reach a piece that was never built, so the plan and the hammer never
 * overlap: one decides what exists, the other decides what it is made of.
 *
 * The upgrade is asked for from the client and decided on the server, which
 * re-finds the target from its own trace rather than trusting the one it was
 * handed.
 */
UCLASS(BlueprintType)
class COOPSURVIVAL_API UHammerItemData : public UEquippableItemData
{
	GENERATED_BODY()

public:
	// How far in front of the camera the hammer reaches, in centimetres
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Hammer")
	float Reach = 300.0f;

	virtual void UsePrimary(APlayerCharacter* _User) override;
};
