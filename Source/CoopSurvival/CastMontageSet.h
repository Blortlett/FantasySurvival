// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"

#include "CastMontageSet.generated.h"

class UAnimMontage;

/**
 * One swing of a chain, and the way out of it.
 *
 * The recovery starts from wherever the swing ended rather than from a pose
 * shared between them, so a chain that alternates sides carries one recovery
 * per side rather than one between them all. It plays only when nothing
 * follows the swing: a cast arriving first interrupts it, and the chain
 * continues from the side the hand is already on.
 *
 * Unreal blends out of a swing on its own where no recovery is authored, and
 * never pops doing it. What it cannot do is anticipate or settle, and the
 * recovery is the one moment in an exchange when the arm is stationary long
 * enough for that to show.
 */
USTRUCT(BlueprintType)
struct FCastSwingStep
{
	GENERATED_BODY()

	// The swing itself, played on the cast
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Cast Montages")
	TObjectPtr<UAnimMontage> Swing;

	// Played once the swing blends out with nothing following it. Left empty,
	// the swing blends back to the carry pose on its own.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Cast Montages")
	TObjectPtr<UAnimMontage> Recover;

	// Seconds cut from the front of the swing when the chain arrives at this
	// step already in motion, rather than starting here from the carry pose.
	//
	// The first step of a cycle is authored from rest, so it opens by winding
	// the arm back. Reached by the cycle wrapping, the arm is already wound —
	// the last step left it there — and those opening frames play a motion that
	// has already happened. Starting the clip past them is the pre-wound pose
	// the chain wants.
	//
	// Every later step follows a swing either way and needs nothing cut, so
	// this is zero on all of them and the chain is unchanged until it is set.
	//
	// Cut past a Spell Cast notify and the swing throws nothing on a wrapped
	// pass, since the notify it was waiting on is no longer in the part that
	// plays — see UAttackTypeData::bCastOnAnimNotify.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Cast Montages")
	float ContinuedStartSeconds = 0.0f;
};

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

	//
	// The chain — an ability that casts again every time the cooldown allows it
	//

	// Played one step per cast, advancing each time and wrapping at the end, for
	// an ability that keeps casting while the button is held. Two steps
	// alternate; three or more cycle. Empty falls through to the held phases
	// above, and then to the item's ActionMontage.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Cast Montages")
	TArray<FCastSwingStep> Cycle;

	// Seconds without a cast after which the next one starts the chain again
	// from its first step. Long enough to cover a recovery playing out, since a
	// chain continued before the arm is home continues from where the arm is.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Cast Montages")
	float CycleResetSeconds = 0.6f;

	// Whether each swing is stretched to fill the ability's cooldown, so the
	// chain has no dead air between swings and no swing cut off by the next one.
	//
	// Rate of fire is a gameplay number and a clip's length is an animation one.
	// Scaling one to the other is what lets the first be tuned without the second
	// being re-exported.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Cast Montages")
	bool bScaleCycleToCooldown = true;

	// Bounds on that stretch. Outside them the chain keeps the clip's own speed
	// and lets the seam show, rather than playing a swing slowly enough to read
	// as slow motion.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Cast Montages")
	float MinCyclePlayRate = 0.4f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Cast Montages")
	float MaxCyclePlayRate = 2.0f;

	// Whether there is a held half to play at all. A set carrying only an End
	// is one montage at the cast moment, which is the single-montage behaviour
	// under a different field name.
	bool HasHeldPhase() const { return Start != nullptr || Hold != nullptr; }

	// Whether this ability animates as a chain. Takes precedence over the held
	// phases: an ability that casts repeatedly is not one that stands on the
	// button, so the two are never authored together.
	bool HasCycle() const { return Cycle.Num() > 0; }

	// Whether anything is authored here. An empty set sends the caller back to
	// the item's ActionMontage.
	bool IsEmpty() const { return Start == nullptr && Hold == nullptr && End == nullptr && Cycle.Num() == 0; }
};
