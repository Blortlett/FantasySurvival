// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ResourceRespawnSubsystem.generated.h"

class AFoliageSuppressionState;
class AResourceNode;
class UInstancedStaticMeshComponent;

/**
 * One thing waiting to come back, and when.
 *
 * Two kinds in one struct, told apart by whether FoliageInstanceIndex is set. A
 * node that started life as a painted foliage instance goes back to being one —
 * its index never moved, so restoring it is writing a transform. Anything else
 * is spawned fresh from its class. No actor pointer either way: the thing this
 * describes was destroyed long before this record comes due.
 */
USTRUCT()
struct FResourceRespawnRecord
{
	GENERATED_BODY()

	// Seconds on the world clock, not a countdown. Ordering the heap by a
	// deadline means nothing has to be decremented as time passes.
	double DueTime = 0.0;

	UPROPERTY()
	TSubclassOf<AActor> ActorClass;

	FTransform Transform = FTransform::Identity;

	UPROPERTY()
	TObjectPtr<UInstancedStaticMeshComponent> FoliageComponent = nullptr;

	int32 FoliageInstanceIndex = INDEX_NONE;

	bool IsFoliageRestore() const { return FoliageInstanceIndex != INDEX_NONE; }

	// Orders the heap. Earliest deadline at the front.
	bool operator<(const FResourceRespawnRecord& _Other) const { return DueTime < _Other.DueTime; }
};

/**
 * Brings depleted resource nodes back, and owns the swap that turns a painted
 * foliage instance into one.
 *
 * Server-only and unreplicated, on the same terms as UBuildingSubsystem. What
 * clients need to know about reaches them through the node actors they are sent
 * and through AFoliageSuppressionState; a client that could read this would know
 * where every chopped tree is about to reappear.
 *
 * **The loop costs nothing while nothing is due.** Pending respawns sit in a
 * min-heap ordered by deadline and exactly one timer is armed, for the front
 * entry alone. Enqueuing something sooner re-arms it; the callback pops
 * everything now due and re-arms for whatever is left. A sweep over the pending
 * list every second would also have been cheap enough at these counts, but it
 * pays that cost forever and this pays it only when something actually happens:
 *
 *   nothing pending     sweep: a timer a second     heap: nothing at all
 *   N pending, idle     sweep: O(N) a second        heap: nothing at all
 *   node depletes       sweep: --                   heap: O(log N) once
 *   respawn due         sweep: --                   heap: O(log N) once
 *
 * Nothing here is about resources specifically. ScheduleActorRespawn takes a
 * class and a transform, which is all ALootContainer needs to cycle an emptied
 * chest through the same queue.
 */
UCLASS()
class COOPSURVIVAL_API UResourceRespawnSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void OnWorldBeginPlay(UWorld& _World) override;
	virtual void Deinitialize() override;
	virtual bool DoesSupportWorldType(const EWorldType::Type _WorldType) const override;

	// Puts one back after _Delay seconds. The general form — resource nodes and
	// emptied loot chests both arrive here.
	void ScheduleActorRespawn(TSubclassOf<AActor> _Class, const FTransform& _Transform, float _Delay);

	// Puts a suppressed foliage instance back after _Delay seconds, which is
	// what a node that was painted rather than placed respawns as.
	void ScheduleFoliageRestore(UInstancedStaticMeshComponent* _Component, int32 _InstanceIndex, float _Delay);

	// Which node a painted instance stands up as, from the harvest settings.
	// Null for anything painted that is only scenery.
	TSubclassOf<AResourceNode> ResolveNodeClass(const UInstancedStaticMeshComponent* _Component) const;

	// Stands an actor up in place of a painted instance and hides the instance
	// on every machine. The first swing at a tree runs this; every swing after
	// it lands on the actor.
	//
	// Returns the spawned actor, or null if the instance was already taken —
	// two players can swing at the same tree in one frame.
	AActor* ReplaceFoliageInstance(UInstancedStaticMeshComponent* _Component, int32 _InstanceIndex,
		TSubclassOf<AActor> _ActorClass);

private:
	bool HasAuthority() const;

	// Ensures the replicated suppression list exists, spawning it on first use.
	AFoliageSuppressionState* GetSuppressionState();

	void Enqueue(FResourceRespawnRecord&& _Record);

	// Arms the timer for the front of the heap, or clears it when the heap is
	// empty. Every path that changes the front goes through here.
	void RearmTimer();

	// Pops everything due and re-arms for the rest
	void ProcessDueRespawns();

	// Runs one record. Returns false when the spot is occupied and the record
	// should be put back for another go rather than dropped.
	bool TryRespawn(const FResourceRespawnRecord& _Record);

	// Is there room to put this back, or has somebody built on it since
	bool IsSpawnLocationClear(const FResourceRespawnRecord& _Record) const;

	// A deadline _Delay from now, spread by +/-RespawnJitterFraction.
	//
	// A player clearing a rock field queues a dozen nodes within a few seconds
	// of each other. Without the spread they all come due on the same frame
	// minutes later, which both spikes the server and looks nothing like a
	// field recovering.
	double MakeDueTime(float _Delay) const;

	UPROPERTY()
	TArray<FResourceRespawnRecord> PendingRespawns;

	UPROPERTY()
	TObjectPtr<AFoliageSuppressionState> SuppressionState;

	FTimerHandle RespawnTimer;

	// How far either side of the requested delay a respawn may land
	static constexpr float RespawnJitterFraction = 0.1f;

	// How long a blocked respawn waits before trying again
	static constexpr float BlockedRetryDelay = 30.0f;

	// How much room a node wants before it comes back, in centimetres. Roughly a
	// trunk's worth — enough to keep a tree out of somebody's doorway without
	// refusing to grow anywhere near a base.
	static constexpr float RespawnClearanceRadius = 100.0f;

	// Floor on the timer, so a record already overdue when it is queued cannot
	// arm a zero-length timer and re-enter the callback from inside itself
	static constexpr float MinimumTimerInterval = 0.05f;
};
