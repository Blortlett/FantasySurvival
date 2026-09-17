// Fill out your copyright notice in the Description page of Project Settings.


#include "RadialMenuTypes.h"

namespace RadialMenuGeometry
{
	float AngleFromOffset(const FVector2D& _Offset)
	{
		if (_Offset.IsNearlyZero()) { return 0.f; }

		// Screen Y grows downwards, so up is -Y. Feeding (X, -Y) to Atan2 puts
		// zero at the top and makes the angle grow clockwise.
		return FRotator::ClampAxis(FMath::RadiansToDegrees(FMath::Atan2(_Offset.X, -_Offset.Y)));
	}

	FVector2D OffsetFromAngle(float _Angle)
	{
		const float Radians = FMath::DegreesToRadians(_Angle);

		return FVector2D(FMath::Sin(Radians), -FMath::Cos(Radians));
	}

	float AngleForOption(int32 _Index, int32 _NumOptions, const FRadialMenuLayout& _Layout)
	{
		if (_NumOptions <= 0) { return _Layout.StartAngle; }

		const float Step = 360.f / _NumOptions;
		const float Direction = _Layout.bClockwise ? 1.f : -1.f;

		return FRotator::ClampAxis(_Layout.StartAngle + Step * _Index * Direction);
	}

	int32 HitTest(const FVector2D& _Pointer, int32 _NumOptions, const FRadialMenuLayout& _Layout)
	{
		if (_NumOptions <= 0) { return INDEX_NONE; }

		const float DeadZone = FMath::Max(0.f, _Layout.DeadZoneRadius);
		if (_Pointer.SizeSquared() <= FMath::Square(DeadZone)) { return INDEX_NONE; }

		const float Step = 360.f / _NumOptions;
		const float Direction = _Layout.bClockwise ? 1.f : -1.f;

		// Measured from the first option's centre, then walked back half a step
		// so that a wedge is centred on its option rather than starting at it
		const float Bearing = (AngleFromOffset(_Pointer) - _Layout.StartAngle) * Direction;
		const int32 Index = FMath::FloorToInt(FRotator::ClampAxis(Bearing + Step * 0.5f) / Step);

		// ClampAxis can hand back a value a hair under 360, which floors to
		// _NumOptions once divided
		return FMath::Clamp(Index, 0, _NumOptions - 1);
	}
}
