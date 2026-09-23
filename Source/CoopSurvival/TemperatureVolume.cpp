// Fill out your copyright notice in the Description page of Project Settings.


#include "TemperatureVolume.h"

#include "Components/BrushComponent.h"

ATemperatureVolume::ATemperatureVolume(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	// The brush keeps the query body AVolume builds for it, because the point
	// test that answers "is this player inside" is measured off that body. Only
	// the overlap events go: membership is asked for once per warmth search
	// rather than pushed, so nothing subscribes to them.
	GetBrushComponent()->SetGenerateOverlapEvents(false);

	// Distinguishes these from the other volume types in the level, which all
	// share the default purple
	bColored = true;
	BrushColor = FColor(120, 190, 255, 255);
}

bool ATemperatureVolume::Outranks(const ATemperatureVolume& _Other) const
{
	if (Priority != _Other.Priority) { return Priority > _Other.Priority; }

	// Smaller wins at equal priority, so a hut dropped inside a valley-wide
	// volume takes over without the level having to keep a priority order in
	// its head. Volumes of the same size overlapping at the same priority are
	// the one case left undecided, and two of those are interchangeable anyway.
	return GetBoundsVolume() < _Other.GetBoundsVolume();
}

double ATemperatureVolume::GetBoundsVolume() const
{
	return GetBounds().GetBox().GetVolume();
}
