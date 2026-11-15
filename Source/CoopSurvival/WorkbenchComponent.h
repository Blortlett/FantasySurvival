// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"

#include "WorkbenchComponent.generated.h"

/**
 * Makes its actor a workbench: recipes with a WorkbenchLevel of 1 to 3 can only
 * be queued by a player within Radius of a workbench of at least that level.
 *
 * A component rather than an AWorkbench class, for the same reason as
 * UDeployableComponent: an actor becomes a workbench by carrying it, whatever
 * else it already is.
 *
 * Registers with UBuildingSubsystem on every machine. The server reads the
 * registry to refuse a craft; the owning client reads it to dim the recipes it
 * cannot make where it stands. Level and Radius are class defaults, so neither
 * replicates and every machine agrees on them.
 */
UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class COOPSURVIVAL_API UWorkbenchComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UWorkbenchComponent();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type _Reason) override;

	// Whether a player standing at the point is close enough to use this bench.
	// Full 3D distance, so a bench on the floor above only counts when it is
	// genuinely close.
	bool CoversLocation(const FVector& _Location) const;

	int32 GetLevel() const { return Level; }

	float GetRadius() const { return Radius; }

	// The highest workbench level a recipe can ask for
	static constexpr int32 MaxLevel = 3;

protected:
	// Satisfies recipes of this level and below
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Workbench", meta = (ClampMin = "1", ClampMax = "3"))
	int32 Level = 1;

	// How far from the bench a player may stand and still craft at it, in uu
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Workbench", meta = (ClampMin = "0.0", Units = "cm"))
	float Radius = 500.0f;
};
