// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "BuildingPiece.h"
#include "GameplayTagContainer.h"
#include "InteractionInterface.h"

#include "DoorPiece.generated.h"

// Fired on every machine when the door opens or shuts. The swing and the sound
// hang off this rather than polling IsOpen.
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnDoorPieceOpenChanged, bool, bIsOpen);

/**
 * A door hung in a doorframe.
 *
 * A building piece rather than a deployable, and being interactable has nothing
 * to do with that: interaction is dispatched off IInteractionInterface on the
 * actor, so it is orthogonal to the category. What makes a door a piece is that
 * it snaps to a socket, that only one may occupy that socket, and that it
 * belongs to a base and dehydrates with it. See DoorsAndLocksPlan.md.
 *
 * **Open is not persisted.** It lives on this actor and nowhere else, so a base
 * that dehydrates and comes back has its doors shut. That is deliberate: a piece
 * record is otherwise fully derivable from its parent and socket, and putting
 * transient state into it would cost that invariant for a door you left open.
 *
 * **Locked is not stored here either**, and needs no storage at all. The lock is
 * simply the piece occupying this door's lock socket, and who placed it is
 * already on that piece's record as OwnerPlayerId. A door with no lock opens for
 * anyone; a door with one opens for the player who put it there.
 *
 * The C++ owns the rule and the replicated state; the Blueprint owns the
 * movement, as ALockedDoor already does it — bIsOpen replicates, every machine
 * runs OnOpenChanged, and a timeline in the subclass swings the mesh.
 */
UCLASS()
class COOPSURVIVAL_API ADoorPiece : public ABuildingPiece, public IInteractionInterface
{
	GENERATED_BODY()

public:
	ADoorPiece();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// Server only, reached through APlayerCharacter::Server_Interact
	virtual void OnInteract_Implementation(AActor* _Instigator) override;

	UFUNCTION(BlueprintPure, Category = "Door")
	bool IsOpen() const { return bIsOpen; }

	// The player id of whoever owns the lock on this door, or INDEX_NONE when it
	// carries no lock.
	//
	// Server only in practice: it reads the subsystem's claim table, which is
	// authoritative and unreplicated, so a client gets INDEX_NONE and must not
	// draw a conclusion from it.
	int32 GetLockOwnerPlayerId() const;

	// Whether this door would open for that actor right now. Server side, and
	// the same question OnInteract asks.
	UFUNCTION(BlueprintPure, Category = "Door")
	bool CanBeOpenedBy(AActor* _Actor) const;

	UPROPERTY(BlueprintAssignable, Category = "Door")
	FOnDoorPieceOpenChanged OnOpenChanged;

protected:
	// Which of this piece's sockets a lock mounts to. Authored rather than
	// hardcoded, so a door shape with its lock somewhere unusual is data.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Door", meta = (Categories = "Build.Socket"))
	FGameplayTag LockSocketType;

	UPROPERTY(ReplicatedUsing = OnRep_IsOpen)
	bool bIsOpen = false;

	UFUNCTION()
	void OnRep_IsOpen();

	// Runs on every machine — the server from OnInteract, clients from
	// OnRep_IsOpen
	void ApplyOpenState();
};
