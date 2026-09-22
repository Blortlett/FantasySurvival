// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "EquippableItemData.h"

#include "PlaceableItemData.generated.h"

class UPlaceableAsset;

/**
 * An item whose whole purpose is to become one thing standing in the world — a
 * campfire, a bed, a door, a key lock.
 *
 * Holding it puts the ghost up, exactly as holding the building plan does. The
 * placement component watches the hotbar and takes whichever kind of placeable
 * the held item names, so there is no deploy mode to toggle and no second
 * preview to maintain.
 *
 * It names a UPlaceableAsset rather than a deployable, which is what lets one
 * item type cover both halves of the split. A campfire item names a deployable
 * and free-places on the ground; a door item names a building piece and snaps
 * into a frame's socket. The solve already branches on which kind it got, so
 * neither needs its own item class.
 *
 * A direct pointer rather than a catalog index, unlike everything downstream of
 * here. The item asset is loaded whenever the item is in someone's hands, so the
 * pointer costs nothing; it is the *record* of a placed thing that has to name
 * it by index, because a save file cannot carry a pointer. The asset has to
 * appear in the catalog too, and placement is refused for one that does not.
 */
UCLASS(BlueprintType)
class COOPSURVIVAL_API UPlaceableItemData : public UEquippableItemData
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Placeable")
	TObjectPtr<UPlaceableAsset> Placeable;

	// Commits whatever the ghost is currently showing
	virtual void UsePrimary(APlayerCharacter* _User) override;
};
