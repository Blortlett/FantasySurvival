// Fill out your copyright notice in the Description page of Project Settings.

#include "WorkbenchComponent.h"

#include "BuildingSubsystem.h"
#include "GameFramework/Actor.h"

UWorkbenchComponent::UWorkbenchComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UWorkbenchComponent::BeginPlay()
{
	Super::BeginPlay();

	if (UBuildingSubsystem* Subsystem = GetWorld()->GetSubsystem<UBuildingSubsystem>())
	{
		Subsystem->RegisterWorkbench(this);
	}
}

void UWorkbenchComponent::EndPlay(const EEndPlayReason::Type _Reason)
{
	if (UWorld* World = GetWorld())
	{
		if (UBuildingSubsystem* Subsystem = World->GetSubsystem<UBuildingSubsystem>())
		{
			Subsystem->UnregisterWorkbench(this);
		}
	}

	Super::EndPlay(_Reason);
}

bool UWorkbenchComponent::CoversLocation(const FVector& _Location) const
{
	const AActor* Owner = GetOwner();
	if (Owner == nullptr) { return false; }

	return FVector::DistSquared(Owner->GetActorLocation(), _Location) <= FMath::Square(Radius);
}
