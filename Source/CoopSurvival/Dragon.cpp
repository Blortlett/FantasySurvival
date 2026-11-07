// Fill out your copyright notice in the Description page of Project Settings.

#include "Dragon.h"

#include "Components/SkeletalMeshComponent.h"
#include "Components/SphereComponent.h"
#include "DragonAnimInstance.h"
#include "Engine/CollisionProfile.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerState.h"
#include "HealthComponent.h"
#include "HotbarComponent.h"
#include "InventoryTypes.h"
#include "Net/UnrealNetwork.h"
#include "PlayerCharacter.h"
#include "ProjectileAttackData.h"
#include "SpellProjectile.h"
#include "TimerManager.h"
#include "WandItemData.h"

DEFINE_LOG_CATEGORY_STATIC(LogDragon, Log, All);

namespace
{
	// Gravity used for the bank angle, in cm/s²
	constexpr float BankGravity = 980.0f;

	// Server tick rate when nobody is watching from the server itself
	constexpr float DedicatedServerTickInterval = 0.1f;

	// Slowest average speed a leg is timed at, as a fraction of FlightSpeed, so
	// a leg that starts and ends at rest still takes a finite time
	constexpr float MinLegSpeedFraction = 0.25f;

	// Shortest gap between two hover plans, so a target running circles under
	// the dragon does not have it re-planning every scan
	constexpr double MinHoverReplanInterval = 1.0;

	// How directly ahead a target has to be for a strafing run to shoot at it,
	// as the cosine of the angle off the nose
	constexpr float RunFireConeCos = 0.5f;

	// Where a projectile leaves from when the mesh has no mouth socket, ahead of
	// the actor's origin
	constexpr float FallbackMuzzleDistance = 1000.0f;
}

ADragon::ADragon()
{
	PrimaryActorTick.bCanEverTick = true;

	bReplicates = true;
	SetReplicateMovement(false);
	SetNetUpdateFrequency(2.0f);
	SetNetCullDistanceSquared(FMath::Square(200000.0f));

	AutoPossessAI = EAutoPossessAI::Disabled;

	Body = CreateDefaultSubobject<USphereComponent>(TEXT("Body"));
	Body->SetSphereRadius(500.0f);
	Body->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	RootComponent = Body;

	Mesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(Body);
	Mesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
	Mesh->SetAnimationMode(EAnimationMode::AnimationBlueprint);
	Mesh->AnimClass = UDragonAnimInstance::StaticClass();
	SetAliveCollision();

	Health = CreateDefaultSubobject<UHealthComponent>(TEXT("Health"));
}

void ADragon::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(ADragon, FlightPath);
	DOREPLIFETIME(ADragon, FocusTarget);
	DOREPLIFETIME(ADragon, bIsDead);
	DOREPLIFETIME(ADragon, AttackCounter);
}

void ADragon::BeginPlay()
{
	Super::BeginPlay();

	MeshRelativeTransform = Mesh->GetRelativeTransform();
	CurrentRotation = GetActorRotation();

	if (GetNetMode() == NM_DedicatedServer)
	{
		SetActorTickInterval(DedicatedServerTickInterval);
	}

	if (HasAuthority())
	{
		PatrolOrigin = IsValid(PatrolCentre) ? PatrolCentre->GetActorLocation() : GetActorLocation();

		Health->InitialiseHealth(MaxHealth, MaxHealth);
		Health->OnHit.AddDynamic(this, &ADragon::OnHealthHit);
		Health->OnDeath.AddDynamic(this, &ADragon::OnHealthDeath);

		StartPatrol();

		GetWorldTimerManager().SetTimer(ScanTimerHandle, this, &ADragon::ScanTargets, ScanInterval, true);
	}
}

void ADragon::EndPlay(const EEndPlayReason::Type _Reason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearAllTimersForObject(this);
	}

	Super::EndPlay(_Reason);
}

void ADragon::Tick(float _DeltaSeconds)
{
	Super::Tick(_DeltaSeconds);

	if (!bIsDead)
	{
		ApplyFlight(_DeltaSeconds);
	}
}

bool ADragon::IsHovering() const
{
	return !bIsDead && bHasFlown && CurrentVelocity.Size() < FlightSpeed * HoverSpeedFraction;
}

//
// Flight, every machine
//

double ADragon::GetServerTime() const
{
	const UWorld* World = GetWorld();
	const AGameStateBase* GameState = World->GetGameState();
	return IsValid(GameState) ? GameState->GetServerWorldTimeSeconds() : World->GetTimeSeconds();
}

FVector ADragon::GetWaypointVelocity(int32 _Index) const
{
	const TArray<FVector_NetQuantize10>& Points = FlightPath.Points;

	if (_Index == 1 && FlightPath.bHasStartVelocity)
	{
		return FlightPath.StartVelocity;
	}

	if (_Index == Points.Num() - 1)
	{
		if (FlightPath.bArriveAtRest)
		{
			return FVector::ZeroVector;
		}
		return (Points[_Index] - Points[_Index - 1]).GetSafeNormal() * FlightSpeed;
	}

	return (Points[_Index + 1] - Points[_Index - 1]).GetSafeNormal() * FlightSpeed;
}

float ADragon::GetLegDuration(int32 _StartIndex) const
{
	const float Length = FVector::Dist(FlightPath.Points[_StartIndex], FlightPath.Points[_StartIndex + 1]);
	const float StartSpeed = GetWaypointVelocity(_StartIndex).Size();
	const float EndSpeed = GetWaypointVelocity(_StartIndex + 1).Size();
	const float AverageSpeed = FMath::Max((StartSpeed + EndSpeed) * 0.5f, FlightSpeed * MinLegSpeedFraction);
	return FMath::Max(Length / AverageSpeed, KINDA_SMALL_NUMBER);
}

int32 ADragon::GetLastFlyableLeg() const
{
	return FlightPath.Points.Num() - (FlightPath.bClosed ? 2 : 3);
}

double ADragon::GetPathEndTime() const
{
	double EndTime = FlightPath.LegStartTime;
	for (int32 Index = 1; Index <= GetLastFlyableLeg(); ++Index)
	{
		EndTime += GetLegDuration(Index);
	}
	return EndTime;
}

bool ADragon::EvaluatePath(double _Time, FVector& _OutPosition, FVector& _OutVelocity, FVector& _OutAcceleration) const
{
	const int32 Count = FlightPath.Points.Num();
	const int32 LastLeg = GetLastFlyableLeg();
	if (Count < 3 || LastLeg < 1)
	{
		return false;
	}

	int32 Index = 1;
	double Elapsed = FMath::Max(_Time - FlightPath.LegStartTime, 0.0);
	float Duration = GetLegDuration(Index);
	while (Elapsed > Duration && Index < LastLeg)
	{
		Elapsed -= Duration;
		++Index;
		Duration = GetLegDuration(Index);
	}

	// Past the end of a closed path the dragon carries on at its end velocity,
	// which is standing still for one that arrives at rest
	if (FlightPath.bClosed && Elapsed > Duration)
	{
		const FVector EndVelocity = GetWaypointVelocity(Count - 1);
		_OutPosition = FlightPath.Points[Count - 1] + EndVelocity * static_cast<float>(Elapsed - Duration);
		_OutVelocity = EndVelocity;
		_OutAcceleration = FVector::ZeroVector;
		return true;
	}

	const float S = FMath::Clamp(static_cast<float>(Elapsed / Duration), 0.0f, 1.0f);
	const float S2 = S * S;
	const float S3 = S2 * S;

	const FVector P0 = FlightPath.Points[Index];
	const FVector P1 = FlightPath.Points[Index + 1];
	const FVector M0 = GetWaypointVelocity(Index) * Duration;
	const FVector M1 = GetWaypointVelocity(Index + 1) * Duration;

	// Cubic Hermite basis and its first two derivatives in S
	_OutPosition = (2.0f * S3 - 3.0f * S2 + 1.0f) * P0
		+ (S3 - 2.0f * S2 + S) * M0
		+ (-2.0f * S3 + 3.0f * S2) * P1
		+ (S3 - S2) * M1;

	const FVector DPDS = (6.0f * S2 - 6.0f * S) * P0
		+ (3.0f * S2 - 4.0f * S + 1.0f) * M0
		+ (-6.0f * S2 + 6.0f * S) * P1
		+ (3.0f * S2 - 2.0f * S) * M1;

	const FVector D2PDS2 = (12.0f * S - 6.0f) * P0
		+ (6.0f * S - 4.0f) * M0
		+ (-12.0f * S + 6.0f) * P1
		+ (6.0f * S - 2.0f) * M1;

	_OutVelocity = DPDS / Duration;
	_OutAcceleration = D2PDS2 / (Duration * Duration);
	return true;
}

void ADragon::ApplyFlight(float _DeltaSeconds)
{
	const double Now = GetServerTime();

	FVector Position;
	FVector Velocity;
	FVector Acceleration;
	if (!EvaluatePath(Now, Position, Velocity, Acceleration))
	{
		return;
	}

	CurrentVelocity = Velocity;

	// 1 when holding position, 0 at half flight speed and above
	const float Speed = Velocity.Size();
	const float HoverWeight = 1.0f - FMath::Clamp(Speed / (FlightSpeed * 0.5f), 0.0f, 1.0f);

	const float BobPhase = static_cast<float>(FMath::Fmod(Now, static_cast<double>(HoverBobPeriod)) / HoverBobPeriod) * UE_TWO_PI;
	Position.Z += FMath::Sin(BobPhase) * HoverBobHeight * HoverWeight;

	const float FlatSpeedSquared = Velocity.X * Velocity.X + Velocity.Y * Velocity.Y;
	const float FlatSpeed = FMath::Sqrt(FlatSpeedSquared);

	FRotator TargetRotation = CurrentRotation;
	TargetRotation.Pitch = 0.0f;
	TargetRotation.Roll = 0.0f;

	if (HoverWeight > 0.5f && IsValid(FocusTarget))
	{
		const FVector ToFocus = FocusTarget->GetActorLocation() - Position;
		if (!ToFocus.IsNearlyZero())
		{
			TargetRotation.Yaw = FMath::RadiansToDegrees(FMath::Atan2(ToFocus.Y, ToFocus.X));
		}
	}
	else if (FlatSpeed > KINDA_SMALL_NUMBER)
	{
		TargetRotation.Yaw = FMath::RadiansToDegrees(FMath::Atan2(Velocity.Y, Velocity.X));
	}

	float TargetBank = 0.0f;
	if (FlatSpeed > KINDA_SMALL_NUMBER)
	{
		const float Pitch = FMath::RadiansToDegrees(FMath::Atan2(Velocity.Z, FlatSpeed));
		TargetRotation.Pitch = FMath::Clamp(Pitch, -MaxPitchAngle, MaxPitchAngle) * (1.0f - HoverWeight);

		// Rate of change of heading, positive turning right. The bank a flyer
		// needs for that turn satisfies tan(roll) = speed * yawRate / g.
		const float YawRate = (Velocity.X * Acceleration.Y - Velocity.Y * Acceleration.X) / FlatSpeedSquared;
		const float PhysicalBank = FMath::RadiansToDegrees(FMath::Atan(FlatSpeed * YawRate / BankGravity));
		TargetBank = FMath::Clamp(PhysicalBank, -MaxBankAngle, MaxBankAngle) * (1.0f - HoverWeight);
	}

	CurrentBankAngle = FMath::FInterpTo(CurrentBankAngle, TargetBank, _DeltaSeconds, BankInterpSpeed);

	if (bHasFlown)
	{
		CurrentRotation = FMath::RInterpTo(CurrentRotation, TargetRotation, _DeltaSeconds, TurnInterpSpeed);
	}
	else
	{
		CurrentRotation = TargetRotation;
		bHasFlown = true;
	}
	CurrentRotation.Roll = CurrentBankAngle;

	SetActorLocationAndRotation(Position, CurrentRotation);
}

//
// Collision and death, every machine
//

void ADragon::SetAliveCollision()
{
	// Hit by spells and traces, passed through by everything else, players
	// included
	Mesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Mesh->SetCollisionObjectType(ECC_Pawn);
	Mesh->SetCollisionResponseToAllChannels(ECR_Ignore);
	Mesh->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
	Mesh->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	Mesh->SetGenerateOverlapEvents(false);
}

void ADragon::OnRep_IsDead()
{
	OnDeathStateChanged(bIsDead);
}

void ADragon::OnDeathStateChanged(bool _bDead)
{
	if (_bDead)
	{
		Mesh->SetCollisionProfileName(TEXT("Ragdoll"));
		Mesh->SetAllBodiesSimulatePhysics(true);
		Mesh->SetSimulatePhysics(true);
		Mesh->WakeAllRigidBodies();
		Mesh->SetAllPhysicsLinearVelocity(CurrentVelocity);
	}
	else
	{
		Mesh->SetSimulatePhysics(false);
		Mesh->SetAllBodiesSimulatePhysics(false);
		Mesh->AttachToComponent(Body, FAttachmentTransformRules::KeepRelativeTransform);
		Mesh->SetRelativeTransform(MeshRelativeTransform);
		SetAliveCollision();
		bHasFlown = false;
		CurrentBankAngle = 0.0f;
	}
}

//
// Planning, server only
//

void ADragon::SetTimerAt(FTimerHandle& _Handle, double _Time, void (ADragon::*_Function)())
{
	const float Delay = FMath::Max(static_cast<float>(_Time - GetServerTime()), KINDA_SMALL_NUMBER);
	GetWorldTimerManager().SetTimer(_Handle, this, _Function, Delay, false);
}

void ADragon::BeginPlanFromCurrent()
{
	const double Now = GetServerTime();

	FVector Position = GetActorLocation();
	FVector Velocity = FVector::ZeroVector;
	FVector Acceleration;
	EvaluatePath(Now, Position, Velocity, Acceleration);

	// Points[0] only seeds the heading for a patrol's next waypoint; the start
	// velocity is given outright
	FVector Heading = Velocity.GetSafeNormal();
	if (Heading.IsNearlyZero())
	{
		Heading = GetActorForwardVector();
	}

	FlightPath.Points.Reset();
	FlightPath.Points.Add(Position - Heading * MinLegLength);
	FlightPath.Points.Add(Position);
	FlightPath.StartVelocity = Velocity;
	FlightPath.bHasStartVelocity = true;
	FlightPath.bClosed = false;
	FlightPath.bArriveAtRest = false;
	FlightPath.LegStartTime = Now;
}

void ADragon::StartPatrol()
{
	UE_LOG(LogDragon, Log, TEXT("%s: patrolling"), *GetName());

	State = EDragonState::Patrol;
	FocusTarget = nullptr;
	ClearCombatTimers();

	if (FlightPath.Points.Num() == 0)
	{
		// First flight: leave the way the dragon was placed facing
		const FVector Start = GetActorLocation();
		FVector Heading = GetActorForwardVector().GetSafeNormal2D();
		if (Heading.IsNearlyZero())
		{
			Heading = FVector::ForwardVector;
		}

		FlightPath.Points.Add(Start - Heading * MinLegLength);
		FlightPath.Points.Add(Start);
		FlightPath.bHasStartVelocity = false;
		FlightPath.bClosed = false;
		FlightPath.bArriveAtRest = false;
		FlightPath.LegStartTime = GetServerTime();
	}
	else
	{
		BeginPlanFromCurrent();
	}

	while (FlightPath.Points.Num() < PatrolWindowSize)
	{
		FlightPath.Points.Add(PickNextWaypoint());
	}

	SetTimerAt(LegTimerHandle, FlightPath.LegStartTime + GetLegDuration(1), &ADragon::AdvancePatrolLeg);
}

void ADragon::AdvancePatrolLeg()
{
	if (State != EDragonState::Patrol)
	{
		return;
	}

	FlightPath.LegStartTime += GetLegDuration(1);
	FlightPath.Points.RemoveAt(0);
	FlightPath.bHasStartVelocity = false;
	FlightPath.Points.Add(PickNextWaypoint());

	SetTimerAt(LegTimerHandle, FlightPath.LegStartTime + GetLegDuration(1), &ADragon::AdvancePatrolLeg);
}

FVector ADragon::PickNextWaypoint() const
{
	const int32 Count = FlightPath.Points.Num();
	check(Count >= 2);

	const FVector Last = FlightPath.Points[Count - 1];
	const FVector Previous = FlightPath.Points[Count - 2];

	FVector Heading = (Last - Previous).GetSafeNormal2D();
	if (Heading.IsNearlyZero())
	{
		Heading = FVector::ForwardVector;
	}

	const float LegLength = FMath::FRandRange(MinLegLength, FMath::Max(MinLegLength, MaxLegLength));
	const float Turn = FMath::FRandRange(-MaxTurnAngle, MaxTurnAngle);
	FVector Next = Last + Heading.RotateAngleAxis(Turn, FVector::UpVector) * LegLength;

	// Outside the circle, head back towards a random point in its inner half
	if (FVector::Dist2D(Next, PatrolOrigin) > PatrolRadius)
	{
		const FVector2D Offset = FMath::RandPointInCircle(PatrolRadius * 0.5f);
		const FVector Target2D = PatrolOrigin + FVector(Offset.X, Offset.Y, 0.0f);
		const FVector ToTarget = (Target2D - Last) * FVector(1.0f, 1.0f, 0.0f);
		const float Distance = ToTarget.Size();
		if (Distance > KINDA_SMALL_NUMBER)
		{
			Next = Last + ToTarget / Distance * FMath::Min(LegLength, Distance);
		}
	}

	Next.Z = PatrolOrigin.Z + FMath::FRandRange(MinAltitude, FMath::Max(MinAltitude, MaxAltitude));
	return Next;
}

//
// Targeting, server only
//

bool ADragon::IsValidTarget(const APlayerCharacter* _Player) const
{
	return IsValid(_Player) && !_Player->IsDead() && IsValid(_Player->GetController());
}

bool ADragon::IsArmed(const APlayerCharacter* _Player) const
{
	const UHotbarComponent* Hotbar = const_cast<APlayerCharacter*>(_Player)->GetHotbarComponent();
	if (!IsValid(Hotbar))
	{
		return false;
	}

	for (int32 SlotIndex = 0; SlotIndex < Hotbar->GetNumSlots(); ++SlotIndex)
	{
		const FInventorySlot* InventorySlot = Hotbar->GetSlot(SlotIndex);
		if (InventorySlot && !InventorySlot->IsEmpty() && InventorySlot->ItemDef->IsA<UWandItemData>())
		{
			return true;
		}
	}
	return false;
}

APlayerCharacter* ADragon::FindArmedPlayerInRange() const
{
	const AGameStateBase* GameState = GetWorld()->GetGameState();
	if (!IsValid(GameState))
	{
		return nullptr;
	}

	const FVector Here = GetActorLocation();
	const float RadiusSquared = FMath::Square(AggroRadius);

	APlayerCharacter* Nearest = nullptr;
	float NearestDistanceSquared = RadiusSquared;

	for (const APlayerState* Member : GameState->PlayerArray)
	{
		if (!IsValid(Member))
		{
			continue;
		}

		APlayerCharacter* Player = Cast<APlayerCharacter>(Member->GetPawn());
		if (!IsValidTarget(Player))
		{
			continue;
		}

		const float DistanceSquared = FVector::DistSquared2D(Here, Player->GetActorLocation());
		if (DistanceSquared <= NearestDistanceSquared && IsArmed(Player))
		{
			Nearest = Player;
			NearestDistanceSquared = DistanceSquared;
		}
	}

	return Nearest;
}

void ADragon::ScanTargets()
{
	if (State == EDragonState::Dead)
	{
		return;
	}

	if (Target.IsValid() && !IsValidTarget(Target.Get()))
	{
		UE_LOG(LogDragon, Log, TEXT("%s: lost %s"), *GetName(), *GetNameSafe(Target.Get()));
		Target.Reset();
		FocusTarget = nullptr;
	}

	if (!Target.IsValid())
	{
		if (APlayerCharacter* Found = FindArmedPlayerInRange())
		{
			SetTarget(Found);
		}
		else if (State != EDragonState::Patrol)
		{
			StartPatrol();
		}
		return;
	}

	if (State == EDragonState::Hover
		&& GetServerTime() - LastHoverPlanTime >= MinHoverReplanInterval
		&& FVector::Dist2D(Target->GetActorLocation(), HoverAnchor) > HoverRepositionDistance)
	{
		PlanHover();
	}
}

void ADragon::SetTarget(APlayerCharacter* _Player)
{
	UE_LOG(LogDragon, Log, TEXT("%s: targeting %s"), *GetName(), *GetNameSafe(_Player));

	Target = _Player;
	TargetAcquiredTime = GetServerTime();
	FocusTarget = _Player;

	if (State == EDragonState::Patrol)
	{
		Engage();
	}
	else if (State == EDragonState::Hover)
	{
		PlanHover();
	}
}

void ADragon::OnHealthHit(AActor* _Attacker)
{
	if (State == EDragonState::Dead)
	{
		return;
	}

	APlayerCharacter* Attacker = Cast<APlayerCharacter>(_Attacker);
	if (!IsValidTarget(Attacker) || Attacker == Target.Get())
	{
		return;
	}

	if (!Target.IsValid() || GetServerTime() - TargetAcquiredTime >= MinTargetTime)
	{
		SetTarget(Attacker);
	}
}

//
// Attacks, server only
//

void ADragon::ClearCombatTimers()
{
	FTimerManager& Timers = GetWorldTimerManager();
	Timers.ClearTimer(LegTimerHandle);
	Timers.ClearTimer(StateTimerHandle);
	Timers.ClearTimer(FireTimerHandle);
	Timers.ClearTimer(ShotTimerHandle);
}

void ADragon::Engage()
{
	if (!Target.IsValid())
	{
		StartPatrol();
		return;
	}

	EDragonState Next = FMath::RandBool() ? EDragonState::Hover : EDragonState::Run;
	if (AttackStreak >= 2 && Next == LastAttack)
	{
		Next = (LastAttack == EDragonState::Hover) ? EDragonState::Run : EDragonState::Hover;
	}

	UE_LOG(LogDragon, Log, TEXT("%s: %s on %s"), *GetName(),
		Next == EDragonState::Hover ? TEXT("hover attack") : TEXT("strafing run"), *GetNameSafe(Target.Get()));

	AttackStreak = (Next == LastAttack) ? AttackStreak + 1 : 1;
	LastAttack = Next;

	if (Next == EDragonState::Hover)
	{
		StartHover();
	}
	else
	{
		StartRun();
	}
}

void ADragon::StartHover()
{
	State = EDragonState::Hover;
	ClearCombatTimers();

	PlanHover();

	const double Arrival = GetPathEndTime();
	SetTimerAt(StateTimerHandle, Arrival + HoverDuration, &ADragon::Engage);

	const float FirstShotDelay = FMath::Max(static_cast<float>(Arrival - GetServerTime()), KINDA_SMALL_NUMBER);
	GetWorldTimerManager().SetTimer(FireTimerHandle, this, &ADragon::HoverFire, HoverFireInterval, true, FirstShotDelay);
}

void ADragon::PlanHover()
{
	if (!Target.IsValid())
	{
		return;
	}

	const FVector TargetLocation = Target->GetActorLocation();

	// Hover on the side the dragon is already on
	FVector Away = (GetActorLocation() - TargetLocation).GetSafeNormal2D();
	if (Away.IsNearlyZero())
	{
		Away = -GetActorForwardVector().GetSafeNormal2D();
	}

	FVector HoverPoint = TargetLocation + Away * HoverDistance;
	HoverPoint.Z = TargetLocation.Z + HoverHeight;

	BeginPlanFromCurrent();
	FlightPath.Points.Add(HoverPoint);
	FlightPath.bClosed = true;
	FlightPath.bArriveAtRest = true;

	HoverAnchor = TargetLocation;
	LastHoverPlanTime = GetServerTime();
}

void ADragon::HoverFire()
{
	if (Target.IsValid())
	{
		Attack(HoverFireDelay);
	}
}

void ADragon::StartRun()
{
	State = EDragonState::Run;
	ClearCombatTimers();

	const FVector TargetLocation = Target->GetActorLocation();

	FVector Away = (GetActorLocation() - TargetLocation).GetSafeNormal2D();
	if (Away.IsNearlyZero())
	{
		Away = -GetActorForwardVector().GetSafeNormal2D();
	}

	// Out to the start of the run on the dragon's own side, straight over the
	// target, and out the far side climbing
	FVector RunStart = TargetLocation + Away * RunLength;
	RunStart.Z = TargetLocation.Z + RunHeight;

	FVector OverTarget = TargetLocation;
	OverTarget.Z = TargetLocation.Z + RunHeight;

	FVector RunEnd = TargetLocation - Away * RunLength;
	RunEnd.Z = TargetLocation.Z + RunHeight * 2.0f;

	BeginPlanFromCurrent();
	FlightPath.Points.Add(RunStart);
	FlightPath.Points.Add(OverTarget);
	FlightPath.Points.Add(RunEnd);
	FlightPath.bClosed = true;
	FlightPath.bArriveAtRest = false;

	RunShotsLeft = RunShots;

	SetTimerAt(StateTimerHandle, GetPathEndTime(), &ADragon::Engage);
	GetWorldTimerManager().SetTimer(FireTimerHandle, this, &ADragon::RunFire, RunShotInterval, true);
}

void ADragon::RunFire()
{
	if (RunShotsLeft <= 0 || !Target.IsValid())
	{
		return;
	}

	const FVector ToTarget = Target->GetActorLocation() - GetActorLocation();
	const float Distance = ToTarget.Size();
	if (Distance < RunFireMinDistance || Distance > RunFireMaxDistance)
	{
		return;
	}

	if (FVector::DotProduct(ToTarget / Distance, GetActorForwardVector()) < RunFireConeCos)
	{
		return;
	}

	--RunShotsLeft;
	Attack(RunFireDelay);
}

void ADragon::Attack(float _Delay)
{
	++AttackCounter;
	GetWorldTimerManager().SetTimer(ShotTimerHandle, this, &ADragon::FireProjectile, FMath::Max(_Delay, KINDA_SMALL_NUMBER), false);
}

void ADragon::FireProjectile()
{
	if (State == EDragonState::Dead || !Target.IsValid() || !IsValid(ProjectileAttack) || !ProjectileAttack->ProjectileClass)
	{
		return;
	}

	const FVector Muzzle = Mesh->DoesSocketExist(MouthSocketName)
		? Mesh->GetSocketLocation(MouthSocketName)
		: GetActorLocation() + GetActorForwardVector() * FallbackMuzzleDistance;

	// Aim where the target will be when the projectile arrives. Two passes
	// settle the flight time well enough at these speeds.
	const float ProjectileSpeed = FMath::Max(ProjectileAttack->ProjectileClass->GetDefaultObject<ASpellProjectile>()->GetSpeed(), 1.0f);
	const FVector TargetLocation = Target->GetActorLocation();
	const FVector TargetVelocity = Target->GetVelocity();

	FVector AimPoint = TargetLocation;
	for (int32 Pass = 0; Pass < 2; ++Pass)
	{
		const float FlightTime = FVector::Dist(Muzzle, AimPoint) / ProjectileSpeed;
		AimPoint = TargetLocation + TargetVelocity * FlightTime;
	}

	const FTransform SpawnTransform((AimPoint - Muzzle).Rotation(), Muzzle);

	ASpellProjectile* Projectile = GetWorld()->SpawnActorDeferred<ASpellProjectile>(
		ProjectileAttack->ProjectileClass,
		SpawnTransform,
		this,
		this,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn
	);

	if (!IsValid(Projectile))
	{
		return;
	}

	Projectile->InitialiseFromCast(this, ProjectileAttack);
	Projectile->FinishSpawning(SpawnTransform);
}

//
// Death, server only
//

void ADragon::OnHealthDeath(AActor* _Attacker)
{
	UE_LOG(LogDragon, Log, TEXT("%s: killed by %s"), *GetName(), *GetNameSafe(_Attacker));

	State = EDragonState::Dead;
	ClearCombatTimers();
	Target.Reset();
	FocusTarget = nullptr;

	bIsDead = true;
	OnDeathStateChanged(true);

	GetWorldTimerManager().SetTimer(DeathTimerHandle, this, &ADragon::HideCorpse, FMath::Max(CorpseTime, KINDA_SMALL_NUMBER), false);
}

void ADragon::HideCorpse()
{
	SetActorHiddenInGame(true);

	const float Remaining = FMath::Max(RespawnTime - CorpseTime, KINDA_SMALL_NUMBER);
	GetWorldTimerManager().SetTimer(DeathTimerHandle, this, &ADragon::Respawn, Remaining, false);
}

void ADragon::Respawn()
{
	UE_LOG(LogDragon, Log, TEXT("%s: respawned"), *GetName());

	Health->InitialiseHealth(MaxHealth, MaxHealth);

	bIsDead = false;
	OnDeathStateChanged(false);

	SetActorLocation(PatrolOrigin);
	SetActorHiddenInGame(false);

	FlightPath.Points.Reset();
	AttackStreak = 0;
	LastAttack = EDragonState::Patrol;

	StartPatrol();
}
