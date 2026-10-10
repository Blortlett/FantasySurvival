// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "DeployableAsset.h"

#include "WardStoneAsset.generated.h"

/**
 * The catalog entry for a ward stone.
 *
 * A deployable like any other in every respect placement cares about, plus one
 * rule only it obeys: its zone may not overlap a ward stone the placer is not
 * authorised on. The placement solve needs to know it is placing one of these
 * before the actor exists, and ActorClass is soft, so the asset's own class is
 * what says so rather than a load of the Blueprint behind it.
 */
UCLASS(BlueprintType)
class COOPSURVIVAL_API UWardStoneAsset : public UDeployableAsset
{
	GENERATED_BODY()
};
