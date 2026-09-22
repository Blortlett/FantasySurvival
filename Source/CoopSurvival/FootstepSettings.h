// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Chaos/ChaosEngineInterface.h"
#include "Engine/DeveloperSettings.h"

#include "FootstepSettings.generated.h"

/**
 * Project-wide footstep audio, under Project Settings → Game → Footsteps.
 *
 * What lives here is the bridge between what the ground is made of and what a
 * boot on it sounds like. The surface comes back from a trace as an
 * EPhysicalSurface — the same value whether the foot landed on painted
 * landscape or on a wooden foundation — and this is the table that turns it
 * into a cue.
 *
 * It is settings rather than pawn properties because the mapping is the same
 * for every pawn that will ever have feet, and because which cue goes with
 * which surface is content.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Footsteps"))
class COOPSURVIVAL_API UFootstepSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	static const UFootstepSettings& Get() { return *GetDefault<UFootstepSettings>(); }

	// Surface underfoot to the cue it plays. Point each entry at a cue that
	// picks its own variation per play, so one asset covers a whole surface.
	//
	// A surface with no entry falls through to DefaultSound. That is what makes
	// the table safe to fill in a bit at a time: geometry nobody has tagged yet
	// still makes a noise.
	UPROPERTY(EditAnywhere, Config, Category = "Footsteps")
	TMap<TEnumAsByte<EPhysicalSurface>, TSoftObjectPtr<USoundBase>> SurfaceSounds;

	// Played when the surface isn't in the map, and when a footfall finds no
	// ground at all. Leaving it empty silences untagged geometry, which is
	// worth doing once the world is tagged and silence means a real gap.
	UPROPERTY(EditAnywhere, Config, Category = "Footsteps")
	TSoftObjectPtr<USoundBase> DefaultSound;

	//
	// Trace
	//

	// How far above the feet the ground trace starts. Enough to clear a foot
	// planted slightly inside a step or a slope.
	UPROPERTY(EditAnywhere, Config, Category = "Footsteps|Trace", meta = (ClampMin = "0.0"))
	float TraceStartHeight = 20.0f;

	// How far below the feet it ends. Short — anything further down is not what
	// the character is standing on.
	UPROPERTY(EditAnywhere, Config, Category = "Footsteps|Trace", meta = (ClampMin = "1.0"))
	float TraceDepth = 30.0f;

	// Distance from the local listener past which a footfall is dropped before
	// it costs a trace.
	//
	// Every machine runs footsteps for every pawn, so this multiplies by the
	// player count. At full server size most of those pawns are out of earshot
	// and the whole cost of one is a distance compare. Keep it comfortably
	// wider than the footstep cue's attenuation or steps will pop in.
	UPROPERTY(EditAnywhere, Config, Category = "Footsteps|Trace", meta = (ClampMin = "100.0"))
	float MaxAudibleDistance = 4000.0f;

	//
	// Water
	//

	// Played when the foot is under a water surface, whatever is underneath it.
	// Wading through the shallows is water, not the sand below.
	UPROPERTY(EditAnywhere, Config, Category = "Footsteps|Water")
	TSoftObjectPtr<USoundBase> WaterSound;

	// Immersion past which footsteps stop entirely.
	//
	// Deep enough and the movement component is swimming, which stops footsteps
	// on its own. This covers the gap below that: walking down a steep shelf
	// still counts as grounded while chest-deep, and footfalls from somebody's
	// chin sound wrong.
	UPROPERTY(EditAnywhere, Config, Category = "Footsteps|Water", meta = (ClampMin = "0.0"))
	float MaxWadingDepth = 120.0f;
};
