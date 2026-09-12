// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "BarrierHighlightManager.generated.h"

class UMaterialInterface;
class UMaterialParameterCollection;
class UStaticMesh;
class UStaticMeshComponent;

/**
 * Makes the prototype's invisible walls visible, but only the patch of wall the
 * player is standing next to.
 *
 * A BlockingVolume carries nothing but a BrushComponent, which does not render
 * at runtime, so there is no surface to put a material on. This actor supplies
 * one: at BeginPlay it walks every BlockingVolume in the level and spawns a box
 * mesh matched to that volume's brush, collisionless and shadowless, wearing
 * BarrierMaterial. The volumes themselves are left completely alone — they keep
 * doing the blocking, and moving one in the editor moves its box with it next
 * time the level runs.
 *
 * The glow is per-pixel and lives entirely in the material. This actor's only
 * job each frame is to push the local view location into ParameterCollection;
 * the material takes the distance from that point to each pixel's world
 * position and fades red in over HighlightRadius. That is what makes a hotspot
 * on the wall nearest the player rather than the whole wall lighting up.
 *
 * Purely cosmetic and purely local. Nothing here replicates: a parameter
 * collection lives on the UWorld, every machine has its own, and each one is
 * driven by whoever is playing on it. So each player sees the walls glow around
 * themselves and nobody sees anybody else's.
 */
UCLASS()
class COOPSURVIVAL_API ABarrierHighlightManager : public AActor
{
	GENERATED_BODY()

public:
	ABarrierHighlightManager();

	virtual void BeginPlay() override;
	virtual void Tick(float _DeltaTime) override;

protected:
	//
	// Setup — the two assets this cannot work without, plus what to wrap
	//

	// The collection the material reads the player's position out of. Must be
	// the same one M_BarrierProximity samples, or the walls never light.
	UPROPERTY(EditAnywhere, Category = "Barrier|Setup")
	TObjectPtr<UMaterialParameterCollection> ParameterCollection;

	// Translucent, unlit and two sided — two sided because the player is on the
	// inside of the box and a cube's faces point out.
	UPROPERTY(EditAnywhere, Category = "Barrier|Setup")
	TObjectPtr<UMaterialInterface> BarrierMaterial;

	// The shape each volume's box is cut from. Defaults to the engine cube; any
	// box-shaped mesh works, since the fit is worked out from the mesh's own
	// bounds rather than assumed.
	UPROPERTY(EditAnywhere, Category = "Barrier|Setup")
	TObjectPtr<UStaticMesh> BarrierMesh;

	// Left empty, every BlockingVolume in the level gets a box. Set it, and only
	// volumes carrying that actor tag do — which is how a volume that blocks
	// something other than the play area opts out.
	UPROPERTY(EditAnywhere, Category = "Barrier|Setup")
	FName VolumeTag;

	//
	// Tuning — pushed to the collection every frame, so these can be dragged
	// during play and the walls answer immediately
	//

	// How far from the player the glow reaches, in world units. Also what the
	// culling is measured against.
	UPROPERTY(EditAnywhere, Category = "Barrier|Tuning", meta = (ClampMin = "1.0"))
	float HighlightRadius = 300.0f;

	// Opacity at the very centre of the hotspot. The wall is meant to read as a
	// warning, not as a solid surface, so this wants to stay well under 1.
	UPROPERTY(EditAnywhere, Category = "Barrier|Tuning", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float MaxOpacity = 0.45f;

	// Shapes the fade across the radius. 1 is a linear ramp; higher pulls the
	// glow into a tighter core with a longer, fainter tail.
	UPROPERTY(EditAnywhere, Category = "Barrier|Tuning", meta = (ClampMin = "0.1"))
	float FalloffPower = 2.0f;

	UPROPERTY(EditAnywhere, Category = "Barrier|Tuning")
	FLinearColor BarrierColor = FLinearColor(1.0f, 0.04f, 0.04f, 1.0f);

	// Multiplies the emissive only. Above 1 the glow blooms, which is most of
	// what sells it as a field rather than a decal.
	UPROPERTY(EditAnywhere, Category = "Barrier|Tuning", meta = (ClampMin = "0.0"))
	float EmissiveBoost = 4.0f;

	// How far past HighlightRadius a box keeps being drawn. Anything beyond it
	// is hidden outright, because a wall whose falloff has already reached zero
	// is a translucent surface being shaded to produce nothing.
	UPROPERTY(EditAnywhere, Category = "Barrier|Tuning", meta = (ClampMin = "0.0"))
	float CullPadding = 200.0f;

private:
	// One box per wrapped volume, built at BeginPlay and never moved after
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> BarrierMeshes;

	// Walks the level's BlockingVolumes and fills BarrierMeshes
	void BuildBarrierMeshes();

	// Fits one box to one volume's brush, in world space
	void AddBarrierMesh(const class ABlockingVolume* _Volume);

	// The camera position on this machine, or a point far enough outside the
	// level to leave every wall dark when there is nobody to read one from.
	FVector GetLocalViewLocation() const;

	void PushMaterialParameters(const FVector& _ViewLocation);

	// Hides the boxes whose falloff has already bottomed out
	void UpdateBarrierVisibility(const FVector& _ViewLocation);

	void ValidateSetup() const;
};
