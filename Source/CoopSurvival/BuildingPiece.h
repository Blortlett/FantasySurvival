// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "BuildingTypes.h"

#include "BuildingPiece.generated.h"

class UBuildingPieceAsset;
class UHealthComponent;
class UStaticMeshComponent;

/**
 * The visible, shootable half of a placed building piece.
 *
 * A view onto a record, not the thing itself. It is spawned when a player comes
 * near enough to need collision and a mesh, and destroyed again when they leave
 * — neither of which is the piece being built or broken. What the piece *is*
 * lives in `FBuildingPieceRecord`, which is why this carries an id rather than
 * any state of its own: everything below is either derived from the record or
 * written straight back to it.
 *
 * Spawned dormant. A building piece does not move, and between raids it does
 * not change at all, so there is nothing for it to say to a client until it is
 * damaged or upgraded. A base of three thousand pieces then costs the
 * replication graph nothing while nobody is shooting it.
 */
UCLASS()
class COOPSURVIVAL_API ABuildingPiece : public AActor
{
	GENERATED_BODY()

public:
	ABuildingPiece();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void EndPlay(const EEndPlayReason::Type _Reason) override;

	// Called by the subsystem immediately after spawning. Drives the mesh on
	// the server and, through OnRep_PieceState, on every client.
	void InitialiseFromRecord(uint32 _PieceId, int32 _AssetIndex, int32 _Tier, int32 _MountIndex, float _Health,
	                          EBuildPieceShape _Shape);

	// Which of the asset's mounts this piece hangs by, or INDEX_NONE if it was
	// free-placed. Replicated because the ghost needs it: a client works out
	// where a piece's used mount sits to tell whether a socket is already
	// spoken for, and it cannot see the server's claims.
	UFUNCTION(BlueprintPure, Category = "Building")
	int32 GetMountIndex() const { return MountIndex; }

	uint32 GetPieceId() const { return PieceId; }

	UFUNCTION(BlueprintPure, Category = "Building")
	UBuildingPieceAsset* GetAsset() const;

	UFUNCTION(BlueprintPure, Category = "Building")
	int32 GetTier() const { return Tier; }

	// Re-reads mesh, material and durability for a tier the hammer just moved
	// this piece to
	void ApplyTier(int32 _NewTier, float _Health);

	// Swaps between the full mesh and the gable, after a roof or a wall beside
	// this piece was placed or removed
	void ApplyShape(EBuildPieceShape _NewShape);

	EBuildPieceShape GetShape() const { return Shape; }

	UStaticMeshComponent* GetMesh() const { return Mesh; }

	UHealthComponent* GetHealthComponent() const { return HealthComponent; }

protected:
	// Replicated together because a client cannot show the piece until it has
	// both: the asset says which shape, the tier says which mesh of it.
	UPROPERTY(ReplicatedUsing = OnRep_PieceState)
	int32 AssetIndex = INDEX_NONE;

	UPROPERTY(ReplicatedUsing = OnRep_PieceState)
	int32 Tier = 0;

	UPROPERTY(Replicated)
	int32 MountIndex = INDEX_NONE;

	// Which of the tier's meshes is drawn, and which way round
	UPROPERTY(ReplicatedUsing = OnRep_PieceState)
	EBuildPieceShape Shape = EBuildPieceShape::Full;

	UFUNCTION()
	void OnRep_PieceState();

	// The piece's own origin, which is what sockets are authored against. The
	// mesh hangs off it at whatever offset the tier names, so art with an
	// awkward pivot does not drag the sockets around with it.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Building")
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Building")
	TObjectPtr<UStaticMeshComponent> Mesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Building")
	TObjectPtr<UHealthComponent> HealthComponent;

	// Writes the damaged health back to the record, so it survives this actor
	// being dehydrated when the attacker walks away mid-raid
	UFUNCTION()
	void HandleHit(AActor* _Attacker);

	UFUNCTION()
	void HandleDeath(AActor* _Attacker);

	void RefreshVisuals();

private:
	// Not replicated. A client has no use for the server's ids, and handing
	// them out would let one enumerate the map's building.
	uint32 PieceId = InvalidPieceId;
};
