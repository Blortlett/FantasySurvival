// Fill out your copyright notice in the Description page of Project Settings.
#include "AnimalCharacter.h"
#include "AnimalAIController.h"
#include "Corpse.h"
#include "Net/UnrealNetwork.h"
#include "HealthComponent.h"
#include "QuestComponent.h"

#include "GameFramework/CharacterMovementComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"

// Sets default values
AAnimalCharacter::AAnimalCharacter()
{
	// Nothing here runs per frame. The controller drives the animal on a timer
	// and ticks only while it needs to turn.
	PrimaryActorTick.bCanEverTick = false;

	bReplicates = true;

	// Use the animal AI controller
	AIControllerClass = AAnimalAIController::StaticClass();

	// Auto-possess so the animal moves as soon as it is placed or spawned in the level
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;

	// Create health component on the animal character
	HealthComponent = CreateDefaultSubobject<UHealthComponent>(TEXT("HealthComponent"));

	// Every weapon and interaction trace in this project runs on ECC_Visibility,
	// and the capsule's default Pawn profile ignores that channel — a shot at an
	// animal left on the defaults passes straight through it. The skeletal mesh
	// is no help either: CharacterMesh ignores Visibility too, and without a
	// physics asset it has no collision bodies to be hit on.
	if (UCapsuleComponent* Capsule = GetCapsuleComponent())
	{
		Capsule->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	}

	// Smooth the animals rotation to face the direction they are moving, rather than snapping to the movement direction
	bUseControllerRotationYaw = false;

	GetCharacterMovement()->bOrientRotationToMovement = true;
	GetCharacterMovement()->RotationRate = FRotator(0.0f, 180.0f, 0.0f);

	// One melee attack with the struct's defaults, which are the defaults the
	// old single-attack fields had. PostLoad overwrites it with whatever an
	// older asset had set there.
	Attacks.AddDefaulted();
}

void AAnimalCharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	// Replicate the current state so all clients see the same animal behaviour
	DOREPLIFETIME(AAnimalCharacter, CurrentState);

	DOREPLIFETIME(AAnimalCharacter, AttackCounter);
	DOREPLIFETIME(AAnimalCharacter, AttackIndex);
}

void AAnimalCharacter::PostInitializeComponents()
{
	// Set directly on every machine rather than through SetState: nothing has
	// replicated yet, and a client that waited for it would draw the default
	// pose first. A late joiner whose copy is already awake gets the real state
	// through OnRep straight after. Before Super, because that is where the
	// pawn spawns its controller, which reads the state on possession.
	if (bStartsDormant)
	{
		CurrentState = EAnimalState::DORMANT;
	}

	Super::PostInitializeComponents();
}

// Called when the game starts or when spawned
void AAnimalCharacter::BeginPlay()
{
	Super::BeginPlay();

	UpdateMovementForState();

	// Nothing about a dormant animal changes until it is hit, so it has nothing
	// to send. A connection that becomes relevant still gets one initial update.
	if (HasAuthority() && CurrentState == EAnimalState::DORMANT)
	{
		SetNetDormancy(DORM_DormantAll);
	}

	// Bind AnimalDeath() function to the HealthComponent's OnDeath event
	if (HealthComponent)
	{
		HealthComponent->OnDeath.AddDynamic(this, &AAnimalCharacter::AnimalDeath);
		HealthComponent->OnHit.AddDynamic(this, &AAnimalCharacter::AnimalHit);
	}

	// The controller raises this to RunSpeed when it starts chasing or fleeing
	if (UCharacterMovementComponent* Movement = GetCharacterMovement())
	{
		Movement->MaxWalkSpeed = WalkSpeed;
	}
}

void AAnimalCharacter::PostLoad()
{
	Super::PostLoad();

	if (bLegacyAttackMigrated) { return; }

	bLegacyAttackMigrated = true;

	// An asset whose author has already emptied the list or put something
	// other than a melee attack first was made after the list existed, and
	// has nothing to bring across
	if (Attacks.IsEmpty() || Attacks[0].Kind != EAnimalAttackKind::MELEE) { return; }

	FAnimalAttack& Melee = Attacks[0];

	Melee.MinRange = 0.0f;
	Melee.MaxRange = AttackRange;
	Melee.Reach = AttackReach;
	Melee.LungeSpeed = AttackLungeSpeed;
	Melee.AngleTolerance = AttackAngleTolerance;
	Melee.Windup = AttackWindup;
	Melee.Damage = AttackDamage;
	Melee.Recovery = AttackCooldown;
	Melee.Cooldown = AttackCooldown;
}

float AAnimalCharacter::GetLongestAttackRange() const
{
	float Longest = 0.0f;

	for (const FAnimalAttack& Attack : Attacks)
	{
		Longest = FMath::Max(Longest, Attack.MaxRange);
	}

	return Longest;
}

float AAnimalCharacter::GetLongestMeleeRange() const
{
	float Longest = 0.0f;

	for (const FAnimalAttack& Attack : Attacks)
	{
		if (Attack.Kind == EAnimalAttackKind::MELEE)
		{
			Longest = FMath::Max(Longest, Attack.GetStrikeReach());
		}
	}

	return Longest;
}

void AAnimalCharacter::SetState(EAnimalState _NewState)
{
	// The server owns the state machine outright. A client reaching this has
	// nothing to say that would survive the next replication anyway.
	if (!HasAuthority()) { return; }

	if (CurrentState == _NewState) { return; }

	// Only a dormant animal is net dormant, and any change ends that: woken
	// before the write, so the new state is sent rather than held back
	if (NetDormancy != DORM_Awake)
	{
		SetNetDormancy(DORM_Awake);
	}

	const EAnimalState PreviousState = CurrentState;
	CurrentState = _NewState;

	// OnRep_CurrentState does not run on the machine that made the change, so
	// the server — including a listen-server host, which has a screen — goes
	// through the same handler here instead.
	ApplyStateChange(PreviousState);

	if (CurrentState == EAnimalState::DEAD)
	{
		HandleServerDeath();
	}
}

void AAnimalCharacter::OnRep_CurrentState(EAnimalState _PreviousState)
{
	ApplyStateChange(_PreviousState);
}

void AAnimalCharacter::ApplyStateChange(EAnimalState _PreviousState)
{
	OnAnimalStateChanged.Broadcast(_PreviousState, CurrentState);

	UpdateMovementForState();

	PlayStateSounds(_PreviousState);

	if (CurrentState == EAnimalState::DEAD)
	{
		StartDeathPresentation();
	}
}

namespace
{
	bool IsHostileState(EAnimalState _State)
	{
		return _State == EAnimalState::CHASING
			|| _State == EAnimalState::ATTACK
			|| _State == EAnimalState::ROAR;
	}
}

void AAnimalCharacter::PlayStateSounds(EAnimalState _PreviousState)
{
	if (GetNetMode() == NM_DedicatedServer) { return; }

	// A client's first OnRep arrives before BeginPlay, carrying whatever state
	// the animal was already in
	if (!HasActorBegunPlay()) { return; }

	if (!IsValid(AggroSound)) { return; }

	if (!IsHostileState(CurrentState) || IsHostileState(_PreviousState)) { return; }

	const float Now = GetWorld()->GetTimeSeconds();
	if (LastAggroSoundTime >= 0.0f && Now - LastAggroSoundTime < AggroSoundCooldown) { return; }
	LastAggroSoundTime = Now;

	// Attached so the growl moves with an animal that is already charging
	UGameplayStatics::SpawnSoundAttached(AggroSound, GetRootComponent());
}

void AAnimalCharacter::UpdateMovementForState()
{
	UCharacterMovementComponent* Movement = GetCharacterMovement();
	if (!IsValid(Movement)) { return; }

	// A dormant animal stands where it was placed, so its movement has nothing
	// to simulate
	Movement->SetComponentTickEnabled(CurrentState != EAnimalState::DORMANT);
}

void AAnimalCharacter::TriggerAttack(int32 _AttackIndex)
{
	if (!HasAuthority() || !Attacks.IsValidIndex(_AttackIndex)) { return; }

	AttackIndex = static_cast<uint8>(_AttackIndex);

	// Wraps at 255 and carries on. A wrapped value still differs from the last
	// one replicated, which is all the clients are reading it for.
	++AttackCounter;

	// OnRep_AttackCounter does not run on the machine that made the change
	OnAnimalAttack.Broadcast(AttackIndex);
}

void AAnimalCharacter::OnRep_AttackCounter()
{
	OnAnimalAttack.Broadcast(AttackIndex);
}

void AAnimalCharacter::AnimalHit(AActor* _Attacker)
{
	if (!HasAuthority()) { return; }

	// Remembered whatever the disposition is: a fleeing deer runs from the
	// thing that shot it, not from whoever happens to be nearest.
	LastAttacker = _Attacker;

	// The first hit wakes a dormant animal. The controller sees WAKING go past
	// and takes it from there.
	if (CurrentState == EAnimalState::DORMANT)
	{
		SetState(EAnimalState::WAKING);
	}

	if (BehaviourType == EAnimalBehaviourType::PROVOCABLE)
	{
		// BehaviourType itself is left alone, so the animal returns to how it
		// was authored once the anger wears off.
		bProvoked = true;

		if (const UWorld* World = GetWorld())
		{
			ProvokedUntilSeconds = World->GetTimeSeconds() + ProvocationMemoryTime;
		}
	}

	if (AAnimalAIController* AnimalController = Cast<AAnimalAIController>(GetController()))
	{
		AnimalController->HandleHit(_Attacker);
	}
}

// Called when health reaches zero
void AAnimalCharacter::AnimalDeath(AActor* _Attacker)
{
	LastAttacker = _Attacker;

	// Read before the death presentation stops the movement
	DeathVelocity = GetVelocity();

	SetState(EAnimalState::DEAD);
}

void AAnimalCharacter::StartDeathPresentation()
{
	// A late-joining client receives DEAD through initial replication, which
	// runs OnRep on top of whatever else has already happened here
	if (bDeathPresentationStarted) { return; }

	bDeathPresentationStarted = true;

	// The capsule stops blocking, so the body neither hovers on it nor shoves
	// players around
	if (UCapsuleComponent* Capsule = GetCapsuleComponent())
	{
		Capsule->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}

	if (UCharacterMovementComponent* Movement = GetCharacterMovement())
	{
		Movement->StopMovementImmediately();
		Movement->DisableMovement();
	}

	USkeletalMeshComponent* SkeletalMesh = GetMesh();
	if (!IsValid(SkeletalMesh)) { return; }

	// The corpse takes over from here and hides this pawn when it arrives. Until
	// then the body holds the pose it died in.
	if (CorpseClass)
	{
		SkeletalMesh->bPauseAnims = true;
		return;
	}

	// Without a physics asset on the skeletal mesh this does nothing and warns,
	// which is a content problem rather than something to guard against here
	SkeletalMesh->SetCollisionProfileName(TEXT("Ragdoll"));
	SkeletalMesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	SkeletalMesh->SetSimulatePhysics(true);
}

void AAnimalCharacter::HandleServerDeath()
{
	// Announced while the body is still where it fell, so a listener can read
	// its transform before anything moves
	OnAnimalDied.Broadcast(this);

	if (DeathEventTag.IsValid())
	{
		UQuestComponent::ReportQuestEvent(this, DeathEventTag);
	}

	// The controller has already stopped deciding by this point — it saw the
	// state change go past. This lets go of the pawn for good.
	DetachFromControllerPendingDestroy();

	SpawnCorpse();

	GetWorldTimerManager().SetTimer(DeathTimerHandle, this, &AAnimalCharacter::FinishDeath, RagdollTime, false);
}

void AAnimalCharacter::FinishDeath()
{
	Destroy();
}

void AAnimalCharacter::SpawnCorpse()
{
	if (!HasAuthority() || !CorpseClass) { return; }

	UWorld* World = GetWorld();
	if (!IsValid(World)) { return; }

	USkeletalMeshComponent* SkeletalMesh = GetMesh();
	if (!IsValid(SkeletalMesh)) { return; }

	// The mesh's transform rather than the actor's, so the corpse mesh lines up
	// with the animal's mesh exactly, offset and facing included
	const FTransform SpawnTransform = SkeletalMesh->GetComponentTransform();

	// The body goes where the body fell. Nudging it clear of whatever it is lying
	// against would be worse than letting physics push it out.
	ACorpse* Corpse = World->SpawnActorDeferred<ACorpse>(CorpseClass, SpawnTransform, nullptr, nullptr,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn);

	if (!IsValid(Corpse)) { return; }

	Corpse->InitialiseFromBody(this, SkeletalMesh, DeathVelocity);
	Corpse->FinishSpawning(SpawnTransform);
}

bool AAnimalCharacter::IsProvoked() const
{
	if (!bProvoked) { return false; }

	const UWorld* World = GetWorld();

	return IsValid(World) && World->GetTimeSeconds() < ProvokedUntilSeconds;
}

UHealthComponent* AAnimalCharacter::GetHealthComponent()
{
	return HealthComponent;
}
