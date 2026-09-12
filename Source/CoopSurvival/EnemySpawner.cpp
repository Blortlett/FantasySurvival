// Fill out your copyright notice in the Description page of Project Settings.


#include "EnemySpawner.h"

#include "AnimalCharacter.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "NavMesh/NavMeshBoundsVolume.h"
#include "NavigationSystem.h"
#include "TimerManager.h"

namespace
{
	// Lateral reach when pulling a random point down onto the nav mesh. Kept
	// tight so a point over a hole lands on the floor beneath it rather than
	// being dragged sideways into the next region.
	constexpr float NavProjectionHorizontalExtent = 200.0f;
}

AEnemySpawner::AEnemySpawner()
{
	// Everything runs off the reconcile timer
	PrimaryActorTick.bCanEverTick = false;
}

void AEnemySpawner::BeginPlay()
{
	Super::BeginPlay();

	if (!HasAuthority()) { return; }

	// The first reconcile finds the whole population missing and places it, so
	// there is no separate initial fill to keep in step with this one
	GetWorldTimerManager().SetTimer(
		ReconcileTimerHandle, this, &AEnemySpawner::ReconcilePopulation, ReconcileInterval, true, 0.0f);
}

void AEnemySpawner::EndPlay(const EEndPlayReason::Type _EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(ReconcileTimerHandle);

	Super::EndPlay(_EndPlayReason);
}

void AEnemySpawner::ReconcilePopulation()
{
	const UWorld* World = GetWorld();
	if (!IsValid(World)) { return; }

	// Anything destroyed without the death path running, so a stale entry can't
	// hold a place open forever
	AliveAnimals.RemoveAll([](const AAnimalCharacter* _Animal) { return !IsValid(_Animal); });

	const float Now = static_cast<float>(World->GetTimeSeconds());

	// Totalled per species rather than read per entry, so two rows naming the
	// same animal are one headcount of five and not two headcounts of five that
	// each see the other's animals and call themselves satisfied
	TMap<UClass*, int32> DesiredCounts;

	for (const FAnimalPopulation& Entry : Population)
	{
		if (!Entry.AnimalClass || Entry.Count <= 0) { continue; }

		DesiredCounts.FindOrAdd(Entry.AnimalClass) += Entry.Count;
	}

	// A species taken out of Population stops being owed, so editing the list
	// doesn't leave debts queued against animals nobody wants any more
	PendingRespawns.RemoveAll([&DesiredCounts](const FPendingRespawn& _Pending)
	{
		return !_Pending.AnimalClass || !DesiredCounts.Contains(_Pending.AnimalClass);
	});

	// What the world owes, counting animals already queued so a death isn't
	// paid for twice
	for (const TPair<UClass*, int32>& Desired : DesiredCounts)
	{
		const int32 Missing = Desired.Value - CountAlive(Desired.Key) - CountPending(Desired.Key);

		// Due immediately: this is a first fill, or an animal that vanished
		// without dying. A death schedules its own entry with the delay on it.
		for (int32 Index = 0; Index < Missing; ++Index)
		{
			PendingRespawns.Add({ Desired.Key, Now });
		}
	}

	// Paying the debt. A spawn that finds nowhere to stand keeps its place in
	// the queue and is tried again next time rather than being dropped.
	for (int32 Index = PendingRespawns.Num() - 1; Index >= 0; --Index)
	{
		const FPendingRespawn& Pending = PendingRespawns[Index];

		if (Pending.DueSeconds > Now) { continue; }

		if (SpawnAnimal(Pending.AnimalClass))
		{
			PendingRespawns.RemoveAt(Index);
		}
	}
}

int32 AEnemySpawner::CountAlive(const TSubclassOf<AAnimalCharacter>& _AnimalClass) const
{
	int32 Count = 0;

	for (const TObjectPtr<AAnimalCharacter>& Animal : AliveAnimals)
	{
		// Exact class rather than IsA, so a Blueprint derived from another
		// species is still counted as its own population
		if (IsValid(Animal) && Animal->GetClass() == _AnimalClass) { ++Count; }
	}

	return Count;
}

int32 AEnemySpawner::CountPending(const TSubclassOf<AAnimalCharacter>& _AnimalClass) const
{
	int32 Count = 0;

	for (const FPendingRespawn& Pending : PendingRespawns)
	{
		if (Pending.AnimalClass == _AnimalClass) { ++Count; }
	}

	return Count;
}

AAnimalCharacter* AEnemySpawner::SpawnAnimal(const TSubclassOf<AAnimalCharacter>& _AnimalClass)
{
	UWorld* World = GetWorld();
	if (!IsValid(World) || !_AnimalClass) { return nullptr; }

	FVector SpawnLocation;
	if (!FindSpawnPoint(_AnimalClass, SpawnLocation)) { return nullptr; }

	const FRotator SpawnRotation(0.0f, FMath::FRandRange(0.0f, 360.0f), 0.0f);

	FActorSpawnParameters SpawnParams;

	// The point is already on the nav mesh and clear of the ground, so a
	// blocking overlap here is another animal rather than the world
	SpawnParams.SpawnCollisionHandlingOverride =
		ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;

	AAnimalCharacter* SpawnedAnimal =
		World->SpawnActor<AAnimalCharacter>(_AnimalClass, SpawnLocation, SpawnRotation, SpawnParams);

	if (!IsValid(SpawnedAnimal)) { return nullptr; }

	// The spawner listens to the animal rather than the animal reporting in, so
	// nothing an animal does needs to know a spawner exists
	SpawnedAnimal->OnAnimalDied.AddDynamic(this, &AEnemySpawner::HandleAnimalDied);

	AliveAnimals.Add(SpawnedAnimal);

	return SpawnedAnimal;
}

bool AEnemySpawner::FindSpawnPoint(const TSubclassOf<AAnimalCharacter>& _AnimalClass, FVector& _OutLocation) const
{
	UNavigationSystemV1* NavigationSystem = UNavigationSystemV1::GetCurrent(GetWorld());
	if (!NavigationSystem) { return false; }

	TArray<ANavMeshBoundsVolume*> Volumes;
	GatherSpawnVolumes(Volumes);

	if (Volumes.Num() == 0) { return false; }

	// The nav mesh is a surface and the capsule's origin is its middle, so a
	// point taken straight from it would leave the animal buried to the waist
	float CapsuleHalfHeight = 0.0f;
	if (const AAnimalCharacter* AnimalDefaults = _AnimalClass->GetDefaultObject<AAnimalCharacter>())
	{
		if (const UCapsuleComponent* Capsule = AnimalDefaults->GetCapsuleComponent())
		{
			CapsuleHalfHeight = Capsule->GetScaledCapsuleHalfHeight();
		}
	}

	// Bounding boxes are gathered once: they also weight the volume roll, so a
	// large region gets proportionally more animals than a small one instead of
	// every region getting an even share regardless of size
	TArray<FBox> Boxes;
	Boxes.Reserve(Volumes.Num());

	float TotalArea = 0.0f;

	for (const ANavMeshBoundsVolume* Volume : Volumes)
	{
		// Non-colliding: a nav mesh volume has no physics body unless somebody
		// has turned one on, and its bounds would otherwise come back empty
		const FBox Box = Volume->GetComponentsBoundingBox(true);
		Boxes.Add(Box);

		const FVector Extent = Box.GetExtent();
		TotalArea += Extent.X * Extent.Y;
	}

	if (TotalArea <= 0.0f) { return false; }

	// Falls back to the furthest point found rather than failing outright. A
	// region entirely inside MinPlayerDistance would otherwise never repopulate,
	// and a population permanently short is worse than one animal appearing
	// closer than it should.
	FVector BestLocation = FVector::ZeroVector;
	float BestDistanceSquared = -1.0f;

	const float MinPlayerDistanceSquared = MinPlayerDistance * MinPlayerDistance;

	for (int32 Attempt = 0; Attempt < SpawnPointAttempts; ++Attempt)
	{
		// Rolled per attempt so a failed region doesn't hold up the others
		float Roll = FMath::FRandRange(0.0f, TotalArea);
		int32 VolumeIndex = Boxes.Num() - 1;

		for (int32 Index = 0; Index < Boxes.Num(); ++Index)
		{
			const FVector Extent = Boxes[Index].GetExtent();
			Roll -= Extent.X * Extent.Y;

			if (Roll <= 0.0f)
			{
				VolumeIndex = Index;
				break;
			}
		}

		const FBox& Box = Boxes[VolumeIndex];

		// Vertical reach spans the volume, so a point rolled up in the air still
		// finds the floor however tall the region is
		const FVector QueryExtent(
			NavProjectionHorizontalExtent, NavProjectionHorizontalExtent, Box.GetExtent().Z);

		FNavLocation Projected;
		if (!NavigationSystem->ProjectPointToNavigation(FMath::RandPointInBox(Box), Projected, QueryExtent))
		{
			continue;
		}

		const FVector Candidate = Projected.Location + FVector(0.0f, 0.0f, CapsuleHalfHeight);
		const float DistanceSquared = DistanceToNearestPlayerSquared(Candidate);

		if (DistanceSquared >= MinPlayerDistanceSquared)
		{
			_OutLocation = Candidate;
			return true;
		}

		if (DistanceSquared > BestDistanceSquared)
		{
			BestDistanceSquared = DistanceSquared;
			BestLocation = Candidate;
		}
	}

	if (BestDistanceSquared < 0.0f) { return false; }

	_OutLocation = BestLocation;

	return true;
}

void AEnemySpawner::GatherSpawnVolumes(TArray<ANavMeshBoundsVolume*>& _OutVolumes) const
{
	_OutVolumes.Reset();

	for (const TObjectPtr<ANavMeshBoundsVolume>& Volume : SpawnVolumes)
	{
		if (IsValid(Volume)) { _OutVolumes.Add(Volume); }
	}

	if (_OutVolumes.Num() > 0) { return; }

	// Nothing picked means the whole level. A spawner that silently did nothing
	// because its volumes were never assigned is the more expensive mistake.
	UWorld* World = GetWorld();
	if (!IsValid(World)) { return; }

	for (TActorIterator<ANavMeshBoundsVolume> It(World); It; ++It)
	{
		_OutVolumes.Add(*It);
	}

	UE_LOG(LogTemp, Warning,
		TEXT("%s: no SpawnVolumes set, falling back to every nav mesh bounds volume in the level (%d found). ")
		TEXT("Set SpawnVolumes on the spawner placed in the level to choose which regions to populate."),
		*GetName(), _OutVolumes.Num());
}

float AEnemySpawner::DistanceToNearestPlayerSquared(const FVector& _Location) const
{
	const UWorld* World = GetWorld();
	if (!IsValid(World)) { return MAX_flt; }

	float NearestSquared = MAX_flt;

	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		const APlayerController* PlayerController = It->Get();
		if (!IsValid(PlayerController)) { continue; }

		const APawn* Pawn = PlayerController->GetPawn();
		if (!IsValid(Pawn)) { continue; }

		NearestSquared = FMath::Min(NearestSquared, FVector::DistSquared(_Location, Pawn->GetActorLocation()));
	}

	return NearestSquared;
}

void AEnemySpawner::HandleAnimalDied(AAnimalCharacter* _Animal)
{
	if (!IsValid(_Animal)) { return; }

	AliveAnimals.Remove(_Animal);

	const UWorld* World = GetWorld();
	if (!IsValid(World)) { return; }

	const float DueSeconds = static_cast<float>(World->GetTimeSeconds()) + RespawnDelay;

	// Queued against the class that died rather than against a headcount, so a
	// bear is always replaced by a bear
	PendingRespawns.Add({ _Animal->GetClass(), DueSeconds });
}

TArray<AAnimalCharacter*> AEnemySpawner::GetAliveAnimals() const
{
	TArray<AAnimalCharacter*> Result;
	Result.Reserve(AliveAnimals.Num());

	for (const TObjectPtr<AAnimalCharacter>& Animal : AliveAnimals)
	{
		if (IsValid(Animal)) { Result.Add(Animal); }
	}

	return Result;
}
