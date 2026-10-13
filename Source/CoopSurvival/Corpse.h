// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "Corpse.generated.h"

class UHarvestableComponent;
class UHealthComponent;
class USkeletalMeshComponent;

/**
 * Where one of the corpse's physics bodies starts, in world space.
 */
USTRUCT()
struct FCorpseBodyPose
{
	GENERATED_BODY()

	UPROPERTY()
	FName BoneName;

	UPROPERTY()
	FTransform Transform;
};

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

	// Server only, between SpawnActorDeferred and FinishSpawning. Records where
	// each of this corpse's bodies sits on _Source, so the corpse falls from the
	// pose the body was in. _ReplacedActor is hidden on every machine as the
	// corpse appears.
	void InitialiseFromBody(AActor* _ReplacedActor, USkeletalMeshComponent* _Source, const FVector& _Velocity);

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:
	virtual void BeginPlay() override;

	// Teleports each body to its recorded pose and sets it moving. Every machine
	// runs this once, before the first physics step.
	void ApplyInitialPose();

	// Initial only. Arrives with the spawn, so a client places the bodies before
	// it ever draws them.
	UPROPERTY(Replicated)
	TArray<FCorpseBodyPose> InitialPose;

	UPROPERTY(Replicated)
	FVector_NetQuantize10 InitialVelocity;

	// The actor this corpse stands in for. Null on a client that never saw it.
	UPROPERTY(Replicated)
	TObjectPtr<AActor> ReplacedActor;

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
