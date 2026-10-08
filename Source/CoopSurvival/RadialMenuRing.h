// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Components/Widget.h"

#include "RadialMenuTypes.h"

#include "RadialMenuRing.generated.h"

class SRadialMenuRing;

/**
 * How the ring's panels are drawn. Radii are in pixels from the ring's centre,
 * so the option widgets — placed at FRadialMenuLayout::Radius — want that
 * radius to sit somewhere between InnerRadius and OuterRadius.
 */
USTRUCT(BlueprintType)
struct COOPSURVIVAL_API FRadialMenuRingStyle
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ring", meta = (ClampMin = "0.0"))
	float InnerRadius = 120.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ring", meta = (ClampMin = "1.0"))
	float OuterRadius = 320.f;

	// Width of the gap between neighbouring panels, in pixels. Kept the same
	// width all the way out rather than widening with the radius.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ring", meta = (ClampMin = "0.0"))
	float GapWidth = 6.f;

	// How far the hovered panel slides outwards
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ring", meta = (ClampMin = "0.0"))
	float HighlightOffset = 10.f;

	// The dark disc in the middle. Zero draws none.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ring", meta = (ClampMin = "0.0"))
	float CentreRadius = 105.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ring|Colour")
	FLinearColor FillColor = FLinearColor(0.02f, 0.02f, 0.025f, 0.78f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ring|Colour")
	FLinearColor HighlightFillColor = FLinearColor(0.22f, 0.42f, 0.58f, 0.9f);

	// A panel whose option refuses selection — one the player cannot afford
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ring|Colour")
	FLinearColor DisabledFillColor = FLinearColor(0.12f, 0.02f, 0.02f, 0.72f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ring|Colour")
	FLinearColor DisabledHighlightFillColor = FLinearColor(0.45f, 0.06f, 0.06f, 0.88f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ring|Colour")
	FLinearColor CentreFillColor = FLinearColor(0.f, 0.f, 0.f, 0.7f);

	// Outline round every panel and the centre disc. Transparent draws none.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ring|Colour")
	FLinearColor EdgeColor = FLinearColor(1.f, 1.f, 1.f, 0.12f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ring|Colour", meta = (ClampMin = "0.0"))
	float EdgeThickness = 1.f;

	// Largest arc, in degrees, drawn as one straight segment
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ring", AdvancedDisplay, meta = (ClampMin = "0.5"))
	float MaxSegmentAngle = 3.f;
};

/**
 * The panels behind a radial menu's options: one wedge per option, laid out
 * with the same bearings as the hit test, so a panel is exactly the area that
 * selects its option.
 *
 * URadialMenuWidget builds one of these into its EntryCanvas and keeps it told
 * about the options and the highlight. It draws and nothing else.
 */
UCLASS()
class COOPSURVIVAL_API URadialMenuRing : public UWidget
{
	GENERATED_BODY()

public:
	void SetRingStyle(const FRadialMenuRingStyle& _Style);

	void SetLayout(const FRadialMenuLayout& _Layout);

	// One entry per option: whether it can be chosen
	void SetOptions(const TArray<bool>& _Selectable);

	void SetHighlightedIndex(int32 _Index);

	virtual void SynchronizeProperties() override;
	virtual void ReleaseSlateResources(bool _bReleaseChildren) override;

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ring")
	FRadialMenuRingStyle RingStyle;

	FRadialMenuLayout Layout;

	TArray<bool> Selectable;

	int32 HighlightedIndex = INDEX_NONE;

	TSharedPtr<SRadialMenuRing> MyRing;

	// Copies everything above into the Slate widget, if it has been built
	void PushStateToSlate();
};
