// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "EnemySpawner.generated.h"

class AAnimalCharacter;
class ANavMeshBoundsVolume;

/**
 * How many of one species the world should be holding at any moment.
 */
USTRUCT(BlueprintType)
struct FAnimalPopulation
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Population")
	TSubclassOf<AAnimalCharacter> AnimalClass;

	// The number kept alive. Two bears and five deer is two entries, not seven.
	UPROPERTY(EditAnywhere, Category = "Population", meta = (ClampMin = "0"))
	int32 Count = 0;
};

/**
 * One species owed back to the world, and the moment it is owed.
 */
USTRUCT()
struct FPendingRespawn
{
	GENERATED_BODY()

	UPROPERTY()
	TSubclassOf<AAnimalCharacter> AnimalClass;

	// World seconds, not a countdown, so a missed reconcile can't stretch it
	float DueSeconds = 0.0f;
};

/**
 * Keeps a fixed population of animals alive inside a set of nav mesh bounds.
 *
 * The spawner states what the world should look like — two bears, five deer —
 * and reconciles towards it on a timer. It does not spawn waves at players and
 * has no notion of difficulty. An animal that dies is owed back after
 * RespawnDelay, and the debt is paid the next time a navigable point can be
 * found for it.
 *
 * Server only. Animals replicate themselves down.
 *
 * Placement is bounded by nav mesh volumes rather than by distance from a
 * player because that is what makes the animal's own behaviour work: the
 * controller patrols with GetRandomReachablePointInRadius from wherever it
 * spawned, so an animal dropped off the nav mesh has nowhere to walk and stands
 * still forever.
 */
UCLASS()
class COOPSURVIVAL_API AEnemySpawner : public AActor
{
	GENERATED_BODY()

public:
	AEnemySpawner();

	UFUNCTION(BlueprintPure, Category = "Spawning")
	TArray<AAnimalCharacter*> GetAliveAnimals() const;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type _EndPlayReason) override;

private:
	// The regions the population lives in. Level actors can only be pointed at
	// from a placed instance, so this is set on the spawner in the level rather
	// than on the Blueprint asset. Left empty, every nav mesh bounds volume in
	// the level is used.
	UPROPERTY(EditInstanceOnly, Category = "Spawning")
	TArray<TObjectPtr<ANavMeshBoundsVolume>> SpawnVolumes;

	// One entry per species, each with its own headcount
	UPROPERTY(EditAnywhere, Category = "Spawning")
	TArray<FAnimalPopulation> Population;

	// How long a dead animal's place stays empty before something takes it
	UPROPERTY(EditAnywhere, Category = "Spawning", meta = (ClampMin = "0.0"))
	float RespawnDelay = 120.0f;

	// How often the world is compared against Population. Also the granularity
	// of RespawnDelay, so there is no point setting it finer than it needs.
	UPROPERTY(EditAnywhere, Category = "Spawning", meta = (ClampMin = "0.1"))
	float ReconcileInterval = 5.0f;

	// How much room a spawn wants from the nearest player, so animals don't
	// appear in front of somebody. Relaxed rather than obeyed to the point of
	// never spawning — see FindSpawnPoint.
	UPROPERTY(EditAnywhere, Category = "Spawning", meta = (ClampMin = "0.0"))
	float MinPlayerDistance = 3000.0f;

	// Points tried per spawn before the best one found so far is taken
	UPROPERTY(EditAnywhere, Category = "Spawning", meta = (ClampMin = "1"))
	int32 SpawnPointAttempts = 20;

	// Everything this spawner has put in the world and not yet seen die
	UPROPERTY()
	TArray<TObjectPtr<AAnimalCharacter>> AliveAnimals;

	// Deaths owed back, and first fills not yet placed
	TArray<FPendingRespawn> PendingRespawns;

	FTimerHandle ReconcileTimerHandle;

	// Compares the world against Population, queues whatever is missing, and
	// spawns whatever has come due
	void ReconcilePopulation();

	int32 CountAlive(const TSubclassOf<AAnimalCharacter>& _AnimalClass) const;
	int32 CountPending(const TSubclassOf<AAnimalCharacter>& _AnimalClass) const;

	AAnimalCharacter* SpawnAnimal(const TSubclassOf<AAnimalCharacter>& _AnimalClass);

	// A navigable point inside one of the volumes, lifted to stand the capsule
	// on the ground. False only when there is nowhere at all to put the animal.
	bool FindSpawnPoint(const TSubclassOf<AAnimalCharacter>& _AnimalClass, FVector& _OutLocation) const;

	// The volumes actually in play, resolving the empty-means-all default
	void GatherSpawnVolumes(TArray<ANavMeshBoundsVolume*>& _OutVolumes) const;

	// Squared, and MAX_flt when nobody is in the world yet
	float DistanceToNearestPlayerSquared(const FVector& _Location) const;

	UFUNCTION()
	void HandleAnimalDied(AAnimalCharacter* _Animal);
};
