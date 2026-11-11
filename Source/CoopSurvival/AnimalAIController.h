// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "AnimalState.h"
#include "AnimalAIController.generated.h"

class AAnimalCharacter;
struct FAnimalAttack;
class UAIPerceptionComponent;
class UAISenseConfig_Sight;
struct FAIStimulus;

// Where the animal is in its swing. Not replicated and not exposed — clients
// see swings through the pawn's attack counter, never through this.
enum class EAnimalAttackPhase : uint8
{
	READY,
	WINDUP,
	COOLDOWN
};

/**
 * The brain behind an animal.
 *
 * Server only — AI controllers are never replicated, so none of this exists on
 * a client. Clients are told which state the animal is in and nothing else.
 *
 * One state machine drives every species. What tells a bear from a deer is the
 * tuning it reads off its pawn when it possesses it, and the single branch in
 * ResolveAlert deciding what a confirmed threat means to that animal.
 *
 * Decisions run on a timer rather than per frame, and slow down further when no
 * player is near. Tick is left for turning, which has to stay smooth.
 */
UCLASS()
class COOPSURVIVAL_API AAnimalAIController : public AAIController
{
	GENERATED_BODY()

public:
	AAnimalAIController();

	virtual void Tick(float _DeltaSeconds) override;

	virtual void OnPossess(APawn* _Pawn) override;
	virtual void OnUnPossess() override;

	// Called by the pawn on every non-lethal hit, after it has recorded the
	// attacker. Skips ALERT's pause and works whether or not the animal could
	// see who hit it: a PASSIVE animal bolts from them, and a HOSTILE or
	// provoked PROVOCABLE one chases them.
	void HandleHit(AActor* _Attacker);

protected:
	// Wait at a patrol destination before moving on to the next one.
	bool IsWaitingAtPatrolPoint = false;
	float PatrolWaitEndTime = 0.0f;

	// Next point the animal is rotating towards
	FVector NextPatrolDestination = FVector::ZeroVector;

	//
	// Perception
	//

	UPROPERTY(VisibleAnywhere, Category = "Animal AI")
	TObjectPtr<UAIPerceptionComponent> AnimalPerception;

	UPROPERTY(VisibleAnywhere, Category = "Animal AI")
	TObjectPtr<UAISenseConfig_Sight> SightConfig;

	// Pushes the possessed pawn's perception values into the sense config.
	// Called on possession, because a sense registered with one animal's
	// numbers would otherwise be shared by every animal in the world.
	void ConfigureSenses();

	UFUNCTION()
	void OnPerceptionUpdated(AActor* _SensedActor, FAIStimulus _Stimulus);

	// Players the sight sense currently reports. A set rather than a flag: an
	// animal can have one player in view and another behind it, and the answer
	// is different for each. Weak, because a player can disconnect while sensed.
	TArray<TWeakObjectPtr<APawn>> SensedPlayers;

	// Players inside the awareness radius with nothing solid in the way.
	// Rebuilt every decision by ScanPlayers.
	TArray<TWeakObjectPtr<APawn>> AwarePlayers;

	// Squared distance to the nearest player pawn, from the last ScanPlayers
	float NearestPlayerDistanceSquared = TNumericLimits<float>::Max();

	// One pass over every player: finds the nearest, for the distance throttle,
	// and fills AwarePlayers. Only a player already inside the radius costs a
	// line trace.
	void ScanPlayers();

	// One trace from the animal's eyes to the player on ECC_Visibility
	bool HasLineOfSightTo(const APawn* _Player) const;

	// Seen by the sight sense, or inside the awareness radius
	bool IsPerceived(const APawn* _Player) const;

	//
	// Targeting
	//

	TWeakObjectPtr<APawn> CurrentTarget;

	// Where the target was last known to be. While chasing, this follows the
	// target every decision whether it is perceived or not.
	FVector LastKnownTargetLocation = FVector::ZeroVector;

	// Whether UpdateTarget found a perceived, non-ignored player this decision
	bool bHasPerceivedTarget = false;

	void UpdateTarget();

	// CHASING or ATTACK. The animal is locked onto its target and tracks it
	// until it dies or can't be reached.
	bool IsChasing() const;

	// A player the animal gave up chasing, ignored until IgnoreUntilSeconds
	TWeakObjectPtr<APawn> IgnoredPlayer;
	float IgnoreUntilSeconds = 0.0f;

	bool IsIgnored(const APawn* _Player) const;

	// Whether this animal reacts to players at all. A chill animal never leaves
	// its patrol, and a provocable one only cares once something has hit it.
	bool ShouldReactToThreat() const;

	bool IsTargetWithin(float _Range) const;

	// Whether the target sits within _Tolerance degrees either side of the
	// animal's forward
	bool IsTargetInAttackAngle(float _Tolerance) const;

	// A target already on the floor is not worth swinging at. Anything with no
	// health component at all counts as alive rather than as a corpse.
	bool IsTargetAlive() const;

	// Interrupts a wandering animal that has noticed something
	void ConsiderThreat();

	//
	// Decision loop
	//

	UPROPERTY(EditDefaultsOnly, Category = "Animal AI|Performance", meta = (ClampMin = "0.01"))
	float DecisionInterval = 0.1f;

	// Past this distance from the nearest player, decisions run at a fraction of
	// the rate. Thirty animals patrolling an empty forest are not worth thirty
	// pathfinding queries a second.
	UPROPERTY(EditDefaultsOnly, Category = "Animal AI|Performance", meta = (ClampMin = "0.0"))
	float DecisionFalloffDistance = 6000.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Animal AI|Performance", meta = (ClampMin = "1"))
	int32 DistantDecisionDivisor = 5;

	FTimerHandle DecisionTimerHandle;
	int32 DecisionCounter = 0;

	void RunDecision();

	// Counts this decision and reports whether it should be thrown away because
	// nobody is close enough for it to matter
	bool ShouldSkipDistantDecision();

	//
	// Movement tuning
	//

	// Degrees per second the animal turns while standing and facing something
	UPROPERTY(EditDefaultsOnly, Category = "Animal AI|Movement", meta = (ClampMin = "0.0"))
	float TurnSpeed = 6.0f;

	// How far a chased target has to move before the path is recalculated.
	// Repathing on every decision would be several full pathfinds a second.
	UPROPERTY(EditDefaultsOnly, Category = "Animal AI|Movement", meta = (ClampMin = "0.0"))
	float RepathTolerance = 150.0f;

	// Melee range is multiplied by this before an animal waiting out a cooldown
	// gives up and chases again, so a target hovering on the boundary doesn't
	// flip the two states
	UPROPERTY(EditDefaultsOnly, Category = "Animal AI|Movement", meta = (ClampMin = "1.0"))
	float AttackBreakMultiplier = 1.2f;

	// How far off the nav mesh a flee destination may be and still be pulled
	// back onto it
	UPROPERTY(EditDefaultsOnly, Category = "Animal AI|Movement", meta = (ClampMin = "0.0"))
	float FleeProjectionExtent = 500.0f;

	//
	// State machine
	//

	void EnterState(EAnimalState _NewState);
	void TickState();

	void EnterIdle();
	void TickIdle();

	void EnterPatrol();
	void TickPatrol();

	void EnterAlert();
	void TickAlert();

	void EnterChasing();
	void TickChasing();

	// Paths to the target and records whether it can be reached. A failed
	// request, or a partial path ending further than the longest melee reach
	// from the target, counts as unreachable.
	void RequestChasePath();

	// The same reachability test as RequestChasePath, without moving. Used
	// while the animal holds its ground to throw, so that a target who comes
	// down within reach is noticed at once.
	void RefreshTargetReachability();

	// Whether a path that stops short of the target still ends close enough
	// for a melee attack to land
	bool DoesPartialPathReachTarget(const FVector& _PathEnd) const;

	void SetTargetReachable(bool _bReachable);

	// World time the target became unreachable, or negative while it is reachable
	float UnreachableSinceSeconds = -1.0f;

	// Flees from the target and ignores it for GiveUpIgnoreTime
	void GiveUpChase();

	void EnterAttack();
	void TickAttack();

	// The first attack in the pawn's list that is off its cooldown and has a
	// perceived target inside its range band. INDEX_NONE when there is none.
	int32 ChooseAttack() const;

	// Whether a ranged attack has the perceived target inside its range band,
	// cooldown or not. While one does, the animal holds its ground and throws
	// rather than walking closer.
	bool IsTargetInRangedBand() const;

	bool HasMeleeAttack() const;

	// The attack under way, or null between attacks
	const FAnimalAttack* GetCurrentAttack() const;

	// Starts Attacks[_AttackIndex]. Once started it plays out — whether it
	// lands is settled at the strike, not here.
	void BeginAttackWindup(int32 _AttackIndex);

	// The moment the blow lands or the projectile leaves. Puts the attack on
	// its cooldown and the animal into recovery whether it hits or not.
	void ExecuteStrike();

	// Applies a melee attack's damage, after re-checking reach and facing
	void StrikeMelee(const FAnimalAttack& _Attack);

	// Spawns a ranged attack's projectile, aimed where the target will be
	void FireProjectile(const FAnimalAttack& _Attack);

	EAnimalAttackPhase AttackPhase = EAnimalAttackPhase::READY;

	// World time the current windup or recovery finishes
	float AttackPhaseEndSeconds = 0.0f;

	// Index into the pawn's Attacks of the attack under way
	int32 CurrentAttackIndex = INDEX_NONE;

	// World time each of the pawn's attacks can next be used, by index
	TArray<float> AttackReadySeconds;

	void EnterRunAway();
	void TickRunAway();

	void EnterDead();

	// Dormancy. A dormant animal's controller does nothing at all: no decision
	// timer, no tick, no sight. All three start when it wakes.
	void EnterWaking();

	// WAKING is over. Goes after whoever hit it, or back to wandering if they
	// are gone.
	void FinishWaking();

	// Stands and faces the target for WakeRoarDuration. Reuses WakeTimerHandle.
	void EnterRoar();

	// ROAR is over. Goes after the target, or back to wandering if it is gone.
	void FinishRoar();

	// Starts the decision timer, the tick and sight
	void StartThinking();

	void SetSightEnabled(bool _bEnabled);

	FTimerHandle WakeTimerHandle;

	// The one place a behaviour type decides anything
	void ResolveAlert();

	// Seconds since the current state was entered. Read from world time rather
	// than accumulated, so skipped decisions don't distort it.
	float GetTimeInState() const;

	float StateEnteredSeconds = 0.0f;

	// Rolled fresh on entering IDLE
	float IdleDuration = 0.0f;

	// Where the last path was asked to end up, so TickChasing can tell whether
	// the target has moved enough to be worth another one
	FVector LastPathTargetLocation = FVector::ZeroVector;

	//
	// Helpers
	//

	UFUNCTION()
	void HandleAnimalStateChanged(EAnimalState _PreviousState, EAnimalState _NewState);

	bool MoveToRandomPointNearHome();

	// Picks ground away from the threat and heads for it. Returns false when
	// there is nowhere to go.
	bool FleeFrom(const FVector& _ThreatLocation);

	void FaceLocation(const FVector& _Location, float _DeltaSeconds);

	void SetMovementSpeed(float _Speed);

	// Set whether the character's movement component should face velocity on its own
	// Turned off whenever FaceLocation is setting rotation instead (ALERT,
	// CHASING, ATTACK), so the two don't fight over yaw each frame.
	void SetRotationMode(bool _UseMovementRotation);

	// Where the animal was when it was possessed, and the centre of its patrol
	FVector HomeLocation = FVector::ZeroVector;

	TObjectPtr<AAnimalCharacter> ThisAnimal;
};
