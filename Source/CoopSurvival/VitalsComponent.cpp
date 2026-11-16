// Fill out your copyright notice in the Description page of Project Settings.


#include "VitalsComponent.h"
#include "Campfire.h"
#include "TemperatureVolume.h"
#include "ArmourComponent.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"

UVitalsComponent::UVitalsComponent()
{
	// Turned back on. UHealthComponent leaves tick off for the thousands of
	// pools that only move when something hits them; hunger and temperature
	// drain continuously, so this subclass is the one that needs a frame.
	PrimaryComponentTick.bCanEverTick = true;
}

void UVitalsComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(UVitalsComponent, Hunger);
	DOREPLIFETIME(UVitalsComponent, Temperature);
	DOREPLIFETIME_CONDITION(UVitalsComponent, PendingHeal, COND_OwnerOnly);
}

void UVitalsComponent::BeginPlay()
{
	Super::BeginPlay();

	const AActor* Owner = GetOwner();
	if (IsValid(Owner) && Owner->HasAuthority())
	{
		Hunger = FMath::Clamp(StartingHunger, 0.0f, MaxHunger);
		Health = FMath::Clamp(StartingHealth, 1.0f, MaxHealth);
	}
}

void UVitalsComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	// Only the server depletes
	const AActor* Owner = GetOwner();
	if (!IsValid(Owner) || !Owner->HasAuthority()) { return; }


	// Nothing drains out of a body that is already dead. A corpse whose pools
	// kept emptying would go on dealing damage to itself, and would be handed
	// back on respawn with its health already draining again.
	if (GetHealth() <= 0.0f) { return; }


	//
	// Update temperature
	//

	// Ahead of hunger, so the multiplier hunger is about to be charged is the
	// one for where the body is now rather than where it was last frame
	UpdateTargetTemperature(DeltaTime);
	UpdateTemperature(DeltaTime);


	//
	// Update heals
	//

	UpdateHeals(DeltaTime);


	//
	// Update hunger
	//

	// Floored rather than left to run negative, so an empty pool reads as empty
	// on the HUD and eating puts a measurable dent in it rather than paying off
	// however far below zero it had drifted.
	Hunger = FMath::Max(0.0f, Hunger - HungerDepletionRate * GetColdHungerMultiplier() * DeltaTime);


	//
	// Starve
	//

	// Routed through DamageActor rather than broadcasting death from here, so
	// starving reaches OnDeath by the same guarded path as a bear does and is
	// announced exactly once no matter how long the pool stays empty.
	if (Hunger <= 0.0f)
	{
		DamageActor(StarvationDamagePerSecond * DeltaTime);
	}
}

void UVitalsComponent::UpdateTargetTemperature(float _DeltaTime)
{
	// Held between searches, so a player standing in a fire's ring keeps being
	// warmed on the frames the search doesn't run
	WarmthSearchTimer -= _DeltaTime;
	if (WarmthSearchTimer > 0.0f) { return; }

	WarmthSearchTimer = WarmthSearchInterval;

	const FVector OwnerLocation = GetOwner()->GetActorLocation();

	// The open snow, until a volume or a fire says otherwise
	TargetTemperature = AmbientTemperature;

	// A volume replaces the ambient rather than competing with it, so one can
	// hold a body below the open world's floor as well as above it. Only the
	// winning volume is applied, so nesting them doesn't stack.
	const ATemperatureVolume* Enclosing = nullptr;

	for (TActorIterator<ATemperatureVolume> It(GetWorld()); It; ++It)
	{
		if (!It->EncompassesPoint(OwnerLocation)) { continue; }

		if (Enclosing == nullptr || It->Outranks(*Enclosing))
		{
			Enclosing = *It;
		}
	}

	if (Enclosing != nullptr)
	{
		TargetTemperature = Enclosing->GetTemperature();
	}
	
	//Checks the players armour resists
	//Moves the TargetTemperature based on the resists
	UArmourComponent* Armour = GetOwner()->FindComponentByClass<UArmourComponent>();
	const float Resistance = Armour ? Armour->GetColdResistance() : 0.f;
	
	if (TargetTemperature < ComfortTemperature)
	{
		TargetTemperature += (ComfortTemperature - TargetTemperature) * Resistance;
	}

	// Warmest wins rather than nearest, so two overlapping fires behave like the
	// hotter one instead of like whichever the player happens to be closer to.
	// Measured against the volume's temperature when one is in play, so a lit
	// fire still rescues a player standing in a cold volume and a volume hotter
	// than any fire is left as it is.
	for (TActorIterator<ACampfire> It(GetWorld()); It; ++It)
	{
		const TOptional<float> Warmth = It->GetWarmthAt(OwnerLocation);

		if (Warmth.IsSet() && Warmth.GetValue() > TargetTemperature)
		{
			TargetTemperature = Warmth.GetValue();
		}
	}
}

void UVitalsComponent::UpdateTemperature(float _DeltaTime)
{
	const float Rate = (TargetTemperature > Temperature) ? WarmingRate : CoolingRate;

	// Constant rather than proportional, so the last few degrees approaching a
	// fire's temperature arrive at the same speed as the first few rather than
	// crawling in forever
	Temperature = FMath::FInterpConstantTo(Temperature, TargetTemperature, _DeltaTime, Rate);
}

float UVitalsComponent::GetColdHungerMultiplier() const
{
	const float DegreesBelow = FMath::Max(0.0f, ColdThreshold - Temperature);

	return FMath::Min(1.0f + DegreesBelow * HungerRatePerColdDegree, MaxHungerMultiplier);
}

void UVitalsComponent::ResetVitals()
{
	const AActor* Owner = GetOwner();
	if (!IsValid(Owner) || !Owner->HasAuthority()) { return; }

	Hunger = FMath::Clamp(StartingHunger, 0.0f, MaxHunger);
	Health = FMath::Clamp(StartingHealth, 1.0f, MaxHealth);

	ActiveHeals.Reset();
	PendingHeal = 0.0f;

	// A respawn starts warm. Without this the new body inherits the temperature
	// the old one froze to death at, and starts its life already starving
	// faster for it.
	Temperature = ComfortTemperature;
	TargetTemperature = ComfortTemperature;
}

void UVitalsComponent::Eat(float Amount)
{
	// Clamped so a big meal can't bank hunger above the maximum
	Hunger = FMath::Clamp(Hunger + Amount, 0.0f, MaxHunger);
}

void UVitalsComponent::AddHealOverTime(float _Amount, float _Duration)
{
	const AActor* Owner = GetOwner();
	if (!IsValid(Owner) || !Owner->HasAuthority()) { return; }

	if (_Amount <= 0.0f) { return; }

	if (_Duration <= 0.0f)
	{
		HealActor(_Amount);
		return;
	}

	FActiveHeal& Heal = ActiveHeals.AddDefaulted_GetRef();
	Heal.Remaining = _Amount;
	Heal.RatePerSecond = _Amount / _Duration;

	PendingHeal += _Amount;
}

void UVitalsComponent::UpdateHeals(float _DeltaTime)
{
	if (ActiveHeals.IsEmpty()) { return; }

	float HealThisFrame = 0.0f;
	float StillPending = 0.0f;

	// Walked backwards so finished heals can be removed in place
	for (int32 Index = ActiveHeals.Num() - 1; Index >= 0; --Index)
	{
		FActiveHeal& Heal = ActiveHeals[Index];

		// The last frame pays only what is left, so a heal totals exactly its
		// amount whatever the frame rate
		const float Step = FMath::Min(Heal.Remaining, Heal.RatePerSecond * _DeltaTime);
		Heal.Remaining -= Step;
		HealThisFrame += Step;

		if (Heal.Remaining <= KINDA_SMALL_NUMBER)
		{
			ActiveHeals.RemoveAtSwap(Index);
		}
		else
		{
			StillPending += Heal.Remaining;
		}
	}

	HealActor(HealThisFrame);
	PendingHeal = StillPending;
}
