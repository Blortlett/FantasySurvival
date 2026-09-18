// Fill out your copyright notice in the Description page of Project Settings.


#include "TreeBase.h"

#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Curves/CurveFloat.h"
#include "Engine/World.h"
#include "Net/UnrealNetwork.h"

ATreeBase::ATreeBase()
{
	// On for the few seconds the top is moving and off the rest of the time. A
	// map's worth of standing trees runs no tick functions between them, which
	// is the only reason driving the fall from a tick is affordable at all.
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	// Long enough for the fall to play out. The tree has paid out everything it
	// is worth by the time it starts, so these seconds are the animation and
	// nothing else.
	DespawnDelay = 6.0f;

	StaticFullMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("TreeFull"));
	StaticFullMesh->SetupAttachment(RootComponent);

	StaticMeshStump = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("TreeStump"));
	StaticMeshStump->SetupAttachment(RootComponent);

	SkeletalMeshTop = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("TreeTop"));
	SkeletalMeshTop->SetupAttachment(RootComponent);

	// A standing tree is the one static trunk. The two halves it breaks into are
	// built now and kept out of sight until there is something to show with
	// them, which costs a hidden mesh and saves swapping actors at the moment
	// the player is watching.
	StaticMeshStump->SetVisibility(false, true);
	SkeletalMeshTop->SetVisibility(false, true);

	// Neither half is ever swung at — the trunk is what has the health, and by
	// the time these are on screen the node is spent
	StaticMeshStump->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SkeletalMeshTop->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void ATreeBase::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(ATreeBase, FallDirection);
}

void ATreeBase::HandleDeath(AActor* _Attacker)
{
	if (!HasAuthority() || IsDepleted()) { return; }

	// Away from whoever felled it, worked out from where they were stood rather
	// than from which way they were facing. A player has to be looking at a tree
	// to chop it, so their forward vector points into it — the old code negated
	// that and dropped the tree onto the player every time.
	//
	// Flattened, because the direction is the compass bearing the top swings
	// round to and a player looking up or down a slope should not tilt it.
	if (IsValid(_Attacker))
	{
		const FVector Away = (GetActorLocation() - _Attacker->GetActorLocation()) * FVector(1.0f, 1.0f, 0.0f);

		// A feller standing exactly in the trunk has told us nothing about which
		// way to drop it. Keeps the default rather than normalising a zero.
		if (!Away.IsNearlyZero())
		{
			FallDirection = Away.GetSafeNormal();
		}
	}

	// Set before the base marks the node depleted, so the direction is in the
	// same update as the flag that makes the other machines act on it. Attacker
	// is not touched again below, and is allowed to be null — a tree can be
	// felled by something with no instigator at all.
	Super::HandleDeath(_Attacker);
}

void ATreeBase::ApplyDepletedState()
{
	// Runs on every machine, which is the whole point of it being here rather
	// than in the death handler: the trunk used to be swapped on the server
	// alone and every client watched an intact tree play no animation.
	StaticFullMesh->SetVisibility(false, true);

	StaticMeshStump->SetVisibility(true, true);
	SkeletalMeshTop->SetVisibility(true, true);

	Super::ApplyDepletedState();

	TreeFall();

	// Nobody is looking at a dedicated server's copy, and its collision is off
	// by now, so the angle the top sits at there changes nothing
	if (GetNetMode() == NM_DedicatedServer) { return; }

	const UWorld* World = GetWorld();
	if (!IsValid(World) || !IsValid(SkeletalMeshTop)) { return; }

	UprightTopRotation = SkeletalMeshTop->GetComponentQuat();
	FallStartTime = World->GetTimeSeconds();
	bIsFalling = true;

	SetActorTickEnabled(true);
}

void ATreeBase::Tick(float _DeltaSeconds)
{
	Super::Tick(_DeltaSeconds);

	if (!bIsFalling) { return; }

	const UWorld* World = GetWorld();
	if (!IsValid(World)) { return; }

	const float Elapsed = static_cast<float>(World->GetTimeSeconds() - FallStartTime);
	const float Alpha = FMath::Clamp(Elapsed / FMath::Max(0.1f, FallDuration), 0.0f, 1.0f);

	ApplyFallRotation(Alpha);

	// Down and settled. Nothing moves again before the actor is destroyed, so
	// the tick goes back off rather than running out the remaining seconds
	// recomputing the same angle.
	if (Alpha >= 1.0f)
	{
		bIsFalling = false;
		SetActorTickEnabled(false);
	}
}

void ATreeBase::ApplyFallRotation(float _Alpha)
{
	if (!IsValid(SkeletalMeshTop)) { return; }

	// A trunk pivoting on its stump is a falling weight, so it starts slowly and
	// arrives fast. A straight line reads as the tree being pushed over rather
	// than giving way, which is why the default is squared rather than linear.
	const float Eased = IsValid(FallCurve)
		? FallCurve->GetFloatValue(_Alpha)
		: _Alpha * _Alpha;

	// The axis to tip about is the horizontal perpendicular to the way it is
	// going: rotating about it by the right-hand rule swings the trunk's own up
	// axis round towards FallDirection.
	//
	// Degenerate only if the direction came through vertical, which
	// HandleDeath's flattening rules out.
	const FVector FallAxis = FVector::CrossProduct(FVector::UpVector, FallDirection).GetSafeNormal();
	if (FallAxis.IsNearlyZero()) { return; }

	const FQuat FallRotation(FallAxis, FMath::DegreesToRadians(FallAngle * Eased));

	// Applied to the upright pose rather than to wherever the top is now.
	// Rotating by a delta each frame accumulates error and never lands on
	// FallAngle; this lands on it exactly, and a frame that gets skipped or
	// doubled costs nothing.
	//
	// World rotation rather than relative, so the tree falls the way it was told
	// to regardless of the yaw a painted instance happened to be planted at.
	// The component turns about its own origin and does not move, which is what
	// keeps the top sitting on the stump it was cut from.
	SkeletalMeshTop->SetWorldRotation(FallRotation * UprightTopRotation);
}
