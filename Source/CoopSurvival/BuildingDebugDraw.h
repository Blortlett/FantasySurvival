// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"

class UPlacementComponent;

/**
 * Draws the sockets and mounts of the pieces around the player, for authoring
 * the transforms on a UBuildingPieceAsset.
 *
 * Sockets and mounts are numbers in a data asset with no representation in the
 * world until something snaps to them, so the only way to tell a correct yaw
 * from a backwards one is to place a piece and look at where it landed. This
 * draws the frames themselves, labelled with the local transform they were
 * authored with, so the asset field and the thing in the world can be read
 * against each other.
 *
 * Driven by `building.DebugDraw 1` on the console, and compiled out of shipping
 * with the rest of the debug drawing.
 */
namespace BuildingDebug
{
	// Whether the console variable is on. Cheap enough to ask every frame.
	bool IsEnabled();

	// Everything within `building.DebugDrawDistance` of the placement
	// component's owner, plus the ghost's own frames when a piece is selected.
	void Draw(const UPlacementComponent* _Placement);
}
