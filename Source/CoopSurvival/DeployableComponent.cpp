// Fill out your copyright notice in the Description page of Project Settings.


#include "DeployableComponent.h"

#include "BuildingSubsystem.h"
#include "DeployableAsset.h"
#include "HealthComponent.h"

#include "Net/UnrealNetwork.h"

UDeployableComponent::UDeployableComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

void UDeployableComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(UDeployableComponent, DeployableId);
	DOREPLIFETIME(UDeployableComponent, CatalogIndex);
	DOREPLIFETIME(UDeployableComponent, OwnerPlayerId);
}

void UDeployableComponent::InitialiseFromRecord(uint32 _DeployableId, int32 _CatalogIndex, int32 _OwnerPlayerId,
                                                float _Health)
{
	DeployableId = _DeployableId;
	CatalogIndex = _CatalogIndex;
	OwnerPlayerId = _OwnerPlayerId;

	BindHealth(_Health);

	// Last, so anything listening — the bed claiming itself for its placer —
	// reads a component that is already fully told what it is
	OnPlaced.Broadcast(OwnerPlayerId);
}

UDeployableAsset* UDeployableComponent::GetAsset() const
{
	const UBuildingSubsystem* Subsystem = GetSubsystem();
	return Subsystem != nullptr ? Subsystem->GetDeployableAsset(CatalogIndex) : nullptr;
}

void UDeployableComponent::BindHealth(float _Health)
{
	const AActor* Owner = GetOwner();
	Health = Owner != nullptr ? Owner->FindComponentByClass<UHealthComponent>() : nullptr;
	if (!Health.IsValid()) { return; }

	// The pool's size comes from the catalog entry rather than the actor's
	// defaults, so the same Blueprint can stand in for two deployables of
	// different durability and so an author changes one number in one place.
	const UDeployableAsset* Asset = GetAsset();
	const float MaxHealth = Asset != nullptr ? Asset->MaxHealth : Health->GetMaxHealth();

	Health->InitialiseHealth(MaxHealth, _Health);

	Health->OnHit.AddDynamic(this, &UDeployableComponent::HandleHit);
	Health->OnDeath.AddDynamic(this, &UDeployableComponent::HandleDeath);
}

void UDeployableComponent::HandleHit(AActor* _Attacker)
{
	UBuildingSubsystem* Subsystem = GetSubsystem();
	if (!Health.IsValid() || Subsystem == nullptr) { return; }

	Subsystem->SetDeployableRecordHealth(DeployableId, Health->GetHealth());
}

void UDeployableComponent::HandleDeath(AActor* _Attacker)
{
	UBuildingSubsystem* Subsystem = GetSubsystem();
	if (Subsystem == nullptr) { return; }

	// Takes the record with it and destroys this actor on the way out, so a
	// deployable cannot be left standing as a husk with no record behind it
	Subsystem->RemoveDeployable(DeployableId);
}

UBuildingSubsystem* UDeployableComponent::GetSubsystem() const
{
	const UWorld* World = GetWorld();
	return World != nullptr ? World->GetSubsystem<UBuildingSubsystem>() : nullptr;
}
