// Fill out your copyright notice in the Description page of Project Settings.


#include "SpellHarvestST.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"

#include "HarvestableComponent.h"
#include "HarvestingAttackData.h"
#include "PlayerCharacter.h"
#include "ResourceNode.h"


ASpellHarvestST::ASpellHarvestST()
{
	// The sweep is animated per frame on every machine, for the half second
	// the actor exists
	PrimaryActorTick.bCanEverTick = true;

	// Replicated so clients get the spawn and the destroy. Movement is not:
	// the root never moves, and the pivot that does is a child component that
	// movement replication does not carry.
	bReplicates = true;
	SetReplicateMovement(false);

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);

	SwingPivot = CreateDefaultSubobject<USceneComponent>(TEXT("SwingPivot"));
	SwingPivot->SetupAttachment(SceneRoot);

	SpellMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SpellMesh"));
	SpellMesh->SetupAttachment(SwingPivot);
	SpellMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	SpellHitbox = CreateDefaultSubobject<UBoxComponent>(TEXT("SpellHitbox"));
	SpellHitbox->SetupAttachment(SceneRoot);

	// Only marks where the trace starts and which way it points. Hits come
	// from the trace, so the box needs no collision of its own.
	SpellHitbox->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SpellHitbox->SetCollisionResponseToAllChannels(ECR_Ignore);
	SpellHitbox->SetGenerateOverlapEvents(false);
}

void ASpellHarvestST::InitialiseHarvest(const UHarvestingAttackData* _HarvestData)
{
	HarvestData = _HarvestData;
}

void ASpellHarvestST::BeginPlay()
{
	Super::BeginPlay();

	StartingRotation = SwingPivot->GetRelativeRotation();
}

void ASpellHarvestST::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	ElapsedTime += DeltaTime;

	const float Alpha = FMath::Clamp(ElapsedTime / SwingDuration, 0.f, 1.f);
	const float CurrentAngle = FMath::Lerp(
		SwingCentreYaw + SwingAngle * 0.5f,
		SwingCentreYaw - SwingAngle * 0.5f,
		Alpha) - StartingRotation.Yaw;

	SwingPivot->SetRelativeRotation(StartingRotation + FRotator(0.f, CurrentAngle, 0.f));

	// A client's copy is only the picture. It stays at the end of the sweep
	// until the server's destroy reaches it.
	if (!HasAuthority()) { return; }

	PerformHitDetection();

	if (ElapsedTime >= SwingDuration)
	{
		Destroy();
	}
}

void ASpellHarvestST::PerformHitDetection()
{
	if (!IsValid(SpellHitbox) || !IsValid(HarvestData)) { return; }

	APlayerCharacter* Caster = Cast<APlayerCharacter>(GetOwner());
	if (!IsValid(Caster)) { return; }

	const FVector StartPosition = SpellHitbox->GetComponentLocation();
	const FVector EndPosition = StartPosition + SpellHitbox->GetForwardVector() * TraceLength;

	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(SpellHarvestSwing), false, this);
	QueryParams.AddIgnoredActor(Caster);

	FHitResult HitResult;
	if (!GetWorld()->LineTraceSingleByChannel(HitResult, StartPosition, EndPosition, ECC_Visibility, QueryParams))
	{
		return;
	}

	AActor* Target = HitResult.GetActor();
	if (!IsValid(Target)) { return; }

	UHarvestableComponent* Harvestable = Target->FindComponentByClass<UHarvestableComponent>();

	// A painted instance has no actor to harvest yet. It is stood up as its
	// node first, as a tool's first swing does, and this hit goes into the node.
	if (!IsValid(Harvestable))
	{
		UInstancedStaticMeshComponent* Foliage = Cast<UInstancedStaticMeshComponent>(HitResult.GetComponent());
		if (!IsValid(Foliage) || HitResult.Item == INDEX_NONE) { return; }

		// Negative reach: the swing's own range already limits where it lands
		AResourceNode* Node = Caster->StandUpFoliageNode(Foliage, HitResult.Item, /*_Reach=*/ -1.0f);
		if (!IsValid(Node)) { return; }

		Target = Node;
		Harvestable = Node->FindComponentByClass<UHarvestableComponent>();
		if (!IsValid(Harvestable)) { return; }
	}

	if (HitActors.Contains(Target)) { return; }

	const AResourceNode* ResourceNode = Cast<AResourceNode>(Target);
	if (ResourceNode != nullptr && ResourceNode->IsDepleted()) { return; }

	HitActors.Add(Target);

	const float GatherRate = HarvestData->GetGatherRate(Harvestable->GetResourceType());
	if (GatherRate <= 0.0f) { return; }

	// The caster's machine threw no chips for this, so it takes the server's
	Caster->HarvestNode(Target, Harvestable, HarvestData->HarvestDamage * GatherRate, HitResult.ImpactPoint,
		/*_bSwingerSpawnedEffect=*/ false);
}
