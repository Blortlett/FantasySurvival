// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "ShieldBarrier.generated.h"

class APlayerCharacter;
class UAttackTypeData;
class UNiagaraComponent;
class URuneItemData;
class USphereComponent;
class UStaticMeshComponent;

/**
 * A shield once it is standing: an actor attached to the caster that spell
 * projectiles die against.
 *
 * It stops bolts by being there rather than by taking damage off them. A bolt
 * that reaches it plays its impact and is destroyed, through the same path it
 * takes into a wall, so nothing in UHealthComponent::DamageActor — the one
 * function every damage path in the game flows through — knows this class
 * exists. What follows from that is that it stops projectiles and not melee,
 * which is the half a player can see.
 *
 * It stops the caster's bolts too. Casting out of your own shield is the cost
 * of standing behind one, and it is what a 360 degree arc is paying.
 *
 * The arc is a number rather than a shape. The collider is a sphere whichever
 * arc this is, and a bolt that reaches it asks CoversLocation whether the arc
 * it is arriving through is covered — so a 90 degree shield and a 360 degree
 * one are two assets of one class rather than two classes.
 */
UCLASS()
class COOPSURVIVAL_API AShieldBarrier : public AActor
{
	GENERATED_BODY()

public:
	AShieldBarrier();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// Copies the shape off the attack type and the colour off the rune, and
	// remembers whose it is.
	//
	// Called on the server between SpawnActorDeferred and FinishSpawning, so
	// the arc and the colour are set before the actor first replicates.
	void InitialiseFromCast(APlayerCharacter* _Caster, URuneItemData* _Rune,
	                        UAttackTypeData* _Source, float _ArcDegrees, float _DurationSeconds);

	// Whether the arc covers the direction _WorldLocation lies in, measured
	// from the barrier's own forward vector — which is the caster's, since the
	// barrier is attached to them and turns as they do.
	//
	// Always true at 360 degrees. Asked by a bolt that has reached the
	// barrier, on the server.
	UFUNCTION(BlueprintPure, Category = "Shield")
	bool CoversLocation(const FVector& _WorldLocation) const;

	// Takes the barrier down. Server only, and safe to call on one already on
	// its way out.
	//
	// _bNotifyCaster tells the caster the ability finished, which is what ends
	// the animation for a shield that is no longer standing. False when the
	// caster is the one replacing it — a re-cast puts another barrier up on the
	// same press, and the cast on that button never ended.
	void Lower(bool _bNotifyCaster = true);

	// The attack type that raised this, so the ability that put it up can find
	// its own barrier among whatever else is attached to the caster.
	UFUNCTION(BlueprintPure, Category = "Shield")
	UAttackTypeData* GetSourceAttackType() const { return SourceAttackType; }

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float _DeltaSeconds) override;

	//
	// Components
	//

	// Query only and overlapping rather than blocking: a blocking sphere would
	// stop every bolt that reached it, including the ones arriving outside the
	// arc, and a hit that has already stopped cannot be let through after the
	// fact.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Shield")
	TObjectPtr<USphereComponent> CollisionSphere;

	// The dome. Fill in either or both on the Blueprint subclass — a mesh for
	// something solid, the Niagara component for something that is mostly
	// light.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Shield")
	TObjectPtr<UStaticMeshComponent> MeshComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Shield")
	TObjectPtr<UNiagaraComponent> BarrierEffect;

	//
	// Appearance
	//

	// Parameter on the mesh's material and on the effect that the rune's colour
	// is written into, named the same on both so one field covers the pair.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Shield")
	FName ColourParameterName = "SpellColour";

	// The element, as everyone else sees it
	UPROPERTY(ReplicatedUsing = OnRep_BarrierColour)
	FLinearColor BarrierColour = FLinearColor::White;

	UFUNCTION()
	void OnRep_BarrierColour();

	void ApplyBarrierColour();

	// How wide the barrier covers, replicated because a player deciding which
	// way to run around someone's shield has to be able to see which way it
	// faces.
	UPROPERTY(ReplicatedUsing = OnRep_ArcDegrees, BlueprintReadOnly, Category = "Shield")
	float ArcDegrees = 360.0f;

	UFUNCTION()
	void OnRep_ArcDegrees();

	// Written into the mesh material and the effect alongside the colour, so
	// one barrier asset can draw itself as a dome or as a panel from the same
	// number the collision test uses.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Shield")
	FName ArcParameterName = "ArcDegrees";

	//
	// Server-only state
	//

	// World seconds this comes down on its own. A shield with no cap is a
	// shield a player leaves up, which is a fight nobody can start.
	float ExpiryTime = 0.0f;

	UPROPERTY()
	TObjectPtr<APlayerCharacter> Caster;

	UPROPERTY()
	TObjectPtr<UAttackTypeData> SourceAttackType;

	// Whether the caster is still holding the weapon that raised this on the
	// button that raised it. Checked on the tick, so putting the wand away
	// drops the shield without the equipment system having to announce it.
	bool IsStillGranted() const;
};
