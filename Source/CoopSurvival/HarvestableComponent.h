// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameplayTagContainer.h"

#include "HarvestableComponent.generated.h"

class UHealthComponent;
class UItemDefinition;

/**
 * Pays a player out for working something down — a tree for wood, a carcass for
 * meat.
 *
 * Sits next to a UHealthComponent and reads its pool. Each landed blow takes the
 * share of HarvestYield that the damage represents, so the whole thing is worth
 * a known amount handed over in pieces rather than a roll at one moment. That is
 * why this is not a ULootTable.
 *
 * Yield is a property of the thing being harvested, not the tool. A better axe
 * gets through a deer in fewer swings; it does not get more meat out of it. That
 * falls out of the arithmetic rather than being special-cased.
 *
 * Server only — it reads a pool only the server writes and hands items to a
 * component only the server can fill.
 */
UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class COOPSURVIVAL_API UHarvestableComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UHarvestableComponent();

	// How much of the yield is still in there. Server side; a client is never
	// told how far through something it is.
	UFUNCTION(BlueprintPure, Category = "Harvest")
	int32 GetRemainingYield() const { return FMath::Max(0, HarvestYield - GrantedYield); }

	UFUNCTION(BlueprintPure, Category = "Harvest")
	FGameplayTag GetResourceType() const { return ResourceType; }

protected:
	virtual void BeginPlay() override;

	// What kind of material this is worked for — Harvest.Wood, Harvest.Stone.
	//
	// Names the node to the tool swinging at it rather than to this component,
	// which never reads it. A tool looks the tag up to find how fast it works
	// this material and what it sounds like hitting it, so one tag is what makes
	// an axe good at trees and poor at rock.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Harvest")
	FGameplayTag ResourceType;

	// What this is worth, and what it is worth it in
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Harvest")
	TObjectPtr<UItemDefinition> HarvestItem;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Harvest", meta = (ClampMin = "0"))
	int32 HarvestYield = 10;

	// Bound to the sibling health component's OnHit and OnDeath. Both mean the
	// same thing here — somebody took a piece out of this — and the last blow is
	// only different in that it happens to empty the pool.
	UFUNCTION()
	void HandleDamaged(AActor* _Attacker);

private:
	// Works out what the harvester is owed and hands it over.
	//
	// Paid against cumulative progress rather than per blow. Rounding a share of
	// the yield each swing loses material every time — a deer worth 10 hands
	// over 8. Tracking the running total and paying the difference cannot: the
	// last blow puts Progress on exactly 1, because the health pool is clamped
	// at zero, so TargetGranted lands on HarvestYield exactly.
	//
	//   Progress      = 1 - (Health / MaxHealth)
	//   TargetGranted = FloorToInt(HarvestYield * Progress)
	//   ToGrant       = TargetGranted - GrantedYield
	//
	// It never needs the damage number, only where the pool ended up. That is
	// what lets one component serve anything with a health pool on it.
	void PayOut(AActor* _Attacker);

	UPROPERTY()
	TObjectPtr<UHealthComponent> HealthComponent;

	// How much of the yield has already been handed over
	int32 GrantedYield = 0;
};
