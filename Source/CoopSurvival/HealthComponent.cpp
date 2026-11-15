// Fill out your copyright notice in the Description page of Project Settings.


#include "HealthComponent.h"
#include "ArmourComponent.h"
#include "Net/UnrealNetwork.h"

// Sets default values for this component's properties
UHealthComponent::UHealthComponent()
{
	// A health pool changes when something damages or heals it, which is an
	// event rather than a frame. Every tree, rock, corpse, animal and building
	// piece carries one of these, so an empty tick here is a registered tick
	// function per actor on the map for no work at all.
	//
	// UVitalsComponent turns it back on for itself — it drains hunger and
	// temperature per frame and is the only subclass that needs to.
	PrimaryComponentTick.bCanEverTick = false;

	SetIsReplicatedByDefault(true);
}

void UHealthComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(UHealthComponent, Health);
	DOREPLIFETIME(UHealthComponent, MaxHealth);
}


// Damages actor and dies when health is 0 or bellow
void UHealthComponent::DamageActor(float Damage, AActor* Attacker)
{
	// Return if disabled
	if (!IsDamageEnabled || bInvincible) { return; }

	// Health replicates down from the server, so a client decrementing its own
	// copy gets overwritten on the next update and the hit is silently lost.
	// Route damage through a server RPC rather than calling this on a client.
	const AActor* Owner = GetOwner();
	if (IsValid(Owner) && !Owner->HasAuthority())
	{
		UE_LOG(LogTemp, Warning,
			TEXT("UHealthComponent::DamageActor called on a client for %s. Ignored — ")
			TEXT("damage has to be applied on the server."),
			*Owner->GetName());
		return;
	}

	// Nothing left to kill. A second swing already in flight arrives after the
	// last one landed, and without this it broadcasts OnDeath all over again —
	// every listener runs its death a second time.
	if (Health <= 0.0f) { return; }

	//Armour res checks. 
	//Reduces damage based on equipped armour
	//TODO: Make starvation damage not reduced by armour.
	float FinalDamage = FMath::Max(0.f, Damage);
	
	if (AActor* OwnerActor = GetOwner())
	{
		if (UArmourComponent* Armour = OwnerActor->FindComponentByClass<UArmourComponent>())
		{
			const float DamageReduction = FMath::Clamp(Armour->GetArmourPool(), 0.f, 1.f);
			
			FinalDamage *= (1.f - DamageReduction);
		}
	}
	
	// Clamped, so a killing blow leaves the pool at exactly empty rather than
	// wherever the overkill put it. Anything reading the pool back as a
	// fraction of MaxHealth — the harvest payout does — is past 1 otherwise.
	Health = FMath::Max(0.0f, Health - FinalDamage);

	if (Health <= 0.0f)
	{
		OnDeath.Broadcast(Attacker);
	}
	else
	{
		OnHit.Broadcast(Attacker);
	}
}

void UHealthComponent::HealActor(float Amount)
{
	Health += Amount;
	Health = FMath::Min(MaxHealth, Health);
}

void UHealthComponent::InitialiseHealth(float _MaxHealth, float _CurrentHealth)
{
	MaxHealth = FMath::Max(1.0f, _MaxHealth);
	Health = FMath::Clamp(_CurrentHealth, 0.0f, MaxHealth);
}

void UHealthComponent::SetDamageEnabled(bool _Enabled)
{
	IsDamageEnabled = _Enabled;
}

float UHealthComponent::GetHealth()
{
	return Health;
}
