// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "AnimalState.h"
#include "AnimalAnimInstance.generated.h"

class AAnimalCharacter;
class UAnimMontage;

/**
 * Anim data for every animal rig.
 *
 * The state machine publishes CurrentState and the movement component publishes
 * velocity; this turns both into variables an AnimBP can read. Nothing here is
 * written from the graph, and nothing here decides anything — a client that
 * disagreed with the server about what an animal is doing would only be lying
 * to the player looking at it.
 *
 * One instance class covers every species. The clips differ, so each species
 * gets its own AnimBP parented to this, and the blend space and attack montage
 * are set there rather than shared.
 */
UCLASS()
class COOPSURVIVAL_API UAnimalAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	virtual void NativeInitializeAnimation() override;
	virtual void NativeUpdateAnimation(float _DeltaSeconds) override;
	virtual void NativeUninitializeAnimation() override;

protected:
	UPROPERTY(BlueprintReadOnly, Category = "Owner")
	TObjectPtr<AAnimalCharacter> OwningAnimal;

	//
	// Locomotion
	//

	// Horizontal speed only, and the blend space's only input. The controller
	// drives walking and running by setting MaxWalkSpeed rather than by asking
	// for a gait, so the speed the body is actually travelling at is the one
	// honest source for which cycle to play.
	UPROPERTY(BlueprintReadOnly, Category = "Locomotion")
	float GroundSpeed = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "Locomotion")
	bool IsMoving = false;

	// Below this the rig plays idle, so residual velocity from a path request
	// finishing doesn't keep a walk cycle alive after the animal has stopped.
	UPROPERTY(EditDefaultsOnly, Category = "Locomotion")
	float MovingSpeedThreshold = 10.0f;

	//
	// State
	//

	// Mirrors the pawn's replicated state. Locomotion reads GroundSpeed instead;
	// this is for the poses that aren't a function of speed — a graze in EAT, a
	// telegraph in ROAR — and for anything that wants to branch on disposition.
	UPROPERTY(BlueprintReadOnly, Category = "State")
	EAnimalState CurrentState = EAnimalState::IDLE;

	//
	// Combat
	//

	// Played on every machine each time the animal swings. Set per species, and
	// needs a slot node in the AnimGraph to play through.
	UPROPERTY(EditDefaultsOnly, Category = "Combat")
	TObjectPtr<UAnimMontage> AttackMontage;

	UFUNCTION()
	void HandleAnimalAttack();

private:
	// Picks up the pawn and moves the attack binding onto it. Safe to call
	// repeatedly: the owner isn't always there on the first update, and this
	// instance can outlive the pawn it was built against.
	void ResolveOwner();
};
