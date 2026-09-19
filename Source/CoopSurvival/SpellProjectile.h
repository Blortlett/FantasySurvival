// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "SpellProjectile.generated.h"

class APlayerCharacter;
class UNiagaraComponent;
class UNiagaraSystem;
class UProjectileMovementComponent;
class URuneItemData;
class USoundBase;
class USphereComponent;
class UStaticMeshComponent;

/**
 * What a projectile spell is once it has left the wand.
 *
 * Spawned on the server and replicated, so every machine watches the same bolt
 * travel. The element it was cast from reaches the other machines as a colour
 * rather than as a rune: ProjectileColour replicates and tints the mesh and the
 * trail, which is how a player on the far side of the map can tell fire from
 * water while it is still in the air.
 *
 * Damage stays on the server and is never replicated. Nothing on a client needs
 * to know the number, and anything a client is told it could also be made to
 * say.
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

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// Copies the payload off the rune and remembers who is responsible.
	//
	// Called on the server between SpawnActorDeferred and FinishSpawning, so
	// the colour is set before the actor first replicates and arrives on the
	// other machines already tinted rather than white for a frame.
	//
	// _DamageMultiplier scales the rune's number once, here, for a delivery
	// that was charged. It is applied at spawn and never replicated, so the
	// bolt carries a single damage figure however it was paid for.
	void InitialiseFromCast(APlayerCharacter* _Caster, URuneItemData* _Rune, float _DamageMultiplier = 1.0f);

protected:
	virtual void BeginPlay() override;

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

	// Scalar-per-channel parameter on the mesh's material and on the trail
	// system that the rune's colour is written into. Both are named the same so
	// one field covers the pair; a system using neither simply ignores it.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Projectile")
	FName ColourParameterName = "SpellColour";

	// Burst played where the bolt stops, tinted the same as the bolt was.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Projectile")
	TObjectPtr<UNiagaraSystem> ImpactEffect;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Projectile")
	TObjectPtr<USoundBase> ImpactSound;

	// The element, as everyone else sees it. Replicated because the colour is
	// the only account a player gets of what is flying at them.
	UPROPERTY(ReplicatedUsing = OnRep_ProjectileColour)
	FLinearColor ProjectileColour = FLinearColor::White;

	UFUNCTION()
	void OnRep_ProjectileColour();

	// Writes ProjectileColour into the mesh material and the trail. Runs on
	// every machine — the server from InitialiseFromCast, clients from the
	// OnRep, since an OnRep never fires on the machine that set the value.
	void ApplyProjectileColour();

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

	// Taken off whatever the bolt lands on, copied from the rune that paid for
	// it. Never replicated.
	float Damage = 0.0f;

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
	TObjectPtr<APlayerCharacter> Caster;
};
