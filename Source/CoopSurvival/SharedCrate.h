// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "LootContainer.h"

#include "SharedCrate.generated.h"

/**
 * A crate the players stock themselves — a shared stash rather than a reward.
 * items can be put in as well as taken out
 * A loot table will still spawn items so dont put one in
 */
UCLASS()
class COOPSURVIVAL_API ASharedCrate : public ALootContainer
{
    GENERATED_BODY()

public:
    ASharedCrate(const FObjectInitializer& ObjectInitializer);
};
