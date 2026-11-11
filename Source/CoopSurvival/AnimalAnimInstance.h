// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "AnimalState.h"
#include "AnimalAnimInstance.generated.h"

class AAnimalCharacter;
class UAnimMontage;
class UAnimSequenceBase;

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

	// Played on every machine for an attack whose own Animation is empty. Set
	// per species, and needs a slot node in the AnimGraph to play through.
	UPROPERTY(EditDefaultsOnly, Category = "Combat")
	TObjectPtr<UAnimMontage> AttackMontage;

	// Played through MontageSlot as a montage built on the fly, when neither
	// the attack nor AttackMontage has an animation. Saves authoring a montage
	// asset for a plain swing.
	UPROPERTY(EditDefaultsOnly, Category = "Combat")
	TObjectPtr<UAnimSequenceBase> AttackAnimation;

	UFUNCTION()
	void HandleAnimalAttack(int32 _AttackIndex);

	// Plays a montage as itself, and anything else through MontageSlot
	void PlayAttackAnimation(UAnimSequenceBase* _Animation);

	//
	// Dormancy
	//

	// The clip that takes a dormant animal from its disguise to its full form.
	// Held on its first frame through DORMANT and played out through WAKING, so
	// the disguise is the first frame of the wake.
	UPROPERTY(EditDefaultsOnly, Category = "Dormancy")
	TObjectPtr<UAnimSequenceBase> WakeAnimation;

	// Played once through MontageSlot each time the animal enters ROAR
	UPROPERTY(EditDefaultsOnly, Category = "Roar")
	TObjectPtr<UAnimSequenceBase> RoarAnimation;

	UPROPERTY(EditDefaultsOnly, Category = "Roar", meta = (ClampMin = "0.0"))
	float RoarBlendInTime = 0.15f;

	UPROPERTY(EditDefaultsOnly, Category = "Roar", meta = (ClampMin = "0.0"))
	float RoarBlendOutTime = 0.25f;

	// The slot node the AnimGraph plays montages through. The wake, the roar
	// and the attack all use it.
	UPROPERTY(EditDefaultsOnly, Category = "Montage")
	FName MontageSlot = TEXT("DefaultSlot");

	// How long the wake takes to hand back to the graph once it has played out
	UPROPERTY(EditDefaultsOnly, Category = "Dormancy", meta = (ClampMin = "0.0"))
	float WakeBlendOutTime = 0.25f;

private:
	// Holds, plays or drops the wake to match CurrentState
	void UpdateWakeAnimation();

	// The montage WakeAnimation was wrapped in, kept so it can be paused,
	// resumed and stopped
	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> WakeMontage;

	// Picks up the pawn and moves the attack binding onto it. Safe to call
	// repeatedly: the owner isn't always there on the first update, and this
	// instance can outlive the pawn it was built against.
	void ResolveOwner();
};
