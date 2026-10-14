// Fill out your copyright notice in the Description page of Project Settings.


#include "BuildingPieceAsset.h"

void UBuildingPieceAsset::PostLoad()
{
	Super::PostLoad();

	// Already on the plural field, so there is nothing to bring across
	if (Mounts.Num() > 0) { return; }

	// A piece that accepted nothing was the free-placing kind; a piece that
	// accepted something becomes its own first mount. A newly created asset
	// lands in the first branch, which is the right default — a piece with no
	// mounts can only ever be put down on open ground.
	if (Mount_DEPRECATED.AcceptedSockets.IsEmpty())
	{
		bCanFreePlace = true;
	}
	else
	{
		Mounts.Add(Mount_DEPRECATED);
	}
}

int32 UBuildingPieceAsset::GetFootprintPolygon(const FTransform& _Transform, float _Inset,
                                               FVector2D (&_OutPoints)[MaxFootprintPoints]) const
{
	// Never inset to nothing. A degenerate outline would overlap nothing at all,
	// which is the unsafe way for this to fail.
	constexpr float MinHalfSize = 1.0f;

	FVector2D Local[MaxFootprintPoints];
	int32 NumPoints = 0;

	switch (FootprintShape)
	{
	case EBuildFootprintShape::Square:
	case EBuildFootprintShape::Slope:
	{
		const float HalfX = FMath::Max(static_cast<float>(FootprintExtent.X) - _Inset, MinHalfSize);
		const float HalfY = FMath::Max(static_cast<float>(FootprintExtent.Y) - _Inset, MinHalfSize);

		Local[0] = FVector2D(HalfX, HalfY);
		Local[1] = FVector2D(-HalfX, HalfY);
		Local[2] = FVector2D(-HalfX, -HalfY);
		Local[3] = FVector2D(HalfX, -HalfY);
		NumPoints = 4;
		break;
	}

	case EBuildFootprintShape::Triangle:
	{
		// The inradius of an equilateral triangle with an edge of 2X is X / sqrt 3,
		// and its circumradius is twice that. Shrinking the inradius by the inset
		// moves every edge in by exactly the inset.
		const float Inradius = FMath::Max(
			static_cast<float>(FootprintExtent.X) / UE_SQRT_3 - _Inset, MinHalfSize);
		const float Circumradius = 2.0f * Inradius;

		// Opposite the edge midpoints at 90, -30 and 210 degrees
		const float VertexAngles[] = { -90.0f, 30.0f, 150.0f };
		for (const float Angle : VertexAngles)
		{
			const float Radians = FMath::DegreesToRadians(Angle);
			Local[NumPoints++] = FVector2D(FMath::Cos(Radians), FMath::Sin(Radians)) * Circumradius;
		}
		break;
	}

	default:
		return 0;
	}

	for (int32 Index = 0; Index < NumPoints; ++Index)
	{
		const FVector World = _Transform.TransformPosition(FVector(Local[Index], 0.0));
		_OutPoints[Index] = FVector2D(World.X, World.Y);
	}

	return NumPoints;
}
