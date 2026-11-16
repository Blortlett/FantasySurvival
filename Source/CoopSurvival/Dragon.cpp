// Fill out your copyright notice in the Description page of Project Settings.

#include "Dragon.h"

#include "Components/AudioComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SphereComponent.h"
#include "Corpse.h"
#include "DragonAnimInstance.h"
#include "Engine/CollisionProfile.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerState.h"
#include "HealthComponent.h"
#include "HotbarComponent.h"
#include "InventoryTypes.h"
#include "Net/UnrealNetwork.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "PlayerCharacter.h"
#include "ProjectileAttackData.h"
#include "QuestComponent.h"
#include "Sound/SoundBase.h"
#include "SpellProjectile.h"
#include "TimerManager.h"
#include "ItemDefinition.h"

DEFINE_LOG_CATEGORY_STATIC(LogDragon, Log, All);

namespace
{
	// Gravity used for the bank angle and for diving, in cm/s²
	constexpr float DragonGravity = 980.0f;

	// Server tick rate when nobody is watching from the server itself
	constexpr float DedicatedServerTickInterval = 0.1f;

	// Slowest average speed a leg is timed at, as a fraction of FlightSpeed, so
	// a leg that starts and ends at rest still takes a finite time
	constexpr float MinLegSpeedFraction = 0.25f;

	// Shortest gap between two hover plans, so a target running circles under
	// the dragon does not have it re-planning every scan
	constexpr double MinHoverReplanInterval = 1.0;

	// Where projectiles and fire leave from when the mesh has no mouth socket,
	// ahead of the actor's origin
	constexpr float FallbackMuzzleDistance = 1000.0f;

	// Turn radius limits at very low and very high speed, as fractions of
	// RunTurnRadius
	constexpr float MinTurnRadiusFraction = 0.2f;
	constexpr float MaxTurnRadiusFraction = 3.0f;

	// Largest angle of arc between two waypoints of a turn
	constexpr float MaxArcStep = UE_PI / 4.0f;

	// Waypoints closer than this to the one before are dropped
	constexpr float MinWaypointSpacing = 100.0f;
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

	// Moved onto the mouth socket in BeginPlay, once the Blueprint's socket
	// name is known
	BreathEffect = CreateDefaultSubobject<UNiagaraComponent>(TEXT("BreathEffect"));
	BreathEffect->SetupAttachment(Body);
	BreathEffect->bAutoActivate = false;

	BreathLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("BreathLight"));
	BreathLight->SetupAttachment(Body);
	BreathLight->SetIntensityUnits(ELightUnits::Candelas);
	BreathLight->SetIntensity(500.0f);
	BreathLight->SetLightColor(FLinearColor(1.0f, 0.51f, 0.0f));
	BreathLight->SetAttenuationRadius(2000.0f);
	BreathLight->SetCastShadows(false);
	BreathLight->bAffectTranslucentLighting = true;
	BreathLight->SetVisibility(false);

	FlapAudioA = CreateAudioComponent(TEXT("FlapAudioA"));
	FlapAudioB = CreateAudioComponent(TEXT("FlapAudioB"));
	RoarAudio = CreateAudioComponent(TEXT("RoarAudio"));
	BreathAudio = CreateAudioComponent(TEXT("BreathAudio"));
	FireballAudio = CreateAudioComponent(TEXT("FireballAudio"));
}

UAudioComponent* ADragon::CreateAudioComponent(const FName& _Name)
{
	UAudioComponent* Audio = CreateDefaultSubobject<UAudioComponent>(_Name);
	Audio->SetupAttachment(Body);
	Audio->bAutoActivate = false;
	Audio->SetUsingAbsoluteRotation(true);
	return Audio;
}

void ADragon::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(ADragon, FlightPath);
	DOREPLIFETIME(ADragon, FocusTarget);
	DOREPLIFETIME(ADragon, bIsDead);
	DOREPLIFETIME(ADragon, AttackCounter);
	DOREPLIFETIME(ADragon, BreathStartTime);
}

void ADragon::OnRep_FlightPath()
{
	RebuildFlightCache();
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
	else
	{
		// Snapping zeroes the relative rotation, which for the audio components
		// is their world rotation, so they stay upright on the turning head
		const bool bHasMouth = Mesh->DoesSocketExist(MouthSocketName);
		USceneComponent* const MouthComponents[] = { BreathEffect, RoarAudio, BreathAudio, FireballAudio };
		for (USceneComponent* Component : MouthComponents)
		{
			if (bHasMouth)
			{
				Component->AttachToComponent(Mesh, FAttachmentTransformRules::SnapToTargetNotIncludingScale, MouthSocketName);
			}
			else
			{
				Component->SetRelativeLocation(FVector(FallbackMuzzleDistance, 0.0f, 0.0f));
			}
		}

		// Flap timing comes from the anim update, which has to keep running
		// while the dragon is off screen. Bones still only refresh when
		// rendered.
		Mesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPose;

		bWasInCombat = FlightPath.bCombat;
		LastHeardAttackCounter = AttackCounter;

		if (IsValid(BreathSystem))
		{
			BreathEffect->SetAsset(BreathSystem);
		}

		BreathLightMaxIntensity = BreathLight->Intensity;
		BreathLight->SetIntensity(0.0f);
		BreathLight->SetVisibility(false);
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

	if (GetNetMode() != NM_DedicatedServer)
	{
		UpdateBreathVisuals(_DeltaSeconds);
		UpdateAudio();
	}
}

bool ADragon::IsHovering() const
{
	return !bIsDead && bHasFlown && CurrentVelocity.Size() < FlightSpeed * HoverSpeedFraction;
}

//
// Fire breath, every machine
//

float ADragon::GetBreathElapsed() const
{
	return IsBreathing() ? FMath::Max(static_cast<float>(GetServerTime() - BreathStartTime), 0.0f) : 0.0f;
}

bool ADragon::IsBreathingFire() const
{
	return IsBreathing() && !bIsDead && GetBreathElapsed() >= BreathMouthOpenTime;
}

FVector ADragon::GetMouthLocation() const
{
	return Mesh->DoesSocketExist(MouthSocketName)
		? Mesh->GetSocketLocation(MouthSocketName)
		: GetActorLocation() + GetActorForwardVector() * FallbackMuzzleDistance;
}

void ADragon::GetBreathStream(FVector& _OutOrigin, FVector& _OutDirection) const
{
	// The nose pitched down, banking with the body, so the stream follows the
	// dragon through a turn the same way on every machine
	_OutOrigin = GetMouthLocation();
	_OutDirection = (GetActorQuat() * FRotator(-BreathDownAngle, 0.0f, 0.0f).Quaternion()).GetForwardVector();
}

void ADragon::UpdateBreathVisuals(float _DeltaSeconds)
{
	const bool bFire = IsBreathingFire();
	if (!bFire && BreathLightAlpha <= 0.0f && !BreathEffect->IsActive())
	{
		return;
	}

	FVector Origin;
	FVector Direction;
	GetBreathStream(Origin, Direction);

	if (bFire)
	{
		const FQuat StreamRotation = GetActorQuat() * FRotator(-BreathDownAngle, 0.0f, 0.0f).Quaternion();
		BreathEffect->SetWorldRotation(StreamRotation * BreathEffectRotation.Quaternion());

		if (!BreathEffect->IsActive() && IsValid(BreathEffect->GetAsset()))
		{
			BreathEffect->Activate(true);
		}
	}
	else if (BreathEffect->IsActive())
	{
		// Live particles finish on their own
		BreathEffect->Deactivate();
	}

	const float TargetAlpha = bFire ? 1.0f : 0.0f;
	const float PreviousAlpha = BreathLightAlpha;
	BreathLightAlpha = BreathLightFadeTime > 0.0f
		? FMath::FInterpConstantTo(BreathLightAlpha, TargetAlpha, _DeltaSeconds, 1.0f / BreathLightFadeTime)
		: TargetAlpha;

	if (BreathLightAlpha > 0.0f)
	{
		BreathLight->SetWorldLocation(Origin + Direction * BreathRange * BreathLightPosition);
		if (BreathLightAlpha != PreviousAlpha)
		{
			BreathLight->SetIntensity(BreathLightMaxIntensity * BreathLightAlpha);
		}
		if (!BreathLight->IsVisible())
		{
			BreathLight->SetVisibility(true);
		}
	}
	else if (BreathLight->IsVisible())
	{
		BreathLight->SetVisibility(false);
	}
}

//
// Audio, clients and listen servers
//

namespace
{
	void PlayOn(UAudioComponent* _Audio, USoundBase* _Sound)
	{
		if (!IsValid(_Sound))
		{
			return;
		}

		_Audio->Stop();
		_Audio->SetSound(_Sound);
		_Audio->Play();
	}
}

void ADragon::PlayWingFlap()
{
	if (bIsDead || GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	UAudioComponent* Audio = bNextFlapOnB ? FlapAudioB : FlapAudioA;
	bNextFlapOnB = !bNextFlapOnB;
	PlayOn(Audio, FlightPath.bCombat ? CombatFlapSound : FlapSound);
}

void ADragon::UpdateAudio()
{
	const bool bInCombat = FlightPath.bCombat && !bIsDead;
	if (bInCombat && !bWasInCombat)
	{
		PlayOn(RoarAudio, RoarSound);
	}
	bWasInCombat = bInCombat;

	const bool bBreathingFire = IsBreathingFire();
	if (bBreathingFire != bWasBreathingFire)
	{
		if (bBreathingFire)
		{
			PlayOn(BreathAudio, BreathSound);
		}
		else
		{
			BreathAudio->FadeOut(BreathSoundFadeOutTime, 0.0f);
		}
		bWasBreathingFire = bBreathingFire;
	}

	// The projectile leaves HoverFireDelay after the attack starts
	if (AttackCounter != LastHeardAttackCounter)
	{
		LastHeardAttackCounter = AttackCounter;
		if (!bIsDead)
		{
			GetWorldTimerManager().SetTimer(FireballSoundTimerHandle, this, &ADragon::PlayFireballSound,
				FMath::Max(HoverFireDelay, KINDA_SMALL_NUMBER), false);
		}
	}
}

void ADragon::PlayFireballSound()
{
	if (!bIsDead)
	{
		PlayOn(FireballAudio, FireballSound);
	}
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

	const float Speed = WaypointSpeeds.IsValidIndex(_Index) ? WaypointSpeeds[_Index] : GetCruiseSpeed();

	if (_Index == Points.Num() - 1)
	{
		if (FlightPath.bArriveAtRest)
		{
			return FVector::ZeroVector;
		}
		return (Points[_Index] - Points[_Index - 1]).GetSafeNormal() * Speed;
	}

	return (Points[_Index + 1] - Points[_Index - 1]).GetSafeNormal() * Speed;
}

float ADragon::GetCruiseSpeed() const
{
	return FlightPath.bCombat ? CombatFlightSpeed : FlightSpeed;
}

void ADragon::RebuildFlightCache()
{
	const TArray<FVector_NetQuantize10>& Points = FlightPath.Points;
	const int32 Count = Points.Num();
	const float Cruise = GetCruiseSpeed();
	const float TopSpeed = FMath::Max(MaxDiveSpeed, Cruise);

	// Each waypoint's speed follows from the one before. Height lost turns
	// into speed and height gained takes it back, as for a glider; level flight
	// eases any excess back towards cruise.
	WaypointSpeeds.SetNumUninitialized(Count);
	for (int32 Index = 0; Index < Count; ++Index)
	{
		if (Index <= 1)
		{
			WaypointSpeeds[Index] = (Index == 1 && FlightPath.bHasStartVelocity) ? FlightPath.StartVelocity.Size() : Cruise;
			continue;
		}

		if (!FlightPath.bCombat)
		{
			WaypointSpeeds[Index] = Cruise;
			continue;
		}

		const float Previous = WaypointSpeeds[Index - 1];
		const float Drop = Points[Index - 1].Z - Points[Index].Z;
		const float Length = FVector::Dist(Points[Index - 1], Points[Index]);

		float Speed = FMath::Sqrt(FMath::Max(Previous * Previous + 2.0f * DragonGravity * DiveSpeedGain * Drop, 0.0f));
		if (Speed > Cruise && DiveSpeedFalloff > KINDA_SMALL_NUMBER)
		{
			Speed = Cruise + (Speed - Cruise) * FMath::Exp(-Length / DiveSpeedFalloff);
		}
		WaypointSpeeds[Index] = FMath::Clamp(Speed, Cruise, TopSpeed);
	}

	LegDurations.SetNumZeroed(FMath::Max(Count - 1, 0));
	for (int32 Index = 1; Index < Count - 1; ++Index)
	{
		LegDurations[Index] = ComputeLegDuration(Index);
	}
}

float ADragon::ComputeLegDuration(int32 _StartIndex) const
{
	const float Length = FVector::Dist(FlightPath.Points[_StartIndex], FlightPath.Points[_StartIndex + 1]);
	const float StartSpeed = GetWaypointVelocity(_StartIndex).Size();
	const float EndSpeed = GetWaypointVelocity(_StartIndex + 1).Size();
	const float AverageSpeed = FMath::Max((StartSpeed + EndSpeed) * 0.5f, FlightSpeed * MinLegSpeedFraction);
	return FMath::Max(Length / AverageSpeed, KINDA_SMALL_NUMBER);
}

float ADragon::GetLegDuration(int32 _StartIndex) const
{
	return (_StartIndex >= 1 && LegDurations.IsValidIndex(_StartIndex)) ? LegDurations[_StartIndex] : ComputeLegDuration(_StartIndex);
}

double ADragon::GetWaypointTime(int32 _Index) const
{
	double Time = FlightPath.LegStartTime;
	for (int32 Index = 1; Index < _Index; ++Index)
	{
		Time += GetLegDuration(Index);
	}
	return Time;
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
		const float PitchLimit = FlightPath.bCombat ? CombatMaxPitchAngle : MaxPitchAngle;
		TargetRotation.Pitch = FMath::Clamp(Pitch, -PitchLimit, PitchLimit) * (1.0f - HoverWeight);

		// Rate of change of heading, positive turning right. The bank a flyer
		// needs for that turn satisfies tan(roll) = speed * yawRate / g.
		const float YawRate = (Velocity.X * Acceleration.Y - Velocity.Y * Acceleration.X) / FlatSpeedSquared;
		const float PhysicalBank = FMath::RadiansToDegrees(FMath::Atan(FlatSpeed * YawRate / DragonGravity));
		const float BankLimit = FlightPath.bCombat ? CombatMaxBankAngle : MaxBankAngle;
		TargetBank = FMath::Clamp(PhysicalBank, -BankLimit, BankLimit) * (1.0f - HoverWeight);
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
		GetWorldTimerManager().ClearTimer(FireballSoundTimerHandle);

		// The corpse takes over and hides this actor when it arrives. Until then
		// the mesh holds the pose it died in.
		if (CorpseClass)
		{
			Mesh->bPauseAnims = true;
			return;
		}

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
		Mesh->bPauseAnims = false;

		// The corpse turns actor collision off on every machine it reaches, and
		// actor collision does not replicate, so each machine turns it back on
		SetActorEnableCollision(true);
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
	FlightPath.bCombat = false;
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
		FlightPath.bCombat = false;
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
	RebuildFlightCache();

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
	RebuildFlightCache();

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
		if (InventorySlot && !InventorySlot->IsEmpty() && InventorySlot->ItemDef->bProvokesDragon)
		{
			return true;
		}
	}
	return false;
}

bool ADragon::CanSee(const APlayerCharacter* _Player) const
{
	const FVector Origin = GetMouthLocation();
	const FVector Points[] = { _Player->GetPawnViewLocation(), _Player->GetActorLocation() };

	FCollisionQueryParams Params(SCENE_QUERY_STAT(DragonSight), false, this);

	for (const FVector& Point : Points)
	{
		FHitResult Hit;
		if (!GetWorld()->LineTraceSingleByChannel(Hit, Origin, Point, ECC_Visibility, Params) || Hit.GetActor() == _Player)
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

	// The cheap checks first, then sight traces nearest first, so a scan
	// usually traces only one or two players
	TArray<TPair<float, APlayerCharacter*>, TInlineAllocator<16>> Candidates;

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
		if (DistanceSquared <= RadiusSquared && IsArmed(Player))
		{
			Candidates.Emplace(DistanceSquared, Player);
		}
	}

	Candidates.Sort([](const TPair<float, APlayerCharacter*>& _A, const TPair<float, APlayerCharacter*>& _B)
	{
		return _A.Key < _B.Key;
	});

	for (const TPair<float, APlayerCharacter*>& Candidate : Candidates)
	{
		if (CanSee(Candidate.Value))
		{
			return Candidate.Value;
		}
	}

	return nullptr;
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

void ADragon::DevForceTarget(APlayerCharacter* _Player)
{
	if (!HasAuthority() || State == EDragonState::Dead || !IsValidTarget(_Player))
	{
		return;
	}

	UE_LOG(LogDragon, Log, TEXT("%s: dev mode forced target %s"), *GetName(), *GetNameSafe(_Player));

	Target = _Player;
	TargetAcquiredTime = GetServerTime();
	FocusTarget = _Player;
	Engage();
}

void ADragon::DevKill(APlayerCharacter* _Killer)
{
	if (!HasAuthority() || State == EDragonState::Dead || !IsValid(Health))
	{
		return;
	}

	UE_LOG(LogDragon, Log, TEXT("%s: dev mode kill by %s"), *GetName(), *GetNameSafe(_Killer));

	// Through the health component, so the death runs exactly as a real kill
	// does: corpse, respawn timer and all
	Health->DamageActor(Health->GetHealth(), _Killer);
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
	Timers.ClearTimer(BreathStartTimerHandle);
	Timers.ClearTimer(BreathStopTimerHandle);
	StopBreath();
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
	FlightPath.bCombat = true;

	// From far off, fly in at speed (diving if above) and only slow down over
	// the last stretch
	const FVector Here = FlightPath.Points[1];
	if (FVector::Dist2D(Here, HoverPoint) > HoverBrakeDistance * 1.5f)
	{
		FVector BrakePoint = HoverPoint - (HoverPoint - Here).GetSafeNormal2D() * HoverBrakeDistance;
		BrakePoint.Z = HoverPoint.Z;
		FlightPath.Points.Add(BrakePoint);
	}

	FlightPath.Points.Add(HoverPoint);
	FlightPath.bClosed = true;
	FlightPath.bArriveAtRest = true;
	RebuildFlightCache();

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

	BeginPlanFromCurrent();
	FlightPath.bCombat = true;

	// The run comes in from the dragon's own side of the target
	const FVector Here = FlightPath.Points[1];
	const FVector ToTarget = (TargetLocation - Here) * FVector(1.0f, 1.0f, 0.0f);
	const float FlatDistance = ToTarget.Size();
	FVector RunDirection = FlatDistance > KINDA_SMALL_NUMBER ? ToTarget / FlatDistance : GetActorForwardVector().GetSafeNormal2D();
	if (RunDirection.IsNearlyZero())
	{
		RunDirection = FVector::ForwardVector;
	}

	// A dragon already close to the target lines up on a shorter straight
	// rather than flying away to make room for a full one
	const float LeadIn = FMath::Clamp(FlatDistance - RunTurnRadius, MinRunLeadIn, FMath::Max(RunLength, MinRunLeadIn));

	// Turn onto the line, straight over the target, and out the far side
	// climbing
	FVector RunStart = TargetLocation - RunDirection * LeadIn;
	RunStart.Z = TargetLocation.Z + RunHeight;

	FVector OverTarget = TargetLocation;
	OverTarget.Z = TargetLocation.Z + RunHeight;

	FVector RunEnd = TargetLocation + RunDirection * RunLength;
	RunEnd.Z = TargetLocation.Z + RunHeight + RunExitClimb;

	if (!AppendTurningPath(RunStart, RunDirection))
	{
		FlightPath.Points.Add(RunStart);
	}
	const int32 RunStartIndex = FlightPath.Points.Num() - 1;

	FlightPath.Points.Add(OverTarget);
	FlightPath.Points.Add(RunEnd);
	FlightPath.bClosed = true;
	FlightPath.bArriveAtRest = false;
	RebuildFlightCache();

	SetTimerAt(StateTimerHandle, GetPathEndTime(), &ADragon::Engage);

	// The mouth opens early enough for fire to come out BreathLeadTime before
	// the pass over the target
	const double OverTargetTime = GetWaypointTime(RunStartIndex + 1);
	SetTimerAt(BreathStartTimerHandle, OverTargetTime - BreathLeadTime - BreathMouthOpenTime, &ADragon::StartBreath);
	SetTimerAt(BreathStopTimerHandle, OverTargetTime + BreathFollowTime, &ADragon::StopBreath);
}

void ADragon::StartBreath()
{
	if (State != EDragonState::Run)
	{
		return;
	}

	BreathStartTime = GetServerTime();
	ForceNetUpdate();

	GetWorldTimerManager().SetTimer(BreathDamageTimerHandle, this, &ADragon::BreathDamageTick,
		BreathTickInterval, true, FMath::Max(BreathMouthOpenTime, KINDA_SMALL_NUMBER));
}

void ADragon::StopBreath()
{
	GetWorldTimerManager().ClearTimer(BreathDamageTimerHandle);

	if (IsBreathing())
	{
		BreathStartTime = -1.0;
		ForceNetUpdate();
	}
}

void ADragon::BreathDamageTick()
{
	const AGameStateBase* GameState = GetWorld()->GetGameState();
	if (!IsBreathingFire() || !IsValid(GameState))
	{
		return;
	}

	FVector Origin;
	FVector Direction;
	GetBreathStream(Origin, Direction);

	const float RangeSquared = FMath::Square(BreathRange);
	const float ConeCos = FMath::Cos(FMath::DegreesToRadians(BreathHalfAngle));
	const float Damage = BreathDamagePerSecond * BreathTickInterval;

	FCollisionQueryParams Params(SCENE_QUERY_STAT(DragonBreath), false, this);

	for (const APlayerState* Member : GameState->PlayerArray)
	{
		if (!IsValid(Member))
		{
			continue;
		}

		APlayerCharacter* Player = Cast<APlayerCharacter>(Member->GetPawn());
		if (!IsValid(Player) || Player->IsDead())
		{
			continue;
		}

		const FVector PlayerLocation = Player->GetActorLocation();
		const FVector ToPlayer = PlayerLocation - Origin;
		const float DistanceSquared = ToPlayer.SizeSquared();
		if (DistanceSquared > RangeSquared || DistanceSquared < KINDA_SMALL_NUMBER)
		{
			continue;
		}

		if (FVector::DotProduct(ToPlayer * FMath::InvSqrt(DistanceSquared), Direction) < ConeCos)
		{
			continue;
		}

		// Walls and roofs between the mouth and the player give cover
		FHitResult Hit;
		if (GetWorld()->LineTraceSingleByChannel(Hit, Origin, PlayerLocation, ECC_Visibility, Params) && Hit.GetActor() != Player)
		{
			continue;
		}

		if (UHealthComponent* PlayerHealth = Player->FindComponentByClass<UHealthComponent>())
		{
			PlayerHealth->DamageActor(Damage, this);
		}
	}
}

bool ADragon::AppendTurningPath(const FVector& _End, const FVector& _EndHeading)
{
	// A Dubins path in the flat: leave along a circle tangent to the start
	// heading, fly the straight tangent line to a circle tangent to the end
	// heading, and follow that onto the end. Each circle can turn either way,
	// so there are four candidates and the shortest wins. Sign +1 turns
	// counterclockwise in the XY plane.
	const FVector Start = FlightPath.Points.Last();
	const FVector2D P(Start.X, Start.Y);
	const FVector2D E(_End.X, _End.Y);

	FVector2D H0 = FVector2D(FlightPath.StartVelocity.X, FlightPath.StartVelocity.Y).GetSafeNormal();
	if (H0.IsNearlyZero())
	{
		const FVector Forward = GetActorForwardVector();
		H0 = FVector2D(Forward.X, Forward.Y).GetSafeNormal();
	}
	const FVector2D H1 = FVector2D(_EndHeading.X, _EndHeading.Y).GetSafeNormal();
	if (H0.IsNearlyZero() || H1.IsNearlyZero())
	{
		return false;
	}

	// Turn radius goes with speed squared at a fixed bank, so a slow dragon
	// leaving a hover wheels round tightly and a fast one swings wide
	const float SpeedRatio = FlightPath.StartVelocity.Size() / FMath::Max(GetCruiseSpeed(), 1.0f);
	const float R0 = RunTurnRadius * FMath::Clamp(SpeedRatio * SpeedRatio, MinTurnRadiusFraction, MaxTurnRadiusFraction);
	const float R1 = RunTurnRadius;

	auto Perp = [](const FVector2D& _V) { return FVector2D(-_V.Y, _V.X); };
	auto AngleOf = [](const FVector2D& _V) { return FMath::Atan2(_V.Y, _V.X); };
	auto Sweep = [](float _From, float _To, float _Sign)
	{
		float Angle = FMath::Fmod(_Sign * (_To - _From), UE_TWO_PI);
		if (Angle < 0.0f)
		{
			Angle += UE_TWO_PI;
		}
		// A full circle from rounding is no turn at all
		return Angle > UE_TWO_PI - 0.01f ? 0.0f : Angle;
	};

	struct FCandidate
	{
		FVector2D C0 = FVector2D::ZeroVector;
		FVector2D C1 = FVector2D::ZeroVector;
		float Sign0 = 1.0f;
		float Sign1 = 1.0f;
		float Start0 = 0.0f;
		float Sweep0 = 0.0f;
		float Start1 = 0.0f;
		float Sweep1 = 0.0f;
		float Straight = 0.0f;
		float Length = TNumericLimits<float>::Max();
	};
	FCandidate Best;

	for (const float Sign0 : { 1.0f, -1.0f })
	{
		for (const float Sign1 : { 1.0f, -1.0f })
		{
			// On a circle turning Sign the heading is Sign * Perp(N), N being
			// the outward normal, so N = -Sign * Perp(Heading)
			const FVector2D StartNormal = -Sign0 * Perp(H0);
			const FVector2D EndNormal = -Sign1 * Perp(H1);
			const FVector2D C0 = P - StartNormal * R0;
			const FVector2D C1 = E - EndNormal * R1;

			// The tangent line runs along U from C0 + R0 * N0 to C1 + R1 * N1,
			// which gives C1 - C0 = Straight * U - K * Perp(U)
			const FVector2D D = C1 - C0;
			const float K = R0 * Sign0 - R1 * Sign1;
			const float DistanceSquared = D.SizeSquared();
			if (DistanceSquared < K * K)
			{
				continue;
			}

			const float Straight = FMath::Sqrt(DistanceSquared - K * K);
			const float Theta = AngleOf(D) + FMath::Atan2(K, Straight);
			const FVector2D U(FMath::Cos(Theta), FMath::Sin(Theta));

			FCandidate Candidate;
			Candidate.C0 = C0;
			Candidate.C1 = C1;
			Candidate.Sign0 = Sign0;
			Candidate.Sign1 = Sign1;
			Candidate.Start0 = AngleOf(StartNormal);
			Candidate.Sweep0 = Sweep(Candidate.Start0, AngleOf(-Sign0 * Perp(U)), Sign0);
			Candidate.Start1 = AngleOf(-Sign1 * Perp(U));
			Candidate.Sweep1 = Sweep(Candidate.Start1, AngleOf(EndNormal), Sign1);
			Candidate.Straight = Straight;
			Candidate.Length = R0 * Candidate.Sweep0 + Straight + R1 * Candidate.Sweep1;

			if (Candidate.Length < Best.Length)
			{
				Best = Candidate;
			}
		}
	}

	if (Best.Length == TNumericLimits<float>::Max())
	{
		return false;
	}

	const float TotalLength = FMath::Max(Best.Length, KINDA_SMALL_NUMBER);
	float Travelled = 0.0f;

	auto AddPoint = [&](const FVector2D& _Flat)
	{
		const float Alpha = FMath::Clamp(Travelled / TotalLength, 0.0f, 1.0f);
		const FVector Point(_Flat.X, _Flat.Y, FMath::Lerp(Start.Z, _End.Z, Alpha));
		if (FVector::Dist(Point, FlightPath.Points.Last()) >= MinWaypointSpacing)
		{
			FlightPath.Points.Add(Point);
		}
	};

	// Evenly spaced points on an arc, so the velocity each one gets (along the
	// chord between its neighbours) is the arc's own tangent
	auto AddArc = [&](const FVector2D& _Centre, float _Radius, float _StartAngle, float _Sweep, float _Sign)
	{
		const int32 Steps = FMath::CeilToInt(_Sweep / MaxArcStep);
		for (int32 Step = 1; Step <= Steps; ++Step)
		{
			const float Angle = _StartAngle + _Sign * _Sweep * Step / Steps;
			Travelled += _Radius * _Sweep / Steps;
			AddPoint(_Centre + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * _Radius);
		}
	};

	AddArc(Best.C0, R0, Best.Start0, Best.Sweep0, Best.Sign0);
	Travelled += Best.Straight;
	AddPoint(Best.C1 + FVector2D(FMath::Cos(Best.Start1), FMath::Sin(Best.Start1)) * R1);
	AddArc(Best.C1, R1, Best.Start1, Best.Sweep1, Best.Sign1);

	// The last arc point lands on the end in theory; pin it there exactly
	if (FlightPath.Points.Num() > 2 && FVector::Dist(FlightPath.Points.Last(), _End) < MinWaypointSpacing)
	{
		FlightPath.Points.Last() = _End;
	}
	else
	{
		FlightPath.Points.Add(_End);
	}
	return true;
}

void ADragon::Attack(float _Delay)
{
	++AttackCounter;

	// Clients time the attack animation and the cast sound from the counter,
	// and the projectile replicates on its own, so the counter is sent at once
	ForceNetUpdate();

	GetWorldTimerManager().SetTimer(ShotTimerHandle, this, &ADragon::FireProjectile, FMath::Max(_Delay, KINDA_SMALL_NUMBER), false);
}

void ADragon::FireProjectile()
{
	if (State == EDragonState::Dead || !Target.IsValid() || !IsValid(ProjectileAttack) || !ProjectileAttack->ProjectileClass)
	{
		return;
	}

	const FVector Muzzle = GetMouthLocation();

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

	SpawnCorpse();

	if (HasAuthority() && DeathEventTag.IsValid())
	{
		UQuestComponent::ReportQuestEvent(this, DeathEventTag);
	}

	GetWorldTimerManager().SetTimer(DeathTimerHandle, this, &ADragon::HideCorpse, FMath::Max(CorpseTime, KINDA_SMALL_NUMBER), false);
}

void ADragon::SpawnCorpse()
{
	if (!HasAuthority() || !CorpseClass || !IsValid(Mesh)) { return; }

	UWorld* World = GetWorld();
	if (!IsValid(World)) { return; }

	// The mesh's transform rather than the actor's, so the corpse mesh lines up
	// with the dragon's mesh exactly, offset and facing included
	const FTransform SpawnTransform = Mesh->GetComponentTransform();

	ACorpse* Corpse = World->SpawnActorDeferred<ACorpse>(CorpseClass, SpawnTransform, nullptr, nullptr,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn);

	if (!IsValid(Corpse)) { return; }

	Corpse->InitialiseFromBody(this, Mesh, CurrentVelocity);
	Corpse->FinishSpawning(SpawnTransform);

	SpawnedCorpse = Corpse;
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

	// A corpse's InitialOnly reference to this dragon would hide it again on any
	// client that joins while the old body is still lying about
	if (ACorpse* OldCorpse = SpawnedCorpse.Get())
	{
		OldCorpse->Destroy();
	}
	SpawnedCorpse.Reset();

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
