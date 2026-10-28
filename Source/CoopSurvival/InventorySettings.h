// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"

#include "InventorySettings.generated.h"

/**
 * Project-wide tuning for moving items around by hand, under Project Settings →
 * Game → Inventory: dropping a stack on the ground, and right-click quick-moves.
 *
 * See Docs/SlicePolishPass1.md.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Inventory"))
class COOPSURVIVAL_API UInventorySettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	static const UInventorySettings& Get() { return *GetDefault<UInventorySettings>(); }

	// Slots in a bag made by dropping a stack. More than one, so the next few
	// drops a player makes in the same spot go into the same bag rather than
	// each standing up a replicated actor of its own.
	UPROPERTY(EditAnywhere, Config, Category = "Dropping", meta = (ClampMin = "1"))
	int32 DroppedBagSlots = 12;

	// How far from a player's feet the last bag they dropped can be and still
	// take their next drop, in uu
	UPROPERTY(EditAnywhere, Config, Category = "Dropping", meta = (ClampMin = "0"))
	float DropMergeRadius = 300.0f;

	// Seconds between right-clicking an item and it moving. Closing the panel
	// in that time cancels the move.
	UPROPERTY(EditAnywhere, Config, Category = "Quick Move", meta = (ClampMin = "0"))
	float QuickMoveSeconds = 0.5f;
};
