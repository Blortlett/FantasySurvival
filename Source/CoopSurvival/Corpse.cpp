// Fill out your copyright notice in the Description page of Project Settings.


#include "Corpse.h"
#include "HarvestableComponent.h"
#include "HealthComponent.h"

#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Net/UnrealNetwork.h"
#include "PhysicsEngine/BodyInstance.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "PhysicsEngine/SkeletalBodySetup.h"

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

	// Pawns walk through the body rather than onto it. Each machine settles its
	// own copy, so a capsule standing on one is standing on something the server
	// and the owning client disagree about, and the two fight over the movement.
	CorpseMesh->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	CorpseMesh->SetSimulatePhysics(true);

	// What is left of the animal, and what that is worth. The pair a tree
	// carries as well, so both pay out through the same code.
	HealthComponent = CreateDefaultSubobject<UHealthComponent>(TEXT("HealthComponent"));

	HarvestableComponent = CreateDefaultSubobject<UHarvestableComponent>(TEXT("HarvestableComponent"));
}

void ACorpse::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME_CONDITION(ACorpse, InitialPose, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(ACorpse, InitialVelocity, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(ACorpse, ReplacedActor, COND_InitialOnly);
}

void ACorpse::InitialiseFromBody(AActor* _ReplacedActor, USkeletalMeshComponent* _Source, const FVector& _Velocity)
{
	if (!HasAuthority()) { return; }

	ReplacedActor = _ReplacedActor;
	InitialVelocity = _Velocity;
	InitialPose.Reset();

	if (!IsValid(_Source) || !IsValid(CorpseMesh)) { return; }

	const UPhysicsAsset* PhysicsAsset = CorpseMesh->GetPhysicsAsset();
	if (!IsValid(PhysicsAsset)) { return; }

	// Nothing renders on a dedicated server, so the source's bones are only as
	// fresh as its last evaluation
	if (!_Source->WasRecentlyRendered())
	{
		_Source->RefreshBoneTransforms();
	}

	// Matched by bone name, so the corpse mesh only has to share bone names with
	// the source rather than be the same asset
	for (const USkeletalBodySetup* BodySetup : PhysicsAsset->SkeletalBodySetups)
	{
		if (!IsValid(BodySetup)) { continue; }

		const int32 BoneIndex = _Source->GetBoneIndex(BodySetup->BoneName);
		if (BoneIndex == INDEX_NONE) { continue; }

		FCorpseBodyPose& Pose = InitialPose.AddDefaulted_GetRef();
		Pose.BoneName = BodySetup->BoneName;
		Pose.Transform = _Source->GetBoneTransform(BoneIndex);
	}
}

void ACorpse::ApplyInitialPose()
{
	if (!IsValid(CorpseMesh)) { return; }

	for (const FCorpseBodyPose& Pose : InitialPose)
	{
		if (FBodyInstance* Body = CorpseMesh->GetBodyInstance(Pose.BoneName))
		{
			Body->SetBodyTransform(Pose.Transform, ETeleportType::TeleportPhysics);
			Body->SetLinearVelocity(InitialVelocity, false);
		}
	}
}

void ACorpse::BeginPlay()
{
	Super::BeginPlay();

	ValidateSetup();

	ApplyInitialPose();

	if (IsValid(ReplacedActor))
	{
		ReplacedActor->SetActorHiddenInGame(true);
		ReplacedActor->SetActorEnableCollision(false);
	}

	if (!HasAuthority()) { return; }

	if (IsValid(HealthComponent))
	{
		HealthComponent->OnHit.AddDynamic(this, &ACorpse::HandleHarvested);
		HealthComponent->OnDeath.AddDynamic(this, &ACorpse::HandleStripped);
	}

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

void ACorpse::HandleHarvested(AActor* _Harvester)
{
	// Somebody is working on this body, so it is not the untouched one Lifetime
	// is about. The meat itself is UHarvestableComponent's to hand over, off the
	// same delegate.
	SetLifeSpan(Lifetime);
}

void ACorpse::HandleStripped(AActor* _Harvester)
{
	// The last blow. Destroyed rather than left as a husk, and on the next tick
	// rather than now: this runs inside the health component's OnDeath
	// broadcast, where UHarvestableComponent is another listener owed the last
	// of the meat, and tearing the actor down from under it would make that
	// payout depend on which handler was bound first.
	GetWorldTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this]()
	{
		Destroy();
	}));
}
