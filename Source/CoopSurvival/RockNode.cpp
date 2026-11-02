// Fill out your copyright notice in the Description page of Project Settings.


#include "RockNode.h"

#include "HealthComponent.h"

#include "Components/StaticMeshComponent.h"
#include "Net/UnrealNetwork.h"

ARockNode::ARockNode()
{
	// A rock has no fall to watch, but the actor is what carries the depletion
	// down to the other machines — destroy it on the same frame it empties and
	// the flag never arrives, so no client gets the chance to play anything for
	// the last of it breaking up. Long enough to replicate, short enough that
	// the hidden rock is gone before anyone looks for it.
	DespawnDelay = 0.5f;

	RockMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("RockMesh"));
	RockMesh->SetupAttachment(RootComponent);
}

void ARockNode::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(ARockNode, StageIndex);
}

void ARockNode::BeginPlay()
{
	Super::BeginPlay();

	if (StageMeshes.Num() == 0)
	{
		UE_LOG(LogTemp, Warning,
			TEXT("Rock '%s' has no stage meshes. There is nothing to draw and nothing to hit, so it ")
			TEXT("cannot be mined."),
			*GetName());
	}

	// Every machine puts the right mesh up for the stage it has been told
	// about. A client that came relevant to a half-mined rock is handed the
	// stage index with everything else and starts at the right size.
	ApplyStageMesh();

	if (!HasAuthority()) { return; }

	if (IsValid(HealthComponent))
	{
		HealthComponent->OnHit.AddDynamic(this, &ARockNode::HandleHit);
	}
}

void ARockNode::HandleHit(AActor* _Attacker)
{
	UpdateStage();
}

void ARockNode::UpdateStage()
{
	if (!HasAuthority() || !IsValid(HealthComponent)) { return; }

	const int32 StageCount = StageMeshes.Num();
	if (StageCount == 0) { return; }

	// The last stage covers the final band rather than being skipped past. At
	// exactly empty the fraction is 1 and the floor would land one off the end
	// of the array — and the rock is depleted at that point anyway.
	const int32 NewStage = FMath::Clamp(
		FMath::FloorToInt(StageCount * HealthComponent->GetDepletionFraction()),
		0, StageCount - 1);

	if (NewStage == StageIndex) { return; }

	StageIndex = static_cast<uint8>(NewStage);

	// No OnRep reaches the machine that wrote the value
	ApplyStageMesh();
	RefreshSweetSpotForLastHit();
}

void ARockNode::OnRep_StageIndex()
{
	ApplyStageMesh();
}

void ARockNode::ApplyStageMesh()
{
	if (!IsValid(RockMesh) || !StageMeshes.IsValidIndex(StageIndex)) { return; }

	UStaticMesh* StageMesh = StageMeshes[StageIndex];
	if (StageMesh == nullptr) { return; }

	// Setting the same mesh again rebuilds the component's physics state for
	// nothing, and a stage change is already rare enough not to want the cost
	// twice
	if (RockMesh->GetStaticMesh() == StageMesh) { return; }

	RockMesh->SetStaticMesh(StageMesh);
}

void ARockNode::ApplyDepletedState()
{
	// The last of it is gone rather than worn down, so nothing is left to draw.
	// The actor itself follows immediately — DespawnDelay is zero — but on the
	// machines that only learn about this through the replicated flag, hiding
	// it here is what makes the rock disappear at the same moment it stops
	// being minable rather than whenever the destruction arrives.
	RockMesh->SetVisibility(false, true);

	Super::ApplyDepletedState();
}
