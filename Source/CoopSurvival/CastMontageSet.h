// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"

#include "CastMontageSet.generated.h"

class UAnimMontage;

/**
 * An animation that lasts as long as the thing it is animating, in three
 * pieces: the same shape a jump has.
 *
 * A single montage is a clip of a fixed length, which is enough for an action
 * that is over on the frame it starts. Anything held — a staff winding up, a
 * shield standing — lasts for a length nobody knows at the time it begins, so
 * it is authored as a wind-up, a loop that covers however long it turns out to
 * be, and a release.
 *
 * Every field is optional and the set degrades in the obvious direction. No
 * Start begins at the loop, no Hold plays the wind-up and stops, and a set with
 * nothing in it falls back to the item's own ActionMontage played once — which
 * is what every item did before this existed.
 *
 * Hold is looped by the code that plays it rather than by the asset, so the
 * montage needs no sections and no next-section wiring of its own.
 */
USTRUCT(BlueprintType)
struct FCastMontageSet
{
	GENERATED_BODY()

	// The wind-up, played once. Blending out of it is what starts the loop, so
	// its blend out time is the length of the seam between the two.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Cast Montages")
	TObjectPtr<UAnimMontage> Start;

	// Looped from the end of Start until the cast ends, however long that is
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Cast Montages")
	TObjectPtr<UAnimMontage> Hold;

	// The release: the bolt leaving, or the shield coming down. Played on every
	// ending, including one that threw nothing, so the rig always has a way
	// back to the carry pose.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Cast Montages")
	TObjectPtr<UAnimMontage> End;

	// Seconds the loop takes to give way to End. Short, because the release is
	// the part the player is watching for.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Cast Montages")
	float EndBlendOutTime = 0.15f;

	// Whether there is a held half to play at all. A set carrying only an End
	// is one montage at the cast moment, which is the single-montage behaviour
	// under a different field name.
	bool HasHeldPhase() const { return Start != nullptr || Hold != nullptr; }

	// Whether anything is authored here. An empty set sends the caller back to
	// the item's ActionMontage.
	bool IsEmpty() const { return Start == nullptr && Hold == nullptr && End == nullptr; }
};
