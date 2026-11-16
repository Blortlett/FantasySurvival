// Fill out your copyright notice in the Description page of Project Settings.


#include "SpellHarvestST.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/World.h"
#include "HealthComponent.h"
#include "Net/UnrealNetwork.h"

#include "HarvestableComponent.h"
#include "HarvestingAttackData.h"
#include "PlayerCharacter.h"
#include "ResourceNode.h"
#include "Engine/OverlapResult.h"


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
	bAreaCheck = true;
}

void ASpellHarvestST::BeginPlay()
{
	Super::BeginPlay();

	StartingRotation = SwingPivot->GetRelativeRotation();
	OnRep_AreaCheck();
	
	if (HasAuthority() && bAreaCheck)
	{
		FindTreesSpawnAxes();
		Destroy();
	}
}

void ASpellHarvestST::GetLifetimeReplicatedProps(TArray<class FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ASpellHarvestST, bAreaCheck);
}

void ASpellHarvestST::InitTreeSwing(const UHarvestingAttackData* _HarvestData, AActor* _Target)
{
	HarvestData = _HarvestData;
	HarvestTarget = _Target;
	bAreaCheck = false;
}

void ASpellHarvestST::FindTreesSpawnAxes()
{
	APlayerCharacter* Caster = Cast<APlayerCharacter>(GetOwner());
	if (!IsValid(Caster) || !IsValid(HarvestData) || !HarvestData->HarvestingActorClass)
	{
		return;
	}
	
	UWorld* World = GetWorld();
	if (!IsValid(World))
	{
		return;
	}
	
	const FVector SphereCenter = Caster->GetActorLocation() + Caster->GetActorForwardVector() * HarvestData->TargetForwardDistance;
	const float Radius = HarvestData->TargetRadius;
	
	FCollisionObjectQueryParams ObjectTypes;
	ObjectTypes.AddObjectTypesToQuery(ECC_WorldStatic);
	ObjectTypes.AddObjectTypesToQuery(ECC_WorldDynamic);
	
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(SpellHarvestArea), false, this);
	QueryParams.AddIgnoredActor(Caster);
	
	TArray<FOverlapResult> Overlaps;
	World->OverlapMultiByObjectType(Overlaps, SphereCenter, FQuat::Identity, ObjectTypes, FCollisionShape::MakeSphere(Radius), QueryParams);
	
	TSet<TWeakObjectPtr<AActor>> Targets;
	TSet<TWeakObjectPtr<UInstancedStaticMeshComponent>> FoliageComponents;
	
	for (const FOverlapResult& Overlap : Overlaps)
	{
		UInstancedStaticMeshComponent* ISM = Cast<UInstancedStaticMeshComponent>(Overlap.GetComponent());
		
		if (IsValid(ISM))
		{
			FoliageComponents.Add(ISM);
			continue;
		}
		
		AActor* Actor = Overlap.GetActor();
		if(!IsValid(Actor))
		{
			continue;	
		}
		
		UHarvestableComponent* Harvestable = Actor->FindComponentByClass<UHarvestableComponent>();
		
		if (IsValid(Harvestable) && HarvestData->GetGatherRate(Harvestable->GetResourceType()) > 0.f)
		{
			Targets.Add(Actor);
		}
	}
	
	struct FFoliageCandidate
	{
		TWeakObjectPtr<UInstancedStaticMeshComponent> Component;
		int32 Index;
	};
	
	TArray<FFoliageCandidate> Candidates;
	
	for (const TWeakObjectPtr<UInstancedStaticMeshComponent>& WeakISM : FoliageComponents)
	{
		UInstancedStaticMeshComponent* ISM = WeakISM.Get();
		if (!IsValid(ISM))
		{
			continue;
		}
		
		TArray<int32> Indices = ISM->GetInstancesOverlappingSphere(SphereCenter, Radius, true);
		
		for (int32 Index : Indices)
		{
			Candidates.Add({ISM, Index});
		}
	}
	
	for (const FFoliageCandidate& Candidate : Candidates)
	{
		UInstancedStaticMeshComponent* ISM = Candidate.Component.Get();
		if (!IsValid(ISM) || !ISM->IsValidInstance(Candidate.Index))
		{
			continue;
		}
		
		AResourceNode* Node = Caster->StandUpFoliageNode(ISM, Candidate.Index, -1.f);
		
		if (IsValid(Node))
		{
			Targets.Add(Node);
		}
	}
	
	for (const TWeakObjectPtr<AActor>& WeakTarget : Targets)
	{
		AActor* Target = WeakTarget.Get();
		if (!IsValid(Target))
		{
			continue;
		}
		
		UHarvestableComponent* Harvestable = Target->FindComponentByClass<UHarvestableComponent>();
		
		if (!IsValid(Harvestable) || HarvestData->GetGatherRate(Harvestable->GetResourceType()) <= 0.f)
		{
			continue;
		}
		
		const FBox TreeBounds = Target->GetComponentsBoundingBox(true);
		const FVector BoundsCenter = TreeBounds.GetCenter();
		
		const FVector AxeLocation(BoundsCenter.X, BoundsCenter.Y, TreeBounds.Min.Z + AxeHeight);
		
		const FTransform AxeTransform(Caster->GetActorRotation(), AxeLocation);
		
		ASpellHarvestST* Axe = World->SpawnActorDeferred<ASpellHarvestST>(HarvestData->HarvestingActorClass, AxeTransform, Caster, Caster, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		
		if (!IsValid(Axe))
		{
			continue;
		}
		
		Axe->InitTreeSwing(HarvestData, Target);
		Axe->FinishSpawning(AxeTransform);
	}
}

void ASpellHarvestST::PerformHarvestHit()
{
	APlayerCharacter* Caster = Cast<APlayerCharacter>(GetOwner());
	
	if (!IsValid(Caster) || !IsValid(HarvestData) || !IsValid(HarvestTarget) || IsTargetDepleted())
	{
		return;
	}
	
	UHarvestableComponent* Harvestable = HarvestTarget->FindComponentByClass<UHarvestableComponent>();
	
	if (!IsValid(Harvestable))
	{
		Destroy();
		return;
	}
	
	const float GatherRate = HarvestData->GetGatherRate(Harvestable->GetResourceType());
	
	if (GatherRate <= 0.f)
	{
		Destroy();
		return;
	}
	
	Caster->HarvestNode(HarvestTarget, Harvestable, HarvestData->HarvestDamage * GatherRate, GetActorLocation(), false);
}

bool ASpellHarvestST::IsTargetDepleted() const
{
	if (!IsValid(HarvestTarget))
	{
		return true;
	}
	
	if (const AResourceNode* Node = Cast<AResourceNode>(HarvestTarget))
	{
		return Node->IsDepleted();
	}
	
	UHealthComponent* Health = HarvestTarget->FindComponentByClass<UHealthComponent>();
	
	return !IsValid(Health) || Health->GetHealth() <= 0.f;
}

void ASpellHarvestST::OnRep_AreaCheck()
{
	if (IsValid(SpellMesh))
	{
		SpellMesh->SetVisibility(!bAreaCheck, true);
	}
	
	SetActorTickEnabled(!bAreaCheck || HasAuthority());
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
	if (!HasAuthority() || bAreaCheck)
	{
		return;
	}
	
	if (IsTargetDepleted())
	{
		Destroy();
		return;
	}
	
	const float SafeSwingDuration = FMath::Max(SwingDuration, KINDA_SMALL_NUMBER);
	
	TimeUntilNextHit += DeltaTime;
	
	if (TimeUntilNextHit > SafeSwingDuration)
	{
		TimeUntilNextHit = 0.f;
		ElapsedTime = 0.f;
		PerformHarvestHit();
	}

	
	// PerformHitDetection();
	//
	// if (ElapsedTime >= SwingDuration)
	// {
	// 	Destroy();
	// }
}

// void ASpellHarvestST::PerformHitDetection()
// {
// 	if (!IsValid(SpellHitbox) || !IsValid(HarvestData)) { return; }
//
// 	APlayerCharacter* Caster = Cast<APlayerCharacter>(GetOwner());
// 	if (!IsValid(Caster)) { return; }
//
// 	const FVector StartPosition = SpellHitbox->GetComponentLocation();
// 	const FVector EndPosition = StartPosition + SpellHitbox->GetForwardVector() * TraceLength;
//
// 	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(SpellHarvestSwing), false, this);
// 	QueryParams.AddIgnoredActor(Caster);
//
// 	FHitResult HitResult;
// 	if (!GetWorld()->LineTraceSingleByChannel(HitResult, StartPosition, EndPosition, ECC_Visibility, QueryParams))
// 	{
// 		return;
// 	}
//
// 	AActor* Target = HitResult.GetActor();
// 	if (!IsValid(Target)) { return; }
//
// 	UHarvestableComponent* Harvestable = Target->FindComponentByClass<UHarvestableComponent>();
//
// 	// A painted instance has no actor to harvest yet. It is stood up as its
// 	// node first, as a tool's first swing does, and this hit goes into the node.
// 	if (!IsValid(Harvestable))
// 	{
// 		UInstancedStaticMeshComponent* Foliage = Cast<UInstancedStaticMeshComponent>(HitResult.GetComponent());
// 		if (!IsValid(Foliage) || HitResult.Item == INDEX_NONE) { return; }
//
// 		// Negative reach: the swing's own range already limits where it lands
// 		AResourceNode* Node = Caster->StandUpFoliageNode(Foliage, HitResult.Item, /*_Reach=*/ -1.0f);
// 		if (!IsValid(Node)) { return; }
//
// 		Target = Node;
// 		Harvestable = Node->FindComponentByClass<UHarvestableComponent>();
// 		if (!IsValid(Harvestable)) { return; }
// 	}
//
// 	if (HitActors.Contains(Target)) { return; }
//
// 	const AResourceNode* ResourceNode = Cast<AResourceNode>(Target);
// 	if (ResourceNode != nullptr && ResourceNode->IsDepleted()) { return; }
//
// 	HitActors.Add(Target);
//
// 	const float GatherRate = HarvestData->GetGatherRate(Harvestable->GetResourceType());
// 	if (GatherRate <= 0.0f) { return; }
//
// 	// The caster's machine threw no chips for this, so it takes the server's
// 	Caster->HarvestNode(Target, Harvestable, HarvestData->HarvestDamage * GatherRate, HitResult.ImpactPoint,
// 		/*_bSwingerSpawnedEffect=*/ false);
// }
