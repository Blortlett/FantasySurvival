// Fill out your copyright notice in the Description page of Project Settings.

#include "Dragon.h"

#include "Components/SkeletalMeshComponent.h"
#include "Components/SphereComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"

namespace
{
	// Gravity used for the bank angle, in cm/s²
	constexpr float BankGravity = 980.0f;

	// Server tick rate when nobody is watching from the server itself
	constexpr float DedicatedServerTickInterval = 0.1f;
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
	Mesh->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	Mesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
}

void ADragon::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(ADragon, FlightPath);
}

void ADragon::BeginPlay()
{
	Super::BeginPlay();

	if (GetNetMode() == NM_DedicatedServer)
	{
		SetActorTickInterval(DedicatedServerTickInterval);
	}

	if (HasAuthority())
	{
		StartPatrol();
	}
}

void ADragon::EndPlay(const EEndPlayReason::Type _Reason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(LegTimerHandle);
	}

	Super::EndPlay(_Reason);
}

void ADragon::Tick(float _DeltaSeconds)
{
	Super::Tick(_DeltaSeconds);

	ApplyFlight(_DeltaSeconds);
}

void ADragon::StartPatrol()
{
	PatrolOrigin = IsValid(PatrolCentre) ? PatrolCentre->GetActorLocation() : GetActorLocation();

	// A point behind the dragon seeds the heading, so the first leg leaves the
	// way it was placed facing.
	const FVector Start = GetActorLocation();
	FVector Heading = GetActorForwardVector().GetSafeNormal2D();
	if (Heading.IsNearlyZero())
	{
		Heading = FVector::ForwardVector;
	}

	FlightPath.Points.Reset(PathWindowSize);
	FlightPath.Points.Add(Start - Heading * MinLegLength);
	FlightPath.Points.Add(Start);
	while (FlightPath.Points.Num() < PathWindowSize)
	{
		FlightPath.Points.Add(PickNextWaypoint());
	}
	FlightPath.LegStartTime = GetServerTime();

	ScheduleLegEnd();
}

void ADragon::AdvanceLeg()
{
	FlightPath.LegStartTime += GetLegDuration(1);
	FlightPath.Points.RemoveAt(0);
	FlightPath.Points.Add(PickNextWaypoint());

	ScheduleLegEnd();
}

void ADragon::ScheduleLegEnd()
{
	const double LegEnd = FlightPath.LegStartTime + GetLegDuration(1);
	const float Delay = FMath::Max(static_cast<float>(LegEnd - GetServerTime()), KINDA_SMALL_NUMBER);
	GetWorldTimerManager().SetTimer(LegTimerHandle, this, &ADragon::AdvanceLeg, Delay, false);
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
		const FVector Target = PatrolOrigin + FVector(Offset.X, Offset.Y, 0.0f);
		const FVector ToTarget = (Target - Last) * FVector(1.0f, 1.0f, 0.0f);
		const float Distance = ToTarget.Size();
		if (Distance > KINDA_SMALL_NUMBER)
		{
			Next = Last + ToTarget / Distance * FMath::Min(LegLength, Distance);
		}
	}

	Next.Z = PatrolOrigin.Z + FMath::FRandRange(MinAltitude, FMath::Max(MinAltitude, MaxAltitude));
	return Next;
}

double ADragon::GetServerTime() const
{
	const UWorld* World = GetWorld();
	const AGameStateBase* GameState = World->GetGameState();
	return IsValid(GameState) ? GameState->GetServerWorldTimeSeconds() : World->GetTimeSeconds();
}

float ADragon::GetLegDuration(int32 _StartIndex) const
{
	const float Length = FVector::Dist(FlightPath.Points[_StartIndex], FlightPath.Points[_StartIndex + 1]);
	return FMath::Max(Length / FlightSpeed, KINDA_SMALL_NUMBER);
}

FVector ADragon::GetWaypointVelocity(int32 _Index) const
{
	const FVector Through = FlightPath.Points[_Index + 1] - FlightPath.Points[_Index - 1];
	return Through.GetSafeNormal() * FlightSpeed;
}

bool ADragon::EvaluatePath(double _Time, FVector& _OutPosition, FVector& _OutVelocity, FVector& _OutAcceleration) const
{
	const int32 Count = FlightPath.Points.Num();
	if (Count < 4)
	{
		return false;
	}

	// Walk forward from the current leg. A leg starting at Index needs a point
	// on either side, so the last one that can be flown starts at Count - 3.
	int32 Index = 1;
	double Elapsed = FMath::Max(_Time - FlightPath.LegStartTime, 0.0);
	float Duration = GetLegDuration(Index);
	while (Elapsed > Duration && Index < Count - 3)
	{
		Elapsed -= Duration;
		++Index;
		Duration = GetLegDuration(Index);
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
	FVector Position;
	FVector Velocity;
	FVector Acceleration;
	if (!EvaluatePath(GetServerTime(), Position, Velocity, Acceleration))
	{
		return;
	}

	CurrentVelocity = Velocity;

	const float FlatSpeedSquared = Velocity.X * Velocity.X + Velocity.Y * Velocity.Y;
	const float FlatSpeed = FMath::Sqrt(FlatSpeedSquared);
	if (FlatSpeed < KINDA_SMALL_NUMBER)
	{
		SetActorLocation(Position);
		return;
	}

	const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(Velocity.Y, Velocity.X));
	const float Pitch = FMath::Clamp(FMath::RadiansToDegrees(FMath::Atan2(Velocity.Z, FlatSpeed)), -MaxPitchAngle, MaxPitchAngle);

	// Rate of change of heading, positive turning right. The bank a flyer needs
	// for that turn satisfies tan(roll) = speed * yawRate / g.
	const float YawRate = (Velocity.X * Acceleration.Y - Velocity.Y * Acceleration.X) / FlatSpeedSquared;
	const float TargetBank = FMath::Clamp(FMath::RadiansToDegrees(FMath::Atan(FlatSpeed * YawRate / BankGravity)), -MaxBankAngle, MaxBankAngle);
	CurrentBankAngle = FMath::FInterpTo(CurrentBankAngle, TargetBank, _DeltaSeconds, BankInterpSpeed);

	SetActorLocationAndRotation(Position, FRotator(Pitch, Yaw, CurrentBankAngle));
}
