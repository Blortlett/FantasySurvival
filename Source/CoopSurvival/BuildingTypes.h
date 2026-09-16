// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"

#include "BuildingTypes.generated.h"

class UItemDefinition;
class UMaterialInterface;
class UStaticMesh;

// Object channel every placed piece registers under, declared as
// GameTraceChannel1 in DefaultEngine.ini. The ghost queries it to find what it
// can snap to; nothing else should need it.
constexpr ECollisionChannel ECC_Building = ECollisionChannel::ECC_GameTraceChannel1;

// An id no piece will ever have. Zero is reserved so a zeroed record reads as
// unparented rather than as a child of piece 0.
constexpr uint32 InvalidPieceId = 0;

/**
 * A connection point a placed piece offers to the next one.
 *
 * Authored in the piece's local space. A foundation offers four edge sockets
 * and a top face; a wall offers its top edge and two sides. The socket's
 * rotation matters as much as its position — it is what decides which way the
 * piece that lands on it faces.
 */
USTRUCT(BlueprintType)
struct FBuildSocket
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Socket")
	FTransform LocalTransform = FTransform::Identity;

	// What this socket offers, as a Build.Socket.* tag. A piece may land here
	// when its mount lists this tag.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Socket", meta = (Categories = "Build.Socket"))
	FGameplayTag SocketType;
};

/**
 * The single connector a piece attaches by.
 *
 * Placement solves for the transform that puts this mount exactly on the chosen
 * socket, which is why a piece needs only one however many neighbours it ends up
 * touching. What it is *structurally* connected to is a separate question,
 * answered from socket positions after the fact.
 */
USTRUCT(BlueprintType)
struct FBuildMount
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mount")
	FTransform LocalTransform = FTransform::Identity;

	// Socket types this mount may attach to. Left empty the piece is *rooted*:
	// it free-places on terrain at any position and any yaw, and never snaps.
	// Foundations are the only rooted pieces.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mount", meta = (Categories = "Build.Socket"))
	FGameplayTagContainer AcceptedSockets;
};

/** One line of a build or upgrade cost. */
USTRUCT(BlueprintType)
struct FBuildingCost
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cost")
	TObjectPtr<UItemDefinition> Item = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cost", meta = (ClampMin = "1"))
	int32 Count = 1;
};

/**
 * One rung of a piece's upgrade chain — twig, wood, stone, metal.
 *
 * The geometry is the same at every tier, so sockets and the mount live on the
 * asset rather than in here. A tier changes what the piece is made of: how it
 * looks, how much it takes to break, and what it costs to get there.
 */
USTRUCT(BlueprintType)
struct FBuildingTier
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tier")
	FText DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tier")
	TObjectPtr<UStaticMesh> Mesh = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tier")
	TObjectPtr<UMaterialInterface> Material = nullptr;

	// Where the mesh sits relative to the piece's own origin.
	//
	// Sockets are authored against the piece, not against the art, so this is
	// what lets a mesh whose pivot is in a corner — or a unit cube standing in
	// for a foundation — line up without every socket being re-authored around
	// it.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tier")
	FTransform MeshOffset = FTransform::Identity;

	// Capped at what a uint16 holds, because that is how a record stores the
	// piece's current health.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tier", meta = (ClampMin = "1", ClampMax = "65535"))
	float MaxHealth = 100.0f;

	// Paid to place the piece at this tier, or to upgrade into it from the tier
	// below. The hammer and the building plan read the same field.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tier")
	TArray<FBuildingCost> Cost;
};
