// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "EquippableItemData.h"
#include "GameplayTagContainer.h"

#include "BuildingPlanItemData.generated.h"

class UBuildingPieceAsset;
class UTexture2D;

/**
 * One ring of the building menu, as authored on the plan.
 *
 * The plan lists these in the order the rings should appear; the pieces
 * themselves carry only a category tag, so adding a piece to an existing ring
 * means tagging it and nothing else.
 */
USTRUCT(BlueprintType)
struct FBuildPlanCategory
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Category", meta = (Categories = "Build.Category"))
	FGameplayTag Category;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Category")
	FText DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Category")
	TSoftObjectPtr<UTexture2D> Icon;
};

/**
 * One ring as handed to the widget, with its pieces gathered into it.
 *
 * Built on demand rather than stored. What the menu shows depends on what the
 * player is holding, so there is nothing here worth keeping between openings.
 */
USTRUCT(BlueprintType)
struct FBuildMenuCategory
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Menu")
	FGameplayTag Category;

	UPROPERTY(BlueprintReadOnly, Category = "Menu")
	FText DisplayName;

	UPROPERTY(BlueprintReadOnly, Category = "Menu")
	TSoftObjectPtr<UTexture2D> Icon;

	UPROPERTY(BlueprintReadOnly, Category = "Menu")
	TArray<TObjectPtr<UBuildingPieceAsset>> Pieces;
};

/**
 * The building plan — what a player holds to put new pieces down.
 *
 * Holding it is what puts the ghost up: the placement component watches the
 * hotbar and enters placement mode when a plan becomes the held item, so there
 * is no separate build mode to toggle and no way to be in one without holding
 * the tool for it.
 *
 * Which piece is currently selected lives on the player's placement component,
 * not here. A data asset is one shared object that every player on the server is
 * looking at, so anything per-player stored on it would be sixty-four people
 * fighting over one integer.
 *
 * Everything the plan places arrives at tier zero. Upgrading is the hammer's
 * job, which is what makes twig the thing you throw up in a hurry and stone the
 * thing you pay for afterwards.
 */
UCLASS(BlueprintType)
class COOPSURVIVAL_API UBuildingPlanItemData : public UEquippableItemData
{
	GENERATED_BODY()

public:
	// Pieces this plan can put down. Each has to be in the building catalog
	// too — the catalog is what the network and the save file name a piece by,
	// and the placement is refused for anything missing from it.
	//
	// Order here is the order within a ring. Which ring a piece lands in comes
	// from its own Category tag.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Building Plan")
	TArray<TObjectPtr<UBuildingPieceAsset>> Pieces;

	// Ring order for the menu. A piece whose category is not listed here still
	// appears, in a trailing group — forgiving while a kit is being authored,
	// and visible rather than silently sorted last.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Building Plan")
	TArray<FBuildPlanCategory> Categories;

	// Commits whatever the ghost is currently showing
	virtual void UsePrimary(APlayerCharacter* _User) override;
};
