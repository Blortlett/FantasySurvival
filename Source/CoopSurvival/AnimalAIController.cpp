// Fill out your copyright notice in the Description page of Project Settings.


#include "AnimalAIController.h"
#include "AnimalCharacter.h"
#include "HealthComponent.h"

#include "Perception/AIPerceptionComponent.h"
#include "Perception/AISenseConfig_Sight.h"
#include "Perception/AISense_Sight.h"

#include "NavigationSystem.h"
#include "NavigationData.h"
#include "Navigation/PathFollowingComponent.h"

#include "GameFramework/CharacterMovementComponent.h"
#include "Engine/World.h"
#include "TimerManager.h"

AAnimalAIController::AAnimalAIController()
{
	// Only the facing behaviour needs per-frame work. Everything else runs off
	// the decision timer.
	PrimaryActorTick.bCanEverTick = true;

	AnimalPerception = CreateDefaultSubobject<UAIPerceptionComponent>(TEXT("AnimalPerception"));

	// Created here but left unconfigured — the numbers belong to the pawn and
	// are not known until something is possessed.
	SightConfig = CreateDefaultSubobject<UAISenseConfig_Sight>(TEXT("SightConfig"));

	SetPerceptionComponent(*AnimalPerception);
}

void AAnimalAIController::OnPossess(APawn* _Pawn)
{
	Super::OnPossess(_Pawn);

	ThisAnimal = Cast<AAnimalCharacter>(_Pawn);

	if (!IsValid(ThisAnimal)) { return; }

	HomeLocation = ThisAnimal->GetActorLocation();

	// Health lives on the pawn, so death is announced rather than decided here
	ThisAnimal->OnAnimalStateChanged.AddDynamic(this, &AAnimalAIController::HandleAnimalStateChanged);

	if (IsValid(AnimalPerception))
	{
		AnimalPerception->OnTargetPerceptionUpdated.AddDynamic(this, &AAnimalAIController::OnPerceptionUpdated);
	}

	ConfigureSenses();

	if (const UWorld* World = GetWorld())
	{
		StateEnteredSeconds = World->GetTimeSeconds();
	}

	// A dormant animal costs nothing until it is hit. The pawn announces WAKING,
	// which starts everything below.
	if (ThisAnimal->GetCurrentState() == EAnimalState::DORMANT)
	{
		SetSightEnabled(false);
		SetActorTickEnabled(false);
		return;
	}

	StartThinking();

	// The pawn already reads IDLE, and EnterState ignores a transition into the
	// state it is already in, so the enter handler is run directly
	EnterIdle();
}

void AAnimalAIController::StartThinking()
{
	SetSightEnabled(true);
	SetActorTickEnabled(true);

	GetWorldTimerManager().SetTimer(DecisionTimerHandle, this, &AAnimalAIController::RunDecision, DecisionInterval, true);
}

void AAnimalAIController::SetSightEnabled(bool _bEnabled)
{
	if (!IsValid(AnimalPerception)) { return; }

	AnimalPerception->SetSenseEnabled(UAISense_Sight::StaticClass(), _bEnabled);
}

void AAnimalAIController::OnUnPossess()
{
	GetWorldTimerManager().ClearTimer(DecisionTimerHandle);
	GetWorldTimerManager().ClearTimer(WakeTimerHandle);

	if (IsValid(ThisAnimal))
	{
		ThisAnimal->OnAnimalStateChanged.RemoveDynamic(this, &AAnimalAIController::HandleAnimalStateChanged);
	}

	if (IsValid(AnimalPerception))
	{
		AnimalPerception->OnTargetPerceptionUpdated.RemoveDynamic(this, &AAnimalAIController::OnPerceptionUpdated);
	}

	SensedPlayers.Reset();
	CurrentTarget = nullptr;
	ThisAnimal = nullptr;

	Super::OnUnPossess();
}

void AAnimalAIController::ConfigureSenses()
{
	if (!IsValid(SightConfig) || !IsValid(AnimalPerception) || !IsValid(ThisAnimal)) { return; }

	SightConfig->SightRadius = ThisAnimal->SightRadius;
	SightConfig->LoseSightRadius = ThisAnimal->LoseSightRadius;

	// The pawn states the full width of the cone; the sense wants the angle
	// either side of forward
	SightConfig->PeripheralVisionAngleDegrees = ThisAnimal->PeripheralVisionAngle * 0.5f;

	// Nothing sets up teams, so every pawn reads as neutral. Without this the
	// animal senses nothing at all.
	SightConfig->DetectionByAffiliation.bDetectNeutrals = true;
	SightConfig->DetectionByAffiliation.bDetectEnemies = true;
	SightConfig->DetectionByAffiliation.bDetectFriendlies = true;

	AnimalPerception->ConfigureSense(*SightConfig);

	// Re-registers the listener against the values just written. Without this
	// the sense keeps whatever it was first registered with, and every animal
	// in the world ends up sharing one set of senses.
	AnimalPerception->RequestStimuliListenerUpdate();
}

void AAnimalAIController::OnPerceptionUpdated(AActor* _SensedActor, FAIStimulus _Stimulus)
{
	APawn* SensedPawn = Cast<APawn>(_SensedActor);

	if (!IsValid(SensedPawn) || !SensedPawn->IsPlayerControlled()) { return; }

	if (_Stimulus.WasSuccessfullySensed())
	{
		SensedPlayers.AddUnique(SensedPawn);
	}
	else
	{
		SensedPlayers.Remove(SensedPawn);
	}
}

void AAnimalAIController::Tick(float _DeltaSeconds)
{
	Super::Tick(_DeltaSeconds);

	if (!IsValid(ThisAnimal)) 
	{ 
		return;
	}

	const EAnimalState State = ThisAnimal->GetCurrentState();

	// Only the states that stand still need help turning. While the animal is
    // moving, the movement component already faces it along its path.
	if (State == EAnimalState::ALERT || State == EAnimalState::CHASING || State == EAnimalState::ATTACK || State == EAnimalState::ROAR)
	{
		const APawn* Target = CurrentTarget.Get();

		FaceLocation(IsValid(Target) ? Target->GetActorLocation() : LastKnownTargetLocation, _DeltaSeconds);
	}
}

//
// Decision loop
//

void AAnimalAIController::RunDecision()
{
	if (!HasAuthority() || !IsValid(ThisAnimal)) { return; }

	if (ThisAnimal->GetCurrentState() == EAnimalState::DEAD) { return; }

	ScanPlayers();

	if (ShouldSkipDistantDecision()) { return; }

	UpdateTarget();

	ConsiderThreat();

	TickState();
}

bool AAnimalAIController::ShouldSkipDistantDecision()
{
	++DecisionCounter;

	const bool bIsSlowFrame = (DecisionCounter % DistantDecisionDivisor) != 0;

	if (NearestPlayerDistanceSquared <= FMath::Square(DecisionFalloffDistance)) { return false; }

	return bIsSlowFrame;
}

//
// Awareness
//

void AAnimalAIController::ScanPlayers()
{
	AwarePlayers.Reset();
	NearestPlayerDistanceSquared = TNumericLimits<float>::Max();

	const UWorld* World = GetWorld();

	if (!World || !IsValid(ThisAnimal)) { return; }

	const FVector AnimalLocation = ThisAnimal->GetActorLocation();

	for (FConstPlayerControllerIterator Iterator = World->GetPlayerControllerIterator(); Iterator; ++Iterator)
	{
		const APlayerController* PlayerController = Iterator->Get();

		if (!IsValid(PlayerController)) { continue; }

		APawn* PlayerPawn = PlayerController->GetPawn();

		if (!IsValid(PlayerPawn)) { continue; }

		const float DistanceSquared = FVector::DistSquared(AnimalLocation, PlayerPawn->GetActorLocation());

		NearestPlayerDistanceSquared = FMath::Min(NearestPlayerDistanceSquared, DistanceSquared);

		// bIsCrouched is authoritative here, since the server runs the player's movement
		const ACharacter* PlayerCharacter = Cast<ACharacter>(PlayerPawn);
		const bool bCrouched = IsValid(PlayerCharacter) && PlayerCharacter->bIsCrouched;

		const float Radius = bCrouched ? ThisAnimal->CrouchedAwarenessRadius : ThisAnimal->AwarenessRadius;

		if (DistanceSquared > FMath::Square(Radius)) { continue; }

		if (!HasLineOfSightTo(PlayerPawn)) { continue; }

		AwarePlayers.Add(PlayerPawn);
	}
}

bool AAnimalAIController::HasLineOfSightTo(const APawn* _Player) const
{
	const UWorld* World = GetWorld();

	if (!World || !IsValid(ThisAnimal) || !IsValid(_Player)) { return false; }

	FCollisionQueryParams Params(SCENE_QUERY_STAT(AnimalAwareness), false, ThisAnimal);

	FHitResult Hit;

	// Player capsules block ECC_Visibility, so a clear line ends on the player
	// and anything solid in front of them ends the trace early
	if (!World->LineTraceSingleByChannel(Hit, ThisAnimal->GetPawnViewLocation(), _Player->GetActorLocation(), ECC_Visibility, Params))
	{
		return true;
	}

	return Hit.GetActor() == _Player;
}

bool AAnimalAIController::IsPerceived(const APawn* _Player) const
{
	if (!IsValid(_Player)) { return false; }

	return SensedPlayers.Contains(_Player) || AwarePlayers.Contains(_Player);
}

//
// Targeting
//

bool AAnimalAIController::IsChasing() const
{
	if (!IsValid(ThisAnimal)) { return false; }

	const EAnimalState State = ThisAnimal->GetCurrentState();

	return State == EAnimalState::CHASING || State == EAnimalState::ATTACK;
}

bool AAnimalAIController::IsIgnored(const APawn* _Player) const
{
	const UWorld* World = GetWorld();

	if (!World || !IsValid(_Player)) { return false; }

	return IgnoredPlayer.Get() == _Player && World->GetTimeSeconds() < IgnoreUntilSeconds;
}

void AAnimalAIController::UpdateTarget()
{
	// Anything that disconnected or was destroyed while sensed
	SensedPlayers.RemoveAll([](const TWeakObjectPtr<APawn>& _Entry) { return !_Entry.IsValid(); });

	bHasPerceivedTarget = false;

	// A chasing animal stays on its target and always knows where it is
	if (IsChasing())
	{
		if (APawn* Target = CurrentTarget.Get())
		{
			LastKnownTargetLocation = Target->GetActorLocation();
			bHasPerceivedTarget = IsPerceived(Target);
		}

		return;
	}

	const FVector AnimalLocation = ThisAnimal->GetActorLocation();

	APawn* Best = nullptr;
	float BestDistanceSquared = TNumericLimits<float>::Max();

	auto Consider = [&](const TWeakObjectPtr<APawn>& _Entry)
	{
		APawn* Candidate = _Entry.Get();

		if (!IsValid(Candidate) || IsIgnored(Candidate)) { return; }

		const float DistanceSquared = FVector::DistSquared(AnimalLocation, Candidate->GetActorLocation());

		if (DistanceSquared < BestDistanceSquared)
		{
			BestDistanceSquared = DistanceSquared;
			Best = Candidate;
		}
	};

	for (const TWeakObjectPtr<APawn>& Entry : SensedPlayers) { Consider(Entry); }
	for (const TWeakObjectPtr<APawn>& Entry : AwarePlayers) { Consider(Entry); }

	// Whoever hit this animal matters more than whoever happens to be nearest,
	// but only while they are perceived
	if (ThisAnimal->IsProvoked())
	{
		if (APawn* AttackerPawn = Cast<APawn>(ThisAnimal->GetLastAttacker()))
		{
			if (IsPerceived(AttackerPawn) && !IsIgnored(AttackerPawn))
			{
				Best = AttackerPawn;
			}
		}
	}

	if (!IsValid(Best)) { return; }

	bHasPerceivedTarget = true;

	CurrentTarget = Best;
	LastKnownTargetLocation = Best->GetActorLocation();
}

bool AAnimalAIController::ShouldReactToThreat() const
{
	switch (ThisAnimal->BehaviourType)
	{
		case EAnimalBehaviourType::HOSTILE:
		case EAnimalBehaviourType::PASSIVE:
			return true;

		// Ignores players until something hits it, and settles again afterwards
		case EAnimalBehaviourType::PROVOCABLE:
			return ThisAnimal->IsProvoked();

		case EAnimalBehaviourType::CHILL:
		default:
			return false;
	}
}

bool AAnimalAIController::IsTargetWithin(float _Range) const
{
	const APawn* Target = CurrentTarget.Get();

	if (!IsValid(Target) || !IsValid(ThisAnimal)) { return false; }

	const float DistanceSquared = FVector::DistSquared(ThisAnimal->GetActorLocation(), Target->GetActorLocation());

	return DistanceSquared <= FMath::Square(_Range);
}

bool AAnimalAIController::IsTargetInAttackAngle() const
{
	const APawn* Target = CurrentTarget.Get();

	if (!IsValid(Target) || !IsValid(ThisAnimal)) { return false; }

	const FVector ToTarget = (Target->GetActorLocation() - ThisAnimal->GetActorLocation()).GetSafeNormal2D();
	const FVector Forward = ThisAnimal->GetActorForwardVector().GetSafeNormal2D();

	if (ToTarget.IsNearlyZero() || Forward.IsNearlyZero()) { return false; }

	// Tolerance is stated either side of forward, so it compares directly
	// against the angle between the two vectors
	const float ToleranceCosine = FMath::Cos(FMath::DegreesToRadians(ThisAnimal->AttackAngleTolerance));

	return FVector::DotProduct(Forward, ToTarget) >= ToleranceCosine;
}

bool AAnimalAIController::IsTargetAlive() const
{
	const APawn* Target = CurrentTarget.Get();

	if (!IsValid(Target)) { return false; }

	UHealthComponent* TargetHealth = Target->FindComponentByClass<UHealthComponent>();

	if (!IsValid(TargetHealth)) { return true; }

	return TargetHealth->GetHealth() > 0.0f;
}

void AAnimalAIController::ConsiderThreat()
{
	const EAnimalState State = ThisAnimal->GetCurrentState();

	// Only interrupts an animal that is wandering. Once it is reacting, the
	// state it is in decides what happens next.
	if (State != EAnimalState::IDLE && State != EAnimalState::PATROL) { return; }

	if (!bHasPerceivedTarget) { return; }

	if (!ShouldReactToThreat()) { return; }

	EnterState(EAnimalState::ALERT);
}

//
// State machine
//

void AAnimalAIController::EnterState(EAnimalState _NewState)
{
	if (!IsValid(ThisAnimal)) { return; }

	if (ThisAnimal->GetCurrentState() == _NewState) { return; }

	ThisAnimal->SetState(_NewState);

	if (const UWorld* World = GetWorld())
	{
		StateEnteredSeconds = World->GetTimeSeconds();
	}

	switch (_NewState)
	{
		case EAnimalState::IDLE:     EnterIdle();    break;
		case EAnimalState::PATROL:   EnterPatrol();  break;
		case EAnimalState::ALERT:    EnterAlert();   break;
		case EAnimalState::CHASING:  EnterChasing(); break;
		case EAnimalState::ATTACK:   EnterAttack();  break;
		case EAnimalState::RUN_AWAY: EnterRunAway(); break;
		case EAnimalState::DEAD:     EnterDead();    break;
		case EAnimalState::ROAR:     EnterRoar();    break;
		default: break;
	}
}

void AAnimalAIController::TickState()
{
	switch (ThisAnimal->GetCurrentState())
	{
		case EAnimalState::IDLE:     TickIdle();    break;
		case EAnimalState::PATROL:   TickPatrol();  break;
		case EAnimalState::ALERT:    TickAlert();   break;
		case EAnimalState::CHASING:  TickChasing(); break;
		case EAnimalState::ATTACK:   TickAttack();  break;
		case EAnimalState::RUN_AWAY: TickRunAway(); break;
		default: break;
	}
}

void AAnimalAIController::EnterIdle()
{
	StopMovement();

	IdleDuration = FMath::FRandRange(ThisAnimal->MinIdleTime, ThisAnimal->MaxIdleTime);
}

void AAnimalAIController::TickIdle()
{
	if (GetTimeInState() >= IdleDuration)
	{
		EnterState(EAnimalState::PATROL);
	}
}

void AAnimalAIController::EnterPatrol()
{
	SetRotationMode(true);
	SetMovementSpeed(ThisAnimal->WalkSpeed);

	IsWaitingAtPatrolPoint = false;

	// A failure leaves the animal standing, which TickPatrol reads as a
	// finished leg and turns back into an idle
	MoveToRandomPointNearHome();
}

void AAnimalAIController::TickPatrol()
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	//
	// Arrived
	//

	if (!IsWaitingAtPatrolPoint &&
		GetMoveStatus() == EPathFollowingStatus::Idle)
	{
		IsWaitingAtPatrolPoint = true;

		PatrolWaitEndTime = World->GetTimeSeconds() + FMath::FRandRange(2.0f, 5.0f); // Pick a random wait time between 2 and 5 seconds

		StopMovement();

		// Pick the next location to face it while waiting
		UNavigationSystemV1* NavSystem = UNavigationSystemV1::GetCurrent(GetWorld());

		if (NavSystem)
		{
			FNavLocation PatrolLocationToMove;

			if (NavSystem->GetRandomReachablePointInRadius(HomeLocation, ThisAnimal->PatrolRadius, PatrolLocationToMove))
			{
				NextPatrolDestination = PatrolLocationToMove.Location;
			}
		}

		return;
	}

	//
	// Waiting
	//

	if (IsWaitingAtPatrolPoint)
	{
		// FaceLocation(NextPatrolDestination, DecisionInterval);

		if (World->GetTimeSeconds() >= PatrolWaitEndTime)
		{
			IsWaitingAtPatrolPoint = false;

			LastPathTargetLocation = NextPatrolDestination;

			MoveToLocation(NextPatrolDestination);
		}
	}
}

void AAnimalAIController::EnterAlert()
{
	// Stops and looks. Tick turns the animal towards whatever it noticed.
	StopMovement();
	SetRotationMode(false);
}

void AAnimalAIController::TickAlert()
{
	if (!CurrentTarget.IsValid())
	{
		EnterState(EAnimalState::PATROL);
		return;
	}

	// A beat before committing, so an animal doesn't snap into a charge the
	// instant a player rounds a corner
	if (GetTimeInState() < ThisAnimal->ReactionTime) { return; }

	ResolveAlert();
}

void AAnimalAIController::ResolveAlert()
{
	EAnimalBehaviourType Behaviour = ThisAnimal->BehaviourType;

	if (Behaviour == EAnimalBehaviourType::PROVOCABLE)
	{
		Behaviour = ThisAnimal->IsProvoked() ? EAnimalBehaviourType::HOSTILE : EAnimalBehaviourType::CHILL;
	}

	switch (Behaviour)
	{
		case EAnimalBehaviourType::HOSTILE:
			EnterState(EAnimalState::CHASING);
			break;

		case EAnimalBehaviourType::PASSIVE:
			EnterState(EAnimalState::RUN_AWAY);
			break;

		case EAnimalBehaviourType::CHILL:
		default:
			EnterState(EAnimalState::PATROL);
			break;
	}
}

void AAnimalAIController::EnterChasing()
{
	SetRotationMode(false);
	SetMovementSpeed(ThisAnimal->RunSpeed);

	UnreachableSinceSeconds = -1.0f;

	if (const APawn* Target = CurrentTarget.Get())
	{
		LastKnownTargetLocation = Target->GetActorLocation();
	}

	RequestChasePath();
}

void AAnimalAIController::TickChasing()
{
	const APawn* Target = CurrentTarget.Get();

	// A target that has gone down or disconnected mid-chase ends it
	if (!IsValid(Target) || !IsTargetAlive())
	{
		EnterState(EAnimalState::PATROL);
		return;
	}

	// Only a perceived target can be swung at, so the animal never attacks
	// through a wall
	if (bHasPerceivedTarget && IsTargetWithin(ThisAnimal->AttackRange))
	{
		EnterState(EAnimalState::ATTACK);
		return;
	}

	// Repathing every decision would be several full pathfinds a second. A path
	// is only requested when the target has moved, when the animal has stopped
	// (at the end of a partial path, or next to a target it can't perceive), or
	// while the target is unreachable so that a landed jump clears it at once.
	const bool bTargetMoved = FVector::DistSquared(LastPathTargetLocation, LastKnownTargetLocation) > FMath::Square(RepathTolerance);
	const bool bStopped = GetMoveStatus() == EPathFollowingStatus::Idle;
	const bool bUnreachable = UnreachableSinceSeconds >= 0.0f;

	if (bTargetMoved || bStopped || bUnreachable)
	{
		RequestChasePath();
	}

	if (UnreachableSinceSeconds >= 0.0f && GetWorld()->GetTimeSeconds() - UnreachableSinceSeconds >= ThisAnimal->UnreachableGiveUpTime)
	{
		GiveUpChase();
	}
}

void AAnimalAIController::RequestChasePath()
{
	const APawn* Target = CurrentTarget.Get();

	if (!IsValid(Target)) { return; }

	LastPathTargetLocation = LastKnownTargetLocation;

	const EPathFollowingRequestResult::Type Result = MoveToLocation(LastKnownTargetLocation);

	if (Result == EPathFollowingRequestResult::Failed)
	{
		SetTargetReachable(false);
		return;
	}

	// Standing at the goal without perceiving the target means something solid
	// is between them
	if (Result == EPathFollowingRequestResult::AlreadyAtGoal)
	{
		SetTargetReachable(bHasPerceivedTarget);
		return;
	}

	const UPathFollowingComponent* PathFollowing = GetPathFollowingComponent();
	const FNavPathSharedPtr Path = PathFollowing ? PathFollowing->GetPath() : nullptr;

	if (!Path.IsValid() || !Path->IsPartial())
	{
		SetTargetReachable(true);
		return;
	}

	// A partial path that ends within swinging distance still lets the animal
	// hit a player standing just off the navmesh
	const float EndDistanceSquared = FVector::DistSquared(Path->GetEndLocation(), Target->GetActorLocation());

	SetTargetReachable(EndDistanceSquared <= FMath::Square(ThisAnimal->AttackRange));
}

void AAnimalAIController::SetTargetReachable(bool _bReachable)
{
	if (_bReachable)
	{
		UnreachableSinceSeconds = -1.0f;
		return;
	}

	if (UnreachableSinceSeconds < 0.0f)
	{
		UnreachableSinceSeconds = GetWorld()->GetTimeSeconds();
	}
}

void AAnimalAIController::GiveUpChase()
{
	IgnoredPlayer = CurrentTarget;
	IgnoreUntilSeconds = GetWorld()->GetTimeSeconds() + ThisAnimal->GiveUpIgnoreTime;

	UnreachableSinceSeconds = -1.0f;

	EnterState(EAnimalState::RUN_AWAY);
}

void AAnimalAIController::EnterAttack()
{
	StopMovement();

	AttackPhase = EAnimalAttackPhase::READY;
}

void AAnimalAIController::TickAttack()
{
	if (!CurrentTarget.IsValid() || !IsTargetAlive())
	{
		EnterState(EAnimalState::PATROL);
		return;
	}

	const UWorld* World = GetWorld();

	if (!World) { return; }

	const float Now = World->GetTimeSeconds();

	switch (AttackPhase)
	{
		case EAnimalAttackPhase::WINDUP:
		{
			if (Now >= AttackPhaseEndSeconds)
			{
				ExecuteStrike();
			}

			break;
		}

		case EAnimalAttackPhase::COOLDOWN:
		{
			if (Now >= AttackPhaseEndSeconds)
			{
				AttackPhase = EAnimalAttackPhase::READY;
			}

			break;
		}

		case EAnimalAttackPhase::READY:
		default:
		{
			// Only the gap between swings can be interrupted. Measured against
			// the widened range so a target hovering on the boundary doesn't
			// bounce the animal between chasing and attacking. A target that
			// has stepped behind something is chased rather than swung at.
			if (!IsTargetWithin(ThisAnimal->AttackRange * AttackBreakMultiplier) || !bHasPerceivedTarget)
			{
				EnterState(EAnimalState::CHASING);
				return;
			}

			BeginAttackWindup();

			break;
		}
	}
}

void AAnimalAIController::BeginAttackWindup()
{
	const UWorld* World = GetWorld();

	if (!World) { return; }

	AttackPhase = EAnimalAttackPhase::WINDUP;
	AttackPhaseEndSeconds = World->GetTimeSeconds() + ThisAnimal->AttackWindup;

	// Clients play the swing off this. Nothing about the animation decides
	// whether it connects — the server settles that at the strike.
	ThisAnimal->TriggerAttack();

	// Follows the target through the windup. MoveToActor tracks the goal as it
	// moves, so one request covers the whole windup.
	APawn* Target = CurrentTarget.Get();

	if (ThisAnimal->AttackLungeSpeed > 0.0f && IsValid(Target))
	{
		SetMovementSpeed(ThisAnimal->AttackLungeSpeed);
		MoveToActor(Target, 0.0f);
	}
}

void AAnimalAIController::ExecuteStrike()
{
	const UWorld* World = GetWorld();

	if (!World) { return; }

	// Set before the hit is worked out, so a miss costs the animal the same
	// recovery a landed blow does
	AttackPhase = EAnimalAttackPhase::COOLDOWN;
	AttackPhaseEndSeconds = World->GetTimeSeconds() + ThisAnimal->AttackCooldown;

	// Ends a lunge. The animal stands through the cooldown.
	StopMovement();

	APawn* Target = CurrentTarget.Get();

	if (!IsValid(Target)) { return; }

	// Checked at the moment the blow lands rather than when it started, so
	// backing out of reach or breaking the animal's line during the windup is a
	// way out of it
	if (!IsTargetWithin(FMath::Max(ThisAnimal->AttackReach, ThisAnimal->AttackRange))) { return; }

	if (!IsTargetInAttackAngle()) { return; }

	// A player carries a UVitalsComponent, which derives from UHealthComponent,
	// so players and animals are both reachable through the same call
	UHealthComponent* TargetHealth = Target->FindComponentByClass<UHealthComponent>();

	if (!IsValid(TargetHealth)) { return; }

	TargetHealth->DamageActor(ThisAnimal->AttackDamage, ThisAnimal);
}

void AAnimalAIController::EnterRunAway()
{
	SetRotationMode(true);

	SetMovementSpeed(ThisAnimal->RunSpeed);

	FleeFrom(LastKnownTargetLocation);
}

// Set whether the character's movement component should face velocity on its own
// Turned off whenever FaceLocation is setting rotation instead 
// (ALERT, CHASING, ATTACK), so the two don't fight over yaw each frame.
void AAnimalAIController::SetRotationMode(bool _UseMovementRotation)
{
	if (UCharacterMovementComponent* AnimalMovement = ThisAnimal->GetCharacterMovement())
	{
		AnimalMovement->bOrientRotationToMovement = _UseMovementRotation;
		AnimalMovement->bUseControllerDesiredRotation = !_UseMovementRotation;
	}
}

void AAnimalAIController::TickRunAway()
{
	const APawn* Threat = CurrentTarget.Get();

	const bool bThreatGone = !IsValid(Threat);

	const float DistanceSquared = bThreatGone
		? TNumericLimits<float>::Max()
		: FVector::DistSquared(ThisAnimal->GetActorLocation(), Threat->GetActorLocation());

	const bool bIsSafe = bThreatGone || DistanceSquared >= FMath::Square(ThisAnimal->SafeDistance);

	// Only reconsidered on arrival — a fleeing animal commits to the ground it
	// picked rather than recalculating mid-stride
	if (GetMoveStatus() != EPathFollowingStatus::Idle) { return; }

	if (bIsSafe)
	{
		EnterState(EAnimalState::PATROL);
		return;
	}

	FleeFrom(Threat->GetActorLocation());
}

void AAnimalAIController::EnterDead()
{
	StopMovement();

	GetWorldTimerManager().ClearTimer(DecisionTimerHandle);
	GetWorldTimerManager().ClearTimer(WakeTimerHandle);

	// Collision, ragdoll and the corpse itself are phase 6
}

void AAnimalAIController::EnterWaking()
{
	StopMovement();

	if (const UWorld* World = GetWorld())
	{
		StateEnteredSeconds = World->GetTimeSeconds();
	}

	GetWorldTimerManager().SetTimer(WakeTimerHandle, this, &AAnimalAIController::FinishWaking,
		FMath::Max(ThisAnimal->WakeDuration, KINDA_SMALL_NUMBER), false);
}

void AAnimalAIController::FinishWaking()
{
	if (!IsValid(ThisAnimal) || ThisAnimal->GetCurrentState() != EAnimalState::WAKING) { return; }

	StartThinking();

	// Whatever woke it is the target, as if just seen. The attacker can be
	// standing behind it, outside the vision cone, and would otherwise be
	// ignored. A projectile's damage is credited to whoever fired it.
	AActor* Attacker = ThisAnimal->GetLastAttacker();
	APawn* AttackerPawn = Cast<APawn>(Attacker);

	if (!IsValid(AttackerPawn) && IsValid(Attacker))
	{
		AttackerPawn = Attacker->GetInstigator();
	}

	if (!IsValid(AttackerPawn))
	{
		EnterState(EAnimalState::IDLE);
		return;
	}

	CurrentTarget = AttackerPawn;
	LastKnownTargetLocation = AttackerPawn->GetActorLocation();

	if (ThisAnimal->WakeRoarDuration > 0.0f)
	{
		EnterState(EAnimalState::ROAR);
		return;
	}

	// The wake stands in for ALERT's pause, so the behaviour type decides at once
	ResolveAlert();
}

void AAnimalAIController::EnterRoar()
{
	StopMovement();
	SetRotationMode(false);

	GetWorldTimerManager().SetTimer(WakeTimerHandle, this, &AAnimalAIController::FinishRoar,
		ThisAnimal->WakeRoarDuration, false);
}

void AAnimalAIController::FinishRoar()
{
	if (!IsValid(ThisAnimal) || ThisAnimal->GetCurrentState() != EAnimalState::ROAR) { return; }

	if (!CurrentTarget.IsValid() || !IsTargetAlive())
	{
		EnterState(EAnimalState::IDLE);
		return;
	}

	ResolveAlert();
}

void AAnimalAIController::HandleAnimalStateChanged(EAnimalState _PreviousState, EAnimalState _NewState)
{
	// Death and waking are both decided by the health component on the pawn, so
	// they arrive here as announcements rather than through EnterState
	if (_NewState == EAnimalState::DEAD)
	{
		EnterDead();
	}
	else if (_NewState == EAnimalState::WAKING)
	{
		EnterWaking();
	}
}

//
// Helpers
//

float AAnimalAIController::GetTimeInState() const
{
	const UWorld* World = GetWorld();

	return World ? World->GetTimeSeconds() - StateEnteredSeconds : 0.0f;
}

bool AAnimalAIController::MoveToRandomPointNearHome()
{
	UNavigationSystemV1* NavigationSystem = UNavigationSystemV1::GetCurrent(GetWorld());

	if (!NavigationSystem || !IsValid(ThisAnimal)) { return false; }

	FNavLocation Destination;

	if (!NavigationSystem->GetRandomReachablePointInRadius(HomeLocation, ThisAnimal->PatrolRadius, Destination))
	{
		return false;
	}

	LastPathTargetLocation = Destination.Location;

	MoveToLocation(Destination.Location);

	return true;
}

bool AAnimalAIController::FleeFrom(const FVector& _ThreatLocation)
{
	UNavigationSystemV1* NavigationSystem = UNavigationSystemV1::GetCurrent(GetWorld());

	if (!NavigationSystem || !IsValid(ThisAnimal)) { return false; }

	const FVector AnimalLocation = ThisAnimal->GetActorLocation();
	const FVector AwayDirection = (AnimalLocation - _ThreatLocation).GetSafeNormal2D();

	const FVector DesiredDestination = AnimalLocation + AwayDirection * ThisAnimal->FleeDistance;

	FNavLocation Destination;

	// Pulled back onto the nav mesh, so an animal with its back to a cliff runs
	// along the edge instead of straight at it
	if (NavigationSystem->ProjectPointToNavigation(DesiredDestination, Destination, FVector(FleeProjectionExtent)))
	{
		MoveToLocation(Destination.Location);
		return true;
	}

	// Nothing that way at all — any reachable ground beats standing still
	if (NavigationSystem->GetRandomReachablePointInRadius(AnimalLocation, ThisAnimal->FleeDistance, Destination))
	{
		MoveToLocation(Destination.Location);
		return true;
	}

	return false;
}

void AAnimalAIController::FaceLocation(const FVector& _Location, float _DeltaSeconds)
{
	const FVector ToTarget = _Location - ThisAnimal->GetActorLocation();

	if (ToTarget.IsNearlyZero()) { return; }

	FRotator DesiredRotation(0.0f, ToTarget.Rotation().Yaw, 0.0f);

	SetControlRotation(FMath::RInterpTo(GetControlRotation(), DesiredRotation, _DeltaSeconds, TurnSpeed));
}

void AAnimalAIController::SetMovementSpeed(float _Speed)
{
	if (UCharacterMovementComponent* Movement = ThisAnimal->GetCharacterMovement())
	{
		Movement->MaxWalkSpeed = _Speed;
	}
}
