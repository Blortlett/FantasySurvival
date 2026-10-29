// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"

#include "InventorySettings.generated.h"

class AItemPickup;
class UStaticMesh;

/**
 * Project-wide tuning for moving items around by hand, under Project Settings →
 * Game → Inventory: dropping a stack on the ground as a pickup, and right-click
 * quick-moves.
 *
 * See Docs/SlicePolishPass1.md and Docs/WorldPickupPlan.md.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Inventory"))
class COOPSURVIVAL_API UInventorySettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	static const UInventorySettings& Get() { return *GetDefault<UInventorySettings>(); }

	// What a dropped stack becomes. Assign BP_ItemPickup.
	UPROPERTY(EditAnywhere, Config, Category = "Dropping")
	TSoftClassPtr<AItemPickup> PickupClass;

	// Shown for an item with no mesh of its own to lie on the ground as
	UPROPERTY(EditAnywhere, Config, Category = "Dropping")
	TSoftObjectPtr<UStaticMesh> PickupFallbackMesh;

	// How far from where a drop lands a pickup of the same item can be and still
	// take it, in uu. Keeps a player emptying their pockets in one spot to one
	// actor per item rather than one per drop.
	UPROPERTY(EditAnywhere, Config, Category = "Dropping", meta = (ClampMin = "0"))
	float DropMergeRadius = 150.0f;

	// Speed a drop leaves the player's hands at, along their view, in uu/s
	UPROPERTY(EditAnywhere, Config, Category = "Dropping", meta = (ClampMin = "0"))
	float ThrowSpeed = 450.0f;

	// Extra upward speed added to the throw, in uu/s, so a drop looked at
	// straight ahead still arcs rather than flying flat
	UPROPERTY(EditAnywhere, Config, Category = "Dropping", meta = (ClampMin = "0"))
	float ThrowLift = 200.0f;

	// Seconds a pickup nobody has taken stays in the world, or forever at zero
	UPROPERTY(EditAnywhere, Config, Category = "Dropping", meta = (ClampMin = "0"))
	float PickupLifetime = 300.0f;

	// How far away a pickup is still replicated to a player, in uu
	UPROPERTY(EditAnywhere, Config, Category = "Dropping", meta = (ClampMin = "0"))
	float PickupNetCullDistance = 5000.0f;

	// Seconds between right-clicking an item and it moving. Closing the panel
	// in that time cancels the move.
	UPROPERTY(EditAnywhere, Config, Category = "Quick Move", meta = (ClampMin = "0"))
	float QuickMoveSeconds = 0.5f;
};
