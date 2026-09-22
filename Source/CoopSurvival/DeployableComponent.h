// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"

#include "DeployableComponent.generated.h"

class UBuildingSubsystem;
class UDeployableAsset;
class UHealthComponent;

// Fired on the server once the subsystem has told the actor which record it is.
// The one moment a deployable learns who put it down, which is what ABed needs
// to claim itself for that player.
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnDeployablePlacedSignature, int32, OwnerPlayerId);

/**
 * Marks an actor as the view of one placed deployable, and carries the little
 * that is deployable-specific about it.
 *
 * A component rather than a base class, and that is not a style preference. The
 * campfire is already an AInteractableContainer and the container half of it is
 * real and shared; an ADeployable base would force it to choose a parent, and
 * would force the same choice on every future deployable that wants to be
 * something else first. Carrying a component composes where a base class does
 * not.
 *
 * Deployables are never dehydrated, unlike building pieces. A piece's record is
 * fully derivable — parent plus socket regenerates it exactly — while a campfire
 * is lit, and has fuel in it, and something half-cooked on it, none of which is
 * derivable from anything. A populated map is a hundred thousand pieces and a
 * few hundred deployables, so the actor budget that made hydration necessary for
 * one makes it unnecessary for the other, and paying a state round-trip to solve
 * a problem that does not exist is how a fire's contents get lost.
 *
 * The record still exists, because persistence and parent attachment need it and
 * because a save path that covers pieces and misses deployables is two save
 * paths.
 */
UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class COOPSURVIVAL_API UDeployableComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UDeployableComponent();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// Told to the actor once by the subsystem that spawned it. Binds the owner's
	// health component, if it has one, so that damage lands on the record and a
	// dead deployable takes itself off the map.
	void InitialiseFromRecord(uint32 _DeployableId, int32 _CatalogIndex, int32 _OwnerPlayerId, float _Health);

	uint32 GetDeployableId() const { return DeployableId; }

	int32 GetCatalogIndex() const { return CatalogIndex; }

	int32 GetOwnerPlayerId() const { return OwnerPlayerId; }

	UDeployableAsset* GetAsset() const;

	UPROPERTY(BlueprintAssignable, Category = "Deployable")
	FOnDeployablePlacedSignature OnPlaced;

	// Called only from the save path today. Deployables are not dehydrated, so
	// nothing else needs a deployable's state to survive leaving memory — but
	// the save does, and writing the pair now means that if dehydration ever
	// becomes worth having, only the caller changes.
	virtual void SaveState(TArray<uint8>& _OutState) const {}

	virtual void LoadState(const TArray<uint8>& _State) {}

protected:
	// Shares its numbering with the building pieces, which is what lets a
	// deployable name the floor it stands on without a second id space and a
	// discriminator on every cross-reference
	UPROPERTY(Replicated)
	uint32 DeployableId = 0;

	// Index into UBuildingCatalog::Deployables
	UPROPERTY(Replicated)
	int32 CatalogIndex = INDEX_NONE;

	// Who placed it, mirrored off the record. APlayerState::GetPlayerId, which
	// is per-session: a player who reconnects gets a new one and no longer
	// matches anything they placed before. The same limitation the key lock's
	// ownership check carries, and it wants the same fix — a stable account id —
	// rather than a local workaround here.
	UPROPERTY(Replicated)
	int32 OwnerPlayerId = INDEX_NONE;

	// Deployables route damage the opposite way round to building pieces. A
	// piece goes through its record because it can be dehydrated mid-raid, so
	// the record has to be the live truth; a deployable always has its actor, so
	// the actor's health component is the truth and the record is written
	// through behind it for the save path.
	//
	// A deployable authored without a health component is simply indestructible,
	// which is why nothing here creates one.
	void BindHealth(float _Health);

	UFUNCTION()
	void HandleHit(AActor* _Attacker);

	UFUNCTION()
	void HandleDeath(AActor* _Attacker);

	// Found once while binding, since the two handlers below run on every hit
	TWeakObjectPtr<UHealthComponent> Health;

	UBuildingSubsystem* GetSubsystem() const;
};
