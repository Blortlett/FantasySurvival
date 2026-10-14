// Fill out your copyright notice in the Description page of Project Settings.


#include "BuildingDebugDraw.h"

#include "BuildingPiece.h"
#include "BuildingPieceAsset.h"
#include "BuildingSettings.h"
#include "BuildingSubsystem.h"
#include "BuildingTypes.h"
#include "PlacementComponent.h"

#include "DrawDebugHelpers.h"
#include "EngineUtils.h"

#if ENABLE_DRAW_DEBUG

namespace
{
	TAutoConsoleVariable<int32> CVarDebugDraw(
		TEXT("building.DebugDraw"),
		0,
		TEXT("Draw the sockets and mounts of the building pieces around the player.\n")
		TEXT("  0: off\n")
		TEXT("  1: on"),
		ECVF_Default);

	TAutoConsoleVariable<float> CVarDebugDrawDistance(
		TEXT("building.DebugDrawDistance"),
		1500.0f,
		TEXT("How far from the player a piece is still drawn, in centimetres."),
		ECVF_Default);

	TAutoConsoleVariable<int32> CVarDebugDrawLabels(
		TEXT("building.DebugDrawLabels"),
		1,
		TEXT("Label each frame with its index, type and the local transform it was authored with."),
		ECVF_Default);

	TAutoConsoleVariable<int32> CVarDebugDrawClearance(
		TEXT("building.DebugDrawClearance"),
		1,
		TEXT("Draw the box the placement clearance test uses, from the piece's ClearanceExtent."),
		ECVF_Default);

	TAutoConsoleVariable<int32> CVarDebugDrawFootprint(
		TEXT("building.DebugDrawFootprint"),
		0,
		TEXT("Draw the ground samples under a free-placed piece and the depth window they allow."),
		ECVF_Default);

	TAutoConsoleVariable<int32> CVarDebugDrawSupport(
		TEXT("building.DebugDrawSupport"),
		0,
		TEXT("Draw every edge a piece leans on, labelled with what that joint costs."),
		ECVF_Default);

	// Long enough to read the direction of at arm's length, short enough that a
	// foundation's four edges do not become a ball of lines
	constexpr float ForwardAxisLength = 70.0f;
	constexpr float SideAxisLength = 30.0f;
	constexpr float ArrowHeadSize = 12.0f;
	constexpr float LineThickness = 2.0f;
	constexpr float OriginRadius = 8.0f;

	// Clear of the arrow head, so a label does not sit on the line it names
	constexpr float LabelHeight = 22.0f;

	// A foundation edge deliberately stacks several frames on one point — the
	// socket a wall stands on, the socket the next foundation joins to, and the
	// mount that took one of them. Drawn as authored they would be one arrow and
	// one unreadable pile of text, so each frame on a piece is given its own
	// line of label and an arrow a little shorter than the one before it. The
	// origin and the direction stay exact, which is what is being aligned.
	constexpr float LabelLineHeight = 16.0f;
	constexpr float StackedArrowStep = 9.0f;
	constexpr float MinArrowLength = 25.0f;

	// One frame. The whole pass runs again next tick, and the debug text list
	// draws a zero-duration entry once before dropping it.
	constexpr float Lifetime = 0.0f;

	const FColor PieceOriginColour = FColor(200, 200, 200);
	const FColor SocketFreeColour = FColor(40, 220, 40);
	const FColor SocketClaimedColour = FColor(220, 40, 40);
	const FColor SocketUnknownColour = FColor(220, 200, 40);
	const FColor MountColour = FColor(40, 180, 220);
	const FColor MountInUseColour = FColor(40, 90, 255);
	const FColor GhostColour = FColor(230, 70, 230);
	const FColor GhostSocketColour = FColor(120, 90, 120);
	const FColor ActiveSnapColour = FColor(255, 150, 20);
	const FColor ClearanceColour = FColor(210, 160, 60);
	const FColor SupportingColour = FColor(60, 230, 130);
	const FColor FootprintSampleColour = FColor(240, 220, 90);
	const FColor FootprintWindowColour = FColor(90, 200, 240);
	const FColor CarriesNothingColour = FColor(110, 110, 110);

	// The tail of a Build.Socket.* tag. The prefix is the same on every socket
	// in the world and only costs reading room.
	FString ShortTagName(const FGameplayTag& _Tag)
	{
		if (!_Tag.IsValid()) { return TEXT("<none>"); }

		FString Name = _Tag.GetTagName().ToString();
		Name.RemoveFromStart(TEXT("Build.Socket."));
		return Name;
	}

	FString ShortTagNames(const FGameplayTagContainer& _Tags)
	{
		if (_Tags.IsEmpty()) { return TEXT("<nothing>"); }

		TArray<FString> Names;
		for (const FGameplayTag& Tag : _Tags)
		{
			Names.Add(ShortTagName(Tag));
		}
		return FString::Join(Names, TEXT(", "));
	}

	// The authored numbers, in the form they are typed into the asset, so a
	// frame in the world can be matched to the field that put it there
	FString DescribeLocal(const FTransform& _Local)
	{
		const FVector Location = _Local.GetLocation();
		const float Yaw = _Local.Rotator().Yaw;
		return FString::Printf(TEXT("(%.0f, %.0f, %.0f) yaw %.0f"), Location.X, Location.Y, Location.Z, Yaw);
	}

	void DrawLabel(const UWorld* _World, const FVector& _Location, const FString& _Text, const FColor& _Colour,
	               int32 _Slot)
	{
		if (CVarDebugDrawLabels.GetValueOnGameThread() == 0) { return; }

		const FVector Offset(0.0f, 0.0f, LabelHeight + _Slot * LabelLineHeight);
		DrawDebugString(_World, _Location + Offset, _Text, nullptr, _Colour, Lifetime, true);
	}

	/**
	 * One connection frame.
	 *
	 * The +X arrow carries the colour, because +X is the axis the convention is
	 * about: a socket's points out of the piece that owns it, and a mount's
	 * points back into the socket it will mate with. Y and Z are drawn thin and
	 * in fixed colours, only so the frame can be told apart from a bare
	 * direction.
	 */
	void DrawFrame(const UWorld* _World, const FTransform& _Transform, const FColor& _Colour, float _Thickness,
	               float _ForwardLength)
	{
		const FVector Origin = _Transform.GetLocation();

		DrawDebugDirectionalArrow(_World, Origin, Origin + _Transform.GetUnitAxis(EAxis::X) * _ForwardLength,
		                          ArrowHeadSize, _Colour, false, Lifetime, 0, _Thickness);

		DrawDebugLine(_World, Origin, Origin + _Transform.GetUnitAxis(EAxis::Y) * SideAxisLength,
		              FColor::Green, false, Lifetime, 0, _Thickness * 0.5f);

		DrawDebugLine(_World, Origin, Origin + _Transform.GetUnitAxis(EAxis::Z) * SideAxisLength,
		              FColor::Blue, false, Lifetime, 0, _Thickness * 0.5f);

		DrawDebugPoint(_World, Origin, OriginRadius, _Colour, false, Lifetime);
	}

	/**
	 * The box the placement clearance test works in.
	 *
	 * ClearanceExtent is a half-extent centred on the piece's origin, so a value
	 * that reads like the piece's full size describes a box twice as wide as the
	 * piece. That has no appearance of its own — it shows up only as placements
	 * being declined where they look legal — which is the reason to draw it.
	 */
	void DrawClearance(const UWorld* _World, const FTransform& _Transform, const UBuildingPieceAsset* _Asset,
	                   const FColor& _Colour)
	{
		if (CVarDebugDrawClearance.GetValueOnGameThread() == 0) { return; }

		const FVector& Extent = _Asset->ClearanceExtent;

		// A slab is tested by its inset outline against other slabs, so that is
		// what is drawn: the outline at the top and bottom of its height, joined
		// at the corners. The box still applies against walls, so draw it as well.
		FVector2D Polygon[MaxFootprintPoints];
		const int32 NumPoints = _Asset->GetFootprintPolygon(
			_Transform, UBuildingSettings::Get().FootprintOverlapInset, Polygon);

		// A slope is drawn as the surface it is tested by, each corner raised by
		// how far along the run it lies
		if (_Asset->FootprintShape == EBuildFootprintShape::Slope && _Asset->FootprintExtent.X > 0.0)
		{
			FVector Corners[MaxFootprintPoints];
			for (int32 Index = 0; Index < NumPoints; ++Index)
			{
				const FVector Local = _Transform.InverseTransformPosition(FVector(Polygon[Index], 0.0));
				const double Along = (Local.X + _Asset->FootprintExtent.X) / (2.0 * _Asset->FootprintExtent.X);
				Corners[Index] = _Transform.TransformPosition(
					FVector(Local.X, Local.Y, Along * _Asset->PieceHeight));
			}

			for (int32 Index = 0; Index < NumPoints; ++Index)
			{
				DrawDebugLine(_World, Corners[Index], Corners[(Index + 1) % NumPoints], _Colour, false, Lifetime, 0,
				              LineThickness);
			}
		}

		const double Bottom = _Transform.GetLocation().Z - Extent.Z;
		const double Top = _Transform.GetLocation().Z + Extent.Z;
		for (int32 Index = 0; Index < NumPoints && _Asset->FootprintShape != EBuildFootprintShape::Slope; ++Index)
		{
			const FVector2D& From = Polygon[Index];
			const FVector2D& To = Polygon[(Index + 1) % NumPoints];

			DrawDebugLine(_World, FVector(From, Bottom), FVector(To, Bottom), _Colour, false, Lifetime, 0,
			              LineThickness);
			DrawDebugLine(_World, FVector(From, Top), FVector(To, Top), _Colour, false, Lifetime, 0, LineThickness);
			DrawDebugLine(_World, FVector(From, Bottom), FVector(From, Top), _Colour, false, Lifetime, 0,
			              LineThickness);
		}

		DrawDebugBox(_World, _Transform.GetLocation(), Extent, _Transform.GetRotation(), _Colour, false, Lifetime,
		             0, LineThickness * 0.5f);

		// Below the frame labels rather than above, so a stack of sockets and the
		// piece's own box do not fight for the same line
		DrawLabel(_World, _Transform.GetLocation(),
		          FString::Printf(TEXT("clearance (%.0f, %.0f, %.0f)"), Extent.X, Extent.Y, Extent.Z),
		          _Colour, -2);
	}

	/**
	 * Whether a socket already has something hanging off it.
	 *
	 * Only the server holds the claims, so a client gets the third answer
	 * rather than a confident "free" — an unclaimed-looking socket on a client
	 * is an absence of knowledge, and colouring it green would be a lie.
	 */
	enum class ESocketState : uint8 { Free, Claimed, Unknown };

	ESocketState GetSocketState(const UWorld* _World, const ABuildingPiece* _Piece, int32 _SocketIndex)
	{
		if (_World->GetNetMode() == NM_Client) { return ESocketState::Unknown; }

		const UBuildingSubsystem* Subsystem = _World->GetSubsystem<UBuildingSubsystem>();
		if (Subsystem == nullptr || _Piece->GetPieceId() == InvalidPieceId) { return ESocketState::Unknown; }

		return Subsystem->IsSocketClaimed(_Piece->GetPieceId(), _SocketIndex)
			       ? ESocketState::Claimed
			       : ESocketState::Free;
	}

	const FColor& ColourForSocketState(ESocketState _State)
	{
		switch (_State)
		{
		case ESocketState::Free:    return SocketFreeColour;
		case ESocketState::Claimed: return SocketClaimedColour;
		default:                    return SocketUnknownColour;
		}
	}

	const TCHAR* NameForSocketState(ESocketState _State)
	{
		switch (_State)
		{
		case ESocketState::Free:    return TEXT("free");
		case ESocketState::Claimed: return TEXT("taken");
		default:                    return TEXT("?");
		}
	}

	float ArrowLengthForSlot(int32 _Slot)
	{
		return FMath::Max(ForwardAxisLength - _Slot * StackedArrowStep, MinArrowLength);
	}

	/**
	 * Stability, and the joints it arrived through.
	 *
	 * Server-side only: the records live there, and a piece's id is deliberately
	 * not replicated, so a client has nothing to look up. The edge that actually
	 * decides this piece's number is picked out from the ones that merely touch
	 * it, because "why is this 80 and not 89" is the question the system asks
	 * constantly and the answer is otherwise invisible.
	 */
	void DrawSupport(const UWorld* _World, const ABuildingPiece* _Piece, const FVector& _Origin)
	{
		const UBuildingSubsystem* Subsystem = _World->GetSubsystem<UBuildingSubsystem>();
		if (Subsystem == nullptr) { return; }

		const FBuildingPieceRecord* Record = Subsystem->FindRecord(_Piece->GetPieceId());
		if (Record == nullptr) { return; }

		DrawLabel(_World, _Origin, FString::Printf(TEXT("stability %d"), Record->Stability),
		          Record->Stability > 0 ? SupportingColour : SocketClaimedColour, -3);

		if (CVarDebugDrawSupport.GetValueOnGameThread() == 0) { return; }

		for (const FBuildNeighbour& Neighbour : Record->Neighbours)
		{
			const FBuildingPieceRecord* Other = Subsystem->FindRecord(Neighbour.PieceId);
			if (Other == nullptr) { continue; }

			const uint8 Through = Neighbour.SupportLoss >= Other->Stability
				                      ? 0
				                      : static_cast<uint8>(Other->Stability - Neighbour.SupportLoss);

			// The joint this piece is actually standing on, rather than one it
			// merely touches
			const bool bCarrying = Record->Stability > 0 && Through == Record->Stability;
			const FColor& Colour = bCarrying ? SupportingColour : CarriesNothingColour;

			const FVector OtherOrigin = Other->WorldTransform.GetLocation();

			DrawDebugLine(_World, _Origin, OtherOrigin, Colour, false, Lifetime, 0,
			              bCarrying ? LineThickness : LineThickness * 0.5f);

			const FString Text = Neighbour.SupportLoss >= BlockedSupport
				                     ? FString(TEXT("carries nothing"))
				                     : FString::Printf(TEXT("-%d  gives %d"), Neighbour.SupportLoss, Through);

			DrawLabel(_World, FMath::Lerp(_Origin, OtherOrigin, 0.35), Text, Colour, 0);
		}
	}

	// Every socket and mount a placed piece carries, in world space
	void DrawPiece(const UWorld* _World, const ABuildingPiece* _Piece)
	{
		const UBuildingPieceAsset* Asset = _Piece->GetAsset();
		if (Asset == nullptr) { return; }

		const FTransform PieceTransform = _Piece->GetActorTransform();
		const FVector PieceOrigin = PieceTransform.GetLocation();

		// The piece's own origin, which is the space the sockets below are
		// authored in. It is not the mesh's pivot — the tier's MeshOffset sits
		// between the two — and seeing the two apart is most of the reason a
		// socket ends up looking misplaced.
		DrawDebugPoint(_World, PieceOrigin, OriginRadius * 1.5f, PieceOriginColour, false, Lifetime);
		DrawDebugCoordinateSystem(_World, PieceOrigin, PieceTransform.Rotator(), SideAxisLength, false, Lifetime, 0,
		                          LineThickness);

		DrawLabel(_World, PieceOrigin, FString::Printf(TEXT("%s  tier %d"), *Asset->GetName(), _Piece->GetTier()),
		          PieceOriginColour, 0);

		DrawClearance(_World, PieceTransform, Asset, ClearanceColour);
		DrawSupport(_World, _Piece, PieceOrigin);

		for (int32 SocketIndex = 0; SocketIndex < Asset->Sockets.Num(); ++SocketIndex)
		{
			const FBuildSocket& Socket = Asset->Sockets[SocketIndex];
			const FTransform SocketWorld = Socket.LocalTransform * PieceTransform;

			const ESocketState State = GetSocketState(_World, _Piece, SocketIndex);
			const FColor& Colour = ColourForSocketState(State);

			DrawFrame(_World, SocketWorld, Colour, LineThickness, ArrowLengthForSlot(SocketIndex));

			DrawLabel(_World, SocketWorld.GetLocation(),
			          FString::Printf(TEXT("S%d  %s  %s  [%s]"), SocketIndex, *ShortTagName(Socket.SocketType),
			                          *DescribeLocal(Socket.LocalTransform), NameForSocketState(State)),
			          Colour, SocketIndex);
		}

		for (int32 MountIndex = 0; MountIndex < Asset->Mounts.Num(); ++MountIndex)
		{
			const FBuildMount& Mount = Asset->Mounts[MountIndex];
			const FTransform MountWorld = Mount.LocalTransform * PieceTransform;

			// The one it actually hangs by, which is the mount whose frame was
			// put onto a socket when it was placed
			const bool bInUse = MountIndex == _Piece->GetMountIndex();
			const FColor& Colour = bInUse ? MountInUseColour : MountColour;

			const int32 Slot = Asset->Sockets.Num() + MountIndex;

			DrawFrame(_World, MountWorld, Colour, bInUse ? LineThickness * 2.0f : LineThickness,
			          ArrowLengthForSlot(Slot));

			DrawLabel(_World, MountWorld.GetLocation(),
			          FString::Printf(TEXT("M%d  %s  accepts %s%s"), MountIndex, *DescribeLocal(Mount.LocalTransform),
			                          *ShortTagNames(Mount.AcceptedSockets), bInUse ? TEXT("  [in use]") : TEXT("")),
			          Colour, Slot);
		}
	}

	/**
	 * The ground a free-placed piece was solved against, and the range of heights
	 * it was allowed to sit at.
	 *
	 * FootprintExtent is true geometry rather than the deliberately undersized
	 * ClearanceExtent, and getting it wrong has no appearance of its own — the
	 * piece simply refuses to go down on ground that looks fine, because the
	 * samples are landing somewhere the mesh is not. Drawing the nine columns
	 * against the mesh is the quickest way to see that.
	 */
	void DrawFootprint(const UWorld* _World, const UBuildingPieceAsset* _Asset, const FPlacementSolution& _Solution)
	{
		if (CVarDebugDrawFootprint.GetValueOnGameThread() == 0) { return; }
		if (!_Solution.bRooted && _Solution.Support.Samples.Num() == 0) { return; }

		const FFootprintSupport& Support = _Solution.Support;

		for (const FVector& Sample : Support.Samples)
		{
			DrawDebugPoint(_World, Sample, OriginRadius, FootprintSampleColour, false, Lifetime);
		}

		if (Support.Samples.Num() == 0) { return; }

		// The band the ground spans, and the band the origin may sit in. They
		// overlap by exactly the slack the piece has left.
		const FVector Centre = Support.Samples[0];

		DrawDebugLine(_World, FVector(Centre.X, Centre.Y, Support.GroundMinZ),
		              FVector(Centre.X, Centre.Y, Support.GroundMaxZ),
		              FootprintSampleColour, false, Lifetime, 0, LineThickness);

		if (Support.bHasWindow)
		{
			const FVector WindowFloor(Centre.X, Centre.Y, Support.DeepestOriginZ);
			const FVector WindowCeiling(Centre.X, Centre.Y, Support.CoveringOriginZ);

			DrawDebugLine(_World, WindowFloor, WindowCeiling, FootprintWindowColour, false, Lifetime, 0,
			              LineThickness * 2.0f);
		}

		DrawLabel(_World, Centre,
		          FString::Printf(TEXT("footprint  ground %.0f..%.0f  slope %.1f/%.1f  floor %.0f  covered to %.0f%s"),
		                          Support.GroundMinZ, Support.GroundMaxZ,
		                          Support.SlopeDegrees, _Asset->MaxGroundSlopeDegrees,
		                          Support.DeepestOriginZ, Support.CoveringOriginZ,
		                          Support.bHasWindow ? TEXT("") : TEXT("  (none)")),
		          FootprintWindowColour, -3);
	}

	/**
	 * The piece about to be placed, drawn at the transform the solve produced.
	 *
	 * The chosen mount's frame lands exactly on the chosen socket's by
	 * construction, so there is nothing to learn from comparing those two. What
	 * the yaw convention actually decides is where the *piece* ends up, which is
	 * why the span back to the parent's origin is called out: a join mount
	 * authored facing outward like a socket puts the new piece on top of the one
	 * it attached to, and that reads here as a span of nearly zero.
	 */
	void DrawGhost(const UWorld* _World, const UBuildingPieceAsset* _Asset, const FPlacementSolution& _Solution)
	{
		const FTransform GhostTransform = _Solution.bValid ? _Solution.Transform : _Solution.FallbackTransform;
		const FVector GhostOrigin = GhostTransform.GetLocation();

		DrawDebugPoint(_World, GhostOrigin, OriginRadius * 1.5f, GhostColour, false, Lifetime);
		DrawDebugCoordinateSystem(_World, GhostOrigin, GhostTransform.Rotator(), SideAxisLength, false, Lifetime, 0,
		                          LineThickness);

		DrawLabel(_World, GhostOrigin, FString::Printf(TEXT("ghost  %s"), *_Asset->GetName()), GhostColour, 0);

		DrawClearance(_World, GhostTransform, _Asset, ClearanceColour);
		DrawFootprint(_World, _Asset, _Solution);

		for (int32 MountIndex = 0; MountIndex < _Asset->Mounts.Num(); ++MountIndex)
		{
			const FBuildMount& Mount = _Asset->Mounts[MountIndex];
			const FTransform MountWorld = Mount.LocalTransform * GhostTransform;

			const bool bChosen = _Solution.bValid && MountIndex == _Solution.MountIndex;
			const FColor& Colour = bChosen ? ActiveSnapColour : GhostColour;

			DrawFrame(_World, MountWorld, Colour, bChosen ? LineThickness * 2.0f : LineThickness,
			          ArrowLengthForSlot(MountIndex));

			DrawLabel(_World, MountWorld.GetLocation(),
			          FString::Printf(TEXT("ghost M%d  %s  accepts %s"), MountIndex,
			                          *DescribeLocal(Mount.LocalTransform), *ShortTagNames(Mount.AcceptedSockets)),
			          Colour, MountIndex);
		}

		// What the piece will offer once it is down, so a run of them can be
		// read one step ahead. Drawn thin and unlabelled — these are the same
		// frames the piece beside it already spells out.
		for (int32 SocketIndex = 0; SocketIndex < _Asset->Sockets.Num(); ++SocketIndex)
		{
			const FBuildSocket& Socket = _Asset->Sockets[SocketIndex];
			DrawFrame(_World, Socket.LocalTransform * GhostTransform, GhostSocketColour, LineThickness * 0.5f,
			          ArrowLengthForSlot(SocketIndex));
		}

		const ABuildingPiece* Parent = _Solution.Parent.Get();
		if (!_Solution.bValid || _Solution.bRooted || Parent == nullptr) { return; }

		const FVector ParentOrigin = Parent->GetActorTransform().GetLocation();

		DrawDebugLine(_World, ParentOrigin, GhostOrigin, ActiveSnapColour, false, Lifetime, 0, LineThickness);

		DrawLabel(_World, (ParentOrigin + GhostOrigin) * 0.5f,
		          FString::Printf(TEXT("S%d <- M%d   origins %.0f apart"), _Solution.SocketIndex,
		                          _Solution.MountIndex, FVector::Dist(ParentOrigin, GhostOrigin)),
		          ActiveSnapColour, 0);
	}
}

namespace BuildingDebug
{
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

		// Iterated rather than overlapped, so a piece whose collision is the
		// thing being got wrong is still drawn. Only hydrated pieces have an
		// actor at all, and the distance test takes the rest out.
		for (TActorIterator<ABuildingPiece> It(World); It; ++It)
		{
			const ABuildingPiece* Piece = *It;
			if (!IsValid(Piece)) { continue; }

			if (FVector::DistSquared(Piece->GetActorLocation(), ViewLocation) > RadiusSq) { continue; }

			DrawPiece(World, Piece);
		}

		if (const UBuildingPieceAsset* Selected = _Placement->GetSelectedPiece())
		{
			DrawGhost(World, Selected, _Placement->GetSolution());
		}
	}
}

#else // ENABLE_DRAW_DEBUG

namespace BuildingDebug
{
	bool IsEnabled() { return false; }

	void Draw(const UPlacementComponent*) {}
}

#endif // ENABLE_DRAW_DEBUG
