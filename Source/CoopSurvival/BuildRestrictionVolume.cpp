// Fill out your copyright notice in the Description page of Project Settings.


#include "BuildRestrictionVolume.h"

#include "BuildingSubsystem.h"

#include "Components/BrushComponent.h"
#include "Engine/World.h"

ABuildRestrictionVolume::ABuildRestrictionVolume(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	// The brush keeps the query body AVolume builds for it, because the point
	// test behind EncompassesPoint is measured off that body. Membership is asked
	// for by the privilege query rather than pushed, so overlap events go.
	GetBrushComponent()->SetGenerateOverlapEvents(false);

	// Red, to stand apart from the other volume types in the level
	bColored = true;
	BrushColor = FColor(255, 80, 60, 255);
}

void ABuildRestrictionVolume::BeginPlay()
{
	Super::BeginPlay();

	// On every machine, as ward stones do, so clients answer privilege locally
	if (UBuildingSubsystem* Subsystem = GetWorld()->GetSubsystem<UBuildingSubsystem>())
	{
		Subsystem->RegisterRestrictionVolume(this);
	}
}

void ABuildRestrictionVolume::EndPlay(const EEndPlayReason::Type _Reason)
{
	if (UBuildingSubsystem* Subsystem = GetWorld()->GetSubsystem<UBuildingSubsystem>())
	{
		Subsystem->UnregisterRestrictionVolume(this);
	}

	Super::EndPlay(_Reason);
}
