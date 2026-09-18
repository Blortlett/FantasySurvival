// Fill out your copyright notice in the Description page of Project Settings.


#include "ResourceRespawnSubsystem.h"

#include "FoliageSuppressionState.h"
#include "BuildingTypes.h"
#include "HarvestSettings.h"
#include "ResourceNode.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/World.h"
#include "TimerManager.h"

void UResourceRespawnSubsystem::OnWorldBeginPlay(UWorld& _World)
{
	Super::OnWorldBeginPlay(_World);

	if (!HasAuthority()) { return; }

	// The suppression list is spawned on demand rather than here. A map with no
	// harvestable foliage on it never needs one, and the first swap is the
	// earliest anything can read it.
}

void UResourceRespawnSubsystem::Deinitialize()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(RespawnTimer);
	}

	PendingRespawns.Empty();
	SuppressionState = nullptr;

	Super::Deinitialize();
}

bool UResourceRespawnSubsystem::DoesSupportWorldType(const EWorldType::Type _WorldType) const
{
	return _WorldType == EWorldType::Game || _WorldType == EWorldType::PIE;
}

bool UResourceRespawnSubsystem::HasAuthority() const
{
	const UWorld* World = GetWorld();

	return IsValid(World) && World->GetNetMode() != NM_Client;
}

AFoliageSuppressionState* UResourceRespawnSubsystem::GetSuppressionState()
{
	if (IsValid(SuppressionState)) { return SuppressionState; }

	UWorld* World = GetWorld();
	if (!IsValid(World) || !HasAuthority()) { return nullptr; }

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	SuppressionState = World->SpawnActor<AFoliageSuppressionState>(
		AFoliageSuppressionState::StaticClass(), FTransform::Identity, SpawnParams);

	return SuppressionState;
}

TSubclassOf<AResourceNode> UResourceRespawnSubsystem::ResolveNodeClass(
	const UInstancedStaticMeshComponent* _Component) const
{
	if (!IsValid(_Component)) { return nullptr; }

	const UStaticMesh* InstancedMesh = _Component->GetStaticMesh();
	if (InstancedMesh == nullptr) { return nullptr; }

	const UHarvestSettings& Settings = UHarvestSettings::Get();

	for (const TPair<TSoftObjectPtr<UStaticMesh>, TSoftClassPtr<AResourceNode>>& Entry :
		Settings.FoliageNodeClasses)
	{
		// Compared by path rather than resolved, so an entry naming a mesh that
		// is not loaded costs a string compare instead of pulling the asset in
		if (Entry.Key.ToSoftObjectPath() != FSoftObjectPath(InstancedMesh)) { continue; }

		// The class itself is loaded, because something is about to be spawned
		// from it
		return Entry.Value.LoadSynchronous();
	}

	return nullptr;
}

AActor* UResourceRespawnSubsystem::ReplaceFoliageInstance(UInstancedStaticMeshComponent* _Component,
	int32 _InstanceIndex, TSubclassOf<AActor> _ActorClass)
{
	if (!HasAuthority()) { return nullptr; }

	if (!IsValid(_Component) || _InstanceIndex == INDEX_NONE || _ActorClass == nullptr) { return nullptr; }

	if (!_Component->IsValidInstance(_InstanceIndex)) { return nullptr; }

	UWorld* World = GetWorld();
	if (!IsValid(World)) { return nullptr; }

	// Read before the instance is collapsed, since collapsing is what makes the
	// transform unreadable
	FTransform InstanceTransform;
	if (!_Component->GetInstanceTransform(_InstanceIndex, InstanceTransform, /*bWorldSpace=*/ true))
	{
		return nullptr;
	}

	AFoliageSuppressionState* State = GetSuppressionState();
	if (!IsValid(State)) { return nullptr; }

	// Whoever gets here first takes the instance. A second swing landing on the
	// same painted tree in the same frame is told the list already says this,
	// and must not be given a second actor standing in the first one's place.
	if (!State->AddSuppression(_Component, _InstanceIndex)) { return nullptr; }

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	// Scale carried across as well as position, so a painted tree that was
	// scaled up in the editor stands up the same size it was drawn
	AActor* SpawnedActor = World->SpawnActor<AActor>(_ActorClass, InstanceTransform, SpawnParams);

	if (!IsValid(SpawnedActor))
	{
		// Nothing took the instance's place, so it should go back to being drawn
		State->RemoveSuppression(_Component, _InstanceIndex);

		UE_LOG(LogTemp, Warning, TEXT("Foliage swap failed to spawn '%s'. The instance has been left standing."),
			*GetNameSafe(_ActorClass));

		return nullptr;
	}

	SpawnedActor->SetActorScale3D(InstanceTransform.GetScale3D());

	return SpawnedActor;
}

void UResourceRespawnSubsystem::ScheduleActorRespawn(TSubclassOf<AActor> _Class, const FTransform& _Transform,
	float _Delay)
{
	if (!HasAuthority() || _Class == nullptr || _Delay <= 0.0f) { return; }

	FResourceRespawnRecord Record;
	Record.DueTime = MakeDueTime(_Delay);
	Record.ActorClass = _Class;
	Record.Transform = _Transform;

	Enqueue(MoveTemp(Record));
}

void UResourceRespawnSubsystem::ScheduleFoliageRestore(UInstancedStaticMeshComponent* _Component,
	int32 _InstanceIndex, float _Delay)
{
	if (!HasAuthority() || !IsValid(_Component) || _InstanceIndex == INDEX_NONE) { return; }

	// Nothing to put back on a delay of zero, and leaving the instance
	// suppressed forever is the documented way to say "this does not return"
	if (_Delay <= 0.0f) { return; }

	FResourceRespawnRecord Record;
	Record.DueTime = MakeDueTime(_Delay);
	Record.FoliageComponent = _Component;
	Record.FoliageInstanceIndex = _InstanceIndex;

	Enqueue(MoveTemp(Record));
}

double UResourceRespawnSubsystem::MakeDueTime(float _Delay) const
{
	const UWorld* World = GetWorld();
	const double Now = IsValid(World) ? World->GetTimeSeconds() : 0.0;

	const float Jitter = FMath::FRandRange(-RespawnJitterFraction, RespawnJitterFraction) * _Delay;

	return Now + FMath::Max(0.0f, _Delay + Jitter);
}

void UResourceRespawnSubsystem::Enqueue(FResourceRespawnRecord&& _Record)
{
	const double PreviousFront = PendingRespawns.Num() > 0 ? PendingRespawns.HeapTop().DueTime : DBL_MAX;
	const double NewDueTime = _Record.DueTime;

	PendingRespawns.HeapPush(MoveTemp(_Record));

	// Only a record that displaces the front changes when the next wake-up
	// should be. Everything queued behind the current front is already covered
	// by the timer that front will fire.
	if (NewDueTime < PreviousFront)
	{
		RearmTimer();
	}
}

void UResourceRespawnSubsystem::RearmTimer()
{
	UWorld* World = GetWorld();
	if (!IsValid(World)) { return; }

	FTimerManager& Timers = World->GetTimerManager();

	if (PendingRespawns.Num() == 0)
	{
		// Nothing pending is the common case, and it costs a cleared timer
		// rather than a sweep that finds nothing
		Timers.ClearTimer(RespawnTimer);
		return;
	}

	const double SecondsUntilDue = PendingRespawns.HeapTop().DueTime - World->GetTimeSeconds();

	Timers.SetTimer(RespawnTimer, this, &UResourceRespawnSubsystem::ProcessDueRespawns,
		FMath::Max(MinimumTimerInterval, static_cast<float>(SecondsUntilDue)), /*bLoop=*/ false);
}

void UResourceRespawnSubsystem::ProcessDueRespawns()
{
	UWorld* World = GetWorld();
	if (!IsValid(World)) { return; }

	const double Now = World->GetTimeSeconds();

	// Everything queued for the same moment comes back together. Popping until
	// the front is in the future is what makes one timer enough for all of them.
	TArray<FResourceRespawnRecord> Deferred;

	while (PendingRespawns.Num() > 0 && PendingRespawns.HeapTop().DueTime <= Now)
	{
		FResourceRespawnRecord Record;
		PendingRespawns.HeapPop(Record, EAllowShrinking::No);

		if (TryRespawn(Record)) { continue; }

		// Somebody has built where this was. Held aside rather than pushed
		// straight back, so a blocked record cannot be popped again by this
		// same loop and spin.
		Record.DueTime = Now + BlockedRetryDelay;
		Deferred.Add(MoveTemp(Record));
	}

	for (FResourceRespawnRecord& Record : Deferred)
	{
		PendingRespawns.HeapPush(MoveTemp(Record));
	}

	RearmTimer();
}

bool UResourceRespawnSubsystem::TryRespawn(const FResourceRespawnRecord& _Record)
{
	UWorld* World = GetWorld();
	if (!IsValid(World)) { return true; }

	if (_Record.IsFoliageRestore())
	{
		// The component can have gone out from under the record — a streamed out
		// level, a map change. There is nothing to put back and nothing to
		// retry, so this counts as done.
		if (!IsValid(_Record.FoliageComponent)) { return true; }

		if (!IsSpawnLocationClear(_Record)) { return false; }

		AFoliageSuppressionState* State = GetSuppressionState();
		if (!IsValid(State)) { return true; }

		// Dropping it off the replicated list is the whole respawn. Every
		// machine restores the transform it saved when the entry arrived.
		State->RemoveSuppression(_Record.FoliageComponent, _Record.FoliageInstanceIndex);

		return true;
	}

	if (_Record.ActorClass == nullptr) { return true; }

	if (!IsSpawnLocationClear(_Record)) { return false; }

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	World->SpawnActor<AActor>(_Record.ActorClass, _Record.Transform, SpawnParams);

	return true;
}

bool UResourceRespawnSubsystem::IsSpawnLocationClear(const FResourceRespawnRecord& _Record) const
{
	const UWorld* World = GetWorld();
	if (!IsValid(World)) { return false; }

	FVector Location = _Record.Transform.GetLocation();

	if (_Record.IsFoliageRestore() && IsValid(_Record.FoliageComponent))
	{
		FTransform InstanceTransform;
		if (_Record.FoliageComponent->GetInstanceTransform(_Record.FoliageInstanceIndex, InstanceTransform,
			/*bWorldSpace=*/ true))
		{
			Location = InstanceTransform.GetLocation();
		}
	}

	// Players and building pieces only. The world's own geometry is what the
	// node stood in to begin with, so testing against it would refuse every
	// respawn on the map; a player or a base is the case actually worth waiting
	// out.
	FCollisionObjectQueryParams ObjectParams;
	ObjectParams.AddObjectTypesToQuery(ECC_Pawn);
	ObjectParams.AddObjectTypesToQuery(ECC_Building);

	// Raised by the sweep radius so the check sits in the trunk rather than half
	// buried in the ground the node is standing on
	const FVector SweepCentre = Location + FVector(0.0f, 0.0f, RespawnClearanceRadius);

	return !World->OverlapAnyTestByObjectType(SweepCentre, FQuat::Identity, ObjectParams,
		FCollisionShape::MakeSphere(RespawnClearanceRadius));
}
