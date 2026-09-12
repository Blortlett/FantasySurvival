// Fill out your copyright notice in the Description page of Project Settings.


#include "HarvestableComponent.h"

#include "HealthComponent.h"
#include "ItemDefinition.h"
#include "PlayerCharacter.h"

UHarvestableComponent::UHarvestableComponent()
{
	// Nothing here runs per frame — it only wakes up when something hits the
	// actor it is on
	PrimaryComponentTick.bCanEverTick = false;
}

void UHarvestableComponent::BeginPlay()
{
	Super::BeginPlay();

	AActor* Owner = GetOwner();
	if (!IsValid(Owner)) { return; }

	// The pool this pays out of. Both of the mistakes below fail identically
	// from inside the game: the player swings, the hit lands, and nothing
	// arrives in their pack.
	HealthComponent = Owner->FindComponentByClass<UHealthComponent>();

	if (!IsValid(HealthComponent))
	{
		UE_LOG(LogTemp, Warning,
			TEXT("'%s' has a HarvestableComponent but no HealthComponent. There is no pool to measure ")
			TEXT("progress against, so it pays out nothing."),
			*Owner->GetName());
		return;
	}

	if (!IsValid(HarvestItem))
	{
		UE_LOG(LogTemp, Warning,
			TEXT("'%s' has a HarvestableComponent with no HarvestItem set. It can be worked down, but it ")
			TEXT("pays out nothing."),
			*Owner->GetName());
	}

	// Two separate defaults on the health component, and the progress fraction
	// is only meaningful if the pool starts full
	if (HealthComponent->GetHealth() > HealthComponent->GetMaxHealth())
	{
		UE_LOG(LogTemp, Warning,
			TEXT("'%s' starts with Health (%.0f) above MaxHealth (%.0f). Harvest progress is measured as a ")
			TEXT("fraction of MaxHealth, so the first blows will pay out nothing."),
			*Owner->GetName(), HealthComponent->GetHealth(), HealthComponent->GetMaxHealth());
	}

	// Both ends of the same event. OnDeath is the last blow rather than a
	// different kind of blow, and it still owes the harvester the remainder.
	HealthComponent->OnHit.AddDynamic(this, &UHarvestableComponent::HandleDamaged);
	HealthComponent->OnDeath.AddDynamic(this, &UHarvestableComponent::HandleDamaged);
}

void UHarvestableComponent::HandleDamaged(AActor* _Attacker)
{
	PayOut(_Attacker);
}

void UHarvestableComponent::PayOut(AActor* _Attacker)
{
	// The yield is the server's to hand out. A client running this would only
	// move its own copy of numbers nobody replicates.
	const AActor* Owner = GetOwner();
	if (!IsValid(Owner) || !Owner->HasAuthority()) { return; }

	if (!IsValid(HealthComponent) || !IsValid(HarvestItem) || HarvestYield <= 0) { return; }

	// Only a player collects. Anything else — an animal shouldering a tree, a
	// falling trunk — still damages it, and still consumes the yield it worked
	// off, because progress is read from the pool rather than accumulated here.
	APlayerCharacter* Harvester = Cast<APlayerCharacter>(_Attacker);
	if (!IsValid(Harvester)) { return; }

	const float MaxHealth = HealthComponent->GetMaxHealth();
	if (MaxHealth <= 0.0f) { return; }

	const float Progress = 1.0f - (HealthComponent->GetHealth() / MaxHealth);
	const int32 TargetGranted = FMath::FloorToInt(HarvestYield * FMath::Clamp(Progress, 0.0f, 1.0f));

	const int32 ToGrant = TargetGranted - GrantedYield;
	if (ToGrant <= 0) { return; }

	GrantedYield = TargetGranted;

	// GrantItem rather than AddItem: harvesting is something the player did on
	// purpose, so it puts a notification on their screen
	const int32 Remainder = Harvester->GrantItem(HarvestItem, ToGrant);

	// A full pack loses it. Dropping the overflow into the world is the right
	// answer and is waiting on item drops existing at all — today an item can
	// only live in an inventory slot.
	if (Remainder > 0)
	{
		UE_LOG(LogTemp, Warning, TEXT("Harvest of '%s' dropped %d of %s — harvester's inventory is full"),
			*Owner->GetName(), Remainder, *GetNameSafe(HarvestItem));
	}
}
