// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "EquippableItemData.h"

#include "DeployableItemData.generated.h"

class UDeployableAsset;

/**
 * The bed in the backpack — an item whose whole purpose is to become a thing
 * standing in the world.
 *
 * Holding it puts the ghost up, exactly as holding the building plan does. The
 * placement component watches the hotbar and takes whichever kind of placeable
 * the held item names, so there is no deploy mode to toggle and no second
 * preview to maintain.
 *
 * A direct pointer rather than a catalog index, unlike everything downstream of
 * here. The item asset is loaded whenever the item is in someone's hands, so the
 * pointer costs nothing; it is the *record* of a placed deployable that has to
 * name it by index, because a save file cannot carry a pointer. The asset has to
 * appear in the catalog too, and placement is refused for one that does not.
 */
UCLASS(BlueprintType)
class COOPSURVIVAL_API UDeployableItemData : public UEquippableItemData
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Deployable")
	TObjectPtr<UDeployableAsset> Deployable;

	// Commits whatever the ghost is currently showing
	virtual void UsePrimary(APlayerCharacter* _User) override;
};
