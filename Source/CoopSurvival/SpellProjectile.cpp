// Fill out your copyright notice in the Description page of Project Settings.


#include "SpellProjectile.h"

#include "HealthComponent.h"
#include "PlayerCharacter.h"
#include "RuneItemData.h"
#include "ShieldBarrier.h"

#include "Components/AudioComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Net/UnrealNetwork.h"

ASpellProjectile::ASpellProjectile()
{
	// Ticks only on the machines that can hear it, and only once BeginPlay has
	// found a sound for it to pitch
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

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

	FlybyAudio = CreateDefaultSubobject<UAudioComponent>(TEXT("FlybyAudio"));
	FlybyAudio->SetupAttachment(CollisionSphere);

	// Started from the tick once the bolt is close enough to be worth a voice,
	// rather than on spawn wherever it was cast
	FlybyAudio->bAutoActivate = false;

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

	// A dedicated server has no audio device and no listener to pitch against,
	// so it never starts the tick and the whole flyby costs it nothing. A listen
	// server is somebody's machine and does all of it.
	const bool bHasEars = GetNetMode() != NM_DedicatedServer;

	if (bHasEars && IsValid(FlybySound) && IsValid(FlybyAudio))
	{
		FlybyAudio->SetSound(FlybySound);

		// The interval belongs to the field rather than to the tick settings on
		// the Blueprint, so there is one number to change and not two
		PrimaryActorTick.TickInterval = FlybyUpdateInterval;

		// Ticked from here rather than played from here: a bolt cast on the far
		// side of the island is out of earshot at spawn and comes into it later,
		// which is a question only the tick is in a position to answer.
		SetActorTickEnabled(true);
	}
}

void ASpellProjectile::Tick(float _DeltaTime)
{
	Super::Tick(_DeltaTime);

	UpdateFlybyAudio();
}

void ASpellProjectile::UpdateFlybyAudio()
{
	if (!IsValid(FlybyAudio)) { return; }

	FVector ListenerLocation = FVector::ZeroVector;
	FVector ListenerVelocity = FVector::ZeroVector;

	if (!GetLocalListener(ListenerLocation, ListenerVelocity)) { return; }

	const FVector ToListener = ListenerLocation - GetActorLocation();
	const bool bInEarshot = ToListener.SizeSquared() <= FMath::Square(MaxFlybyDistance);

	// The voice is taken and handed back as the bolt crosses the boundary, which
	// is what keeps a firefight across the island from costing a voice per bolt
	// fired in it. A MetaSound source runs its graph every audio block whether
	// or not anything is listening, so a voice nobody can hear is the one real
	// expense here — the arithmetic below is not.
	if (bInEarshot != FlybyAudio->IsPlaying())
	{
		if (bInEarshot) { FlybyAudio->Play(); }
		else            { FlybyAudio->Stop(); }
	}

	if (!bInEarshot) { return; }

	// Closure: how fast the gap between bolt and ears is shutting, taken from
	// the two velocities rather than from the change in distance since last
	// time. Clients simulate the flight between the server's position updates,
	// and a correction that shifts the bolt would come out of a difference as a
	// jump in pitch — the dot product takes the same correction smoothly.
	//
	// The listener's own velocity is in there because a player sprinting at an
	// incoming bolt is closing the gap just as surely as the bolt is.
	//
	// The bolt's velocity is read straight off the movement component, which is
	// right on every machine rather than only the server's: BeginPlay sets it
	// everywhere, and a spell flies straight at a constant speed, so the figure
	// a client set for itself at spawn is still the figure when it lands.
	const FVector BoltVelocity = IsValid(ProjectileMovement) ? ProjectileMovement->Velocity : GetVelocity();
	const float ApproachSpeed = (BoltVelocity - ListenerVelocity) | ToListener.GetSafeNormal();

	FlybyAudio->SetFloatParameter(ApproachSpeedParameterName, ApproachSpeed);
}

bool ASpellProjectile::GetLocalListener(FVector& _OutLocation, FVector& _OutVelocity) const
{
	const UWorld* World = GetWorld();
	if (!World) { return false; }

	// Index 0 is the local controller on a client and the listen server's own on
	// a host, which in both cases is the player whose ears these are
	const APlayerController* LocalController = World->GetFirstPlayerController();
	if (!IsValid(LocalController)) { return false; }

	FRotator ViewRotation = FRotator::ZeroRotator;
	LocalController->GetPlayerViewPoint(_OutLocation, ViewRotation);

	// The view point is a camera hanging off the pawn and has no velocity of its
	// own, so the movement comes off the pawn underneath it
	const APawn* LocalPawn = LocalController->GetPawn();
	_OutVelocity = IsValid(LocalPawn) ? LocalPawn->GetVelocity() : FVector::ZeroVector;

	return true;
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
