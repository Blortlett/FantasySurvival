// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"

#include "RadialMenuTypes.generated.h"

class UTexture2D;

/**
 * One wedge of a radial menu.
 *
 * The menu draws these and hands one back; it never looks inside them. What an
 * option means is entirely the caller's business — Id and Payload come back
 * untouched with the choice.
 */
USTRUCT(BlueprintType)
struct COOPSURVIVAL_API FRadialMenuOption
{
	GENERATED_BODY()

	// Names the option to whoever opened the menu
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Radial Menu")
	FName Id;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Radial Menu")
	FText Label;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Radial Menu")
	FText Description;

	// What choosing the option takes, one line per thing paid, shown in the
	// centre under the label while the option is hovered
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Radial Menu")
	FText Cost;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Radial Menu")
	TObjectPtr<UTexture2D> Icon = nullptr;

	// A greyed-out option still highlights under the pointer, and releasing
	// over it chooses nothing
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Radial Menu")
	bool bSelectable = true;

	// Which band of the menu this option belongs to, for a menu drawn as more
	// than one ring. Options arrive already sorted into groups, so a widget that
	// ignores these still gets a sensibly ordered single ring and a widget that
	// reads them can put each group on its own band.
	//
	// Left unset the menu is one ring, which is what a caller with nothing to
	// group by should do.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Radial Menu")
	FGameplayTag Group;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Radial Menu")
	FText GroupLabel;

	// Whatever the caller wants back with the choice — the item, the building
	// piece, the spell. Never read by the menu.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Radial Menu")
	TObjectPtr<UObject> Payload = nullptr;
};

/**
 * The shape of the ring: how far the pointer has to travel before anything is
 * hovered, how far out the wedges sit, and which way round they are laid out.
 */
USTRUCT(BlueprintType)
struct COOPSURVIVAL_API FRadialMenuLayout
{
	GENERATED_BODY()

	// Pointer travel from the centre, in pixels, needed before any option is
	// hovered. Inside it the menu reports no selection, which is what makes a
	// press-and-release without moving the mouse a no-op.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Radial Menu", meta = (ClampMin = "0.0"))
	float DeadZoneRadius = 90.f;

	// Where the option widgets are placed, and the distance the pointer is
	// clamped to
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Radial Menu", meta = (ClampMin = "1.0"))
	float Radius = 220.f;

	// Compass bearing of the first option's centre. Zero is straight up.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Radial Menu")
	float StartAngle = 0.f;

	// Order the remaining options are laid out in, walking from StartAngle
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Radial Menu")
	bool bClockwise = true;
};

/**
 * The hit test, with no widget attached.
 *
 * Angles here are compass bearings: zero is straight up, they grow clockwise,
 * and they wrap at 360. Offsets are screen space, so Y grows downwards.
 */
namespace RadialMenuGeometry
{
	// Bearing of a screen-space offset. Zero for a zero offset.
	COOPSURVIVAL_API float AngleFromOffset(const FVector2D& _Offset);

	// Unit vector pointing along a bearing
	COOPSURVIVAL_API FVector2D OffsetFromAngle(float _Angle);

	// Bearing of an option's centre
	COOPSURVIVAL_API float AngleForOption(int32 _Index, int32 _NumOptions, const FRadialMenuLayout& _Layout);

	// Option the pointer is over, or INDEX_NONE while it is inside the dead
	// zone or there is nothing to hover
	COOPSURVIVAL_API int32 HitTest(const FVector2D& _Pointer, int32 _NumOptions, const FRadialMenuLayout& _Layout);
}
