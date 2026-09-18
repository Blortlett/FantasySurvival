// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "FoliageSuppressionState.generated.h"

class UInstancedStaticMeshComponent;

/**
 * One painted foliage instance that has been worked into an actor and should
 * not be drawn.
 *
 * The component reference survives the wire because an AInstancedFoliageActor is
 * placed in the level rather than spawned, so it is net-addressable by name on
 * every machine.
 */
USTRUCT()
struct FFoliageSuppression
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<UInstancedStaticMeshComponent> Component = nullptr;

	UPROPERTY()
	int32 InstanceIndex = INDEX_NONE;

	bool operator==(const FFoliageSuppression& _Other) const
	{
		return Component == _Other.Component && InstanceIndex == _Other.InstanceIndex;
	}
};

FORCEINLINE uint32 GetTypeHash(const FFoliageSuppression& _Suppression)
{
	return HashCombine(GetTypeHash(_Suppression.Component), ::GetTypeHash(_Suppression.InstanceIndex));
}

/**
 * Which painted foliage instances are currently standing in as actors, held as
 * replicated state so that every machine agrees.
 *
 * Chopping a tree used to be a multicast: the server spawned the actor and told
 * everyone connected to remove the instance. That reaches nobody who joins
 * afterwards, so a late joiner kept the painted tree *and* received the spawned
 * one and saw both. A replicated array has no such window — a client that joins
 * an hour in is handed the whole list on its first update and suppresses
 * everything on it before it draws a frame.
 *
 * One of these exists per world, spawned by UResourceRespawnSubsystem on the
 * server and always relevant. It is a replication surface and nothing else: the
 * subsystem decides what belongs on the list, this carries it.
 *
 * Instances are suppressed by collapsing their scale rather than by
 * RemoveInstance. Removal renumbers every instance after the one taken out and
 * rebuilds the hierarchical cull tree, which makes a stored index meaningless
 * the moment anyone else chops anything — two players felling trees in the same
 * frame could each remove the other's. A collapsed instance keeps its index
 * forever, which is what makes the entry below enough to find it again, and its
 * bounds collapse to a point so culling is unaffected.
 */
UCLASS(NotPlaceable)
class COOPSURVIVAL_API AFoliageSuppressionState : public AActor
{
	GENERATED_BODY()

public:
	AFoliageSuppressionState();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// Server side. Both return whether the list actually changed.
	bool AddSuppression(UInstancedStaticMeshComponent* _Component, int32 _InstanceIndex);
	bool RemoveSuppression(UInstancedStaticMeshComponent* _Component, int32 _InstanceIndex);

protected:
	virtual void BeginPlay() override;

	UPROPERTY(ReplicatedUsing = OnRep_Suppressed)
	TArray<FFoliageSuppression> Suppressed;

	UFUNCTION()
	void OnRep_Suppressed();

private:
	// Brings this machine's instances in line with the replicated list, in both
	// directions: anything newly on it is collapsed, anything that has dropped
	// off it is put back. Run on the server directly and on clients from the
	// OnRep, so one implementation drives every machine.
	void ApplySuppressionDelta();

	void SuppressInstance(const FFoliageSuppression& _Suppression);
	void RestoreInstance(const FFoliageSuppression& _Suppression);

	// What this machine has already collapsed, and the transform to put back
	// when it stops being suppressed.
	//
	// Held locally rather than replicated: the original transform is already
	// sitting in the instance when the suppression arrives, so every machine can
	// read its own copy and none of them need to be sent it.
	TMap<FFoliageSuppression, FTransform> AppliedSuppressions;
};
