// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "SpellProjectile.generated.h"

class AShieldBarrier;
class APawn;
class UAudioComponent;
class UNiagaraComponent;
class UNiagaraSystem;
class UProjectileAttackData;
class UProjectileMovementComponent;
class USoundBase;
class USphereComponent;
class UStaticMeshComponent;

/**
 * What a projectile spell is once it has left the wand.
 *
 * Spawned on the server and replicated, so every machine watches the same bolt
 * travel. Each spell names its own Blueprint subclass, so what a bolt looks
 * like in flight — and so which element it is — comes with the class rather
 * than with anything replicated.
 *
 * Damage stays on the server and is never replicated. Nothing on a client needs
 * to know the number, and anything a client is told it could also be made to
 * say.
 *
 * The flyby sound is the one thing here that is neither replicated nor shared.
 * Every machine that has ears starts a voice on every bolt it can hear — its
 * own and other players' alike — and pitches it against its own view point. So
 * the sound is worked out rather than broadcast, and a dedicated server, having
 * nobody to hear it, does none of it.
 *
 * Shape and behaviour — speed, lifetime, meshes, effects — belong to the
 * Blueprint subclass a UProjectileAttackData points at. What is here is the
 * plumbing every projectile shares.
 */
UCLASS()
class COOPSURVIVAL_API ASpellProjectile : public AActor
{
	GENERATED_BODY()

public:
	ASpellProjectile();

	// Copies the damage and splash off the spell and remembers who is
	// responsible. Called on the server between SpawnActorDeferred and
	// FinishSpawning.
	//
	// _DamageMultiplier scales the spell's Damage once, here, for a delivery
	// that was charged. It is applied at spawn and never replicated, so the
	// bolt carries a single damage figure however it was paid for.
	void InitialiseFromCast(APawn* _Caster, const UProjectileAttackData* _Spell, float _DamageMultiplier = 1.0f);

	// Flight speed in cm/s, read off the class default by anything that has to
	// lead a moving target
	float GetSpeed() const { return Speed; }

	// The movement component's gravity scale, read off the class default by
	// anything that has to throw in an arc. 0 for a projectile that flies
	// straight.
	float GetGravityScale() const;

protected:
	virtual void BeginPlay() override;

	// Runs on the machines with ears and nowhere else, at FlybyUpdateInterval
	// rather than every frame. Its whole job is the flyby's pitch.
	virtual void Tick(float _DeltaTime) override;

	//
	// Components
	//

	// Collision and root both. The projectile is a moving sphere that stops on
	// the first blocking thing it meets, so there is nothing for a separate
	// root to do.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Projectile")
	TObjectPtr<USphereComponent> CollisionSphere;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Projectile")
	TObjectPtr<UProjectileMovementComponent> ProjectileMovement;

	// The bolt itself. Fill in either or both — a mesh for something solid, the
	// Niagara component for something that is mostly light.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Projectile")
	TObjectPtr<UStaticMeshComponent> MeshComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Projectile")
	TObjectPtr<UNiagaraComponent> TrailEffect;

	// Carries the flyby. Attached to the collision sphere, so spatialisation and
	// attenuation follow the bolt without anything having to move it.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Projectile")
	TObjectPtr<UAudioComponent> FlybyAudio;

	//
	// Flight
	//

	// Centimetres per second, applied to the movement component on spawn.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Projectile")
	float Speed = 3000.0f;

	// How long a bolt that hits nothing lasts before it gives up. Caps how far
	// a spell reaches, and keeps a shot fired at the sky from living forever.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Projectile")
	float LifeSeconds = 5.0f;

	//
	// Appearance
	//

	// Burst played where the bolt stops
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Projectile")
	TObjectPtr<UNiagaraSystem> ImpactEffect;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Projectile")
	TObjectPtr<USoundBase> ImpactSound;

	//
	// Flyby
	//

	// The doppler loop, normally a MetaSound. Left empty, a bolt flies silently
	// and none of the rest of this runs.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Projectile")
	TObjectPtr<USoundBase> FlybySound;

	// The float input on FlybySound that the closing speed is written into, in
	// centimetres per second and signed: positive closing, negative receding.
	//
	// Raw engine units rather than anything normalised, because what a given
	// speed should do to the pitch is a question for the sound. Everything from
	// the mapping onwards lives in the MetaSound, where it can be dragged while
	// listening to it.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Projectile")
	FName ApproachSpeedParameterName = "ApproachSpeed";

	// How far away a bolt has to be before it is not worth a voice. Should sit
	// at or inside the point the sound's attenuation reaches silence — past
	// that, the voice is running to produce nothing.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Projectile")
	float MaxFlybyDistance = 6000.0f;

	// Seconds between pitch updates, written onto the tick itself. Thirty a
	// second is inaudible as steps because the MetaSound interpolates between
	// the values it is given.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Projectile")
	float FlybyUpdateInterval = 0.033f;

	// Takes or releases the voice as the bolt crosses into earshot, and while it
	// is in there writes the closing speed into the sound.
	void UpdateFlybyAudio();

	// Where the local player's ears are and how fast they are moving. False when
	// there is no local player to be a listener, which is a dedicated server or
	// a machine between levels.
	bool GetLocalListener(FVector& _OutLocation, FVector& _OutVelocity) const;

	//
	// Impact
	//

	UFUNCTION()
	void OnProjectileHit(UPrimitiveComponent* _HitComponent, AActor* _OtherActor,
	                     UPrimitiveComponent* _OtherComponent, FVector _NormalImpulse,
	                     const FHitResult& _Hit);

	// Shields, which overlap rather than block.
	//
	// A barrier cannot block: a 90 degree shield has to let through the bolts
	// arriving outside its arc, and a hit that has already stopped the bolt
	// cannot be taken back. So the bolt passes into the barrier and asks it
	// whether this direction is covered — see AShieldBarrier::CoversLocation.
	//
	// The caster is not excluded here the way it is from a hit. You cannot cast
	// out of your own shield, and that is what a full circle of one costs.
	UFUNCTION()
	void OnProjectileOverlap(UPrimitiveComponent* _OverlappedComponent, AActor* _OtherActor,
	                         UPrimitiveComponent* _OtherComponent, int32 _OtherBodyIndex,
	                         bool _FromSweep, const FHitResult& _Sweep);

	// Cosmetics for the hit, run everywhere. The damage is applied on the
	// server alone in OnProjectileHit; this is the half that has to reach the
	// machines that only watched.
	UFUNCTION(NetMulticast, Reliable)
	void Multicast_PlayImpact(FVector _Location, FVector _Normal);

	//
	// Server-only state
	//

	// Taken off whatever the bolt lands on, copied from the spell that threw
	// it. Never replicated.
	float Damage = 0.0f;

	// The spell's splash, copied with the damage. A radius of zero is no
	// splash. Never replicated.
	float SplashRadius = 0.0f;
	float SplashDamageFraction = 0.0f;
	float SelfSplashFraction = 0.0f;

	// Splash fraction for building pieces. Zero means the splash ignores
	// structures entirely. Never replicated.
	float StructureSplashFraction = 0.0f;

	// Hurts everything with health within SplashRadius of _Origin, falling off
	// linearly to nothing at the edge. Server only.
	//
	// Pawns are measured to their actor location. Building pieces are measured
	// to the nearest point on their collision, since a wall's pivot can sit
	// metres from where the bolt landed against it.
	//
	// _DirectHit took the full damage already and is skipped. Anything the
	// blast has no line of sight to is skipped too, so a wall between a player
	// and the impact shelters them.
	//
	// _StoppedBy is the barrier the bolt died against, if it did. Everything
	// nearer that barrier's centre than the impact is behind the shield, so
	// only the side the bolt came from is hurt.
	void ApplySplashDamage(const FVector& _Origin, const AActor* _DirectHit, const AShieldBarrier* _StoppedBy);

	// Who cast it: credited as the attacker, and the one actor a bolt cannot
	// hit.
	//
	// Resolved on every machine, but not by replicating this pointer — the
	// caster is also set as the actor's Instigator, which AActor replicates on
	// its own, and BeginPlay reads it back from there. Clients need it because
	// they go on simulating the bolt's flight between position updates, and a
	// client that does not know to ignore its own pawn watches its own spell
	// stop dead in front of its face.
	UPROPERTY()
	TObjectPtr<APawn> Caster;
};
