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
// can snap to, and raiding spell splash queries it to find pieces to damage.
constexpr ECollisionChannel ECC_Building = ECollisionChannel::ECC_GameTraceChannel1;

// An id no piece will ever have. Zero is reserved so a zeroed record reads as
// unparented rather than as a child of piece 0.
constexpr uint32 InvalidPieceId = 0;

// Stability is a percentage kept in a byte: a piece standing on the ground is
// at the top of the scale, a piece nothing holds up is at the bottom.
constexpr uint8 GroundStability = 100;

// A joint that carries nothing.
//
// Support has a direction. A piece hangs off a socket by a mount, so the
// socket's owner holds up the mount's owner and never the other way round — a
// foundation does not lean on the wall standing on it. The edge in the
// unsupported direction carries this.
constexpr uint8 BlockedSupport = 255;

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

	// Stability lost by a piece drawing its support through this socket.
	//
	// The number belongs to the joint rather than to either piece, because the
	// same piece costs different amounts depending on what it is standing on: a
	// wall on a foundation loses nothing, the same wall on a floor loses some.
	// Authoring it here also puts it next to the transform it describes.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Socket", meta = (ClampMin = "0", ClampMax = "100"))
	int32 SupportLoss = 0;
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

/**
 * The true outline of a slab piece, a floor or a foundation, for the overlap
 * test between two of them.
 *
 * Squares and triangles together build at rotations 30° apart, and the overlaps
 * that produces are partial: neither piece's origin lands inside the other.
 * Only a test on the outlines themselves catches them. Pieces left on None,
 * walls among them, keep the origin-in-box test, since a wall straddles the
 * seam between two slabs by design.
 */
UENUM(BlueprintType)
enum class EBuildFootprintShape : uint8
{
	None,

	// FootprintExtent.X by FootprintExtent.Y, as half-extents
	Square,

	// Equilateral, with an edge 2 * FootprintExtent.X long facing local +Y and a
	// vertex pointing down -Y. The orientation the triangle kit's sockets are
	// authored in.
	Triangle,

	// A square outline whose surface climbs along local +X: at origin height on
	// the low edge, x = -FootprintExtent.X, and PieceHeight above it on the high
	// edge. A roof. The space under the slope is empty, so a slab is refused
	// only where the slope passes through it, and one meeting it at the low or
	// high edge is only touching.
	Slope
};

// The most corners any footprint shape has
constexpr int32 MaxFootprintPoints = 4;

/**
 * Which mesh a placed piece shows, worked out from the pieces around it.
 *
 * A wall standing under the side edge of a slanted roof shows its tier's gable
 * mesh, a right triangle that fills the space under the slope. The triangle's
 * tall end is at the piece's local +Y, so which way the roof rises decides
 * whether it is drawn as authored or turned half a circle.
 */
UENUM(BlueprintType)
enum class EBuildPieceShape : uint8
{
	Full,

	// Rises toward the piece's local +Y, the gable mesh as authored
	GableRisingPositiveY,

	// Rises toward local -Y, the gable mesh turned 180° about the piece's Z
	GableRisingNegativeY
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

	// Shown instead of Mesh while the piece stands under the side of a slanted
	// roof. Drawn with the same MeshOffset and Material, so it has to share
	// Mesh's pivot and scale. Left empty, the piece has no gable form at this
	// tier and always shows Mesh.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tier")
	TObjectPtr<UStaticMesh> GableMesh = nullptr;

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

/**
 * What a placeable will stand on.
 *
 * A foundation starts a base and so wants bare ground and nothing else. A bed is
 * furniture and is as happy on a floor piece as on the grass. The ground sampler
 * takes this as a filter rather than each caller re-tracing with its own rule.
 */
UENUM(BlueprintType, meta = (Bitflags, UseEnumValuesAsMaskValuesInEditor = "true"))
enum class EPlaceableSurface : uint8
{
	None = 0,
	Landscape = 1 << 0,
	BuildingPiece = 1 << 1,
};
ENUM_CLASS_FLAGS(EPlaceableSurface);

// How many points the terrain under a free-placed piece is sampled at: the
// centre, the four corners and the four edge midpoints. The corners find the
// drop, the edge midpoints find a ridge running under an edge, and the centre
// finds a bump the perimeter walks straight past.
constexpr int32 FootprintSampleCount = 9;

/**
 * How high above the reference point a footprint column may accept ground.
 *
 * The sampler probes each column from well above the reference point downward
 * and takes the first surface the placeable may stand on. That is right for a
 * piece being dialled to a depth and wrong for one being aimed at a surface: a
 * player standing inside their base and pointing at the foundation has a floor
 * above their head, and the floor is the first thing every column meets on the
 * way down.
 */
enum class EFootprintProbe : uint8
{
	// Anything the column finds. What a free-placed foundation needs, since its
	// origin arrives already sunk by however far the player dialled it and the
	// ground it stands on is above that origin by an unbounded amount.
	FullSpan,

	// Only ground the placeable could legally stand on, which is the slope cap
	// re-expressed as a height: a sample at run d may be no more than
	// d * tan(MaxGroundSlopeDegrees) above the reference point, or the pair of
	// it and the centre sample fails the slope test anyway. So the ceiling
	// discards only ground that was going to be refused, and needs no tuning.
	AimedSurface
};

/**
 * The ground under one placeable's footprint, and — for a piece that free-places
 * — the range of heights it may sit at because of it.
 *
 * The sampling half is common to everything placed on a surface. The window half
 * is a foundation's problem: a 4 m block has to be buried to sit level, while a
 * bed rests on top of the ground and has no vertical freedom to constrain. So
 * SampleFootprintSupport reports what the ground *is*, and FillDepthWindow is
 * asked separately by the one caller that needs it.
 *
 * Solved on the owning client every frame to drive the ghost, and solved again
 * on the server from its own landscape when the placement is committed. As with
 * every other placement query, the client's copy is a prediction and never an
 * input.
 */
struct FFootprintSupport
{
	// False when any sample found no landscape at all — a piece half over a
	// cliff edge, or off the end of the map. There is nothing for the bottom
	// face to be covered by, so there is no window to speak of.
	bool bSupported = false;

	// Filled by FillDepthWindow, and meaningless until it has been. False when
	// the ground varies by more than the piece is tall: the piece cannot bridge
	// it, so there is no height that is both deep enough to be reachable and
	// shallow enough to still be covered.
	bool bHasWindow = false;

	float GroundMinZ = 0.0f;
	float GroundMaxZ = 0.0f;

	// Steepest rise between any pair of samples, which is the steepness of the
	// ground the piece is standing on rather than of one triangle under the
	// crosshair
	float SlopeDegrees = 0.0f;

	// Deepest the origin may go. A hard stop: the ghost refuses to descend past
	// it, which is what the player feels as the piece bottoming out.
	float DeepestOriginZ = 0.0f;

	// Highest origin at which the bottom face is still covered by ground.
	//
	// Not a stop. The ghost follows the aim straight past it into the air and
	// simply stops being placeable, because a piece the player can see and
	// cannot build tells them more than one stuck to the ground that will not
	// say why.
	float CoveringOriginZ = 0.0f;

	// Where each sample landed, kept for the debug draw. Inline because this is
	// built once a frame while the ghost is up and has no business allocating.
	TArray<FVector, TInlineAllocator<FootprintSampleCount>> Samples;
};

/**
 * Whether a player may build at a point, as decided by the ward stones covering
 * it.
 *
 * Three values rather than a bool because the HUD treats "nobody has claimed
 * this ground" and "you are on every claim here" differently, while placement
 * cares only whether the answer is Blocked.
 */
UENUM(BlueprintType)
enum class EBuildPrivilege : uint8
{
	// No ward stone's zone covers the point
	None,

	// Covered, and on the list of every stone that covers it
	Authorized,

	// Covered by at least one stone whose list does not include the player
	Blocked
};
