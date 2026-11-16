// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "PlaceableAsset.h"
#include "BuildingTypes.h"

#include "DeployableAsset.generated.h"

class AActor;
class UStaticMesh;

/**
 * Something the player puts down from the hotbar that is not part of the base —
 * a bed, a campfire, a workbench.
 *
 * The other half of UPlaceableAsset. Where a building piece snaps to sockets,
 * carries load and upgrades through tiers, a deployable does none of those: it
 * rests on a surface, it has health, and destroying it is the only way to be rid
 * of it. What it *does* once it is standing is the spawned actor's business and
 * nothing this asset describes.
 *
 * There is deliberately no bInteractable here. Whether a player can press E on a
 * deployable is decided by whether its actor implements IInteractionInterface,
 * which is what APlayerCharacter::FindInteractable already asks. A bool here
 * would be a second source of truth, and the first time the two disagreed the
 * bed would stop being a bed.
 */
UCLASS(BlueprintType)
class COOPSURVIVAL_API UDeployableAsset : public UPlaceableAsset
{
	GENERATED_BODY()

public:
	// What gets spawned once the placement is committed.
	//
	// Soft, because the catalog names every deployable in the game and resolving
	// it must not drag forty Blueprints and their meshes into memory to answer a
	// question about one of them. Loaded on the server at the moment of placing.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Deployable")
	TSoftClassPtr<AActor> ActorClass;

	// The preview geometry.
	//
	// Hard, and authored as a pair with ActorClass above. The ghost needs
	// something to draw before the actor exists, and reaching into the Blueprint
	// for its mesh would mean a synchronous class load every time the player
	// scrolls the hotbar past this.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Deployable")
	TObjectPtr<UStaticMesh> GhostMesh;

	// Where the ghost's mesh sits relative to the placed origin, for art whose
	// pivot is not where the thing stands
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Deployable")
	FTransform MeshOffset = FTransform::Identity;

	// What this will stand on. Bare ground only for something that wants open
	// terrain; ground or a floor piece for furniture.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Deployable", meta = (Bitmask, BitmaskEnum = "/Script/CoopSurvival.EPlaceableSurface"))
	uint8 AllowedSurfaces = static_cast<uint8>(EPlaceableSurface::Landscape) | static_cast<uint8>(EPlaceableSurface::BuildingPiece);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Deployable", meta = (ClampMin = "1", ClampMax = "65535"))
	float MaxHealth = 250.0f;

	// Paid to put it down. Separate from the item being consumed: the item is
	// the deployable in the bag, this is anything else the placing costs, and
	// most deployables leave it empty.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Deployable")
	TArray<FBuildingCost> Cost;

	// Reported to the quest line each time one of these is placed. A
	// Quest.Event.* tag, or empty for a deployable no quest asks about.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Deployable", meta = (Categories = "Quest.Event"))
	FGameplayTag PlacedEventTag;

	EPlaceableSurface GetAllowedSurfaces() const { return static_cast<EPlaceableSurface>(AllowedSurfaces); }
};
