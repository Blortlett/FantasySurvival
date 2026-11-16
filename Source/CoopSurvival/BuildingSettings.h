// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "GameplayTagContainer.h"

#include "BuildingSettings.generated.h"

/**
 * Project-wide tuning for the building system, under Project Settings →
 * Game → Building.
 *
 * These are server-side limits as much as they are tuning knobs. The rate limit
 * and the piece budget are the two that stop a scripted client from making the
 * server's problem everyone's problem, so they belong somewhere an operator can
 * change them without a build.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Building"))
class COOPSURVIVAL_API UBuildingSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	static const UBuildingSettings& Get() { return *GetDefault<UBuildingSettings>(); }

	// The catalog every record's asset index points into
	UPROPERTY(EditAnywhere, Config, Category = "Building", meta = (AllowedClasses = "/Script/CoopSurvival.BuildingCatalog"))
	FSoftObjectPath Catalog;

	// The actor spawned to give a record collision, damage and a mesh
	UPROPERTY(EditAnywhere, Config, Category = "Building")
	TSoftClassPtr<class ABuildingPiece> PieceActorClass;

	//
	// Placement
	//

	// How far in front of the camera a piece can be put
	UPROPERTY(EditAnywhere, Config, Category = "Building|Placement", meta = (ClampMin = "100.0"))
	float MaxBuildDistance = 500.0f;

	// How far from the ghost's trace point to look for sockets to snap to
	UPROPERTY(EditAnywhere, Config, Category = "Building|Placement", meta = (ClampMin = "50.0"))
	float SocketSearchRadius = 450.0f;

	// How close two sockets must be to count as the same point, for occupancy
	// and for adjacency
	UPROPERTY(EditAnywhere, Config, Category = "Building|Placement", meta = (ClampMin = "1.0"))
	float SocketMergeTolerance = 15.0f;

	// How far each slab's outline is pulled in before two are compared. Slabs
	// that only meet along an edge or at a corner are then this far apart twice
	// over, so they pass, while any real overlap is far larger than this.
	UPROPERTY(EditAnywhere, Config, Category = "Building|Placement", meta = (ClampMin = "0.5"))
	float FootprintOverlapInset = 10.0f;

	// Slack allowed on the server's distance check, to cover the gap between
	// where the client believed it was standing and where the server has it
	UPROPERTY(EditAnywhere, Config, Category = "Building|Placement", meta = (ClampMin = "0.0"))
	float ServerDistanceSlack = 150.0f;

	// How far below the lowest ground under its footprint a free-placed piece may
	// be pushed. The depth the ghost bottoms out at, and the one number that
	// decides how much burying leeway a foundation gets.
	//
	// Expressed as a depth rather than as leftover exposure so that it means the
	// same thing on a piece of any height — a taller foundation gets more room
	// above the ground, not more room under it.
	UPROPERTY(EditAnywhere, Config, Category = "Building|Placement", meta = (ClampMin = "0.0"))
	float MaxFreePlaceDepth = 100.0f;

	// How much of a free-placed piece must stand above the highest ground under
	// its footprint.
	//
	// A backstop under MaxFreePlaceDepth rather than the depth control itself: it
	// is what stops a piece shorter than that limit disappearing entirely, and
	// what stops a foundation being buried until nothing can shoot it. On a piece
	// tall enough to afford the full depth it never binds.
	UPROPERTY(EditAnywhere, Config, Category = "Building|Placement", meta = (ClampMin = "1.0"))
	float MinExposedHeight = 25.0f;

	// How far above the lowest ground under its footprint a free-placed piece may
	// still be *placed*. Zero keeps the bottom face covered everywhere, which is
	// the rule a foundation is meant to obey; raising it buys a piece standing
	// proud of the terrain at the cost of a gap under the low corner.
	//
	// It does not limit how far the ghost may be lifted, only how far it may be
	// lifted and still go down.
	UPROPERTY(EditAnywhere, Config, Category = "Building|Placement", meta = (ClampMin = "0.0"))
	float MaxFreePlaceLift = 0.0f;

	// Overlay put on the ghost while the placement is legal
	UPROPERTY(EditAnywhere, Config, Category = "Building|Placement", meta = (AllowedClasses = "/Script/Engine.MaterialInterface"))
	FSoftObjectPath GhostValidMaterial;

	// Overlay put on the ghost while it is not
	UPROPERTY(EditAnywhere, Config, Category = "Building|Placement", meta = (AllowedClasses = "/Script/Engine.MaterialInterface"))
	FSoftObjectPath GhostInvalidMaterial;

	//
	// Gables
	//

	// The socket a roof offers on each side edge. A wall whose base sits on one
	// shows its gable mesh, sloping the way the socket's +X points.
	UPROPERTY(EditAnywhere, Config, Category = "Building|Gables", meta = (Categories = "Build.Socket"))
	FGameplayTag GableSocketType;

	// Sockets on a wall's top that turn its gable back into a full wall while a
	// piece stands on them. Only a piece whose mount could join that socket
	// counts, so a wall stacked above does and a floor beside does not.
	UPROPERTY(EditAnywhere, Config, Category = "Building|Gables", meta = (Categories = "Build.Socket"))
	FGameplayTagContainer GableCancellingSockets;

	//
	// Ward stones
	//

	// How far a ward stone's claim reaches, measured flat so that a basement or
	// a tower above the stone is still inside it
	UPROPERTY(EditAnywhere, Config, Category = "Building|Ward Stones", meta = (ClampMin = "100.0"))
	float WardRadius = 1000.0f;

	//
	// Chunks
	//

	// Edge of one chunk. Wants to be comfortably larger than a typical base so
	// most of one sits in a single cell.
	UPROPERTY(EditAnywhere, Config, Category = "Building|Chunks", meta = (ClampMin = "1000.0"))
	float ChunkSize = 12800.0f;

	// Pieces within this distance of any player get an actor; the rest exist
	// only as records
	UPROPERTY(EditAnywhere, Config, Category = "Building|Chunks", meta = (ClampMin = "1000.0"))
	float HydrationRadius = 15000.0f;

	// How often hydration reconsiders which chunks are near a player
	UPROPERTY(EditAnywhere, Config, Category = "Building|Chunks", meta = (ClampMin = "0.05"))
	float HydrationInterval = 0.5f;

	//
	// Stability
	//

	// Below this a piece is not standing and is queued to come down. Stability
	// runs 0 to 100, where a foundation is 100.
	UPROPERTY(EditAnywhere, Config, Category = "Building|Stability", meta = (ClampMin = "0", ClampMax = "100"))
	int32 MinStability = 10;

	// How many pieces come down per collapse step. Paced so that a large
	// collapse costs a little each step rather than a frame, and so that it
	// reads as falling rather than vanishing.
	UPROPERTY(EditAnywhere, Config, Category = "Building|Stability", meta = (ClampMin = "1"))
	int32 CollapsePerStep = 8;

	UPROPERTY(EditAnywhere, Config, Category = "Building|Stability", meta = (ClampMin = "0.02"))
	float CollapseInterval = 0.15f;

	//
	// Abuse limits
	//

	// Placements one player may commit per second
	UPROPERTY(EditAnywhere, Config, Category = "Building|Limits", meta = (ClampMin = "1.0"))
	float MaxPlacementsPerSecond = 8.0f;

	// Pieces one player may have standing at once
	UPROPERTY(EditAnywhere, Config, Category = "Building|Limits", meta = (ClampMin = "1"))
	int32 MaxPiecesPerPlayer = 5000;

	//
	// HUD
	//

	// How far from the camera a building piece can be for the health panel at
	// the top of the screen to name it
	UPROPERTY(EditAnywhere, Config, Category = "Building|HUD", meta = (ClampMin = "100.0"))
	float HealthReadoutRange = 600.0f;
};
