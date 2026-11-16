// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "GameplayTagContainer.h"
#include "AnimalState.h"
#include "AnimalAttack.h"
#include "AnimalCharacter.generated.h"

class ACorpse;
class UHealthComponent;
class USoundBase;

// Fires on every machine when the animal's state changes. The server broadcasts
// from SetState, clients from OnRep_CurrentState.
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnAnimalStateChangedSignature, EAnimalState, PreviousState, EAnimalState, NewState);

// Fires on every machine each time the animal starts an attack, with that
// attack's index into AAnimalCharacter::Attacks. Separate from the state change
// because a second attack while already in ATTACK is not a state change, and
// would otherwise replicate nothing for clients to play.
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnAnimalAttackSignature, int32, AttackIndex);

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
	// Combat. Empty for an animal that never attacks.
	//

	// Every attack the animal can make, in priority order. The controller uses
	// the first one that is off its cooldown and has the target in range.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animal|Combat", meta = (TitleProperty = "Kind"))
	TArray<FAnimalAttack> Attacks;

	// The furthest any attack can be started from. 0 with no attacks.
	float GetLongestAttackRange() const;

	// The furthest a melee attack can be started from. 0 with no melee attack.
	float GetLongestMeleeRange() const;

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

	// Reported to the quest line when this animal dies, whoever killed it. A
	// Quest.Event.* tag, or empty for an animal no quest asks about.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animal|Death", meta = (Categories = "Quest.Event"))
	FGameplayTag DeathEventTag;

	//
	// Audio. Played locally on every machine with a listener, from the state
	// replicating down; nothing extra goes over the wire.
	//

	// Played the moment the animal turns on someone: entering CHASING, ATTACK
	// or ROAR from any calmer state. Attenuation and sound class belong on the
	// sound asset. Left unset, the animal is silent.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animal|Audio")
	TObjectPtr<USoundBase> AggroSound;

	// The shortest gap between two aggro sounds, so an animal that loses and
	// re-acquires a target in quick succession doesn't growl every time
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animal|Audio", meta = (ClampMin = "0.0"))
	float AggroSoundCooldown = 5.0f;

	// One paw landing. Played by the Animal Footstep notifies on the walk and
	// run animations, from the bone each one names.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animal|Audio")
	TObjectPtr<USoundBase> FootstepSound;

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

	// Raised on every machine when the animal starts an attack. Bind the attack
	// animation here — whether it connects is settled separately, on the server.
	UPROPERTY(BlueprintAssignable, Category = "Animal")
	FOnAnimalAttackSignature OnAnimalAttack;

	// Announces the start of Attacks[_AttackIndex] to every machine. Server
	// only; the damage itself is the controller's business.
	void TriggerAttack(int32 _AttackIndex);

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

	// Moves the old single-attack fields into Attacks[0]
	virtual void PostLoad() override;

	//
	// The single melee attack every animal had before Attacks. Still loaded,
	// and copied into the first entry of Attacks once by PostLoad; nothing
	// else reads them.
	//

	UPROPERTY()
	float AttackRange = 200.0f;

	UPROPERTY()
	float AttackReach = 0.0f;

	UPROPERTY()
	float AttackLungeSpeed = 0.0f;

	UPROPERTY()
	float AttackAngleTolerance = 45.0f;

	UPROPERTY()
	float AttackWindup = 0.5f;

	UPROPERTY()
	float AttackDamage = 35.0f;

	UPROPERTY()
	float AttackCooldown = 2.0f;

	// Set once the fields above have been copied into Attacks, and saved with
	// the asset so the copy happens once
	UPROPERTY()
	bool bLegacyAttackMigrated = false;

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

	// Bumped once per attack. Only the fact that it changed carries any
	// meaning, so it is free to wrap.
	UPROPERTY(ReplicatedUsing = OnRep_AttackCounter)
	uint8 AttackCounter = 0;

	// Which entry in Attacks the latest attack was. Written before the counter
	// is bumped, and replicated in the same update, so OnRep_AttackCounter
	// always reads the index that goes with it.
	UPROPERTY(Replicated)
	uint8 AttackIndex = 0;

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

	// Plays AggroSound if this change is the animal turning hostile. Does
	// nothing on a dedicated server, or for the state a client receives with
	// the actor itself: someone who joins or walks into range mid-chase
	// shouldn't hear a growl that happened before they arrived.
	void PlayStateSounds(EAnimalState _PreviousState);

	// World time of the last aggro sound on this machine, or negative if none
	float LastAggroSoundTime = -1.0f;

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
