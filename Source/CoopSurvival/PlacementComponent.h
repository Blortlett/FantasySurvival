// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"

#include "BuildingTypes.h"
#include "BuildingPlanItemData.h"

#include "PlacementComponent.generated.h"

class ABuildingPiece;
class UBuildingPieceAsset;
class UDeployableAsset;
class UPlaceableAsset;
class UBuildingPlanItemData;
class UCameraComponent;
class UInventoryComponent;
class UMaterialInterface;
class UStaticMeshComponent;
class APlayerState;

/**
 * Where a piece would go if the player committed right now.
 *
 * Solved on the owning client every frame to drive the ghost, and solved again
 * on the server from its own state when the placement is committed. The client's
 * copy is a prediction of the answer and never an input to it.
 */
struct FPlacementSolution
{
	bool bValid = false;

	// A rooted piece carries a position and a yaw; everything else carries a
	// parent and a socket, and its transform is derived from them
	bool bRooted = false;

	FTransform Transform = FTransform::Identity;

	// Where the ghost sits while there is nothing legal under the cursor, so a
	// refused placement follows the player's aim in red rather than sticking to
	// the last spot that worked
	FTransform FallbackTransform = FTransform::Identity;

	TWeakObjectPtr<ABuildingPiece> Parent;
	int32 SocketIndex = INDEX_NONE;

	// Which of the placed piece's own mounts took that socket. A piece with
	// several connectors lands somewhere different depending on the answer, so
	// it travels with the placement rather than being re-derived.
	int32 MountIndex = INDEX_NONE;

	// The ground the free-placement solve read, kept so the debug draw can show
	// what the refusal was about without tracing the footprint a second time.
	// Untouched on the snapped path, where the ground is not consulted.
	FFootprintSupport Support;

	// Whether the aim ray met anything at all. The two ways a deployable ends up
	// with no ground look identical from the outside — an empty Support — and
	// they want opposite things done about them: aiming at the sky is the player
	// pointing at nothing, while a footprint column finding nothing is a
	// footprint too big for where they are pointing.
	bool bAimHitSurface = false;
};

/**
 * Turns "the player is pointing there" into a placed piece.
 *
 * Lives on the player. Runs the ghost on the owning client, and owns the two
 * RPCs that are the only way anything gets built.
 *
 * The client's half is a preview and nothing more: it moves a mesh around and
 * decides what colour it is. It does not spawn the piece, does not spend the
 * materials and does not play the build sound — all three wait on the server
 * saying yes, because a placement that gets refused should leave no trace of
 * having been tried.
 *
 * The RPCs are shaped so that the illegal placements cannot be described rather
 * than merely rejected. A snapped piece is named by the piece it attaches to and
 * the socket it takes, and the server derives the transform from its own copy of
 * that parent — there is no field in which a client can say "put this wall a
 * hundred metres away". Only a foundation carries a position at all, and that is
 * the one path that gets the full geometric check.
 */
UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class COOPSURVIVAL_API UPlacementComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UPlacementComponent();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type _Reason) override;
	virtual void TickComponent(float _DeltaTime, ELevelTick _TickType,
	                           FActorComponentTickFunction* _ThisTickFunction) override;

	// Holding a plan is what puts the ghost up — there is no build mode to
	// toggle, and no way to be in one without the tool for it in hand. Null
	// puts the ghost away.
	void SetActivePlan(UBuildingPlanItemData* _Plan);

	// Walks the held plan's piece list. Wraps both ways.
	void CyclePiece(int32 _Delta);

	//
	// Menu. The widget decides whether this is one ring, two, or a drill-down;
	// all this promises is the grouping and an honest answer about what the
	// player can currently afford.
	//

	// Pieces the held plan offers, grouped into the plan's category order.
	// Empty when nothing is held.
	UFUNCTION(BlueprintPure, Category = "Placement|Menu")
	void GetBuildMenu(TArray<FBuildMenuCategory>& _OutCategories) const;

	// The selection as a building piece, or null when what is held places
	// something else. Every piece-only path — sockets, mounts, tiers, the depth
	// window — asks through this rather than assuming.
	UFUNCTION(BlueprintPure, Category = "Placement|Menu")
	UBuildingPieceAsset* GetSelectedPiece() const;

	// Whether the player can pay for this piece at tier zero right now. Reads
	// the replicated inventory, so it is answerable on the owning client and the
	// menu can grey out what cannot be built.
	UFUNCTION(BlueprintPure, Category = "Placement|Menu")
	bool CanAfford(const UBuildingPieceAsset* _Piece) const;

	// As above for any rung of the piece's tier chain. False for a tier the
	// piece does not have.
	UFUNCTION(BlueprintPure, Category = "Placement|Menu")
	bool CanAffordTier(const UBuildingPieceAsset* _Piece, int32 _TierIndex) const;

	// Picks a piece outright rather than stepping to it. Moves the cycle key's
	// position with it, so cycling after a pick carries on from what was
	// picked rather than from wherever the key had got to. False for a piece
	// the held plan does not list.
	bool SelectPiece(UBuildingPieceAsset* _Asset);

	// As above, by position in the held plan's piece list
	bool SelectPieceByIndex(int32 _Index);

	// The plan in the player's hands, or null when they are holding anything
	// else
	UBuildingPlanItemData* GetActivePlan() const { return ActivePlan; }

	// Where the selected piece sits in that plan's list
	int32 GetSelectedPieceIndex() const { return SelectedPieceIndex; }

	// Traces for a piece in front of the player and asks the server to move it
	// one rung up its tier chain. The hammer's primary click.
	bool UpgradeTarget(float _Reach);

	// Asks the server to move a piece straight to a tier, skipping any rungs in
	// between. The hammer's radial choice.
	bool UpgradeTargetTo(ABuildingPiece* _Target, int32 _TargetTier);

	// The building piece under the crosshair within reach, or null
	ABuildingPiece* TraceForBuildingPiece(float _Reach) const;

	// What is currently going to be placed. Null puts the ghost away.
	void SetSelectedAsset(UPlaceableAsset* _Asset);

	UPlaceableAsset* GetSelectedAsset() const { return SelectedAsset; }

	// The selection as a deployable, or null when it is a building piece
	UDeployableAsset* GetSelectedDeployable() const;

	// Build mode swallows the primary click, so the caller has to know before
	// deciding whether that click was a swing or a wall
	bool IsPlacing() const { return SelectedAsset != nullptr; }

	// Turns the current solution into a request. Returns false when there is
	// nothing valid under the cursor, which is a local check only — the server
	// re-decides regardless.
	bool CommitPlacement();

	// Spins a free-placed foundation. Snapped pieces take their rotation from
	// the socket, so this does nothing for them.
	void RotateGhost(bool _bClockwise);

	const FPlacementSolution& GetSolution() const { return Solution; }

protected:
	// The plan in the player's hands, and which of its pieces is up. Both live
	// here rather than on the item, because an item data asset is one shared
	// object that every player on the server is looking at.
	UPROPERTY()
	TObjectPtr<UBuildingPlanItemData> ActivePlan;

	int32 SelectedPieceIndex = 0;

	// Bound to the hotbar's active slot, which is what makes holding the plan
	// and being in placement mode the same thing
	UFUNCTION()
	void HandleActiveSlotChanged(int32 _NewSlotIndex, int32 _OldSlotIndex);

	// A piece or a deployable. The two share the ghost, the ground sampling, the
	// clearance test and the reach check, and differ only where the solve
	// branches — which is the whole reason UPlaceableAsset exists.
	UPROPERTY()
	TObjectPtr<UPlaceableAsset> SelectedAsset;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Ghost;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> GhostValidMaterial;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> GhostInvalidMaterial;

	// What is currently on the ghost's slots, so the material is pushed on the
	// frame the verdict changes rather than on every frame
	UPROPERTY()
	TObjectPtr<UMaterialInterface> AppliedGhostMaterial;

	// Yaw the player has dialled in for free-placed foundations, quantised to
	// the 256 steps the RPC carries so the ghost shows exactly what the server
	// will be told
	uint8 RootYawStep = 0;

	FPlacementSolution Solution;

	//
	// Client-side solve
	//

	// Camera trace, socket search, occupancy test. Fills Solution.
	void SolvePlacement();

	// Best socket within reach that this piece's mount will take, or an invalid
	// solution if there is none
	bool SolveSnapped(const FVector& _TracePoint, const TArray<ABuildingPiece*>& _Nearby, FPlacementSolution& _Out) const;

	bool SolveRooted(const FVector& _TraceStart, const FVector& _TraceEnd, FPlacementSolution& _Out) const;

	// Where a deployable would stand. Rests on the highest ground under its
	// footprint rather than sinking into it: the depth window is a foundation's
	// problem, and furniture has no business underground.
	bool SolveDeployable(const FVector& _TraceStart, const FVector& _TraceEnd, FPlacementSolution& _Out) const;

	// Every hydrated piece within the socket search radius of a point
	void GatherNearbyPieces(const FVector& _Point, TArray<ABuildingPiece*>& _OutPieces) const;

	// Whether some piece already has its mount on this spot. Answered from the
	// actors the client can see, which is enough because a player can only
	// build within a few metres of themselves and everything that close is
	// hydrated.
	// Whether some piece is already hanging off this socket: at its point, of its
	// type, facing its way.
	//
	// The type matters as much as the position. A foundation edge offers a
	// socket for the wall that stands on it and another for the foundation that
	// joins to it, at the same spot, and a wall standing there must not make the
	// join look taken. The facing matters for the same reason: a wall top offers
	// one floor socket each way from a single point. The client cannot read the
	// server's claims, so it infers one from a neighbour whose used mount sits
	// here, faces this way and accepts this kind of socket.
	bool IsSocketTakenLocally(const FTransform& _SocketWorld, const FGameplayTag& _SocketType,
	                          const TArray<ABuildingPiece*>& _Nearby) const;

	// Whether the ward stones around the point refuse this player. Asked by the
	// ghost and again by the server, which answer it from the same registry: the
	// server against the stones' own lists, the client against its copy of
	// which stones it is on.
	bool IsPrivilegeBlocked(const UPlaceableAsset* _Asset, const FVector& _Location) const;

	void UpdateGhost();

	// Puts one material on every slot the ghost's mesh has.
	//
	// An override rather than SetOverlayMaterial. An overlay draws the mesh a
	// second time on top of its real material, which needs the renderer to emit
	// that extra pass for this mesh type — a Nanite static mesh does not — and
	// which is not the look the ghost wants anyway: a translucent unlit
	// blueprint reads as a hologram when it replaces the wood, and as a coloured
	// film over the wood when it is laid on top of it.
	void ApplyGhostMaterial(UMaterialInterface* _Material);

	void DestroyGhost();

	//
	// Server
	//

	UFUNCTION(Server, Reliable, WithValidation)
	void Server_PlaceFoundation(uint16 _AssetIndex, FVector_NetQuantize _Location, uint8 _YawStep);

	UFUNCTION(Server, Reliable, WithValidation)
	void Server_PlaceAttached(uint16 _AssetIndex, ABuildingPiece* _Parent, uint8 _SocketIndex, uint8 _MountIndex);

	// Shaped like the foundation's RPC and checked the same way: the client says
	// where, and the server re-derives from its own ground whether that was a
	// place the thing could stand.
	UFUNCTION(Server, Reliable, WithValidation)
	void Server_PlaceDeployable(uint16 _CatalogIndex, FVector_NetQuantize _Location, uint8 _YawStep);

	// The client names a piece it can see and the tier it wants; the server
	// decides whether it is in reach, whether that tier is above the one the
	// record holds, and whether the player can pay for it.
	UFUNCTION(Server, Reliable, WithValidation)
	void Server_UpgradePiece(ABuildingPiece* _Target, uint8 _TargetTier);

	// One second's worth of placements per player. Both placement paths pass
	// through it before doing any work, so a scripted client cannot make the
	// stability walk and the save system everyone else's problem.
	bool ServerCheckRateLimit();

	// Shared gate for both paths: piece budget, reach and building privilege,
	// answered from the server's own state rather than from anything the client
	// asserted.
	bool ServerCanPlace(const UPlaceableAsset* _Asset, const FVector& _Location) const;

	// Charges for one placement, whichever way it was made.
	//
	// The building plan spends materials; an item that names one placeable
	// spends itself — one bed in the bag, one bed on the ground, and no refund,
	// because destroying it is the only way to be rid of one. Which of the two
	// applies is read off the player's hand on the server rather than claimed by
	// the client, since a flag saying "from the plan" is one a client would
	// always set.
	bool ServerPayForPlacement(const UPlaceableAsset* _Asset, const TArray<FBuildingCost>& _Cost);

	// Whether the ground under a deployable will hold it, and whether the height
	// the client asked for is the one that ground implies
	bool ServerValidateDeployableGround(const UDeployableAsset* _Asset, const FVector& _Location, float _Yaw,
	                                    FFootprintSupport& _OutSupport) const;

	// Whether the terrain under a foundation is flat enough and clear enough,
	// and whether the depth the client asked for was one it was entitled to.
	//
	// The window is recomputed here from the server's own landscape rather than
	// taken on trust, which is what stops a client burying a foundation until
	// nothing can shoot it. The support it derived comes back out so the reach
	// check can be measured against the ground rather than against an origin
	// that may be metres underneath it.
	bool ServerValidateGround(const UBuildingPieceAsset* _Asset, const FVector& _Location, float _Yaw,
	                          FFootprintSupport& _OutSupport) const;

	// Checks every line of the cost, then spends every line. Separate passes so
	// a player who cannot afford the last item is not charged for the first.
	bool ServerTryPayCost(const TArray<FBuildingCost>& _Cost) const;

	// Told to the owning client once the server has actually built something,
	// which is when the sound plays
	UFUNCTION(Client, Reliable)
	void Client_PlacementConfirmed(FVector_NetQuantize _Location);

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Placement")
	TObjectPtr<USoundBase> PlaceSound;

private:
	UInventoryComponent* GetOwnerInventory() const;
	UCameraComponent* GetOwnerCamera() const;
	int32 GetOwnerPlayerId() const;
	const APlayerState* GetOwnerPlayerState() const;

	// Server side. Timestamps of recent placements, for the rate limit.
	double RateWindowStart = 0.0;
	int32 RateWindowCount = 0;
};
