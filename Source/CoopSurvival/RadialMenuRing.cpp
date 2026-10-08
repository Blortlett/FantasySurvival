// Fill out your copyright notice in the Description page of Project Settings.


#include "RadialMenuRing.h"

#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"
#include "Textures/SlateShaderResource.h"
#include "Widgets/SLeafWidget.h"

/**
 * Draws the wedges as triangle strips and outlines them with antialiased
 * lines, which is what softens the otherwise hard edge of the strips.
 */
class SRadialMenuRing : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SRadialMenuRing) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& _Args) {}

	FRadialMenuRingStyle Style;
	FRadialMenuLayout Layout;
	TArray<bool> Selectable;
	int32 HighlightedIndex = INDEX_NONE;

	virtual FVector2D ComputeDesiredSize(float _LayoutScale) const override
	{
		const float Extent = FMath::Max(Style.OuterRadius + Style.HighlightOffset, Style.CentreRadius) + Style.EdgeThickness;
		return FVector2D(Extent * 2.f);
	}

	virtual int32 OnPaint(const FPaintArgs& _Args, const FGeometry& _Geometry, const FSlateRect& _CullingRect,
		FSlateWindowElementList& _OutDrawElements, int32 _LayerId, const FWidgetStyle& _WidgetStyle, bool _bParentEnabled) const override
	{
		const FSlateBrush* WhiteBrush = FCoreStyle::Get().GetBrush("WhiteBrush");
		const FSlateResourceHandle Handle = FSlateApplication::Get().GetRenderer()->GetResourceHandle(*WhiteBrush);

		const FSlateShaderResourceProxy* Proxy = Handle.GetResourceProxy();
		const FVector2f UV = Proxy != nullptr ? FVector2f(Proxy->StartUV) : FVector2f::ZeroVector;

		const FPaintGeometry PaintGeometry = _Geometry.ToPaintGeometry();
		const FSlateRenderTransform& RenderTransform = PaintGeometry.GetAccumulatedRenderTransform();
		const ESlateDrawEffect Effects = _bParentEnabled ? ESlateDrawEffect::None : ESlateDrawEffect::DisabledEffect;
		const FLinearColor Tint = _WidgetStyle.GetColorAndOpacityTint();

		const FVector2f Centre = FVector2f(_Geometry.GetLocalSize()) * 0.5f;
		const bool bDrawEdges = Style.EdgeColor.A > 0.f && Style.EdgeThickness > 0.f;

		TArray<FSlateVertex> Verts;
		TArray<SlateIndex> Indices;
		TArray<FVector2f> Outline;

		const auto Point = [](const FVector2f& _Origin, float _Bearing, float _Radius)
		{
			return _Origin + FVector2f(RadialMenuGeometry::OffsetFromAngle(_Bearing)) * _Radius;
		};

		if (Style.CentreRadius > 0.f)
		{
			const FColor Colour = (Style.CentreFillColor * Tint).ToFColor(true);
			const int32 Segments = FMath::Max(16, FMath::CeilToInt(360.f / Style.MaxSegmentAngle));

			Verts.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(RenderTransform, Centre, UV, Colour));

			for (int32 Step = 0; Step <= Segments; ++Step)
			{
				const FVector2f Rim = Point(Centre, 360.f * Step / Segments, Style.CentreRadius);
				Verts.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(RenderTransform, Rim, UV, Colour));
				Outline.Add(Rim);

				if (Step > 0)
				{
					Indices.Append({ 0, static_cast<SlateIndex>(Step), static_cast<SlateIndex>(Step + 1) });
				}
			}

			FSlateDrawElement::MakeCustomVerts(_OutDrawElements, _LayerId, Handle, Verts, Indices, nullptr, 0, 0, Effects);

			if (bDrawEdges)
			{
				FSlateDrawElement::MakeLines(_OutDrawElements, _LayerId + 1, PaintGeometry, Outline, Effects,
					Style.EdgeColor * Tint, true, Style.EdgeThickness);
			}
		}

		const int32 NumOptions = Selectable.Num();
		if (NumOptions == 0 || Style.OuterRadius <= Style.InnerRadius) { return _LayerId + 1; }

		const float HalfStep = 180.f / NumOptions;

		Verts.Reset();
		Indices.Reset();

		for (int32 Index = 0; Index < NumOptions; ++Index)
		{
			const bool bHighlighted = Index == HighlightedIndex;
			const bool bSelectable = Selectable[Index];

			const FLinearColor& Fill = bSelectable
				? (bHighlighted ? Style.HighlightFillColor : Style.FillColor)
				: (bHighlighted ? Style.DisabledHighlightFillColor : Style.DisabledFillColor);

			const FColor Colour = (Fill * Tint).ToFColor(true);

			const float Bearing = RadialMenuGeometry::AngleForOption(Index, NumOptions, Layout);
			const FVector2f Origin = bHighlighted
				? Point(Centre, Bearing, Style.HighlightOffset)
				: Centre;

			// The gap is a fixed width, so it subtends a wider angle at the
			// inner edge than at the outer one. A single option is a full ring
			// with no gap to leave.
			const auto Inset = [this, NumOptions](float _Radius)
			{
				if (NumOptions == 1 || _Radius <= 0.f) { return 0.f; }
				return FMath::RadiansToDegrees(FMath::Asin(FMath::Min(1.f, Style.GapWidth * 0.5f / _Radius)));
			};

			const float InnerInset = Inset(Style.InnerRadius);
			const float OuterInset = Inset(Style.OuterRadius);
			if (InnerInset >= HalfStep || OuterInset >= HalfStep) { continue; }

			const int32 Segments = FMath::Max(2, FMath::CeilToInt(HalfStep * 2.f / Style.MaxSegmentAngle));
			const SlateIndex FirstVert = static_cast<SlateIndex>(Verts.Num());

			TArray<FVector2f> InnerArc;
			TArray<FVector2f> OuterArc;

			for (int32 Step = 0; Step <= Segments; ++Step)
			{
				const float Alpha = static_cast<float>(Step) / Segments;

				const float InnerBearing = Bearing + FMath::Lerp(-HalfStep + InnerInset, HalfStep - InnerInset, Alpha);
				const float OuterBearing = Bearing + FMath::Lerp(-HalfStep + OuterInset, HalfStep - OuterInset, Alpha);

				InnerArc.Add(Point(Origin, InnerBearing, Style.InnerRadius));
				OuterArc.Add(Point(Origin, OuterBearing, Style.OuterRadius));

				Verts.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(RenderTransform, InnerArc.Last(), UV, Colour));
				Verts.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(RenderTransform, OuterArc.Last(), UV, Colour));

				if (Step > 0)
				{
					const SlateIndex Base = FirstVert + static_cast<SlateIndex>((Step - 1) * 2);
					Indices.Append({ Base, static_cast<SlateIndex>(Base + 1), static_cast<SlateIndex>(Base + 2) });
					Indices.Append({ static_cast<SlateIndex>(Base + 1), static_cast<SlateIndex>(Base + 3), static_cast<SlateIndex>(Base + 2) });
				}
			}

			if (bDrawEdges)
			{
				// Out along the outer arc, back along the inner one, closed
				Outline = MoveTemp(OuterArc);
				for (int32 Step = InnerArc.Num() - 1; Step >= 0; --Step)
				{
					Outline.Add(InnerArc[Step]);
				}
				const FVector2f Start = Outline[0];
				Outline.Add(Start);

				FSlateDrawElement::MakeLines(_OutDrawElements, _LayerId + 3, PaintGeometry, Outline, Effects,
					Style.EdgeColor * Tint, true, Style.EdgeThickness);
			}
		}

		FSlateDrawElement::MakeCustomVerts(_OutDrawElements, _LayerId + 2, Handle, Verts, Indices, nullptr, 0, 0, Effects);

		return _LayerId + 3;
	}
};

void URadialMenuRing::SetRingStyle(const FRadialMenuRingStyle& _Style)
{
	RingStyle = _Style;
	PushStateToSlate();
}

void URadialMenuRing::SetLayout(const FRadialMenuLayout& _Layout)
{
	Layout = _Layout;
	PushStateToSlate();
}

void URadialMenuRing::SetOptions(const TArray<bool>& _Selectable)
{
	Selectable = _Selectable;
	PushStateToSlate();
}

void URadialMenuRing::SetHighlightedIndex(int32 _Index)
{
	if (HighlightedIndex == _Index) { return; }

	HighlightedIndex = _Index;
	PushStateToSlate();
}

void URadialMenuRing::SynchronizeProperties()
{
	Super::SynchronizeProperties();

	PushStateToSlate();
}

void URadialMenuRing::PushStateToSlate()
{
	if (!MyRing.IsValid()) { return; }

	MyRing->Style = RingStyle;
	MyRing->Layout = Layout;
	MyRing->Selectable = Selectable;
	MyRing->HighlightedIndex = HighlightedIndex;

	// The desired size follows the radii, and the panels follow everything
	MyRing->Invalidate(EInvalidateWidgetReason::Layout | EInvalidateWidgetReason::Paint);
}

void URadialMenuRing::ReleaseSlateResources(bool _bReleaseChildren)
{
	Super::ReleaseSlateResources(_bReleaseChildren);

	MyRing.Reset();
}

TSharedRef<SWidget> URadialMenuRing::RebuildWidget()
{
	MyRing = SNew(SRadialMenuRing);

	return MyRing.ToSharedRef();
}
