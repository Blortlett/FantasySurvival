// Fill out your copyright notice in the Description page of Project Settings.


#include "FoliageSuppressionState.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Net/UnrealNetwork.h"

AFoliageSuppressionState::AFoliageSuppressionState()
{
	PrimaryActorTick.bCanEverTick = false;

	// Always relevant because a client that misses this misses every suppression
	// on the map and sees a painted tree standing inside every node
	bReplicates = true;
	bAlwaysRelevant = true;
	SetReplicateMovement(false);

	// A replicated actor wants a root to hang a transform off, even one that
	// never moves and is never drawn
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

void AFoliageSuppressionState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AFoliageSuppressionState, Suppressed);
}

void AFoliageSuppressionState::BeginPlay()
{
	Super::BeginPlay();

	// A client whose first update carried the array before BeginPlay ran has
	// already had its OnRep, against an empty applied set that was about to be
	// wiped. Reconciling once more here costs nothing on an empty list and
	// covers that ordering.
	ApplySuppressionDelta();
}

bool AFoliageSuppressionState::AddSuppression(UInstancedStaticMeshComponent* _Component, int32 _InstanceIndex)
{
	if (!HasAuthority() || !IsValid(_Component) || _InstanceIndex == INDEX_NONE) { return false; }

	const FFoliageSuppression Entry{ _Component, _InstanceIndex };

	// Two players swinging at the same painted tree in one frame both reach
	// here. The second is asking for something already true.
	if (Suppressed.Contains(Entry)) { return false; }

	Suppressed.Add(Entry);

	// The server gets no OnRep of its own
	ApplySuppressionDelta();

	return true;
}

bool AFoliageSuppressionState::RemoveSuppression(UInstancedStaticMeshComponent* _Component, int32 _InstanceIndex)
{
	if (!HasAuthority()) { return false; }

	const FFoliageSuppression Entry{ _Component, _InstanceIndex };

	if (Suppressed.RemoveSingle(Entry) == 0) { return false; }

	ApplySuppressionDelta();

	return true;
}

void AFoliageSuppressionState::OnRep_Suppressed()
{
	ApplySuppressionDelta();
}

void AFoliageSuppressionState::ApplySuppressionDelta()
{
	// The replicated list is the truth and this machine's applied set is what it
	// has acted on. Everything below is the difference between the two, taken in
	// both directions — the array arrives whole on every update, with no record
	// of which entries are new.
	TSet<FFoliageSuppression> Wanted;
	Wanted.Reserve(Suppressed.Num());

	for (const FFoliageSuppression& Entry : Suppressed)
	{
		if (IsValid(Entry.Component)) { Wanted.Add(Entry); }
	}

	// Gone from the list: the node that stood here has respawned
	for (auto It = AppliedSuppressions.CreateIterator(); It; ++It)
	{
		if (Wanted.Contains(It.Key())) { continue; }

		RestoreInstance(It.Key());
		It.RemoveCurrent();
	}

	// New on the list: a node has taken this instance's place
	for (const FFoliageSuppression& Entry : Wanted)
	{
		if (AppliedSuppressions.Contains(Entry)) { continue; }

		SuppressInstance(Entry);
	}
}

void AFoliageSuppressionState::SuppressInstance(const FFoliageSuppression& _Suppression)
{
	UInstancedStaticMeshComponent* Component = _Suppression.Component;
	if (!IsValid(Component)) { return; }

	// A stale index outlives the component it was recorded against — a streamed
	// out level, an instance removed by something other than this
	if (!Component->IsValidInstance(_Suppression.InstanceIndex)) { return; }

	FTransform InstanceTransform;
	if (!Component->GetInstanceTransform(_Suppression.InstanceIndex, InstanceTransform, /*bWorldSpace=*/ true))
	{
		return;
	}

	// Read before it is collapsed, because collapsing destroys the only copy of
	// it this machine has
	AppliedSuppressions.Add(_Suppression, InstanceTransform);

	FTransform Collapsed = InstanceTransform;
	Collapsed.SetScale3D(FVector::ZeroVector);

	Component->UpdateInstanceTransform(_Suppression.InstanceIndex, Collapsed,
		/*bWorldSpace=*/ true, /*bMarkRenderStateDirty=*/ true, /*bTeleport=*/ true);
}

void AFoliageSuppressionState::RestoreInstance(const FFoliageSuppression& _Suppression)
{
	UInstancedStaticMeshComponent* Component = _Suppression.Component;
	if (!IsValid(Component)) { return; }

	if (!Component->IsValidInstance(_Suppression.InstanceIndex)) { return; }

	const FTransform* OriginalTransform = AppliedSuppressions.Find(_Suppression);
	if (OriginalTransform == nullptr) { return; }

	Component->UpdateInstanceTransform(_Suppression.InstanceIndex, *OriginalTransform,
		/*bWorldSpace=*/ true, /*bMarkRenderStateDirty=*/ true, /*bTeleport=*/ true);
}
