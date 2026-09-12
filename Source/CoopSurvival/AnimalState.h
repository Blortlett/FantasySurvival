#pragma once
#include "CoreMinimal.h"

#include "AnimalState.generated.h"

// New entries go on the end. Blueprint default values serialise the enumerator's
// numeric value, so inserting one in the middle repoints every existing BP_*
// animal at the state that used to sit at that index.
UENUM(BlueprintType)
enum class EAnimalState : uint8
{
    IDLE,
    PATROL,
    EAT,
    CHASING,
    ATTACK,
    RUN_AWAY,
    ROAR,
    DEAD,
    ALERT // Stopped and facing a stimulus, working out what to do about it
};

UENUM(BlueprintType)
enum class EAnimalBehaviourType : uint8
{
    PASSIVE, // Runs away when the player is detected
    HOSTILE, // Attack the player on sight
    PROVOCABLE, // Doesn't react until attacked, then becomes hostile
    CHILL // Never reacts at all
};
