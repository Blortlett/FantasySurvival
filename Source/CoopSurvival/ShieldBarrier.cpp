// Fill out your copyright notice in the Description page of Project Settings.


#include "ShieldBarrier.h"

#include "AttackTypeData.h"
#include "MagicTypes.h"
#include "PlayerCharacter.h"
#include "RuneItemData.h"
#include "WandItemData.h"

#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NiagaraComponent.h"
#include "Net/UnrealNetwork.h"

AShieldBarrier::AShieldBarrier()
{
	// Ticks for the two things that take it down without anyone asking: the
	// duration running out, and the caster putting the weapon away.
	PrimaryActorTick.bCanEverTick = true;

	bReplicates = true;

	CollisionSphere = CreateDefaultSubobject<USphereComponent>(TEXT("CollisionSphere"));
	CollisionSphere->InitSphereRadius(180.0f);

	// Overlaps everything and blocks nothing. The barrier is a question a bolt
	// asks on its way through, not a wall — see CoversLocation.
	CollisionSphere->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	CollisionSphere->SetCollisionProfileName(TEXT("OverlapAllDynamic"));
	CollisionSphere->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);

	RootComponent = CollisionSphere;

	MeshComponent = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	MeshComponent->SetupAttachment(CollisionSphere);
	MeshComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	BarrierEffect = CreateDefaultSubobject<UNiagaraComponent>(TEXT("BarrierEffect"));
	BarrierEffect->SetupAttachment(CollisionSphere);
}

void AShieldBarrier::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AShieldBarrier, BarrierColour);
	DOREPLIFETIME(AShieldBarrier, ArcDegrees);
}

void AShieldBarrier::BeginPlay()
{
	Super::BeginPlay();

	// Clients are handed the barrier already attached and already coloured;
	// only the server has anything to decide about it.
	SetActorTickEnabled(HasAuthority());

	ApplyBarrierColour();
}

void AShieldBarrier::InitialiseFromCast(APlayerCharacter* _Caster, URuneItemData* _Rune,
                                        UAttackTypeData* _Source, float _ArcDegrees, float _DurationSeconds)
{
	Caster = _Caster;
	SourceAttackType = _Source;

	SetInstigator(_Caster);
	SetOwner(_Caster);

	ArcDegrees = FMath::Clamp(_ArcDegrees, 0.0f, 360.0f);

	if (IsValid(_Rune))
	{
		BarrierColour = _Rune->ProjectileColour;
	}

	const UWorld* World = GetWorld();
	ExpiryTime = World ? World->GetTimeSeconds() + _DurationSeconds : 0.0f;

	ApplyBarrierColour();
}

void AShieldBarrier::Tick(float _DeltaSeconds)
{
	Super::Tick(_DeltaSeconds);

	if (!HasAuthority()) { return; }

	const UWorld* World = GetWorld();
	if (!World) { return; }

	if (World->GetTimeSeconds() >= ExpiryTime)
	{
		Lower();
		return;
	}

	if (!IsStillGranted())
	{
		Lower();
	}
}

bool AShieldBarrier::IsStillGranted() const
{
	if (!IsValid(Caster) || Caster->IsDead()) { return false; }

	const UWandItemData* Wand = Caster->GetEquippedWand();
	if (!Wand) { return false; }

	// The same ability on the same button. A wand swapped for a staff mid
	// shield is a different ability, so the old one comes down.
	return Wand->GetAttackType(ECastSlot::Secondary) == SourceAttackType;
}

bool AShieldBarrier::CoversLocation(const FVector& _WorldLocation) const
{
	if (ArcDegrees >= 360.0f) { return true; }

	FVector ToTarget = _WorldLocation - GetActorLocation();

	// Flattened, so a bolt arriving from above or below is judged by the
	// direction it came from rather than by how steep it was
	ToTarget.Z = 0.0f;

	if (!ToTarget.Normalize()) { return true; }

	FVector Facing = GetActorForwardVector();
	Facing.Z = 0.0f;

	if (!Facing.Normalize()) { return true; }

	const float AngleDegrees = FMath::RadiansToDegrees(FMath::Acos(FVector::DotProduct(Facing, ToTarget)));

	// Half the arc either side of straight ahead
	return AngleDegrees <= (ArcDegrees * 0.5f);
}

void AShieldBarrier::Lower(bool _bNotifyCaster)
{
	if (!HasAuthority()) { return; }

	if (IsActorBeingDestroyed()) { return; }

	// The caster is still holding the button down when this is the duration cap
	// or a weapon swap rather than a release. Telling them here is what ends the
	// animation for a shield that is no longer there, and is why the duration
	// lives on this ability alone instead of being copied beside the montages.
	if (_bNotifyCaster && IsValid(Caster))
	{
		Caster->NotifyDeliveryFinished(SourceAttackType);
	}

	Destroy();
}

void AShieldBarrier::OnRep_BarrierColour()
{
	ApplyBarrierColour();
}

void AShieldBarrier::OnRep_ArcDegrees()
{
	ApplyBarrierColour();
}

void AShieldBarrier::ApplyBarrierColour()
{
	// The arc rides along with the colour rather than in a pass of its own:
	// both are written the moment either arrives, and both are what the barrier
	// looks like.
	if (IsValid(MeshComponent))
	{
		if (UMaterialInstanceDynamic* Material = MeshComponent->CreateAndSetMaterialInstanceDynamic(0))
		{
			Material->SetVectorParameterValue(ColourParameterName, BarrierColour);
			Material->SetScalarParameterValue(ArcParameterName, ArcDegrees);
		}
	}

	if (IsValid(BarrierEffect))
	{
		BarrierEffect->SetVariableLinearColor(ColourParameterName, BarrierColour);
		BarrierEffect->SetVariableFloat(ArcParameterName, ArcDegrees);
	}
}
