// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Volume.h"

#include "TemperatureVolume.generated.h"

/**
 * A region that holds a body at its own temperature instead of the world's.
 *
 * Read by UVitalsComponent, which swaps its AmbientTemperature for this
 * volume's while a player stands inside. It replaces the ambient rather than
 * competing with it, so an ice cave can sit below the open world's floor as
 * easily as a shelter can sit above it. Campfires are weighed afterwards
 * against whatever the volume settled on, and the warmest of the two wins — a
 * lit fire still rescues a player standing in the cold volume, and a volume
 * warmer than any fire is left alone.
 *
 * Nothing here replicates and nothing is stored per player. The volume is a
 * level actor loaded on every machine, and only the server ever reads it,
 * because only the server runs the vitals tick that asks.
 */
UCLASS()
class COOPSURVIVAL_API ATemperatureVolume : public AVolume
{
	GENERATED_BODY()

public:
	ATemperatureVolume(const FObjectInitializer& ObjectInitializer);

	// The temperature a body settles at inside this volume
	UFUNCTION(BlueprintPure, Category = "Temperature")
	float GetTemperature() const { return Temperature; }

	// Which of two volumes covering the same spot decides the temperature there
	bool Outranks(const ATemperatureVolume& _Other) const;

protected:
	// In the same degrees UVitalsComponent carries. Free to sit either side of
	// the component's AmbientTemperature.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Temperature")
	float Temperature = -15.0f;

	// Decides between volumes a player is standing in at once; higher wins.
	// Volumes that never overlap can all leave this at zero.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Temperature")
	int32 Priority = 0;

	// The size of the box this volume's brush fits in, which settles overlaps
	// at equal priority
	double GetBoundsVolume() const;
};
