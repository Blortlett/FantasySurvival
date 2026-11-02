// Fill out your copyright notice in the Description page of Project Settings.


#include "ResourceNode.h"

#include "HarvestableComponent.h"
#include "HealthComponent.h"
#include "ResourceRespawnSubsystem.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/World.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"
#include "PlayerCharacter.h"

AResourceNode::AResourceNode()
{
	// Nothing here runs per frame. Depletion is an event, the despawn is a
	// timer, and the respawn belongs to a subsystem that is asleep until it is
	// due.
	PrimaryActorTick.bCanEverTick = false;

	bReplicates = true;

	DefaultRoot = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(DefaultRoot);

	HealthComponent = CreateDefaultSubobject<UHealthComponent>(TEXT("HealthComponent"));

	HarvestableComponent = CreateDefaultSubobject<UHarvestableComponent>(TEXT("HarvestableComponent"));
	
	SweetSpotMarker = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SweetSpotMarker"));
	
	SweetSpotMarker->SetupAttachment(RootComponent);
	SweetSpotMarker->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SweetSpotMarker->SetVisibility(false);
}

void AResourceNode::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AResourceNode, bDepleted);
	DOREPLIFETIME(AResourceNode, hasSweetSpot);
	DOREPLIFETIME(AResourceNode, SweetSpotLoc);
	DOREPLIFETIME(AResourceNode, SweetSpotNorm);
	DOREPLIFETIME(AResourceNode, SweetSpotStreak);
}

void AResourceNode::BeginPlay()
{
	Super::BeginPlay();

	if (IsValid(HealthComponent))
	{
		HealthComponent->OnDeath.AddDynamic(this, &AResourceNode::HandleDeath);
	}

	// A node that replicated in already spent — a client joining next to a tree
	// mid-fall, or one that came relevant after it was felled — never sees the
	// OnRep, because the value was already set when it arrived.
	if (bDepleted)
	{
		ApplyDepletedState();
	}
}

void AResourceNode::SetFoliageOrigin(UInstancedStaticMeshComponent* _Component, int32 _InstanceIndex)
{
	if (!HasAuthority()) { return; }

	FoliageComponent = _Component;
	FoliageInstanceIndex = _InstanceIndex;
}

float AResourceNode::ProcessSweetSpot(APlayerCharacter* _Player, const FVector& _HitLoc)
{
	if (!HasAuthority() || bDepleted || !_Player) return 1.f;
	
	LastSweetSpotPlayer = _Player;
	LastSweetSpotHitLoc = _HitLoc;
	
	FVector NewLoc;
	FVector NewNorm;
	
	//First hit only generates the spot, no bonus
	if (!hasSweetSpot)
	{
		
		
		if (TryChooseSweetSpot(_Player, _HitLoc, NewLoc, NewNorm))
		{
			SweetSpotLoc = NewLoc;
			SweetSpotNorm = NewNorm;
			hasSweetSpot = true;
			
			OnRep_SweetSpotChanged();
		}
		
		return 1.f;
	}
	
	//Compare players hit to radius of sweetspot
	const float DistanceSquared = FVector::DistSquared(_HitLoc, FVector(SweetSpotLoc));
	
	//Missed, keep marker and streak the same
	if (DistanceSquared > FMath::Square(SweetSpotRadius)) return 1.f;
	
	//If they didn't miss, they hit (probably)
	const float Multi = StartingSweetSpotMultiplier + (SweetSpotStreak * SweetSpotIncrement);
	
	++SweetSpotStreak;
	
	//Move the marker
	if (TryChooseSweetSpot(_Player, _HitLoc, NewLoc, NewNorm))
	{
		SweetSpotLoc = NewLoc;
		SweetSpotNorm = NewNorm;
		
		OnRep_SweetSpotChanged();
	}
	
	if (MaxSweetSpotMulti > 0.f)
	{
		return FMath::Min(Multi, MaxSweetSpotMulti);
	}
	
	return Multi;
}

void AResourceNode::RefreshSweetSpotForLastHit()
{
	if (!HasAuthority()) { return; }
	
	APlayerCharacter* Player = LastSweetSpotPlayer.Get();
	FVector NewLoc;
	FVector NewNorm;
	
	if (Player && TryChooseSweetSpot(Player, LastSweetSpotHitLoc, NewLoc, NewNorm))
	{
		SweetSpotLoc = NewLoc;
		SweetSpotNorm = NewNorm;
		hasSweetSpot = true;
	}
	else
	{
		hasSweetSpot = false;
	}
	
	OnRep_SweetSpotChanged();
}

void AResourceNode::OnRep_SweetSpotChanged()
{
	if (!SweetSpotMarker) return;
	
	if (!hasSweetSpot || bDepleted)
	{
		SweetSpotMarker->SetVisibility(false);
		return;
	}
	
	const FVector Loc = FVector(SweetSpotLoc);
	const FVector Norm = FVector(SweetSpotNorm).GetSafeNormal();
	
	SweetSpotMarker->SetWorldLocation(Loc + Norm);
	
	//Align with surface normal
	const FRotator MarkerRot = FRotationMatrix::MakeFromZ(Norm).Rotator();
	SweetSpotMarker->SetWorldRotation(MarkerRot);
	SweetSpotMarker->SetVisibility(true);
}

bool AResourceNode::TryChooseSweetSpot(APlayerCharacter* _Player, const FVector& _InitHitLoc, FVector& _SweetSpotLoc,
                                       FVector& _SweetSpotNorm)
{
	if (!HasAuthority() || !_Player || !GetWorld()) return false;
	
	APlayerController* PC = Cast<APlayerController>(_Player->GetController());
	
	if (!PC) return false;
	
	FVector PCViewLoc;
	FRotator PCViewRot;
	
	PC->GetPlayerViewPoint(PCViewLoc, PCViewRot);
	
	//Aim direction of initial hit
	const FVector AimDirection = (_InitHitLoc - PCViewLoc).GetSafeNormal();
	
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(SweetSpotTrace), true);
	
	QueryParams.AddIgnoredActor(_Player);
	
	constexpr int32 MaxAttempts = 40;
	constexpr float SearchConeDeg = 18.f;
	constexpr float TraceDistance = 1000.f;
	
	//Generate random direction
	for (int32 Attempts = 0; Attempts < MaxAttempts; Attempts++)
	{
		const FVector RandDir = FMath::VRandCone(AimDirection, FMath::DegreesToRadians(SearchConeDeg));
		
		const FVector TraceEnd = PCViewLoc + RandDir * TraceDistance;
		
		FHitResult Hit;
		
		//Check if we hit something and store the result
		if (GetWorld()->LineTraceSingleByChannel(Hit, PCViewLoc, TraceEnd, ECC_Visibility, QueryParams))
		{
			//Check if the thing that was hit is the resource being mined
			if (Hit.GetActor() == this)
			{
				_SweetSpotLoc = Hit.ImpactPoint;
				_SweetSpotNorm = Hit.ImpactNormal;
				return true;
			}
		}
	}
	
	//Nothing suitable found
	return false;
}

void AResourceNode::HandleDeath(AActor* _Attacker)
{
	if (!HasAuthority() || bDepleted) { return; }

	bDepleted = true;

	// Nothing more comes out of it, and nothing more goes into it. Refused here
	// rather than left to the health pool's own zero check so that a felled
	// tree cannot be re-killed by a blow already in flight.
	if (IsValid(HealthComponent))
	{
		HealthComponent->SetDamageEnabled(false);
	}

	// The server gets no OnRep of its own, which is exactly what stopped the old
	// tree from ever falling for the host
	ApplyDepletedState();

	// Never destroyed from here, even with no delay to wait out. This is running
	// inside the health component's OnDeath broadcast, and the harvest payout is
	// another listener on the same delegate — tearing the actor down mid-broadcast
	// would make the last swing's wood depend on which handler was bound first.
	if (DespawnDelay > 0.0f)
	{
		GetWorldTimerManager().SetTimer(DespawnTimer, this, &AResourceNode::FinishDespawn,
			DespawnDelay, /*bLoop=*/ false);
	}
	else
	{
		GetWorldTimerManager().SetTimerForNextTick(this, &AResourceNode::FinishDespawn);
	}
}

void AResourceNode::OnRep_Depleted()
{
	// Only ever set, never cleared — a node that comes back is a new actor or a
	// restored instance, not this one turned back on
	if (bDepleted)
	{
		ApplyDepletedState();
	}
}

void AResourceNode::ApplyDepletedState()
{
	// The axe traces on the visibility channel, so a spent node left collidable
	// would go on swallowing swings meant for whatever is behind it for as long
	// as it stands there
	SetActorEnableCollision(false);

	BP_OnDepleted();
}

void AResourceNode::FinishDespawn()
{
	if (!HasAuthority()) { return; }

	if (UWorld* World = GetWorld())
	{
		if (UResourceRespawnSubsystem* Respawns = World->GetSubsystem<UResourceRespawnSubsystem>())
		{
			if (IsValid(FoliageComponent))
			{
				// Painted to begin with, so it goes back to being painted. The
				// instance never moved out of its slot, so putting it back is a
				// transform rather than a spawn.
				Respawns->ScheduleFoliageRestore(FoliageComponent, FoliageInstanceIndex, RespawnDelay);
			}
			else
			{
				Respawns->ScheduleActorRespawn(GetClass(), GetActorTransform(), RespawnDelay);
			}
		}
	}

	Destroy();
}
