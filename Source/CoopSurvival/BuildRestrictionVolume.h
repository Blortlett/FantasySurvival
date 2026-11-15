// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Volume.h"

#include "BuildRestrictionVolume.generated.h"

/**
 * A region nobody may build in, placed around monuments and other shared ground.
 *
 * Inside it UBuildingSubsystem::GetBuildPrivilege answers Blocked for every
 * player, ahead of any ward stone, so building pieces, deployables and ward
 * stones are all refused by the same check that already gates placement. A ward
 * stone outside whose radius reaches in does not lift it.
 *
 * Nothing here replicates. The volume is a level actor loaded on every machine
 * and registers with the subsystem on each, so a client's ghost and HUD agree
 * with the server without being told anything, late joiners included.
 */
UCLASS()
class COOPSURVIVAL_API ABuildRestrictionVolume : public AVolume
{
	GENERATED_BODY()

public:
	ABuildRestrictionVolume(const FObjectInitializer& ObjectInitializer);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type _Reason) override;
};
