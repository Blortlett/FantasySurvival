// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "GameplayTagContainer.h"

#include "Dragon.generated.h"

class ACorpse;
class APlayerCharacter;
class UAnimSequence;
class UAudioComponent;
class UHealthComponent;
class UNiagaraComponent;
class UNiagaraSystem;
class UPointLightComponent;
class UProjectileAttackData;
class USkeletalMeshComponent;
class USoundBase;
class USphereComponent;

// The stretch of flight a client needs to fly on its own.
//
// Points[1] is where the current leg starts and Points[2] where it ends.
// Points[0] only shapes the velocity at Points[1], and is ignored when
// StartVelocity is given. An open path is a patrol the server keeps appending
// to, so a client can run on into the legs past the current one but never
// onto the last, whose far velocity is not known yet. A closed path ends at
// its last point: at rest if bArriveAtRest, otherwise carrying on in a
// straight line until the server replaces it.
USTRUCT()
struct FDragonFlightPath
{
	GENERATED_BODY()

	UPROPERTY()
	TArray<FVector_NetQuantize10> Points;

	// Server world time at which the leg from Points[1] to Points[2] began
	UPROPERTY()
	double LegStartTime = 0.0;

	// Velocity at Points[1] when bHasStartVelocity is set
	UPROPERTY()
	FVector_NetQuantize10 StartVelocity = FVector::ZeroVector;

	UPROPERTY()
	bool bHasStartVelocity = false;

	UPROPERTY()
	bool bClosed = false;

	UPROPERTY()
	bool bArriveAtRest = false;

	// Flown at combat speed, gaining speed when descending and losing it when
	// climbing
	UPROPERTY()
	bool bCombat = false;
};

/**
 * A dragon that patrols the sky and hunts armed players.
 *
 * Flight. The dragon flies a chain of waypoints joined by cubic Hermite legs.
 * Only the server plans: it replicates a short window of waypoints and the
 * time the current leg began, and every machine evaluates the same curve
 * against the server clock each frame. A plan can start from wherever the
 * dragon is at whatever velocity, so a new plan never kinks the flight. A plan
 * that ends at rest is a hover, held with a slight bob and turned towards
 * FocusTarget on every machine.
 *
 * Combat. Twice a second the server looks for the nearest living player within
 * AggroRadius, measured flat, who carries an item marked bProvokesDragon in
 * their hotbar and whom it can see from its mouth (CanSee).
 * Anyone who damages the dragon is a target too. A target is kept until it
 * dies or leaves, or until another player damages the dragon after the
 * current target has been held for MinTargetTime. While it has a target the
 * dragon alternates hover attacks with strafing runs, and never does the same
 * one three times running. A hover attack spits projectiles. A strafing run
 * breathes fire across the target with the mouth held open.
 *
 * Fire breath. The server replicates only the time a breath began. Every
 * machine works out from it whether the mouth is open yet, and aims the stream
 * from the mouth along the dragon's nose pitched down, so the stream clients
 * see and the cone the server damages are the same. Only players take breath
 * damage. The effect and its light never run on a dedicated server.
 *
 * Death. With a CorpseClass the server spawns a harvestable ACorpse in the
 * mesh's pose, which hides the dragon on every machine as it arrives, and the
 * dragon's own mesh holds still. Without one the mesh ragdolls on every machine
 * and hides after CorpseTime. Either way the dragon comes back to patrol at full
 * health after RespawnTime, and any corpse still lying about is removed.
 *
 * Animation is picked on each machine by UDragonAnimInstance from the flight
 * itself and from AttackCounter, so nothing about it is replicated beyond
 * that counter.
 *
 * Audio (Docs/DragonAudioPlan.md) is worked out on each machine with a player
 * from state it already has: a wing flap at each Flap notify the anim instance
 * passes, a roar when FlightPath.bCombat comes on, the breath sound while
 * IsBreathingFire, and a cast HoverFireDelay after each AttackCounter change.
 * Every audio component keeps an absolute world rotation, because the shared
 * attenuation is a tall upright capsule that must not bank with the body.
 */
UCLASS()
class COOPSURVIVAL_API ADragon : public APawn
{
	GENERATED_BODY()

public:
	ADragon();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type _Reason) override;
	virtual void Tick(float _DeltaSeconds) override;

	UFUNCTION(BlueprintPure, Category = "Dragon")
	float GetBankAngle() const { return CurrentBankAngle; }

	UFUNCTION(BlueprintPure, Category = "Dragon")
	FVector GetFlightVelocity() const { return CurrentVelocity; }

	// Slow enough to be holding position rather than flying
	UFUNCTION(BlueprintPure, Category = "Dragon")
	bool IsHovering() const;

	UFUNCTION(BlueprintPure, Category = "Dragon")
	bool IsDead() const { return bIsDead; }

	// Goes up by one each time the dragon attacks with a projectile. Read by
	// the anim instance, which plays an attack whenever the value it last saw
	// changes.
	uint8 GetAttackCounter() const { return AttackCounter; }

	UFUNCTION(BlueprintPure, Category = "Dragon")
	bool IsBreathing() const { return BreathStartTime >= 0.0; }

	// Seconds since the current breath began, or 0 when not breathing
	float GetBreathElapsed() const;

	// True once a breath has run past BreathMouthOpenTime, which is when fire
	// comes out
	bool IsBreathingFire() const;

	// Where the fire stream leaves from and the way it points, the same on
	// every machine
	void GetBreathStream(FVector& _OutOrigin, FVector& _OutDirection) const;

	// Dev mode only (Docs/DevModePlan.md). Server only. Takes _Player as the
	// target at once, skipping the armed, range and MinTargetTime rules, and
	// starts a new attack on them.
	void DevForceTarget(APlayerCharacter* _Player);

	// Dev mode only (Docs/DevModePlan.md). Server only. Deals the dragon its
	// remaining health as damage from _Killer, so it dies as from any other blow.
	void DevKill(APlayerCharacter* _Killer);

	// Plays one wing flap, the combat set while FlightPath.bCombat. Called by
	// the anim instance at each Flap notify. Does nothing on a dedicated
	// server.
	void PlayWingFlap();

	//
	// Animation, read by UDragonAnimInstance
	//

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Dragon|Animation")
	TObjectPtr<UAnimSequence> FlyLoopAnim;

	// Played once on slowing into a hover, ending in the hover pose
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Dragon|Animation")
	TObjectPtr<UAnimSequence> FlyToHoverAnim;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Dragon|Animation")
	TObjectPtr<UAnimSequence> HoverLoopAnim;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Dragon|Animation")
	TObjectPtr<UAnimSequence> FlyAttackAnim;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Dragon|Animation")
	TObjectPtr<UAnimSequence> HoverAttackAnim;

	// Crossfade between any two animations
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Dragon|Animation", meta = (ClampMin = "0.0", Units = "s"))
	float AnimBlendTime = 0.4f;

	// Point in FlyAttackAnim where the jaw is open. A breath plays the clip up
	// to here, holds it while breathing, then plays the rest. Fire comes out
	// from this point on.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Dragon|Animation", meta = (ClampMin = "0.0", Units = "s"))
	float BreathMouthOpenTime = 0.4f;

	// Name of the skeleton notify placed on each downstroke in the clips. The
	// anim instance reads these as markers and calls PlayWingFlap.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Dragon|Audio")
	FName FlapNotifyName = TEXT("Flap");

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Dragon")
	TObjectPtr<USphereComponent> Body;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Dragon")
	TObjectPtr<USkeletalMeshComponent> Mesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Dragon")
	TObjectPtr<UHealthComponent> Health;

	// The fire stream. Attached at the mouth, aimed every frame while on.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Dragon")
	TObjectPtr<UNiagaraComponent> BreathEffect;

	// Lights the stream's smoke and what is under it. Its intensity on the
	// Blueprint is the full brightness it fades up to.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Dragon")
	TObjectPtr<UPointLightComponent> BreathLight;

	// Two flap players, alternated, so a flap never cuts off the tail of the
	// one before
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Dragon")
	TObjectPtr<UAudioComponent> FlapAudioA;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Dragon")
	TObjectPtr<UAudioComponent> FlapAudioB;

	// At the mouth, moved onto the socket in BeginPlay as BreathEffect is
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Dragon")
	TObjectPtr<UAudioComponent> RoarAudio;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Dragon")
	TObjectPtr<UAudioComponent> BreathAudio;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Dragon")
	TObjectPtr<UAudioComponent> FireballAudio;

	//
	// Patrol
	//

	// Circled instead of the spawn point when set
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dragon|Patrol")
	TObjectPtr<AActor> PatrolCentre;

	// How far from the centre waypoints may be placed, measured flat
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dragon|Patrol", meta = (ClampMin = "0.0", Units = "cm"))
	float PatrolRadius = 40000.0f;

	// Waypoint heights, above the centre
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dragon|Patrol", meta = (Units = "cm"))
	float MinAltitude = 6000.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dragon|Patrol", meta = (Units = "cm"))
	float MaxAltitude = 12000.0f;

	// Straight-line distance between consecutive waypoints, rolled evenly
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dragon|Patrol", meta = (ClampMin = "100.0", Units = "cm"))
	float MinLegLength = 8000.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dragon|Patrol", meta = (ClampMin = "100.0", Units = "cm"))
	float MaxLegLength = 20000.0f;

	// Largest change of heading from one leg to the next, either side
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dragon|Patrol", meta = (ClampMin = "0.0", ClampMax = "180.0", Units = "deg"))
	float MaxTurnAngle = 70.0f;

	//
	// Flight
	//

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dragon|Flight", meta = (ClampMin = "1.0", Units = "cm/s"))
	float FlightSpeed = 2500.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dragon|Flight", meta = (ClampMin = "0.0", ClampMax = "80.0", Units = "deg"))
	float MaxBankAngle = 35.0f;

	// How quickly the roll follows the turn
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dragon|Flight", meta = (ClampMin = "0.0"))
	float BankInterpSpeed = 2.0f;

	// Steepest climb or dive the body pitches to
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dragon|Flight", meta = (ClampMin = "0.0", ClampMax = "89.0", Units = "deg"))
	float MaxPitchAngle = 20.0f;

	// How quickly the body turns to face where it is going, or its target
	// while hovering
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dragon|Flight", meta = (ClampMin = "0.0"))
	float TurnInterpSpeed = 3.0f;

	// Below this fraction of FlightSpeed the dragon counts as hovering
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dragon|Flight", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float HoverSpeedFraction = 0.3f;

	// Rise and fall while hovering
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dragon|Flight", meta = (ClampMin = "0.0", Units = "cm"))
	float HoverBobHeight = 150.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dragon|Flight", meta = (ClampMin = "0.1", Units = "s"))
	float HoverBobPeriod = 3.0f;

	//
	// Combat flight
	//

	// Level speed while the dragon has a target
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dragon|Combat Flight", meta = (ClampMin = "1.0", Units = "cm/s"))
	float CombatFlightSpeed = 3500.0f;

	// Fastest the dragon gets by diving
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dragon|Combat Flight", meta = (ClampMin = "1.0", Units = "cm/s"))
	float MaxDiveSpeed = 6000.0f;

	// Fraction of gravity turned into speed while descending, and taken back
	// while climbing. Climbing never slows the dragon below CombatFlightSpeed.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dragon|Combat Flight", meta = (ClampMin = "0.0"))
	float DiveSpeedGain = 1.0f;

	// Distance over which speed gained in a dive bleeds back towards
	// CombatFlightSpeed in level flight, to 1/e of the excess
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dragon|Combat Flight", meta = (ClampMin = "0.0", Units = "cm"))
	float DiveSpeedFalloff = 40000.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dragon|Combat Flight", meta = (ClampMin = "0.0", ClampMax = "80.0", Units = "deg"))
	float CombatMaxBankAngle = 60.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dragon|Combat Flight", meta = (ClampMin = "0.0", ClampMax = "89.0", Units = "deg"))
	float CombatMaxPitchAngle = 35.0f;

	//
	// Targeting
	//

	// Armed players inside this flat distance are noticed
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dragon|Targeting", meta = (ClampMin = "0.0", Units = "cm"))
	float AggroRadius = 8000.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dragon|Targeting", meta = (ClampMin = "0.05", Units = "s"))
	float ScanInterval = 0.5f;

	// How long a target is held before damage from another player can pull the
	// dragon off it
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dragon|Targeting", meta = (ClampMin = "0.0", Units = "s"))
	float MinTargetTime = 10.0f;

	//
	// Hover attack
	//

	// Flat distance from the target the dragon hovers at
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dragon|Hover Attack", meta = (ClampMin = "0.0", Units = "cm"))
	float HoverDistance = 4000.0f;

	// Height above the target the dragon hovers at
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dragon|Hover Attack", meta = (Units = "cm"))
	float HoverHeight = 2500.0f;

	// How long the dragon hovers once it arrives
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dragon|Hover Attack", meta = (ClampMin = "0.0", Units = "s"))
	float HoverDuration = 10.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dragon|Hover Attack", meta = (ClampMin = "0.1", Units = "s"))
	float HoverFireInterval = 2.5f;

	// Time from the attack animation starting to the projectile leaving
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dragon|Hover Attack", meta = (ClampMin = "0.0", Units = "s"))
	float HoverFireDelay = 0.8f;

	// How far the target may move from where the hover was planned before the
	// dragon moves to a new hover point
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dragon|Hover Attack", meta = (ClampMin = "0.0", Units = "cm"))
	float HoverRepositionDistance = 2500.0f;

	// Length of the final, slowing leg into a hover when coming from far off.
	// The legs before it can dive and pick up speed.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dragon|Hover Attack", meta = (ClampMin = "0.0", Units = "cm"))
	float HoverBrakeDistance = 8000.0f;

	//
	// Strafing run
	//

	// Flat distance after the target that the run carries on for, and the
	// longest straight line-up before it
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dragon|Strafing Run", meta = (ClampMin = "0.0", Units = "cm"))
	float RunLength = 12000.0f;

	// Shortest straight line-up before the target. The line-up shrinks from
	// RunLength towards this when the dragon starts close to the target.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dragon|Strafing Run", meta = (ClampMin = "0.0", Units = "cm"))
	float MinRunLeadIn = 6000.0f;

	// Radius of the turns that line a run up, at CombatFlightSpeed. It grows
	// with the square of the speed, so a faster dragon swings wider.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dragon|Strafing Run", meta = (ClampMin = "100.0", Units = "cm"))
	float RunTurnRadius = 6000.0f;

	// Height above the target the run passes over it at
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dragon|Strafing Run", meta = (Units = "cm"))
	float RunHeight = 3000.0f;

	// How much higher than RunHeight the run ends. The next line-up dives back
	// down from there.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dragon|Strafing Run", meta = (Units = "cm"))
	float RunExitClimb = 3000.0f;

	//
	// Fire breath, on strafing runs
	//

	// Fire starts coming out this long before the dragon passes over the
	// target...
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dragon|Fire Breath", meta = (ClampMin = "0.0", Units = "s"))
	float BreathLeadTime = 1.0f;

	// ...and stops this long after
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dragon|Fire Breath", meta = (ClampMin = "0.0", Units = "s"))
	float BreathFollowTime = 1.5f;

	// How far below the nose the stream points
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dragon|Fire Breath", meta = (ClampMin = "-89.0", ClampMax = "89.0", Units = "deg"))
	float BreathDownAngle = 40.0f;

	// Length of the cone that burns
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dragon|Fire Breath", meta = (ClampMin = "0.0", Units = "cm"))
	float BreathRange = 3000.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dragon|Fire Breath", meta = (ClampMin = "0.0", ClampMax = "89.0", Units = "deg"))
	float BreathHalfAngle = 12.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dragon|Fire Breath", meta = (ClampMin = "0.05", Units = "s"))
	float BreathTickInterval = 0.2f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dragon|Fire Breath", meta = (ClampMin = "0.0"))
	float BreathDamagePerSecond = 40.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dragon|Fire Breath")
	TObjectPtr<UNiagaraSystem> BreathSystem;

	// Turns the effect relative to the stream direction, for a system that
	// does not emit along its own X axis
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dragon|Fire Breath")
	FRotator BreathEffectRotation = FRotator::ZeroRotator;

	// Where along the stream the light sits, as a fraction of BreathRange
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dragon|Fire Breath", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float BreathLightPosition = 0.4f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dragon|Fire Breath", meta = (ClampMin = "0.0", Units = "s"))
	float BreathLightFadeTime = 0.2f;

	//
	// Audio
	//

	// Wing flaps on patrol
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dragon|Audio")
	TObjectPtr<USoundBase> FlapSound;

	// Wing flaps while the flight plan is a combat one
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dragon|Audio")
	TObjectPtr<USoundBase> CombatFlapSound;

	// On going from patrol to combat
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dragon|Audio")
	TObjectPtr<USoundBase> RoarSound;

	// While fire comes out on a strafing run
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dragon|Audio")
	TObjectPtr<USoundBase> BreathSound;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dragon|Audio", meta = (ClampMin = "0.0", Units = "s"))
	float BreathSoundFadeOutTime = 0.4f;

	// As each hover attack's projectile leaves the mouth
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dragon|Audio")
	TObjectPtr<USoundBase> FireballSound;

	//
	// Projectile, on hover attacks
	//

	// Projectile class and damage. Only those are read; the aim is the
	// dragon's own.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dragon|Projectile")
	TObjectPtr<UProjectileAttackData> ProjectileAttack;

	// Where projectiles leave from. A bone name works too.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dragon|Projectile")
	FName MouthSocketName = TEXT("Mouth");

	//
	// Death
	//

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dragon|Death", meta = (ClampMin = "1.0"))
	float MaxHealth = 1500.0f;

	// How long the body lies before it hides
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dragon|Death", meta = (ClampMin = "0.0", Units = "s"))
	float CorpseTime = 30.0f;

	// How long after death the dragon comes back
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dragon|Death", meta = (ClampMin = "0.0", Units = "s"))
	float RespawnTime = 300.0f;

	// The harvestable body left where the dragon dies, spawned in the pose it
	// died in and carrying on at the speed it was flying. It hides the dragon as
	// it appears, and is removed when the dragon respawns. Left unset, the dragon
	// ragdolls and hides after CorpseTime.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dragon|Death")
	TSubclassOf<ACorpse> CorpseClass;

	// Reported to the quest line each time the dragon dies. The last chapter
	// waits on it, so the first kill during that chapter wins the game; kills
	// before it, or after the line is done, are ignored by the quest line.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dragon|Death", meta = (Categories = "Quest.Event"))
	FGameplayTag DeathEventTag;

private:
	enum class EDragonState : uint8
	{
		Patrol,
		Hover,
		Run,
		Dead,
	};

	// How many waypoints a patrol window holds. Four cover the current leg;
	// each one past that is a further leg a client can fly unaided.
	static constexpr int32 PatrolWindowSize = 6;

	//
	// Replicated
	//

	UPROPERTY(ReplicatedUsing = OnRep_FlightPath)
	FDragonFlightPath FlightPath;

	// What a hovering dragon turns to face
	UPROPERTY(Replicated)
	TObjectPtr<AActor> FocusTarget;

	UPROPERTY(ReplicatedUsing = OnRep_IsDead)
	bool bIsDead = false;

	UPROPERTY(Replicated)
	uint8 AttackCounter = 0;

	// Server time the current breath began, negative when not breathing
	UPROPERTY(Replicated)
	double BreathStartTime = -1.0;

	UFUNCTION()
	void OnRep_IsDead();

	UFUNCTION()
	void OnRep_FlightPath();

	//
	// Every machine
	//

	float CurrentBankAngle = 0.0f;
	FVector CurrentVelocity = FVector::ZeroVector;
	FRotator CurrentRotation = FRotator::ZeroRotator;
	bool bHasFlown = false;

	FTransform MeshRelativeTransform;

	// Breath light brightness from the Blueprint, and how far it has faded up
	float BreathLightMaxIntensity = 0.0f;
	float BreathLightAlpha = 0.0f;

	// Turns the effect and light on and off from IsBreathingFire, aims them,
	// and fades the light. Clients and listen servers only.
	void UpdateBreathVisuals(float _DeltaSeconds);

	// Last frame's FlightPath.bCombat, AttackCounter and IsBreathingFire, as
	// this machine saw them. Set from the replicated values in BeginPlay, so
	// a late joiner hears nothing for what happened before it arrived.
	bool bWasInCombat = false;
	uint8 LastHeardAttackCounter = 0;
	bool bWasBreathingFire = false;

	// Which of FlapAudioA and FlapAudioB plays the next flap
	bool bNextFlapOnB = false;

	FTimerHandle FireballSoundTimerHandle;

	// Plays the roar, breath and fireball sounds from changes in replicated
	// state. Clients and listen servers only.
	void UpdateAudio();

	void PlayFireballSound();

	// Creates an audio component on Body that never plays on its own and
	// never turns with the dragon
	UAudioComponent* CreateAudioComponent(const FName& _Name);

	// Speed through each waypoint and duration of each leg, indexed by the
	// leg's first waypoint. Worked out once per flight path change.
	TArray<float> WaypointSpeeds;
	TArray<float> LegDurations;

	// Refills WaypointSpeeds and LegDurations. Called on every change to
	// FlightPath.
	void RebuildFlightCache();

	float GetCruiseSpeed() const;

	double GetServerTime() const;

	float GetLegDuration(int32 _StartIndex) const;
	float ComputeLegDuration(int32 _StartIndex) const;

	// Server time at which the path passes the given waypoint
	double GetWaypointTime(int32 _Index) const;

	// Velocity the curve passes through the given waypoint with
	FVector GetWaypointVelocity(int32 _Index) const;

	// Index of the last leg a machine may fly on its own
	int32 GetLastFlyableLeg() const;

	// When a closed path reaches its last point
	double GetPathEndTime() const;

	// Position, velocity and acceleration on the path at the given server time.
	// False when the window is too short to evaluate.
	bool EvaluatePath(double _Time, FVector& _OutPosition, FVector& _OutVelocity, FVector& _OutAcceleration) const;

	void ApplyFlight(float _DeltaSeconds);

	void SetAliveCollision();

	// The mouth socket, or a point ahead of the dragon when the mesh has none
	FVector GetMouthLocation() const;

	// Ragdolls or restores the mesh to match bIsDead
	void OnDeathStateChanged(bool _bDead);

	//
	// Server only
	//

	EDragonState State = EDragonState::Patrol;

	TWeakObjectPtr<APlayerCharacter> Target;
	double TargetAcquiredTime = 0.0;

	FVector PatrolOrigin = FVector::ZeroVector;

	// Where the target stood when the current hover was planned
	FVector HoverAnchor = FVector::ZeroVector;
	double LastHoverPlanTime = -1000.0;

	EDragonState LastAttack = EDragonState::Patrol;
	int32 AttackStreak = 0;

	FTimerHandle LegTimerHandle;
	FTimerHandle ScanTimerHandle;
	FTimerHandle StateTimerHandle;
	FTimerHandle FireTimerHandle;
	FTimerHandle ShotTimerHandle;
	FTimerHandle BreathStartTimerHandle;
	FTimerHandle BreathStopTimerHandle;
	FTimerHandle BreathDamageTimerHandle;
	FTimerHandle DeathTimerHandle;

	// The body from the last death, removed on respawn so a late joiner never
	// has the living dragon hidden by an old corpse
	TWeakObjectPtr<ACorpse> SpawnedCorpse;

	// Starts the plan's window at the dragon's current position and velocity
	void BeginPlanFromCurrent();

	// Sets the timer that runs a state's next step at the given server time
	void SetTimerAt(FTimerHandle& _Handle, double _Time, void (ADragon::*_Function)());

	void StartPatrol();
	void AdvancePatrolLeg();
	FVector PickNextWaypoint() const;

	void ScanTargets();
	bool IsValidTarget(const APlayerCharacter* _Player) const;
	bool IsArmed(const APlayerCharacter* _Player) const;

	// True if a Visibility trace from the mouth reaches the player's eyes or
	// the middle of their body, so anything that stops the breath also hides
	// a player from being spotted
	bool CanSee(const APlayerCharacter* _Player) const;

	APlayerCharacter* FindArmedPlayerInRange() const;
	void SetTarget(APlayerCharacter* _Player);

	// Picks and starts the next attack on the current target
	void Engage();

	void StartHover();
	void PlanHover();
	void HoverFire();

	void StartRun();

	void StartBreath();
	void StopBreath();

	// Burns every player inside the stream's cone with a clear line from the
	// mouth
	void BreathDamageTick();

	// Appends waypoints that turn from the end of the plan, flying at its
	// start velocity, onto _End heading along _EndHeading: an arc, a straight
	// and an arc, the shortest such path. Height changes evenly along it.
	// False when no such path exists, with nothing appended.
	bool AppendTurningPath(const FVector& _End, const FVector& _EndHeading);

	// Starts the attack animation everywhere, and the projectile after _Delay
	void Attack(float _Delay);
	void FireProjectile();

	void ClearCombatTimers();

	UFUNCTION()
	void OnHealthHit(AActor* _Attacker);

	UFUNCTION()
	void OnHealthDeath(AActor* _Attacker);

	// Spawns CorpseClass in the mesh's place, posed as the mesh is
	void SpawnCorpse();

	void HideCorpse();
	void Respawn();
};
