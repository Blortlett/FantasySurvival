// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "Corpse.generated.h"

class UHarvestableComponent;
class UHealthComponent;
class USkeletalMeshComponent;

/**
 * The body an animal leaves behind, and the only thing left of it.
 *
 * A corpse is butchered, not opened. There is no inventory on it, no widget and
 * no interaction interface — the player swings an axe at it, each landed blow
 * takes a share of a fixed yield, and the meat goes straight into their pack.
 * That is deliberately not a ULootTable: a table rolls a random set of stacks at
 * one moment, and a carcass is worth a known amount handed over in pieces.
 *
 * How much is left and what each blow is worth belong to the health and
 * harvestable components, which a tree carries too — so a carcass and a trunk
 * pay out through one implementation. What is left here is the body itself: how
 * it is hit, how long it lasts, and when it goes.
 */
UCLASS()
class COOPSURVIVAL_API ACorpse : public AActor
{
	GENERATED_BODY()

public:
	ACorpse();

	// Whether there is anything left to cut off. False once the last blow has
	// landed and the body is on its way out.
	UFUNCTION(BlueprintPure, Category = "Corpse")
	bool IsStripped() const;

protected:
	virtual void BeginPlay() override;

	// Reports the content mistakes that make a corpse look like broken code —
	// no physics asset to be hit on, nothing to pay out. Runs on every machine.
	void ValidateSetup() const;

	// Bound to the health component's delegates. Swinging at a corpse is
	// ordinary tool damage now — APlayerCharacter routes every landed swing
	// through one path and does not know a corpse from a tree — so what is left
	// here is what the body does about being cut, which is to stay a while
	// longer and then to go.
	UFUNCTION()
	void HandleHarvested(AActor* _Harvester);

	UFUNCTION()
	void HandleStripped(AActor* _Harvester);

	// The body. Root component, so physics settles the whole actor into a heap,
	// and blocks ECC_Visibility because that is the channel the axe traces on.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Corpse")
	TObjectPtr<USkeletalMeshComponent> CorpseMesh;

	// How much axe damage strips the body. Set it on this component's MaxHealth —
	// what the swings are working against, and what the payout below measures
	// progress as a fraction of.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Corpse")
	TObjectPtr<UHealthComponent> HealthComponent;

	// What the animal is worth and what it is worth it in. Fill in Yields on
	// this component — one entry for a carcass that is only meat, more if
	// something else comes off it.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Corpse")
	TObjectPtr<UHarvestableComponent> HarvestableComponent;

	// How long an untouched body stays in the world, or forever at zero. Landing a
	// swing starts the clock again, so a body is never pulled out from under
	// somebody working on it.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Corpse", meta = (ClampMin = "0.0"))
	float Lifetime = 300.0f;
};
