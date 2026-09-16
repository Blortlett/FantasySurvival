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
	// Called when the game starts
	virtual void BeginPlay() override;

	//
	// Properties
	//

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Replicated, Category = "Health")
	float Health = 100.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Health")
	float MaxHealth = 100.0f;

	bool IsDamageEnabled = true;

public:	
	// Called every frame
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;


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
};
