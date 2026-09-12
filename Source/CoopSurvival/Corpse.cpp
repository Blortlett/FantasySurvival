// Fill out your copyright notice in the Description page of Project Settings.


#include "Corpse.h"
#include "HarvestableComponent.h"
#include "HealthComponent.h"
#include "PlayerCharacter.h"

#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "PhysicsEngine/PhysicsAsset.h"

ACorpse::ACorpse()
{
	// Nothing here runs per frame. The body settles under physics and then waits
	// to be cut up.
	PrimaryActorTick.bCanEverTick = false;

	bReplicates = true;

	// The heap each machine settles into is its own. Replicating the root of a
	// simulating body would fight the physics on the client and jitter it, and
	// the only thing that has to agree between machines is roughly where the body
	// is — which it does, since every machine starts it from the same transform.
	SetReplicateMovement(false);

	CorpseMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("CorpseMesh"));
	SetRootComponent(CorpseMesh);

	// PhysicsActor for the settling, and Visibility explicitly, because that is
	// the channel the axe traces on and the profile leaves it alone. Both of
	// these need a physics asset on the mesh to mean anything — without one the
	// mesh has no collision bodies, cannot be hit and cannot ragdoll.
	CorpseMesh->SetCollisionProfileName(TEXT("PhysicsActor"));
	CorpseMesh->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	CorpseMesh->SetSimulatePhysics(true);

	// What is left of the animal, and what that is worth. The pair a tree
	// carries as well, so both pay out through the same code.
	HealthComponent = CreateDefaultSubobject<UHealthComponent>(TEXT("HealthComponent"));

	HarvestableComponent = CreateDefaultSubobject<UHarvestableComponent>(TEXT("HarvestableComponent"));
}

void ACorpse::BeginPlay()
{
	Super::BeginPlay();

	ValidateSetup();

	if (!HasAuthority()) { return; }

	// Set on the server only, so the body goes when the server says it does and
	// the destruction replicates down. Zero is the engine's "never expire", which
	// is what Lifetime means at zero too.
	SetLifeSpan(Lifetime);
}

void ACorpse::ValidateSetup() const
{
	// Both of these fail silently and identically from inside the game: the
	// player swings, the swing sound plays, and nothing happens.

	if (!IsValid(CorpseMesh) || CorpseMesh->GetSkeletalMeshAsset() == nullptr)
	{
		UE_LOG(LogTemp, Warning,
			TEXT("Corpse '%s' has no skeletal mesh set. There is nothing to see and nothing to hit."),
			*GetName());
	}
	// A skeletal mesh carries no collision of its own — every body it can be hit
	// on comes from its physics asset. Without one the axe's line trace passes
	// straight through the corpse and the body never settles either, so this
	// reads exactly like the harvest code being broken.
	else if (CorpseMesh->GetPhysicsAsset() == nullptr)
	{
		UE_LOG(LogTemp, Warning,
			TEXT("Corpse '%s': the skeletal mesh '%s' has no physics asset, so it has no collision ")
			TEXT("bodies. The axe trace will pass straight through it and it cannot be harvested. ")
			TEXT("Make one from the Content Browser: right-click the mesh, Create > Physics Asset."),
			*GetName(), *GetNameSafe(CorpseMesh->GetSkeletalMeshAsset()));
	}

	// Nothing here checks what the body pays out — UHarvestableComponent reports
	// its own empty HarvestItem, on every actor that carries one
}

bool ACorpse::IsStripped() const
{
	return !IsValid(HealthComponent) || HealthComponent->GetHealth() <= 0.0f;
}

void ACorpse::Harvest(APlayerCharacter* _Harvester, float _Damage)
{
	// The yield is the server's to hand out. A client running this would only
	// move its own copy of numbers nobody replicates.
	if (!HasAuthority()) { return; }

	if (!IsValid(_Harvester) || _Damage <= 0.0f) { return; }

	// The last blow destroys the body, but a second swing already in flight can
	// still arrive after that. Also covers a corpse with no health component,
	// which has nothing left to cut by definition.
	if (IsStripped()) { return; }

	// The meat is UHarvestableComponent's to hand over, off the back of this.
	// Overkill on the final blow buys nothing — the pool clamps at zero, which
	// is what puts the harvest's progress on exactly 1 and makes the total land
	// on HarvestYield.
	HealthComponent->DamageActor(_Damage, _Harvester);

	if (IsStripped())
	{
		Destroy();
		return;
	}

	// Somebody is working on this body, so it is not the untouched one Lifetime
	// is about
	SetLifeSpan(Lifetime);
}
