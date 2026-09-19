// Fill out your copyright notice in the Description page of Project Settings.


#include "SpellProjectile.h"

#include "HealthComponent.h"
#include "PlayerCharacter.h"
#include "RuneItemData.h"
#include "ShieldBarrier.h"

#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Net/UnrealNetwork.h"

ASpellProjectile::ASpellProjectile()
{
	PrimaryActorTick.bCanEverTick = false;

	bReplicates = true;
	SetReplicateMovement(true);

	CollisionSphere = CreateDefaultSubobject<USphereComponent>(TEXT("CollisionSphere"));
	CollisionSphere->InitSphereRadius(12.0f);

	// Blocks anything solid, including pawns, and lets the camera through so a
	// bolt passing the view does not shove it.
	CollisionSphere->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	CollisionSphere->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	CollisionSphere->SetNotifyRigidBodyCollision(true);

	// Shields are asked rather than run into, so the bolt has to be told about
	// what it passes through as well as what it stops against
	CollisionSphere->SetGenerateOverlapEvents(true);

	RootComponent = CollisionSphere;

	MeshComponent = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	MeshComponent->SetupAttachment(CollisionSphere);

	// The sphere does the colliding for both of them
	MeshComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	TrailEffect = CreateDefaultSubobject<UNiagaraComponent>(TEXT("Trail"));
	TrailEffect->SetupAttachment(CollisionSphere);

	ProjectileMovement = CreateDefaultSubobject<UProjectileMovementComponent>(TEXT("ProjectileMovement"));
	ProjectileMovement->bRotationFollowsVelocity = true;
	ProjectileMovement->bShouldBounce = false;

	// Spells fly straight. Gravity would make aiming a matter of learning a
	// drop per element, which is a rule the player has to be taught rather than
	// one they can see.
	ProjectileMovement->ProjectileGravityScale = 0.0f;
}

void ASpellProjectile::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(ASpellProjectile, ProjectileColour);
}

void ASpellProjectile::InitialiseFromCast(APlayerCharacter* _Caster, URuneItemData* _Rune, float _DamageMultiplier)
{
	Caster = _Caster;

	// Instigator is the copy that reaches the other machines. Setting it here
	// rather than in the spawn parameters keeps the whole of the cast's payload
	// in one place.
	SetInstigator(_Caster);
	SetOwner(_Caster);

	if (IsValid(_Rune))
	{
		Damage = _Rune->Damage * _DamageMultiplier;
		ProjectileColour = _Rune->ProjectileColour;
	}

	ApplyProjectileColour();
}

void ASpellProjectile::BeginPlay()
{
	Super::BeginPlay();

	ProjectileMovement->InitialSpeed = Speed;
	ProjectileMovement->MaxSpeed = Speed;
	ProjectileMovement->Velocity = GetActorForwardVector() * Speed;

	// Clients arrive here with Caster unset — the pointer is not replicated, so
	// it is read back out of the Instigator that is.
	if (!IsValid(Caster))
	{
		Caster = Cast<APlayerCharacter>(GetInstigator());
	}

	if (IsValid(Caster))
	{
		CollisionSphere->IgnoreActorWhenMoving(Caster, true);
	}

	CollisionSphere->OnComponentHit.AddDynamic(this, &ASpellProjectile::OnProjectileHit);
	CollisionSphere->OnComponentBeginOverlap.AddDynamic(this, &ASpellProjectile::OnProjectileOverlap);

	// The server owns the bolt's death, whether it lands or expires. A lifespan
	// run on clients as well would have each machine destroying its own copy on
	// its own clock.
	if (HasAuthority())
	{
		SetLifeSpan(LifeSeconds);
	}

	ApplyProjectileColour();
}

void ASpellProjectile::OnRep_ProjectileColour()
{
	ApplyProjectileColour();
}

void ASpellProjectile::ApplyProjectileColour()
{
	if (IsValid(MeshComponent) && MeshComponent->GetMaterial(0))
	{
		if (UMaterialInstanceDynamic* DynamicMaterial = MeshComponent->CreateDynamicMaterialInstance(0))
		{
			DynamicMaterial->SetVectorParameterValue(ColourParameterName, ProjectileColour);
		}
	}

	if (IsValid(TrailEffect))
	{
		TrailEffect->SetVariableLinearColor(ColourParameterName, ProjectileColour);
	}
}

void ASpellProjectile::OnProjectileHit(UPrimitiveComponent* _HitComponent, AActor* _OtherActor,
                                       UPrimitiveComponent* _OtherComponent, FVector _NormalImpulse,
                                       const FHitResult& _Hit)
{
	// A bolt that came back to whoever cast it isn't a hit
	if (_OtherActor == Caster) { return; }

	// Clients simulate the flight but decide nothing about it. Their copy of
	// the impact arrives through Multicast_PlayImpact, and their copy of the
	// bolt goes away when the server's does.
	if (!HasAuthority()) { return; }

	// Whatever carries health takes the damage, rather than one named class —
	// the same rule the axe and the rifle already follow, so players, animals
	// and trees are all targets with nothing added here.
	if (IsValid(_OtherActor))
	{
		if (UHealthComponent* TargetHealth = _OtherActor->FindComponentByClass<UHealthComponent>())
		{
			TargetHealth->DamageActor(Damage, Caster);
		}
	}

	Multicast_PlayImpact(_Hit.ImpactPoint, _Hit.ImpactNormal);

	Destroy();
}

void ASpellProjectile::OnProjectileOverlap(UPrimitiveComponent* _OverlappedComponent, AActor* _OtherActor,
                                           UPrimitiveComponent* _OtherComponent, int32 _OtherBodyIndex,
                                           bool _FromSweep, const FHitResult& _Sweep)
{
	// Clients simulate the flight but decide nothing about it
	if (!HasAuthority()) { return; }

	const AShieldBarrier* Barrier = Cast<AShieldBarrier>(_OtherActor);
	if (!IsValid(Barrier)) { return; }

	// Arriving outside the arc is arriving where the shield is not. The bolt
	// keeps going, and whatever is behind the barrier is still a target.
	if (!Barrier->CoversLocation(GetActorLocation())) { return; }

	// Stopped rather than absorbed. Nothing takes damage, because a barrier
	// carries no health — this is the same ending the bolt gets from a wall.
	const FVector ImpactNormal = -GetActorForwardVector();

	Multicast_PlayImpact(GetActorLocation(), ImpactNormal);

	Destroy();
}

void ASpellProjectile::Multicast_PlayImpact_Implementation(FVector _Location, FVector _Normal)
{
	if (IsValid(ImpactEffect))
	{
		UNiagaraComponent* Burst = UNiagaraFunctionLibrary::SpawnSystemAtLocation(
			GetWorld(),
			ImpactEffect,
			_Location,
			_Normal.Rotation(),
			FVector(1.0f),
			true,
			true,
			ENCPoolMethod::AutoRelease,
			true
		);

		// Tinted to match the bolt, so the burst names the element that made it
		if (IsValid(Burst))
		{
			Burst->SetVariableLinearColor(ColourParameterName, ProjectileColour);
		}
	}

	if (IsValid(ImpactSound))
	{
		UGameplayStatics::PlaySoundAtLocation(GetWorld(), ImpactSound, _Location);
	}
}
