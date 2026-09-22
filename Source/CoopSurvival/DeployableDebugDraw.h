// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"

class UPlacementComponent;

/**
 * Draws the footprint, clearance box and mesh bounds of the deployables around
 * the player, for authoring the extents on a UDeployableAsset.
 *
 * Separate from BuildingDebug, and on its own console variables, because the
 * building draw is already dense: a foundation stacks several sockets and mounts
 * on one edge and spells each of them out. Adding the boxes below to that pass
 * would make both harder to read, and a deployable's extents are usually being
 * aligned while nothing else is of interest.
 *
 * What it is for is the one thing about a deployable that has no appearance of
 * its own. FootprintExtent is a half-extent in XY that decides where the ground
 * is sampled, and getting it wrong shows up only as a bed that refuses to go
 * down on ground that looks flat — the samples are landing somewhere the mesh is
 * not. Drawing the rectangle and the nine columns against the art is the
 * shortest way to see that, and the mesh bounds are drawn beside them so the
 * number that would be right can simply be read off.
 *
 * Driven by `deployable.DebugDraw 1` on the console, and compiled out of
 * shipping with the rest of the debug drawing.
 */
namespace DeployableDebug
{
	bool IsEnabled();

	// Every deployable within `deployable.DebugDrawDistance` of the placement
	// component's owner, plus the ghost's own footprint when one is selected.
	void Draw(const UPlacementComponent* _Placement);
}
