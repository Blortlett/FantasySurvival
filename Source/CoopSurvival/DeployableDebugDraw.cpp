// Fill out your copyright notice in the Description page of Project Settings.


#include "DeployableDebugDraw.h"

#include "BuildingTypes.h"
#include "DeployableAsset.h"
#include "DeployableComponent.h"
#include "HealthComponent.h"
#include "PlacementComponent.h"

#include "DrawDebugHelpers.h"
#include "EngineUtils.h"

#if ENABLE_DRAW_DEBUG

// Everything, helpers included, inside the named namespace rather than in an
// anonymous one beside it.
//
// A unity build stitches this file into one translation unit with
// BuildingDebugDraw.cpp, which reaches for the same words — DrawLabel,
// DrawGhost, ClearanceColour, CVarDebugDraw — in an anonymous namespace of its
// own, and two anonymous namespaces in one translation unit are the same
// namespace. Pulling those names into a namespace of their own is not enough on
// its own either: a using-directive for it would bring them into the global
// scope the other file's names already occupy, and every shared name would be
// ambiguous instead of redefined. Declaring them here means lookup from inside
// this namespace finds them and stops before it ever reaches the other file's.
namespace DeployableDebug
{
	TAutoConsoleVariable<int32> CVarDebugDraw(
		TEXT("deployable.DebugDraw"),
		0,
		TEXT("Draw the footprint, clearance and mesh bounds of the deployables around the player.\n")
		TEXT("  0: off\n")
		TEXT("  1: on"),
		ECVF_Default);

	TAutoConsoleVariable<float> CVarDebugDrawDistance(
		TEXT("deployable.DebugDrawDistance"),
		1500.0f,
		TEXT("How far from the player a deployable is still drawn, in centimetres."),
		ECVF_Default);

	TAutoConsoleVariable<int32> CVarDebugDrawLabels(
		TEXT("deployable.DebugDrawLabels"),
		1,
		TEXT("Label each deployable with the extents it was authored with."),
		ECVF_Default);

	TAutoConsoleVariable<int32> CVarDebugDrawFootprint(
		TEXT("deployable.DebugDrawFootprint"),
		1,
		TEXT("Draw the footprint rectangle and the nine points the ground is sampled at."),
		ECVF_Default);

	TAutoConsoleVariable<int32> CVarDebugDrawClearance(
		TEXT("deployable.DebugDrawClearance"),
		1,
		TEXT("Draw the box ClearanceExtent describes. Nothing on the deployable path reads it yet."),
		ECVF_Default);

	TAutoConsoleVariable<int32> CVarDebugDrawBounds(
		TEXT("deployable.DebugDrawBounds"),
		1,
		TEXT("Draw the deployable's own mesh bounds, labelled with the half-extent that would match it."),
		ECVF_Default);

	constexpr float Lifetime = 0.0f;
	constexpr float LineThickness = 2.0f;
	constexpr float OriginRadius = 10.0f;
	constexpr float SampleRadius = 7.0f;
	constexpr float AxisLength = 40.0f;

	constexpr float LabelHeight = 22.0f;
	constexpr float LabelLineHeight = 16.0f;

	// A rectangle is a box that has to be given some thickness to be drawn at
	// all. Thin enough to read as the ground plane it stands for.
	constexpr float FootprintPlateHalfHeight = 1.0f;

	// From a different family to BuildingDebug's greens and ambers, so a session
	// with both toggles on can still be read
	const FColor OriginColour = FColor(120, 220, 255);
	const FColor FootprintColour = FColor(255, 120, 200);
	const FColor SampleColour = FColor(255, 190, 230);
	const FColor ClearanceColour = FColor(150, 120, 255);
	const FColor BoundsColour = FColor(120, 255, 200);
	const FColor GhostColour = FColor(255, 240, 120);
	const FColor RefusedColour = FColor(235, 60, 60);
	const FColor SupportedColour = FColor(80, 230, 130);

	// The nine points UBuildingSubsystem::SampleFootprintSupport probes, as
	// multiples of FootprintExtent and in the same order: the centre, the four
	// corners, then the four edge midpoints.
	const FVector2D SampleFactors[FootprintSampleCount] = {
		FVector2D(0.0, 0.0),
		FVector2D(-1.0, -1.0), FVector2D(1.0, -1.0), FVector2D(1.0, 1.0), FVector2D(-1.0, 1.0),
		FVector2D(1.0, 0.0), FVector2D(-1.0, 0.0), FVector2D(0.0, 1.0), FVector2D(0.0, -1.0)
	};

	FString DescribeSurfaces(EPlaceableSurface _Surfaces)
	{
		TArray<FString> Names;
		if (EnumHasAnyFlags(_Surfaces, EPlaceableSurface::Landscape)) { Names.Add(TEXT("ground")); }
		if (EnumHasAnyFlags(_Surfaces, EPlaceableSurface::BuildingPiece)) { Names.Add(TEXT("pieces")); }

		return Names.Num() > 0 ? FString::Join(Names, TEXT(" + ")) : FString(TEXT("<nothing>"));
	}

	void DrawLabel(const UWorld* _World, const FVector& _Location, const FString& _Text, const FColor& _Colour,
	               int32 _Slot)
	{
		if (CVarDebugDrawLabels.GetValueOnGameThread() == 0) { return; }

		const FVector Offset(0.0f, 0.0f, LabelHeight + _Slot * LabelLineHeight);
		DrawDebugString(_World, _Location + Offset, _Text, nullptr, _Colour, Lifetime, true);
	}

	/**
	 * The rectangle the ground is sampled in, and the points it is sampled at.
	 *
	 * FootprintExtent is a half-extent, so a value typed as the deployable's full
	 * width describes a rectangle twice as wide as the art. The corner samples
	 * then land a whole bed's width away from the bed, find whatever is out
	 * there, and the placement is refused over ground the player can see nothing
	 * wrong with. Drawn at the origin's own height, which is where the sampler
	 * starts each of its columns.
	 */
	void DrawFootprint(const UWorld* _World, const FTransform& _Transform, const FVector2D& _Extent,
	                   const FColor& _Colour)
	{
		if (CVarDebugDrawFootprint.GetValueOnGameThread() == 0) { return; }

		const FVector Origin = _Transform.GetLocation();

		DrawDebugBox(_World, Origin,
		             FVector(_Extent.X, _Extent.Y, FootprintPlateHalfHeight),
		             _Transform.GetRotation(), _Colour, false, Lifetime, 0, LineThickness);

		for (const FVector2D& Factor : SampleFactors)
		{
			const FVector Local(Factor.X * _Extent.X, Factor.Y * _Extent.Y, 0.0);
			const FVector Sample = Origin + _Transform.GetRotation().RotateVector(Local);

			DrawDebugPoint(_World, Sample, SampleRadius, SampleColour, false, Lifetime);
		}

		DrawLabel(_World, Origin, FString::Printf(TEXT("footprint half (%.0f, %.0f)"), _Extent.X, _Extent.Y),
		          _Colour, 1);
	}

	/**
	 * The box ClearanceExtent describes.
	 *
	 * Drawn, and labelled as unread, because nothing on the deployable path
	 * consults it: the solve samples the ground, checks the slope and stands the
	 * thing at GroundMaxZ, and neither that nor ServerValidateDeployableGround
	 * tests this box against anything. What keeps a deployable out of a building
	 * piece is its collision, found by the piece's own clearance overlap.
	 *
	 * Saying so on the label is the point. The field is inherited from
	 * UPlaceableAsset and shows up in every deployable's details panel, so
	 * without this it is a number that looks authoritative and can be tuned for
	 * an afternoon to no effect.
	 */
	void DrawClearance(const UWorld* _World, const FTransform& _Transform, const FVector& _Extent)
	{
		if (CVarDebugDrawClearance.GetValueOnGameThread() == 0) { return; }

		DrawDebugBox(_World, _Transform.GetLocation(), _Extent, _Transform.GetRotation(), ClearanceColour, false,
		             Lifetime, 0, LineThickness * 0.5f);

		DrawLabel(_World, _Transform.GetLocation(),
		          FString::Printf(TEXT("clearance (%.0f, %.0f, %.0f)  [unread on this path]"),
		                          _Extent.X, _Extent.Y, _Extent.Z),
		          ClearanceColour, 2);
	}

	/**
	 * What the art actually occupies, and the numbers that would match it.
	 *
	 * The half-extent of the bounds is what FootprintExtent wants, give or take
	 * how much of the mesh should be allowed to overhang the ground it samples,
	 * so this is the line to read while authoring. The height above the origin is
	 * on the same label because it is the other measurement a deployable needs —
	 * for a bed it is where the RespawnPoint belongs.
	 */
	void DrawBounds(const UWorld* _World, const AActor* _Actor)
	{
		if (CVarDebugDrawBounds.GetValueOnGameThread() == 0) { return; }

		// Non-colliding components included: the art is what is being measured,
		// whether or not it is the part that blocks.
		const FBox Bounds = _Actor->GetComponentsBoundingBox(true);
		if (!Bounds.IsValid) { return; }

		const FVector Extent = Bounds.GetExtent();
		const float HeightAboveOrigin = static_cast<float>(Bounds.Max.Z - _Actor->GetActorLocation().Z);

		DrawDebugBox(_World, Bounds.GetCenter(), Extent, FQuat::Identity, BoundsColour, false, Lifetime, 0,
		             LineThickness * 0.5f);

		// The box is axis-aligned, so a deployable standing at an angle reads
		// wider than it is. Called out on the label rather than rotated into the
		// actor's frame, because the number that can be typed straight into the
		// asset is the one measured at yaw zero.
		const bool bYawed = !FMath::IsNearlyZero(_Actor->GetActorRotation().Yaw, 1.0f);

		DrawLabel(_World, _Actor->GetActorLocation(),
		          FString::Printf(TEXT("mesh half (%.0f, %.0f, %.0f)  top %.0f above origin%s"),
		                          Extent.X, Extent.Y, Extent.Z, HeightAboveOrigin,
		                          bYawed ? TEXT("  (yawed, so XY reads wide)") : TEXT("")),
		          BoundsColour, 3);
	}

	// One deployable standing in the world
	void DrawPlaced(const UWorld* _World, const AActor* _Actor, const UDeployableComponent* _Deployable)
	{
		const UDeployableAsset* Asset = _Deployable->GetAsset();
		if (Asset == nullptr) { return; }

		const FTransform Transform = _Actor->GetActorTransform();
		const FVector Origin = Transform.GetLocation();

		// The placed origin, which is the ground the thing stands on rather than
		// the middle of its mesh. Everything else here is measured about this
		// point, and art whose pivot is somewhere else is the usual reason a
		// footprint looks off-centre.
		DrawDebugPoint(_World, Origin, OriginRadius, OriginColour, false, Lifetime);
		DrawDebugCoordinateSystem(_World, Origin, Transform.Rotator(), AxisLength, false, Lifetime, 0, LineThickness);

		// Non-const, since UHealthComponent::GetHealth is not a const accessor.
		// Read from the actor rather than from the deployable's record, so the
		// draw says the same thing on a client as on the server.
		UHealthComponent* Health = _Actor->FindComponentByClass<UHealthComponent>();
		const FString HealthText = Health != nullptr
			                           ? FString::Printf(TEXT("  %.0f/%.0f hp"), Health->GetHealth(),
			                                             Health->GetMaxHealth())
			                           : FString(TEXT("  indestructible"));

		DrawLabel(_World, Origin,
		          FString::Printf(TEXT("%s  stands on %s%s"), *Asset->GetName(),
		                          *DescribeSurfaces(Asset->GetAllowedSurfaces()), *HealthText),
		          OriginColour, 0);

		DrawFootprint(_World, Transform, Asset->FootprintExtent, FootprintColour);
		DrawClearance(_World, Transform, Asset->ClearanceExtent);
		DrawBounds(_World, _Actor);
	}

	/**
	 * The deployable about to be placed, and the ground the solve read under it.
	 *
	 * The samples here are the traced points rather than the flat ring
	 * DrawFootprint lays out, so the two together show what was asked for and
	 * where it landed: a column that has dropped away from the rectangle is one
	 * that found a hole, and that single sample is what refused the placement.
	 */
	void DrawGhost(const UWorld* _World, const UDeployableAsset* _Asset, const FPlacementSolution& _Solution)
	{
		const FTransform Transform = _Solution.bValid ? _Solution.Transform : _Solution.FallbackTransform;
		const FVector Origin = Transform.GetLocation();
		const FColor& Colour = _Solution.bValid ? GhostColour : RefusedColour;

		DrawDebugPoint(_World, Origin, OriginRadius * 1.5f, Colour, false, Lifetime);
		DrawDebugCoordinateSystem(_World, Origin, Transform.Rotator(), AxisLength, false, Lifetime, 0, LineThickness);

		DrawLabel(_World, Origin,
		          FString::Printf(TEXT("ghost  %s  %s"), *_Asset->GetName(),
		                          _Solution.bValid ? TEXT("[will place]") : TEXT("[refused]")),
		          Colour, 0);

		DrawFootprint(_World, Transform, _Asset->FootprintExtent, Colour);
		DrawClearance(_World, Transform, _Asset->ClearanceExtent);

		// The mesh the player is looking at sits at this offset from the origin
		// the extents are measured about, so an offset ghost is another way for a
		// correct footprint to look wrong.
		if (!_Asset->MeshOffset.Equals(FTransform::Identity))
		{
			const FVector OffsetLocation = _Asset->MeshOffset.GetLocation();
			DrawLabel(_World, Origin,
			          FString::Printf(TEXT("mesh offset (%.0f, %.0f, %.0f)"), OffsetLocation.X, OffsetLocation.Y,
			                          OffsetLocation.Z),
			          Colour, 5);
		}

		const FFootprintSupport& Support = _Solution.Support;
		if (Support.Samples.Num() == 0)
		{
			// Two different problems with one appearance. Aiming at the sky
			// samples no ground because there was nothing to sample; a column
			// finding nothing means the footprint reaches somewhere the
			// deployable cannot stand, and the fix for that is the extent rather
			// than where the player is looking.
			DrawLabel(_World, Origin,
			          _Solution.bAimHitSurface
				          ? TEXT("a footprint column found no ground it can stand on")
				          : TEXT("aim ray hit nothing"),
			          RefusedColour, 4);
			return;
		}

		for (const FVector& Sample : Support.Samples)
		{
			DrawDebugPoint(_World, Sample, SampleRadius * 1.4f, SupportedColour, false, Lifetime);

			// Up to the plane the deployable will rest on, so a sample that found
			// ground well below the others shows as a long spur
			DrawDebugLine(_World, Sample, FVector(Sample.X, Sample.Y, Support.GroundMaxZ), SupportedColour, false,
			              Lifetime, 0, LineThickness * 0.5f);
		}

		const bool bTooSteep = Support.SlopeDegrees > _Asset->MaxGroundSlopeDegrees;

		DrawLabel(_World, Origin,
		          FString::Printf(TEXT("ground %.0f..%.0f  rests at %.0f  slope %.1f/%.1f%s"),
		                          Support.GroundMinZ, Support.GroundMaxZ, Support.GroundMaxZ,
		                          Support.SlopeDegrees, _Asset->MaxGroundSlopeDegrees,
		                          bTooSteep ? TEXT("  [too steep]") : TEXT("")),
		          bTooSteep ? RefusedColour : SupportedColour, 4);
	}
	bool IsEnabled()
	{
		return CVarDebugDraw.GetValueOnGameThread() != 0;
	}

	void Draw(const UPlacementComponent* _Placement)
	{
		if (_Placement == nullptr || !IsEnabled()) { return; }

		UWorld* World = _Placement->GetWorld();
		const AActor* Owner = _Placement->GetOwner();
		if (World == nullptr || Owner == nullptr) { return; }

		const FVector ViewLocation = Owner->GetActorLocation();
		const float Radius = CVarDebugDrawDistance.GetValueOnGameThread();
		const float RadiusSq = Radius * Radius;

		// Every actor rather than a class iterator, because an actor is a
		// deployable by carrying a component and may be anything otherwise — the
		// campfire is an AInteractableContainer and a bed is a plain AActor. The
		// distance test comes first, so the component lookup runs only for the
		// handful nearby.
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			const AActor* Actor = *It;
			if (!IsValid(Actor)) { continue; }

			if (FVector::DistSquared(Actor->GetActorLocation(), ViewLocation) > RadiusSq) { continue; }

			if (const UDeployableComponent* Deployable = Actor->FindComponentByClass<UDeployableComponent>())
			{
				DrawPlaced(World, Actor, Deployable);
			}
		}

		if (const UDeployableAsset* Selected = _Placement->GetSelectedDeployable())
		{
			DrawGhost(World, Selected, _Placement->GetSolution());
		}
	}
}

#else // ENABLE_DRAW_DEBUG

namespace DeployableDebug
{
	bool IsEnabled() { return false; }

	void Draw(const UPlacementComponent*) {}
}

#endif // ENABLE_DRAW_DEBUG
