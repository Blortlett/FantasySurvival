// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "AnimalState.h"
#include "AnimalCharacter.generated.h"

class ACorpse;
class UHealthComponent;

// Fires on every machine when the animal's state changes. The server broadcasts
// from SetState, clients from OnRep_CurrentState.
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnAnimalStateChangedSignature, EAnimalState, PreviousState, EAnimalState, NewState);

// Fires on every machine each time the animal swings. Separate from the state
// change because a second swing while already in ATTACK is not a state change,
// and would otherwise replicate nothing for clients to play.
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnAnimalAttackSignature);

// Server side. Raised once, the moment the animal dies, before the body has
// gone anywhere — whoever spawned it listens to free its slot.
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnAnimalDiedSignature, AAnimalCharacter*, Animal);

/**
 * An animal in the world.
 *
 * This class holds what an animal *is* — its health, its disposition, and every
 * number that tells it apart from another species. It decides nothing. All the
 * decisions live in AAnimalAIController, which reads these values when it
 * possesses the pawn and runs on the server only.
 *
 * Everything a client needs is reachable from CurrentState, which replicates
 * down and raises OnAnimalStateChanged wherever it lands. Anim Blueprints and
 * effects hang off that event; nothing on a client writes back.
 */
UCLASS()
class COOPSURVIVAL_API AAnimalCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	// Sets default values for this character's properties
	AAnimalCharacter();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	//
	// Disposition
	//

	// What this animal does about a player it has noticed. The state machine
	// branches on this in one place only, when a stimulus resolves.
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Animal")
	EAnimalBehaviourType BehaviourType = EAnimalBehaviourType::PASSIVE;

	//
	// Perception. Read by the controller on possession — see the note on
	// RequestStimuliListenerUpdate there, without which these are ignored.
	//

	// How far this animal can see. Prey sees further than it can fight.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animal|Perception", meta = (ClampMin = "0.0"))
	float SightRadius = 1800.0f;

	// How far a target already seen has to get before it counts as lost. Kept
	// above SightRadius so a target hovering at the edge doesn't flicker.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animal|Perception", meta = (ClampMin = "0.0"))
	float LoseSightRadius = 2200.0f;

	// Full width of the vision cone. A forward-facing predator can be flanked;
	// an animal with eyes on the sides of its head can't.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animal|Perception", meta = (ClampMin = "0.0", ClampMax = "360.0"))
	float PeripheralVisionAngle = 90.0f;

	// How far away a noise still registers
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animal|Perception", meta = (ClampMin = "0.0"))
	float HearingRange = 2500.0f;

	// How long the animal stands and looks before it commits to a reaction. A
	// jumpy grazer bolts sooner than a bear decides to charge.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animal|Perception", meta = (ClampMin = "0.0"))
	float ReactionTime = 0.75f;

	// A player inside this is noticed whichever way the animal is facing, as
	// long as nothing solid stands between them
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animal|Perception", meta = (ClampMin = "0.0"))
	float AwarenessRadius = 400.0f;

	// The awareness radius for a crouched player
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animal|Perception", meta = (ClampMin = "0.0"))
	float CrouchedAwarenessRadius = 200.0f;

	//
	// Chase. A chasing animal tracks its target wherever it goes, until the
	// target dies or can't be reached.
	//

	// How long the target has to stay out of reach of the navmesh before the
	// animal gives up and flees. Long enough that a jump doesn't count.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animal|Chase", meta = (ClampMin = "0.0"))
	float UnreachableGiveUpTime = 2.0f;

	// How long the animal ignores a player it gave up chasing
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animal|Chase", meta = (ClampMin = "0.0"))
	float GiveUpIgnoreTime = 20.0f;

	//
	// Memory
	//

	// How long a PROVOCABLE animal stays angry after being hit, before settling
	// back into the disposition it was authored with.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animal|Memory", meta = (ClampMin = "0.0"))
	float ProvocationMemoryTime = 30.0f;

	//
	// Movement
	//

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animal|Movement", meta = (ClampMin = "0.0"))
	float WalkSpeed = 150.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animal|Movement", meta = (ClampMin = "0.0"))
	float RunSpeed = 700.0f;

	//
	// Patrol
	//

	// How far from where it spawned the animal will wander
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animal|Patrol", meta = (ClampMin = "0.0"))
	float PatrolRadius = 800.0f;

	// How long the animal stands still between patrol legs, rolled evenly
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animal|Patrol", meta = (ClampMin = "0.0"))
	float MinIdleTime = 2.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animal|Patrol", meta = (ClampMin = "0.0"))
	float MaxIdleTime = 6.0f;

	//
	// Combat. Unused by an animal that never attacks.
	//

	// How close the animal has to be to start a swing
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animal|Combat", meta = (ClampMin = "0.0"))
	float AttackRange = 200.0f;

	// How far away the target can be when the blow lands and still be hit.
	// Never shorter than AttackRange, so 0 leaves it equal to AttackRange.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animal|Combat", meta = (ClampMin = "0.0"))
	float AttackReach = 0.0f;

	// Speed the animal keeps moving at towards its target during the windup.
	// 0 stands it still from the moment it starts the swing.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animal|Combat", meta = (ClampMin = "0.0"))
	float AttackLungeSpeed = 0.0f;

	// How far off dead-ahead the target may be and still be hit, in degrees
	// either side. Re-checked at the strike, so turning away during the windup
	// is a way out.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animal|Combat", meta = (ClampMin = "0.0", ClampMax = "180.0"))
	float AttackAngleTolerance = 45.0f;

	// Delay between the swing starting and the damage landing
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animal|Combat", meta = (ClampMin = "0.0"))
	float AttackWindup = 0.5f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animal|Combat", meta = (ClampMin = "0.0"))
	float AttackDamage = 35.0f;

	// Rest between the damage landing and the animal being able to swing again
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animal|Combat", meta = (ClampMin = "0.0"))
	float AttackCooldown = 2.0f;

	//
	// Fleeing. Unused by an animal that never runs.
	//

	// How far ahead the animal aims each time it picks a spot to run to
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animal|Flee", meta = (ClampMin = "0.0"))
	float FleeDistance = 1200.0f;

	// How much room the animal wants before it stops running
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animal|Flee", meta = (ClampMin = "0.0"))
	float SafeDistance = 2500.0f;

	//
	// Dormancy. An ambusher that sits disguised until something hits it.
	//

	// Starts in DORMANT: no perception, no decisions, no movement, and the actor
	// net dormant. The first hit moves it to WAKING.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animal|Dormancy")
	bool bStartsDormant = false;

	// How long WAKING lasts before the animal goes after whoever hit it. Matches
	// the length of the wake animation.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animal|Dormancy", meta = (ClampMin = "0.0", EditCondition = "bStartsDormant"))
	float WakeDuration = 1.0f;

	// How long the animal stands in ROAR after WAKING, facing whoever hit it,
	// before it goes after them. Matches the length of the anim instance's
	// RoarAnimation. 0 skips the roar.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animal|Dormancy", meta = (ClampMin = "0.0", EditCondition = "bStartsDormant"))
	float WakeRoarDuration = 0.0f;

	//
	// Death
	//

	// How long the pawn outlives its death. With a CorpseClass the corpse spawns
	// at once and hides the pawn, so this only has to cover the corpse reaching
	// clients. Without one it is how long the ragdoll lies.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animal|Death", meta = (ClampMin = "0.0"))
	float RagdollTime = 5.0f;

	// The harvestable body this animal leaves, spawned the moment it dies in the
	// pose it died in. Left unset, the pawn ragdolls and disappears once
	// RagdollTime is up.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animal|Death")
	TSubclassOf<ACorpse> CorpseClass;

	//
	// State
	//

	// Raised on every machine when CurrentState changes. Bind cosmetics here
	// rather than polling — the server never runs anything visual.
	UPROPERTY(BlueprintAssignable, Category = "Animal")
	FOnAnimalStateChangedSignature OnAnimalStateChanged;

	// The only way CurrentState changes. Ignored anywhere but the server.
	void SetState(EAnimalState _NewState);

	UFUNCTION(BlueprintPure, Category = "Animal")
	EAnimalState GetCurrentState() const { return CurrentState; }

	// Raised on every machine when the animal swings. Bind the attack montage
	// here — whether the swing connects is settled separately, on the server.
	UPROPERTY(BlueprintAssignable, Category = "Animal")
	FOnAnimalAttackSignature OnAnimalAttack;

	// Announces a swing to every machine. Server only; the damage itself is the
	// controller's business.
	void TriggerAttack();

	// Server side. Fires once when the animal dies, while the body is still
	// where it fell.
	UPROPERTY(BlueprintAssignable, Category = "Animal")
	FOnAnimalDiedSignature OnAnimalDied;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Animal")
	UHealthComponent* HealthComponent;

protected:
	// Puts a dormant animal into DORMANT on every machine before anything
	// replicates, so no client draws a frame of the waking pose.
	virtual void PostInitializeComponents() override;

	// Called when the game starts or when spawned
	virtual void BeginPlay() override;

	// Movement only ticks while the animal is awake. Runs on every machine.
	void UpdateMovementForState();

	UFUNCTION()
	void AnimalDeath(AActor* _Attacker);

	UFUNCTION()
	void AnimalHit(AActor* _Attacker);

	// Protected so that the controller, which is not a subclass, has to go
	// through SetState. Anim Blueprints still read it directly.
	UPROPERTY(ReplicatedUsing = OnRep_CurrentState, BlueprintReadOnly, Category = "Animal")
	EAnimalState CurrentState = EAnimalState::IDLE;

	UFUNCTION()
	void OnRep_CurrentState(EAnimalState _PreviousState);

	// Bumped once per swing. Only the fact that it changed carries any meaning,
	// so it is free to wrap.
	UPROPERTY(ReplicatedUsing = OnRep_AttackCounter)
	uint8 AttackCounter = 0;

	UFUNCTION()
	void OnRep_AttackCounter();

	// Raises the state-change event and runs anything the new state needs doing
	// locally. Called from SetState on the server and OnRep on clients, so both
	// ends of the wire go through the same code.
	void ApplyStateChange(EAnimalState _PreviousState);

	// Stops collision and movement, then either freezes the pose for the corpse
	// to replace or ragdolls the pawn. Runs on every machine, from the state
	// replicating down.
	void StartDeathPresentation();

	// The server's half of dying: hand the slot back, let go of the controller,
	// and start the clock on the body.
	void HandleServerDeath();

	// Server side, once RagdollTime is up
	void FinishDeath();

	// Spawns the harvestable body in the pawn's place, posed as the pawn is.
	// Server only.
	void SpawnCorpse();

	// Server side. How the animal was moving when it died, handed to the corpse.
	FVector DeathVelocity = FVector::ZeroVector;

	bool bDeathPresentationStarted = false;

	FTimerHandle DeathTimerHandle;

	// Weak: an attacker can die, disconnect or be destroyed while the animal
	// still remembers them.
	TWeakObjectPtr<AActor> LastAttacker;

	// Server side. A PROVOCABLE animal fights back until this expires.
	bool bProvoked = false;
	float ProvokedUntilSeconds = 0.0f;

public:
	UHealthComponent* GetHealthComponent();

	UFUNCTION(BlueprintPure, Category = "Animal")
	AActor* GetLastAttacker() const { return LastAttacker.Get(); }

	// Whether a PROVOCABLE animal is still angry about being hit
	UFUNCTION(BlueprintPure, Category = "Animal")
	bool IsProvoked() const;
};
