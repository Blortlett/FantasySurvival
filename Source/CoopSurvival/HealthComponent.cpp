// Fill out your copyright notice in the Description page of Project Settings.


#include "HealthComponent.h"
#include "Net/UnrealNetwork.h"

// Sets default values for this component's properties
UHealthComponent::UHealthComponent()
{
	// Set this component to be initialized when the game starts, and to be ticked every frame.  You can turn these features
	// off to improve performance if you don't need them.
	PrimaryComponentTick.bCanEverTick = true;

	SetIsReplicatedByDefault(true);
}

void UHealthComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(UHealthComponent, Health);
}


// Called when the game starts
void UHealthComponent::BeginPlay()
{
	Super::BeginPlay();

	// ...
	
	//
}


// Called every frame
void UHealthComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	// ...
}

// Damages actor and dies when health is 0 or bellow
void UHealthComponent::DamageActor(float Damage, AActor* Attacker)
{
	// Return if disabled
	if (!IsDamageEnabled) { return; }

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

	// Clamped, so a killing blow leaves the pool at exactly empty rather than
	// wherever the overkill put it. Anything reading the pool back as a
	// fraction of MaxHealth — the harvest payout does — is past 1 otherwise.
	Health = FMath::Max(0.0f, Health - Damage);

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
