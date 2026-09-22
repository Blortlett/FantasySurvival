// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "Bed.generated.h"

class ACoopPlayerState;
class UDeployableComponent;
class UHealthComponent;
class USceneComponent;
class UStaticMeshComponent;

/**
 * A bed a player puts down to respawn at.
 *
 * A deployable rather than a building piece: it free-places on a surface, rides
 * whatever it was put on, and is never dehydrated, so unlike ABuildingPiece this
 * actor is the bed rather than a view that comes and goes. It carries a
 * UDeployableComponent to be tracked as one and a UHealthComponent to be
 * destroyable.
 *
 * The bed a player respawns at is held as a weak pointer on their
 * ACoopPlayerState, and the bed holds the matching weak pointer back. Two weak
 * pointers rather than a table keyed on player id, because a bed can leave for
 * several reasons — raided, removed by the subsystem, level unload, and
 * eventually taken down with the floor it stands on — and a weak pointer goes
 * stale on all of them at once. A stale pointer is exactly what respawning reads
 * as "no bed", so the fallback to a player start needs no bookkeeping of its
 * own.
 *
 * Placing a second bed overwrites the player state's pointer and leaves the
 * first one standing and orphaned. When that orphan is eventually destroyed it
 * clears the assignment only if the state still names it, so an old bed's death
 * cannot take the new bed's claim with it.
 */
UCLASS()
class COOPSURVIVAL_API ABed : public AActor
{
	GENERATED_BODY()

public:
	ABed();

	virtual void PostInitializeComponents() override;
	virtual void EndPlay(const EEndPlayReason::Type _Reason) override;

	// Where a player respawning here is put, in world space. The pawn adds its
	// own capsule half-height on top: how tall a player is is the pawn's fact,
	// not the bed's.
	UFUNCTION(BlueprintPure, Category = "Bed")
	FVector GetRespawnLocation() const;

	// Yaw only. A bed sits level, and a respawning player inheriting pitch or
	// roll from anything would come back leaning.
	UFUNCTION(BlueprintPure, Category = "Bed")
	float GetRespawnYaw() const { return GetActorRotation().Yaw; }

	UStaticMeshComponent* GetMesh() const { return Mesh; }

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Bed")
	TObjectPtr<UStaticMeshComponent> Mesh;

	// Authored to sit just above the mattress, since that is where a player
	// standing on the bed has their feet
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Bed")
	TObjectPtr<USceneComponent> RespawnPoint;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Bed")
	TObjectPtr<UHealthComponent> HealthComponent;

	// What makes this the view of a deployable record. Destruction and the
	// write-through of damage to that record are its business, not the bed's.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Bed")
	TObjectPtr<UDeployableComponent> DeployableComponent;

	// Server only. Claims the bed for whoever placed it, which is the whole of
	// how a bed is assigned — there is no interaction to set it later.
	UFUNCTION()
	void HandlePlaced(int32 _OwnerPlayerId);

	// Which player state this bed wrote itself onto, so its destruction can
	// clear that state again without searching for it
	TWeakObjectPtr<ACoopPlayerState> OwningState;

private:
	ACoopPlayerState* FindPlayerStateById(int32 _PlayerId) const;
};
