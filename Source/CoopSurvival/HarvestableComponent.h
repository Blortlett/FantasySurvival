// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameplayTagContainer.h"

#include "HarvestableComponent.generated.h"

class APlayerCharacter;
class UHealthComponent;
class UItemDefinition;

/**
 * One of the things a node is worth, and how much of it is in there.
 */
USTRUCT(BlueprintType)
struct FHarvestYield
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Harvest")
	TObjectPtr<UItemDefinition> Item = nullptr;

	// How much of it the whole node holds, not how much a swing gives
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Harvest", meta = (ClampMin = "1"))
	int32 Quantity = 10;
};

/**
 * Pays a player out for working something down — a tree for wood, a rock for
 * stone and a little raw rune, a carcass for meat.
 *
 * Sits next to a UHealthComponent and reads its pool. Each landed blow takes the
 * share of the yield that the damage represents, so the whole thing is worth a
 * known amount handed over in pieces rather than a roll at one moment. That is
 * why this is not a ULootTable.
 *
 * Yield is a property of the thing being harvested, not the tool. A better axe
 * gets through a deer in fewer swings; it does not get more meat out of it. That
 * falls out of the arithmetic rather than being special-cased.
 *
 * **Several resources come out of one node as a drawn bag.** A rock holding 1000
 * stone and 100 rune is 1100 units, and a blow that takes a tenth of its health
 * draws 110 of them. Which 110 is random, weighted by what is still in there —
 * so the mix varies swing to swing while the totals cannot: a resource that has
 * run out is simply no longer in the bag to draw, and the last blow empties it.
 * Over-drawing rune early means less rune left to draw later, which is what
 * makes the ratio correct itself without anything having to track it.
 *
 * YieldVariance is the width of that randomness, and setting it to zero gives
 * fixed ratios — every swing pays out strictly in proportion. Nothing else
 * changes, so the choice between "random mix" and "fixed quantities" is one
 * float rather than two implementations.
 *
 * Server only — it reads a pool only the server writes and hands items to a
 * component only the server can fill. Nothing here replicates: what reaches the
 * other machines is the inventory the items land in, which would replicate the
 * same whether they came from one resource or three.
 */
UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class COOPSURVIVAL_API UHarvestableComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UHarvestableComponent();

	// How many units of anything are still in there. Server side; a client is
	// never told how far through something it is.
	UFUNCTION(BlueprintPure, Category = "Harvest")
	int32 GetRemainingYield() const;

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
	//
	// One tag for the node, not one per resource: it describes what is being
	// swung at, and a rock is stone to swing at however much rune is in it.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Harvest")
	FGameplayTag ResourceType;

	// Everything the node is worth. One entry is the ordinary case; a rock with
	// rune in it is two.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Harvest")
	TArray<FHarvestYield> Yields;

	// How far a single blow's mix may stray from the strict proportion, as a
	// fraction of it. At 0.35 a blow owed 10 stone pays between 6 and 13; at 0
	// it pays 10 every time and the ratios are fixed.
	//
	// Only ever the mix within a blow. The totals are fixed at any variance,
	// because what is drawn is bounded by what is left.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Harvest",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float YieldVariance = 0.35f;

	// Bound to the sibling health component's OnHit and OnDeath. Both mean the
	// same thing here — somebody took a piece out of this — and the last blow is
	// only different in that it happens to empty the pool.
	UFUNCTION()
	void HandleDamaged(AActor* _Attacker);

private:
	// Works out how much the harvester is owed and hands it over.
	//
	// Paid against cumulative progress rather than per blow. Rounding a share of
	// the yield each swing loses material every time — a deer worth 10 hands
	// over 8. Tracking the running total and paying the difference cannot: the
	// last blow puts Progress on exactly 1, because the health pool is clamped
	// at zero, so the target lands on the full yield exactly.
	//
	//   Progress    = 1 - (Health / MaxHealth)
	//   TargetUnits = FloorToInt(TotalUnits * Progress)
	//   UnitsOwed   = TargetUnits - UnitsTaken
	//
	// It never needs the damage number, only where the pool ended up. That is
	// what lets one component serve anything with a health pool on it.
	void PayOut(AActor* _Attacker);

	// Splits _Units between whatever is still in the node and hands each share
	// over. Random in the mix, exact in the totals.
	void DrawAndGrant(int32 _Units, APlayerCharacter* _Harvester);

	// How much of entry _Index has not been handed over yet
	int32 GetRemainingFor(int32 _Index) const;

	UPROPERTY()
	TObjectPtr<UHealthComponent> HealthComponent;

	// How much of each entry has already been handed over, one for one with
	// Yields
	TArray<int32> GrantedYields;

	// Everything the node holds, summed once at BeginPlay because it is read on
	// every blow and never changes
	int32 TotalUnits = 0;
};
