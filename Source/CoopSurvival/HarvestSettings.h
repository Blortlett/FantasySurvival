// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "GameplayTagContainer.h"

#include "HarvestSettings.generated.h"

/**
 * Project-wide tuning for harvesting, under Project Settings → Game →
 * Harvesting.
 *
 * What lives here is the bridge between painted foliage and resource nodes.
 * Trees and rocks are drawn in their tens of thousands as instances, which have
 * no health, no inventory and nothing to bind a delegate to; the first swing at
 * one stands an actor up in its place. Which actor depends on what was painted,
 * and that mapping is content rather than code.
 *
 * It sat on APlayerCharacter before, as a single tree foliage type and a single
 * tree class, which is both the wrong home — the pawn has no business knowing
 * what the map is planted with — and only able to describe one kind of thing.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Harvesting"))
class COOPSURVIVAL_API UHarvestSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	static const UHarvestSettings& Get() { return *GetDefault<UHarvestSettings>(); }

	// Painted mesh to the node it becomes when somebody swings at it.
	//
	// Keyed by the instanced mesh rather than by the UFoliageType because the
	// mesh is what a line trace comes back holding. Getting from a hit
	// instance to its foliage type means walking the level's foliage actor
	// looking for the component again, which is a search to recover something
	// the hit already told us.
	//
	// Anything painted and not listed here is scenery: swinging at it does
	// nothing, which is the right default for grass and for rubble.
	UPROPERTY(EditAnywhere, Config, Category = "Harvesting")
	TMap<TSoftObjectPtr<UStaticMesh>, TSoftClassPtr<class AResourceNode>> FoliageNodeClasses;

	// The burst of chips a tool hit throws off a node, keyed by the node's
	// material (Harvest.Wood, Harvest.Stone). On the material rather than the
	// tool, because the chips are made of what was struck. A material with no
	// entry throws nothing, and the server sends nothing for it.
	UPROPERTY(EditAnywhere, Config, Category = "Harvesting|Effects")
	TMap<FGameplayTag, TSoftObjectPtr<class UNiagaraSystem>> ImpactEffects;
};
