// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "HealthComponent.h"
#include "VitalsComponent.generated.h"

/**
 * 
 */
UCLASS()
class COOPSURVIVAL_API UVitalsComponent : public UHealthComponent
{
	GENERATED_BODY()

public:
	UVitalsComponent();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	virtual void BeginPlay() override;

protected:

	//
	// Properties
	//


	//
	// Hunger
	//

	// Server owns this and replicates it down — see TickComponent
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Replicated, Category = "Hunger")
	float Hunger = 100.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hunger")
	float MaxHunger = 100.0f;

	// What hunger is set to on the first spawn and on every respawn. Below the
	// maximum, so finding food is an early goal rather than a late one.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hunger", meta = (ClampMin = "0.0"))
	float StartingHunger = 50.0f;

	// Per second second
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hunger")
	float HungerDepletionRate = 0.05f;


	//
	// Health
	//

	// What health is set to on the first spawn and on every respawn, clamped to
	// MaxHealth
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Health", meta = (ClampMin = "1.0"))
	float StartingHealth = 100.0f;


	//
	// Healing over time
	//
	// Each heal (one cooked meat, say) is its own entry with its own rate, so
	// eating two in a row runs both at once instead of queueing the second
	// behind the first. Server only; the HUD reads the replicated total.

	struct FActiveHeal
	{
		float Remaining = 0.0f;
		float RatePerSecond = 0.0f;
	};

	TArray<FActiveHeal> ActiveHeals;

	// Sum of what every active heal still has to give. Owner only: nobody else's
	// HUD draws it.
	UPROPERTY(BlueprintReadOnly, Replicated, Category = "Health")
	float PendingHeal = 0.0f;

	// Server only. Pays out this frame's share of every active heal.
	void UpdateHeals(float _DeltaTime);


	//
	// Cold
	//
	// The player carries a body temperature in degrees rather than a warmth
	// bar, so the number on the HUD is the model itself and not a reading taken
	// off one. It drifts toward whatever the surroundings hold it at: the open
	// snow, a temperature volume the body is standing in, or a lit campfire
	// standing nearer than its warmth radius.
	//
	// Warming is far faster than cooling, so the walk back out to the trees
	// costs minutes and the fire pays it back in seconds.

	// Server owns this and replicates it down — see TickComponent
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Replicated, Category = "Cold")
	float Temperature = 20.0f;

	// Where a spawn and a respawn start. Deliberately above anything a fire can
	// reach, so the opening minutes are spent in credit and the first trip to a
	// campfire is a recovery rather than a requirement.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cold")
	float ComfortTemperature = 20.0f;

	// What the open world settles a body at, everywhere no ATemperatureVolume
	// covers. The floor outdoors rather than the floor of the whole system —
	// a volume is free to hold a body colder than this.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cold")
	float AmbientTemperature = -15.0f;

	// Degrees per second, drifting down toward the ambient
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cold", meta = (ClampMin = "0.0"))
	float CoolingRate = 0.2f;

	// Degrees per second, climbing toward a fire's temperature
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cold", meta = (ClampMin = "0.0"))
	float WarmingRate = 1.5f;

	// At or below this the player counts as cold: hunger starts running faster
	// and the HUD panel appears.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cold")
	float ColdThreshold = 0.0f;

	// Extra hunger drain per degree below ColdThreshold, as a fraction of the
	// normal rate. At the ambient floor this is what decides whether being
	// frozen is an inconvenience or a clock.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cold", meta = (ClampMin = "0.0"))
	float HungerRatePerColdDegree = 0.1f;

	// Ceiling on the multiplier the line above builds, so dropping the ambient
	// temperature during tuning can't quietly turn hunger into instant death
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cold", meta = (ClampMin = "1.0"))
	float MaxHungerMultiplier = 3.0f;

	// How often the search for a nearby fire runs. The result is held between
	// searches, so this is a cap on how long a player keeps freezing after
	// stepping into a fire's ring rather than a cap on how often warmth applies.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cold", meta = (ClampMin = "0.01"))
	float WarmthSearchInterval = 0.25f;

	// Counts up to WarmthSearchInterval
	float WarmthSearchTimer = 0.0f;

	// The temperature the surroundings are currently holding this body at,
	// found by the last search
	float TargetTemperature = 20.0f;

	// Server only. Settles on an ambient, being the temperature volume covering
	// this player or AmbientTemperature when none does, then writes the warmest
	// of that and any campfire reaching the player into TargetTemperature.
	void UpdateTargetTemperature(float _DeltaTime);

	// Server only. Moves Temperature toward TargetTemperature.
	void UpdateTemperature(float _DeltaTime);

	//
	// Starvation
	//

	// Health per second drained by an empty stomach.
	//
	// An empty pool is damage rather than instant death: it goes through
	// DamageActor, which is the single path that broadcasts OnDeath exactly
	// once, so a pool that sits empty keeps draining health without
	// re-announcing a death that has already happened. It also leaves finding
	// food as a way out right up until the last of the health is gone.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Vitals")
	float StarvationDamagePerSecond = 2.0f;

public:
	// Called every frame
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	UFUNCTION(BlueprintCallable, Category = "Hunger")
	void Eat(float Amount);

	// Server only. Heals _Amount spread evenly over _Duration seconds. A
	// duration of zero heals it all at once.
	UFUNCTION(BlueprintCallable, Category = "Health")
	void AddHealOverTime(float _Amount, float _Duration);

	// Health still to come from active heals. Valid on the owning client.
	UFUNCTION(BlueprintPure, Category = "Health")
	float GetPendingHeal() const { return PendingHeal; }

	// Where health will sit, as a fraction of the maximum, once every active
	// heal has finished. The HUD draws this behind the health bar.
	UFUNCTION(BlueprintPure, Category = "Health")
	float GetHealthAfterHealsFraction() const
	{
		return MaxHealth > 0.0f ? FMath::Clamp((Health + PendingHeal) / MaxHealth, 0.0f, 1.0f) : 0.0f;
	}

	// Body temperature in degrees. Valid on every machine — the server owns it
	// and it replicates down.
	UFUNCTION(BlueprintPure, Category = "Cold")
	float GetTemperature() const { return Temperature; }

	UFUNCTION(BlueprintPure, Category = "Cold")
	bool IsCold() const { return Temperature <= ColdThreshold; }

	// How much faster hunger is running for being cold. 1 when warm.
	UFUNCTION(BlueprintPure, Category = "Cold")
	float GetColdHungerMultiplier() const;

	// Server only. Hunger back to StartingHunger, temperature back to comfort and
	// any heals still running dropped, for a respawn.
	void ResetVitals();
};
