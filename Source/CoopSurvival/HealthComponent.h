// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "HealthComponent.generated.h"

// For broadcasting actor death
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnDeathSignature, AActor*, Attacker);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnHitSignature, AActor*, Attacker);

UCLASS( ClassGroup=(Custom), meta=(BlueprintSpawnableComponent) )
class COOPSURVIVAL_API UHealthComponent : public UActorComponent
{
	GENERATED_BODY()

public:	
	// Sets default values for this component's properties
	UHealthComponent();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:
	//
	// Properties
	//

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Replicated, Category = "Health")
	float Health = 100.0f;

	// Replicated because anything showing a bar, or reading how far through
	// something is, needs both ends of the pool. InitialiseHealth writes this on
	// the server for actors whose durability is not a class default, and without
	// replication a client keeps reading the default it was compiled with.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Replicated, Category = "Health")
	float MaxHealth = 100.0f;

	bool IsDamageEnabled = true;

	// Dev mode's Numpad 0. Kept apart from IsDamageEnabled, which death and
	// respawn switch, so a respawn leaves it as it was. Server only.
	bool bInvincible = false;

public:	
	// Damages actor and dies when health is 0 or bellow
	UFUNCTION(BlueprintCallable, Category = "Health")
	void DamageActor(float Damage, AActor* Attacker = nullptr);

	UFUNCTION(BlueprintCallable, Category = "Health")
	void HealActor(float Amount);

	// For broadcasting actor death
	UPROPERTY(BlueprintAssignable)
	FOnDeathSignature OnDeath;

	// For broadcasting actor hit
	UPROPERTY(BlueprintAssignable)
	FOnHitSignature OnHit;

	void SetDamageEnabled(bool _Enabled);

	// Server only. While set, DamageActor does nothing.
	void SetInvincible(bool _bInvincible) { bInvincible = _bInvincible; }
	bool IsInvincible() const { return bInvincible; }

	// Sets the pool's size and its current level together, for an actor whose
	// durability is not a class default — a building piece takes both from
	// whichever tier it is currently built in, and takes its current health
	// from the record it was spawned to represent.
	void InitialiseHealth(float _MaxHealth, float _CurrentHealth);

	float GetHealth();

	// What the pool started at. Needed by anything measuring how far through
	// something is rather than how much is left — see UHarvestableComponent.
	UFUNCTION(BlueprintPure, Category = "Health")
	float GetMaxHealth() const { return MaxHealth; }

	// How far through the pool is, from 0 at full to 1 at empty.
	//
	// The one number two separate systems are driven by: UHarvestableComponent
	// pays out against it, and ARockNode picks which mesh to show from it. Both
	// reading the same fraction is what stops a rock's appearance and its payout
	// from ever disagreeing.
	UFUNCTION(BlueprintPure, Category = "Health")
	float GetDepletionFraction() const
	{
		return MaxHealth > 0.0f ? FMath::Clamp(1.0f - (Health / MaxHealth), 0.0f, 1.0f) : 1.0f;
	}
};
