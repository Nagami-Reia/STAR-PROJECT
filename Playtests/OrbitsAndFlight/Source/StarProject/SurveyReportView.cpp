// STAR-PROJECT - Geological Exchange survey report sheet (prototype).
// Native Slate only: plain colour / rounded-box brushes, CoreStyle default fonts, no textures, no tick polling.
// Module dependencies: Slate, SlateCore, InputCore.

#include "SurveyReportView.h"

#include "Brushes/SlateColorBrush.h"
#include "Brushes/SlateNoResource.h"
#include "Framework/Application/SlateApplication.h"
#include "Input/Events.h"
#include "Input/NavigationReply.h"
#include "Input/Reply.h"
#include "InputCoreTypes.h"
#include "Layout/Geometry.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "Styling/SlateBrush.h"
#include "Styling/SlateTypes.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWidgetSwitcher.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace SurveyReportViewPrivate
{
	// ------------------------------------------------------------------------------------------------------------
	// Layout constants (Slate units on a fixed 16:9 design canvas that SScaleBox fits to the viewport).
	// 960x540 -> x0.833, 1280x720 -> x1.11, 1920x1080 -> x1.667. Smallest body text (15) renders at 12.5 px at 540p.
	// ------------------------------------------------------------------------------------------------------------
	constexpr float CanvasWidth = 1152.f;
	constexpr float CanvasHeight = 648.f;
	constexpr float SheetMargin = 24.f;     // sheet = 1104 x 600
	constexpr float SheetPadding = 28.f;
	constexpr float DiagramWidth = 560.f;   // left-hand specimen area = core panel + gap + locator panel
	constexpr float CorePanelWidth = 316.f;
	constexpr float PanelGap = 24.f;
	constexpr float LocatorWidth = DiagramWidth - CorePanelWidth - PanelGap; // 220
	constexpr float LocatorHeight = 140.f;
	constexpr float CaptionMinHeight = 40.f; // two caption lines, so both drawings start on one baseline
	constexpr float ColumnGap = 30.f;
	constexpr float FocusRingGap = 5.f;     // focus ring is drawn this far outside an item
	constexpr float FocusRingRoom = 6.f;    // padding that keeps the ring inside scroll clipping

	// Specimen constants (metres). The Exchange core rack (SurveySettlement.cpp) cuts 0.18 m diameter cores.
	constexpr float CoreDiameterM = 0.18f;
	constexpr float CoreRadiusM = 0.5f * CoreDiameterM;
	constexpr float LocatorMarginPx = 8.f;
	constexpr float CoreRimInsetPx = 4.f;

	// ------------------------------------------------------------------------------------------------------------
	// QuarryBasalt.obj (Blender metres, +Z up): base rings (z = -0.035) of the 42 standing columns, in file order.
	// Each column is a stack of identical-count vertex rings; its wall faces share those rings, so the base ring is
	// the column's transverse outline. Loose talus blocks (vertices 1465+) are not part of the joint network and are
	// omitted. Values rounded to the millimetre; plan coordinates are X right, Y up.
	// ------------------------------------------------------------------------------------------------------------
	constexpr uint8 ColumnSides[] =
	{
		4, 5, 5, 7, 6, 6, 5, 5,
		6, 6, 6, 6, 6, 6, 6, 6,
		6, 6, 6, 6, 6, 6, 6, 6, 6,
		6, 6, 6, 6, 6, 6, 6, 6,
		6, 5, 7, 6, 6, 5, 6,
		5, 5
	};

	constexpr float ColumnXY[] =
	{
		// Row y ~ -1.2 (south edge)
		-0.312f,-1.214f, -0.624f,-1.655f, -0.006f,-1.714f, 0.371f,-1.678f,
		-2.292f,-1.025f, -1.698f,-1.379f, -1.617f,-1.404f, -1.671f,-0.877f, -1.895f,-0.747f,
		-1.651f,-0.878f, -1.598f,-1.406f, -1.138f,-1.545f, -1.041f,-1.023f, -1.301f,-0.784f,
		-1.016f,-1.028f, -1.113f,-1.551f, -0.882f,-1.621f, -0.646f,-1.643f, -0.335f,-1.202f, -0.346f,-0.958f, -0.573f,-0.797f,
		-0.314f,-0.956f, -0.302f,-1.199f, 0.381f,-1.663f, 0.458f,-1.656f, 0.335f,-0.907f, 0.105f,-0.789f,
		0.360f,-0.909f, 0.483f,-1.658f, 0.883f,-1.620f, 0.985f,-1.590f, 0.982f,-0.952f, 0.643f,-0.761f,
		1.005f,-0.947f, 1.008f,-1.585f, 1.588f,-1.408f, 1.603f,-0.992f, 1.328f,-0.705f,
		1.625f,-0.992f, 1.609f,-1.408f, 1.698f,-1.381f, 2.290f,-1.028f, 1.951f,-0.818f,
		// Row y ~ -0.5
		-2.699f,-0.561f, -2.327f,-0.997f, -2.308f,-1.008f, -1.911f,-0.731f, -1.920f,-0.471f, -2.325f,-0.226f,
		-1.894f,-0.467f, -1.886f,-0.727f, -1.661f,-0.856f, -1.311f,-0.761f, -1.250f,-0.369f, -1.600f,-0.196f,
		-1.224f,-0.370f, -1.285f,-0.762f, -1.025f,-1.002f, -0.583f,-0.770f, -0.640f,-0.420f, -0.932f,-0.246f,
		-0.613f,-0.418f, -0.556f,-0.769f, -0.329f,-0.931f, 0.090f,-0.764f, 0.084f,-0.295f, -0.331f,-0.205f,
		0.109f,-0.294f, 0.116f,-0.763f, 0.346f,-0.881f, 0.628f,-0.733f, 0.705f,-0.389f, 0.289f,-0.134f,
		0.731f,-0.391f, 0.654f,-0.734f, 0.993f,-0.925f, 1.316f,-0.683f, 1.328f,-0.403f, 1.012f,-0.259f,
		1.353f,-0.403f, 1.341f,-0.683f, 1.617f,-0.970f, 1.943f,-0.796f, 1.947f,-0.411f, 1.650f,-0.213f,
		1.972f,-0.416f, 1.968f,-0.801f, 2.307f,-1.010f, 2.327f,-0.998f, 2.676f,-0.589f, 2.335f,-0.349f,
		// Row y ~ 0
		-2.746f,0.462f, -2.870f,-0.004f, -2.734f,-0.514f, -2.714f,-0.538f, -2.340f,-0.203f, -2.342f,0.200f,
		-2.315f,0.203f, -2.313f,-0.200f, -1.908f,-0.445f, -1.615f,-0.174f, -1.665f,0.181f, -1.903f,0.323f,
		-1.638f,0.181f, -1.588f,-0.174f, -1.237f,-0.346f, -0.945f,-0.223f, -0.958f,0.217f, -1.295f,0.341f,
		-0.933f,0.217f, -0.920f,-0.223f, -0.628f,-0.396f, -0.346f,-0.183f, -0.364f,0.202f, -0.743f,0.361f,
		-0.339f,0.202f, -0.321f,-0.182f, 0.094f,-0.272f, 0.274f,-0.112f, 0.299f,0.088f, -0.075f,0.375f,
		0.326f,0.087f, 0.300f,-0.113f, 0.717f,-0.369f, 0.997f,-0.237f, 0.920f,0.215f, 0.629f,0.332f,
		0.947f,0.215f, 1.024f,-0.238f, 1.341f,-0.381f, 1.637f,-0.191f, 1.673f,0.054f, 1.301f,0.419f,
		1.700f,0.053f, 1.664f,-0.192f, 1.962f,-0.390f, 2.325f,-0.324f, 2.351f,0.226f, 2.010f,0.278f,
		2.870f,-0.005f, 2.754f,0.434f, 2.376f,0.223f, 2.350f,-0.326f, 2.691f,-0.567f, 2.735f,-0.515f,
		// Row y ~ +0.6
		-2.335f,0.986f, -2.722f,0.533f, -2.734f,0.489f, -2.330f,0.226f, -1.918f,0.347f, -1.872f,0.797f,
		-1.843f,0.797f, -1.890f,0.347f, -1.651f,0.204f, -1.309f,0.365f, -1.315f,0.807f, -1.658f,0.950f,
		-1.290f,0.807f, -1.284f,0.365f, -0.946f,0.241f, -0.756f,0.385f, -0.703f,0.790f, -0.950f,0.983f,
		-0.679f,0.788f, -0.732f,0.383f, -0.353f,0.224f, -0.090f,0.397f, -0.076f,0.637f, -0.374f,0.879f,
		-0.049f,0.635f, -0.063f,0.395f, 0.311f,0.108f, 0.614f,0.353f, 0.548f,0.767f, 0.347f,0.845f,
		0.574f,0.769f, 0.640f,0.356f, 0.932f,0.239f, 1.286f,0.443f, 1.329f,0.743f, 0.882f,0.977f,
		1.357f,0.741f, 1.314f,0.441f, 1.685f,0.077f, 1.996f,0.302f, 1.880f,0.769f, 1.631f,0.921f,
		2.743f,0.460f, 2.724f,0.532f, 2.393f,0.920f, 1.909f,0.769f, 2.025f,0.302f, 2.365f,0.249f,
		// Row y ~ +1.2 (north edge)
		-1.671f,1.389f, -1.702f,1.380f, -2.314f,1.014f, -2.320f,1.007f, -1.856f,0.818f, -1.671f,0.970f,
		-1.000f,1.588f, -1.647f,1.391f, -1.646f,0.973f, -1.303f,0.830f, -0.963f,1.005f,
		-0.777f,1.631f, -0.882f,1.621f, -0.976f,1.593f, -0.938f,1.010f, -0.692f,0.817f, -0.387f,0.907f, -0.252f,1.294f,
		-0.225f,1.286f, -0.359f,0.899f, -0.061f,0.657f, 0.335f,0.867f, 0.166f,1.307f, 0.018f,1.384f,
		0.896f,1.613f, 0.886f,1.616f, 0.192f,1.313f, 0.361f,0.873f, 0.561f,0.794f, 0.870f,1.001f,
		1.659f,1.387f, 0.923f,1.611f, 0.896f,0.999f, 1.342f,0.765f, 1.616f,0.945f,
		2.376f,0.941f, 2.314f,1.014f, 1.703f,1.379f, 1.685f,1.384f, 1.642f,0.942f, 1.892f,0.790f,
		0.014f,1.711f, -0.008f,1.713f, -0.757f,1.643f, -0.232f,1.305f, 0.011f,1.403f,
		0.877f,1.630f, 0.870f,1.632f, 0.037f,1.711f, 0.035f,1.403f, 0.183f,1.326f,
	};

	constexpr int32 NumColumns = int32(sizeof(ColumnSides) / sizeof(ColumnSides[0]));

	constexpr int32 SumColumnSides()
	{
		int32 Sum = 0;
		for (int32 Index = 0; Index < NumColumns; ++Index)
		{
			Sum += ColumnSides[Index];
		}
		return Sum;
	}

	static_assert(NumColumns == 42, "QuarryBasalt.obj has 42 standing columns.");
	static_assert(SumColumnSides() * 2 == int32(sizeof(ColumnXY) / sizeof(ColumnXY[0])), "Column ring data does not match side counts.");
	// The bore sits on a real triple junction of three central columns: the corners below are the three ring
	// vertices that meet there (gaps of 15-27 mm between them are the asset's actual joint widths).
	// Column 20 corner 4 (0.299, 0.088), column 21 corner 0 (0.326, 0.087), column 29 corner 2 (0.311, 0.108).
	struct FJunctionCorner
	{
		int32 Column;
		int32 Corner;
	};
	constexpr FJunctionCorner BoreJunction[3] = { { 20, 4 }, { 21, 0 }, { 29, 2 } };
	static_assert(BoreJunction[0].Corner < ColumnSides[BoreJunction[0].Column]
		&& BoreJunction[1].Corner < ColumnSides[BoreJunction[1].Column]
		&& BoreJunction[2].Corner < ColumnSides[BoreJunction[2].Column], "Bore junction corner out of range.");

	static bool IsBoreColumn(int32 Column)
	{
		return Column == BoreJunction[0].Column || Column == BoreJunction[1].Column || Column == BoreJunction[2].Column;
	}

	struct FJointPlan
	{
		TArray<TArray<FVector2f>> Rings;  // actual column base rings, metres, unmodified
		FVector2f Min = FVector2f(0.f, 0.f);
		FVector2f Max = FVector2f(0.f, 0.f);
		FVector2f CoreCentre = FVector2f(0.f, 0.f); // bore axis, metres (~0.312, 0.094)
	};

	static FJointPlan BuildJointPlan()
	{
		FJointPlan Plan;
		Plan.Min = FVector2f(TNumericLimits<float>::Max(), TNumericLimits<float>::Max());
		Plan.Max = FVector2f(-TNumericLimits<float>::Max(), -TNumericLimits<float>::Max());
		Plan.Rings.Reserve(NumColumns);

		int32 Cursor = 0;
		for (int32 Column = 0; Column < NumColumns; ++Column)
		{
			const int32 Sides = ColumnSides[Column];
			TArray<FVector2f> Ring;
			Ring.Reserve(Sides);
			for (int32 Corner = 0; Corner < Sides; ++Corner)
			{
				const FVector2f P(ColumnXY[2 * (Cursor + Corner)], ColumnXY[2 * (Cursor + Corner) + 1]);
				Ring.Add(P);
				Plan.Min.X = FMath::Min(Plan.Min.X, P.X);
				Plan.Min.Y = FMath::Min(Plan.Min.Y, P.Y);
				Plan.Max.X = FMath::Max(Plan.Max.X, P.X);
				Plan.Max.Y = FMath::Max(Plan.Max.Y, P.Y);
			}
			Cursor += Sides;
			Plan.Rings.Add(MoveTemp(Ring));
		}

		FVector2f Sum(0.f, 0.f);
		for (const FJunctionCorner& Junction : BoreJunction)
		{
			Sum += Plan.Rings[Junction.Column][Junction.Corner];
		}
		Plan.CoreCentre = Sum / 3.f;
		return Plan;
	}

	static const FJointPlan& GetJointPlan()
	{
		static const FJointPlan Plan = BuildJointPlan();
		return Plan;
	}

	// ------------------------------------------------------------------------------------------------------------
	// Palette. Colours are given as sRGB bytes and converted, except bronze which is the established linear value.
	// ------------------------------------------------------------------------------------------------------------
	static FLinearColor SRGB(uint8 R, uint8 G, uint8 B, float Alpha = 1.f)
	{
		FLinearColor Colour(FColor(R, G, B, 255));
		Colour.A = Alpha;
		return Colour;
	}

	static FLinearColor Bronze()       { return FLinearColor(0.37f, 0.16f, 0.059f, 1.f); }
	static FLinearColor Scrim()        { return SRGB(16, 20, 22, 0.80f); } // dark slate veil over terrain or orbit
	static FLinearColor Paper()        { return SRGB(237, 234, 227); }     // pale working surface
	static FLinearColor PaperDeep()    { return SRGB(228, 224, 215); }     // drafting field behind the plan
	static FLinearColor HoverFill()    { return SRGB(225, 220, 209); }
	static FLinearColor SelectedFill() { return SRGB(216, 208, 193); }
	static FLinearColor Ink()          { return SRGB(27, 31, 33); }        // dark slate, 14:1 on paper
	static FLinearColor InkRaised()    { return SRGB(52, 58, 62); }
	static FLinearColor InkSecondary() { return SRGB(77, 84, 88); }        // 6.5:1 on paper
	static FLinearColor Rule()         { return SRGB(170, 164, 152); }
	static FLinearColor SheetEdge()    { return SRGB(46, 52, 55); }
	static FLinearColor BasaltFace()   { return SRGB(121, 126, 127); }     // restrained basalt grey column end
	static FLinearColor FractureVoid() { return SRGB(36, 41, 44); }        // open joint between column ends

	static FSlateFontInfo Font(const TCHAR* Typeface, int32 Size)
	{
		return FCoreStyle::GetDefaultFontStyle(FName(Typeface), Size);
	}

	// ------------------------------------------------------------------------------------------------------------
	// Brushes (plain colour and analytic rounded-box only; nothing loaded from disk).
	// ------------------------------------------------------------------------------------------------------------
	static const FSlateBrush* WhiteBrush()
	{
		static const FSlateColorBrush Brush(FLinearColor::White);
		return &Brush;
	}

	static FSlateBrush MakeOutlinedBrush(const FLinearColor& Fill, const FLinearColor& Edge, float EdgeWidth, bool bCircle)
	{
		FSlateBrush Brush;
		Brush.DrawAs = ESlateBrushDrawType::RoundedBox;
		Brush.TintColor = FSlateColor(Fill);
		Brush.OutlineSettings.Color = FSlateColor(Edge);
		Brush.OutlineSettings.Width = EdgeWidth;
		Brush.OutlineSettings.RoundingType = bCircle ? ESlateBrushRoundingType::HalfHeightRadius : ESlateBrushRoundingType::FixedRadius;
		return Brush;
	}

	static const FSlateBrush* SheetBrush()
	{
		static const FSlateBrush Brush = MakeOutlinedBrush(Paper(), SheetEdge(), 1.f, false);
		return &Brush;
	}

	// True circles (analytic half-height rounding on a square box): the core is never drawn as a polygon.
	static const FSlateBrush* CoreVoidBrush()
	{
		static const FSlateBrush Brush = MakeOutlinedBrush(FractureVoid(), FractureVoid(), 0.f, true);
		return &Brush;
	}

	static const FSlateBrush* CoreRimBrush()
	{
		static const FSlateBrush Brush = MakeOutlinedBrush(FLinearColor::Transparent, Bronze(), 3.f, true);
		return &Brush;
	}

	static const FSlateBrush* FootprintBrush()
	{
		static const FSlateBrush Brush = MakeOutlinedBrush(Bronze(), Paper(), 1.f, true);
		return &Brush;
	}

	static const FScrollBoxStyle& PlainScrollBoxStyle()
	{
		static const FScrollBoxStyle Style = FScrollBoxStyle()
			.SetTopShadowBrush(FSlateNoResource())
			.SetBottomShadowBrush(FSlateNoResource())
			.SetLeftShadowBrush(FSlateNoResource())
			.SetRightShadowBrush(FSlateNoResource());
		return Style;
	}

	static const FScrollBarStyle& PlainScrollBarStyle()
	{
		static const FScrollBarStyle Style = FScrollBarStyle()
			.SetHorizontalBackgroundImage(FSlateNoResource())
			.SetVerticalBackgroundImage(FSlateNoResource())
			.SetHorizontalTopSlotImage(FSlateNoResource())
			.SetVerticalTopSlotImage(FSlateNoResource())
			.SetHorizontalBottomSlotImage(FSlateNoResource())
			.SetVerticalBottomSlotImage(FSlateNoResource())
			.SetNormalThumbImage(FSlateColorBrush(Rule()))
			.SetHoveredThumbImage(FSlateColorBrush(InkSecondary()))
			.SetDraggedThumbImage(FSlateColorBrush(Ink()));
		return Style;
	}

	// ------------------------------------------------------------------------------------------------------------
	// Paint helpers. Axis-aligned marks are boxes so they stay pixel-crisp; joint outlines are anti-aliased lines.
	// ------------------------------------------------------------------------------------------------------------
	static void FillRect(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geometry, const FVector2f& Pos, const FVector2f& Size, const FLinearColor& Colour)
	{
		if (Size.X <= 0.f || Size.Y <= 0.f)
		{
			return;
		}
		FSlateDrawElement::MakeBox(Out, Layer, Geometry.ToPaintGeometry(Size, FSlateLayoutTransform(Pos)), WhiteBrush(), ESlateDrawEffect::None, Colour);
	}

	static float PixelScale(const FGeometry& Geometry)
	{
		return FMath::Max(Geometry.GetAccumulatedLayoutTransform().GetScale(), 0.1f);
	}

	// Moves a local point onto the nearest physical pixel corner.
	static FVector2f SnapToPixel(const FGeometry& Geometry, const FVector2f& Local)
	{
		const FVector2D Absolute = Geometry.LocalToAbsolute(FVector2D(Local.X, Local.Y));
		const FVector2D Back = Geometry.AbsoluteToLocal(FVector2D(FMath::RoundToDouble(Absolute.X), FMath::RoundToDouble(Absolute.Y)));
		return FVector2f(float(Back.X), float(Back.Y));
	}

	// Rectangle outline whose edges sit on whole physical pixels and are never thinner than one pixel, so no side
	// drops out at fractional scales such as 0.83x (960x540).
	static void FrameRect(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geometry, const FVector2f& Pos, const FVector2f& Size, float Thickness, const FLinearColor& Colour)
	{
		const float Scale = PixelScale(Geometry);
		const FVector2f A = SnapToPixel(Geometry, Pos);
		const FVector2f B = SnapToPixel(Geometry, Pos + Size);
		const float T = FMath::Max(1.f, FMath::RoundToFloat(Thickness * Scale)) / Scale;
		const FVector2f S = B - A;
		FillRect(Out, Layer, Geometry, A, FVector2f(S.X, T), Colour);
		FillRect(Out, Layer, Geometry, FVector2f(A.X, B.Y - T), FVector2f(S.X, T), Colour);
		FillRect(Out, Layer, Geometry, FVector2f(A.X, A.Y + T), FVector2f(T, S.Y - 2.f * T), Colour);
		FillRect(Out, Layer, Geometry, FVector2f(B.X - T, A.Y + T), FVector2f(T, S.Y - 2.f * T), Colour);
	}

	static FVector2f LocalSizeOf(const FGeometry& Geometry)
	{
		const FVector2D Size = Geometry.GetLocalSize();
		return FVector2f(float(Size.X), float(Size.Y));
	}

	// Solid fill of a convex polygon (local units), optionally clipped to a circle, as one-physical-pixel scanline
	// boxes. Uses only plain boxes, so it needs no vertex buffers or textures.
	static void FillConvex(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geometry, const TArray<FVector2f>& Poly,
		const FLinearColor& Colour, const FVector2f* ClipCentre = nullptr, float ClipRadius = 0.f)
	{
		if (Poly.Num() < 3)
		{
			return;
		}
		float MinY = TNumericLimits<float>::Max();
		float MaxY = -TNumericLimits<float>::Max();
		for (const FVector2f& P : Poly)
		{
			MinY = FMath::Min(MinY, P.Y);
			MaxY = FMath::Max(MaxY, P.Y);
		}
		if (ClipCentre)
		{
			MinY = FMath::Max(MinY, ClipCentre->Y - ClipRadius);
			MaxY = FMath::Min(MaxY, ClipCentre->Y + ClipRadius);
		}
		if (MinY >= MaxY)
		{
			return;
		}

		const float Step = 1.f / PixelScale(Geometry);
		float Y = SnapToPixel(Geometry, FVector2f(0.f, MinY)).Y;
		if (Y > MinY)
		{
			Y -= Step;
		}
		for (; Y < MaxY; Y += Step)
		{
			const float Mid = Y + 0.5f * Step;
			float Left = TNumericLimits<float>::Max();
			float Right = -TNumericLimits<float>::Max();
			for (int32 Index = 0; Index < Poly.Num(); ++Index)
			{
				const FVector2f& P = Poly[Index];
				const FVector2f& Q = Poly[(Index + 1) % Poly.Num()];
				if ((P.Y <= Mid && Q.Y > Mid) || (Q.Y <= Mid && P.Y > Mid))
				{
					const float X = P.X + (Mid - P.Y) * (Q.X - P.X) / (Q.Y - P.Y);
					Left = FMath::Min(Left, X);
					Right = FMath::Max(Right, X);
				}
			}
			if (ClipCentre)
			{
				const float DY = Mid - ClipCentre->Y;
				const float Inside = ClipRadius * ClipRadius - DY * DY;
				if (Inside <= 0.f)
				{
					continue;
				}
				const float HalfChord = FMath::Sqrt(Inside);
				Left = FMath::Max(Left, ClipCentre->X - HalfChord);
				Right = FMath::Min(Right, ClipCentre->X + HalfChord);
			}
			if (Right > Left)
			{
				FillRect(Out, Layer, Geometry, FVector2f(Left, Y), FVector2f(Right - Left, Step), Colour);
			}
		}
	}

	// Clips segment AB to the disc (Centre, Radius). Returns false when nothing remains.
	static bool ClipSegmentToCircle(FVector2f& A, FVector2f& B, const FVector2f& Centre, float Radius)
	{
		const FVector2f D = B - A;
		const FVector2f F = A - Centre;
		const float QA = FVector2f::DotProduct(D, D);
		if (QA < 1e-6f)
		{
			return false;
		}
		const float QB = 2.f * FVector2f::DotProduct(F, D);
		const float QC = FVector2f::DotProduct(F, F) - Radius * Radius;
		const float Disc = QB * QB - 4.f * QA * QC;
		if (Disc <= 0.f)
		{
			return false;
		}
		const float Root = FMath::Sqrt(Disc);
		const float T0 = FMath::Max(0.f, (-QB - Root) / (2.f * QA));
		const float T1 = FMath::Min(1.f, (-QB + Root) / (2.f * QA));
		if (T0 >= T1)
		{
			return false;
		}
		const FVector2f Start = A + D * T0;
		B = A + D * T1;
		A = Start;
		return true;
	}

	static TSharedRef<STextBlock> MakeText(const FText& Text, const FSlateFontInfo& FontInfo, const FLinearColor& Colour, bool bWrap = true)
	{
		return SNew(STextBlock)
			.Text(Text)
			.Font(FontInfo)
			.ColorAndOpacity(FSlateColor(Colour))
			.AutoWrapText(bWrap);
	}

	static TSharedRef<SWidget> MakeBar(const FLinearColor& Colour, float Width, float Height)
	{
		TSharedRef<SBox> Box = SNew(SBox)
			[
				SNew(SBorder)
				.BorderImage(WhiteBrush())
				.BorderBackgroundColor(FSlateColor(Colour))
				.Padding(0.f)
			];
		if (Width > 0.f)
		{
			Box->SetWidthOverride(Width);
		}
		if (Height > 0.f)
		{
			Box->SetHeightOverride(Height);
		}
		return Box;
	}

	static void DrawCircleBox(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geometry, const FVector2f& Centre, float Radius, const FSlateBrush* Brush)
	{
		FSlateDrawElement::MakeBox(Out, Layer,
			Geometry.ToPaintGeometry(FVector2f(2.f * Radius, 2.f * Radius), FSlateLayoutTransform(Centre - FVector2f(Radius, Radius))),
			Brush, ESlateDrawEffect::None, Brush->TintColor.GetSpecifiedColor());
	}

	// ------------------------------------------------------------------------------------------------------------
	// Specimen view: the 0.18 m core end, enlarged. The same QuarryBasalt.obj rings are projected about the bore axis
	// with plan orientation preserved (X right, Y up), clipped to the disc and filled as basalt faces. What remains
	// between them is the asset's actual open joint width. The disc edge is a true circle.
	// ------------------------------------------------------------------------------------------------------------
	class SCoreEndView final : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SCoreEndView) {}
		SLATE_END_ARGS()

		void Construct(const FArguments&)
		{
			SetVisibility(EVisibility::HitTestInvisible);
		}

		virtual FVector2D ComputeDesiredSize(float) const override
		{
			return FVector2D(CorePanelWidth, CorePanelWidth);
		}

		virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&, FSlateWindowElementList& Out,
			int32 LayerId, const FWidgetStyle&, bool) const override
		{
			const FJointPlan& Plan = GetJointPlan();
			const FVector2f Size = LocalSizeOf(Geometry);
			const float Radius = 0.5f * (FMath::Min(Size.X, Size.Y) - 2.f * CoreRimInsetPx);
			if (Radius < 20.f)
			{
				return LayerId;
			}
			const FVector2f Centre(0.5f * Size.X, CoreRimInsetPx + Radius); // top-aligned under its caption
			const float Scale = Radius / CoreRadiusM;                       // local units per metre
			auto ToLocal = [&](const FVector2f& Metres)
			{
				return FVector2f(Centre.X + (Metres.X - Plan.CoreCentre.X) * Scale, Centre.Y - (Metres.Y - Plan.CoreCentre.Y) * Scale);
			};

			// Open joints first (the whole disc), then each column end that reaches into the disc.
			DrawCircleBox(Out, LayerId, Geometry, Centre, Radius, CoreVoidBrush());

			const FPaintGeometry PaintGeometry = Geometry.ToPaintGeometry();
			for (const TArray<FVector2f>& Ring : Plan.Rings)
			{
				TArray<FVector2f> Local;
				Local.Reserve(Ring.Num());
				for (const FVector2f& P : Ring)
				{
					Local.Add(ToLocal(P));
				}
				FillConvex(Out, LayerId + 1, Geometry, Local, BasaltFace(), &Centre, Radius);

				// Anti-aliased face edges, clipped to the disc, soften the one-pixel scanline steps.
				for (int32 Index = 0; Index < Local.Num(); ++Index)
				{
					FVector2f A = Local[Index];
					FVector2f B = Local[(Index + 1) % Local.Num()];
					if (ClipSegmentToCircle(A, B, Centre, Radius))
					{
						TArray<FVector2f> Edge;
						Edge.Add(A);
						Edge.Add(B);
						FSlateDrawElement::MakeLines(Out, LayerId + 2, PaintGeometry, MoveTemp(Edge), ESlateDrawEffect::None, BasaltFace(), true, 1.f);
					}
				}
			}

			// Core wall: true circle straddling the clipped edge.
			DrawCircleBox(Out, LayerId + 3, Geometry, Centre, Radius + 1.5f, CoreRimBrush());
			return LayerId + 3;
		}
	};

	// ------------------------------------------------------------------------------------------------------------
	// Source plan: all 42 column rings at small scale, the three bored columns filled in the same basalt grey as the
	// specimen faces, and the bore footprint as a true-scale bronze disc on their shared junction.
	// ------------------------------------------------------------------------------------------------------------
	class SSourcePlanView final : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SSourcePlanView) {}
		SLATE_END_ARGS()

		void Construct(const FArguments&)
		{
			SetVisibility(EVisibility::HitTestInvisible);
		}

		virtual FVector2D ComputeDesiredSize(float) const override
		{
			return FVector2D(LocatorWidth, LocatorHeight);
		}

		virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&, FSlateWindowElementList& Out,
			int32 LayerId, const FWidgetStyle&, bool) const override
		{
			const FJointPlan& Plan = GetJointPlan();
			const FVector2f Size = LocalSizeOf(Geometry);
			if (Size.X < 4.f * LocatorMarginPx || Size.Y < 4.f * LocatorMarginPx)
			{
				return LayerId;
			}

			FillRect(Out, LayerId, Geometry, FVector2f(0.f, 0.f), Size, PaperDeep());
			FrameRect(Out, LayerId + 3, Geometry, FVector2f(0.f, 0.f), Size, 1.f, InkSecondary());

			const FVector2f Extent = Plan.Max - Plan.Min;
			const float Scale = FMath::Min((Size.X - 2.f * LocatorMarginPx) / Extent.X, (Size.Y - 2.f * LocatorMarginPx) / Extent.Y);
			const FVector2f Mid = (Plan.Min + Plan.Max) * 0.5f;
			const FVector2f Half = Size * 0.5f;
			auto ToLocal = [&](const FVector2f& Metres)
			{
				return FVector2f(Half.X + (Metres.X - Mid.X) * Scale, Half.Y - (Metres.Y - Mid.Y) * Scale);
			};

			const FPaintGeometry PaintGeometry = Geometry.ToPaintGeometry();
			for (int32 Column = 0; Column < Plan.Rings.Num(); ++Column)
			{
				const TArray<FVector2f>& Ring = Plan.Rings[Column];
				TArray<FVector2f> Local;
				Local.Reserve(Ring.Num() + 1);
				for (const FVector2f& P : Ring)
				{
					Local.Add(ToLocal(P));
				}
				if (IsBoreColumn(Column))
				{
					FillConvex(Out, LayerId + 1, Geometry, Local, BasaltFace());
				}
				Local.Add(ToLocal(Ring[0]));
				FSlateDrawElement::MakeLines(Out, LayerId + 2, PaintGeometry, MoveTemp(Local), ESlateDrawEffect::None, Ink(), true, 1.f);
			}

			// Footprint at true scale (0.18 m), never smaller than a legible dot.
			const float FootprintRadius = FMath::Max(CoreRadiusM * Scale, 3.f);
			DrawCircleBox(Out, LayerId + 3, Geometry, ToLocal(Plan.CoreCentre), FootprintRadius, FootprintBrush());
			return LayerId + 3;
		}
	};

	// ------------------------------------------------------------------------------------------------------------
	// One clickable element: a candidate observation, the filing action, or the close action. Keyboard focus stays
	// on the sheet root; this widget only draws state (selection = fill + bronze bar + solid marker; focus = ring).
	// ------------------------------------------------------------------------------------------------------------
	enum class EItemKind : uint8
	{
		Choice,
		Primary,
		Secondary
	};

	class SReportItem final : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SReportItem)
			: _Kind(EItemKind::Choice)
			, _IsChosen(false)
			, _ShowFocus(false)
			, _CanActivate(true)
		{}
			SLATE_ARGUMENT(EItemKind, Kind)
			SLATE_ATTRIBUTE(bool, IsChosen)
			SLATE_ATTRIBUTE(bool, ShowFocus)
			SLATE_ATTRIBUTE(bool, CanActivate)
			SLATE_ARGUMENT(TWeakPtr<SWidget>, FocusOwner)
			SLATE_EVENT(FSimpleDelegate, OnActivated)
			SLATE_DEFAULT_SLOT(FArguments, Content)
		SLATE_END_ARGS()

		void Construct(const FArguments& InArgs)
		{
			Kind = InArgs._Kind;
			IsChosen = InArgs._IsChosen;
			ShowFocus = InArgs._ShowFocus;
			CanActivate = InArgs._CanActivate;
			FocusOwner = InArgs._FocusOwner;
			OnActivated = InArgs._OnActivated;

			if (Kind == EItemKind::Choice)
			{
				ChildSlot
				.HAlign(HAlign_Fill)
				.VAlign(VAlign_Center)
				.Padding(FMargin(50.f, 12.f, 16.f, 12.f))
				[
					InArgs._Content.Widget
				];
			}
			else
			{
				ChildSlot
				.HAlign(HAlign_Center)
				.VAlign(VAlign_Center)
				.Padding(FMargin(20.f, 8.f))
				[
					InArgs._Content.Widget
				];
			}
		}

		virtual FReply OnMouseButtonDown(const FGeometry&, const FPointerEvent& MouseEvent) override
		{
			if (MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton)
			{
				return FReply::Unhandled();
			}
			FReply Reply = FReply::Handled();
			if (const TSharedPtr<SWidget> Owner = FocusOwner.Pin())
			{
				Reply.SetUserFocus(Owner.ToSharedRef(), EFocusCause::Mouse);
			}
			if (CanActivate.Get())
			{
				OnActivated.ExecuteIfBound();
			}
			return Reply;
		}

		virtual FCursorReply OnCursorQuery(const FGeometry&, const FPointerEvent&) const override
		{
			return CanActivate.Get() ? FCursorReply::Cursor(EMouseCursor::Hand) : FCursorReply::Unhandled();
		}

		virtual void OnMouseEnter(const FGeometry& Geometry, const FPointerEvent& MouseEvent) override
		{
			SCompoundWidget::OnMouseEnter(Geometry, MouseEvent);
			Invalidate(EInvalidateWidgetReason::Paint);
		}

		virtual void OnMouseLeave(const FPointerEvent& MouseEvent) override
		{
			SCompoundWidget::OnMouseLeave(MouseEvent);
			Invalidate(EInvalidateWidgetReason::Paint);
		}

		virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& CullingRect, FSlateWindowElementList& Out,
			int32 LayerId, const FWidgetStyle& WidgetStyle, bool bParentEnabled) const override
		{
			const FVector2f Size = LocalSizeOf(Geometry);
			const bool bChosen = IsChosen.Get();
			const bool bActive = CanActivate.Get();
			const bool bHover = bActive && IsHovered();

			switch (Kind)
			{
			case EItemKind::Choice:
			{
				if (bChosen)
				{
					FillRect(Out, LayerId, Geometry, FVector2f(0.f, 0.f), Size, SelectedFill());
					FrameRect(Out, LayerId + 1, Geometry, FVector2f(0.f, 0.f), Size, 1.f, Ink());
					FillRect(Out, LayerId + 1, Geometry, FVector2f(0.f, 0.f), FVector2f(5.f, Size.Y), Bronze());
				}
				else
				{
					if (bHover)
					{
						FillRect(Out, LayerId, Geometry, FVector2f(0.f, 0.f), Size, HoverFill());
					}
					FrameRect(Out, LayerId + 1, Geometry, FVector2f(0.f, 0.f), Size, 1.f, Rule());
				}

				// Marker: hollow square when open, solid square when chosen (shape, not just colour).
				const float Marker = 16.f;
				const FVector2f MarkerPos(19.f, FMath::RoundToFloat(0.5f * (Size.Y - Marker)));
				if (bChosen)
				{
					FillRect(Out, LayerId + 1, Geometry, MarkerPos, FVector2f(Marker, Marker), Ink());
				}
				else
				{
					FrameRect(Out, LayerId + 1, Geometry, MarkerPos, FVector2f(Marker, Marker), 2.f, Ink());
				}
				break;
			}
			case EItemKind::Primary:
			{
				if (bActive)
				{
					FillRect(Out, LayerId, Geometry, FVector2f(0.f, 0.f), Size, bHover ? InkRaised() : Ink());
					FillRect(Out, LayerId + 1, Geometry, FVector2f(0.f, Size.Y - 3.f), FVector2f(Size.X, 3.f), Bronze());
				}
				else
				{
					FrameRect(Out, LayerId + 1, Geometry, FVector2f(0.f, 0.f), Size, 1.f, InkSecondary());
				}
				break;
			}
			case EItemKind::Secondary:
			{
				if (bHover)
				{
					FillRect(Out, LayerId, Geometry, FVector2f(0.f, 0.f), Size, HoverFill());
				}
				FrameRect(Out, LayerId + 1, Geometry, FVector2f(0.f, 0.f), Size, 1.f, Ink());
				break;
			}
			}

			int32 MaxLayer = SCompoundWidget::OnPaint(Args, Geometry, CullingRect, Out, LayerId + 2, WidgetStyle, bParentEnabled);

			if (ShowFocus.Get())
			{
				++MaxLayer;
				FrameRect(Out, MaxLayer, Geometry, FVector2f(-FocusRingGap, -FocusRingGap), Size + FVector2f(2.f * FocusRingGap, 2.f * FocusRingGap), 2.f, Ink());
			}
			return MaxLayer;
		}

	private:
		EItemKind Kind = EItemKind::Choice;
		TAttribute<bool> IsChosen;
		TAttribute<bool> ShowFocus;
		TAttribute<bool> CanActivate;
		TWeakPtr<SWidget> FocusOwner;
		FSimpleDelegate OnActivated;
	};

	// ------------------------------------------------------------------------------------------------------------
	// Sheet root: owns state, keyboard focus and all input routing.
	// ------------------------------------------------------------------------------------------------------------
	struct FInit
	{
		bool bFiled = false;
		FText Coordinates;
		TFunction<FText(FName)> GetCopy;
		TFunction<bool(int32)> Submit;
		FSimpleDelegate Close;
	};

	struct FCopy
	{
		FText Title, Specimen, Provenance, Prompt, Choices[3], File, Retry, AtlasTitle, Finding, Evidence, Close, Section, CoreSection, Coordinates;
	};

	class SSurveyReportView final : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SSurveyReportView) {}
		SLATE_END_ARGS()

		void Construct(const FArguments&, const FInit& Init)
		{
			SubmitFn = Init.Submit;
			CloseFn = Init.Close;
			bFiled = Init.bFiled;
			Focus = bFiled ? FocusClose : 0;

			auto Get = [&Init](const TCHAR* Key) -> FText
			{
				return Init.GetCopy ? Init.GetCopy(FName(Key)) : FText::GetEmpty();
			};
			FCopy Copy;
			Copy.Title = Get(TEXT("Report.Title"));
			Copy.Specimen = Get(TEXT("Report.Specimen"));
			Copy.Provenance = Get(TEXT("Report.Provenance"));
			Copy.Prompt = Get(TEXT("Report.Prompt"));
			Copy.Choices[0] = Get(TEXT("Report.ChoiceBands"));
			Copy.Choices[1] = Get(TEXT("Report.ChoiceJoints"));
			Copy.Choices[2] = Get(TEXT("Report.ChoiceClasts"));
			Copy.File = Get(TEXT("Report.File"));
			Copy.Retry = Get(TEXT("Report.Retry"));
			Copy.AtlasTitle = Get(TEXT("Report.AtlasTitle"));
			Copy.Finding = Get(TEXT("Report.Finding"));
			Copy.Evidence = Get(TEXT("Report.Evidence"));
			Copy.Close = Get(TEXT("Report.Close"));
			Copy.Section = Get(TEXT("Report.Section"));         // caption: source plan of the exposure
			Copy.CoreSection = Get(TEXT("Report.CoreSection")); // caption: enlarged end of the player's core
			Copy.Coordinates = Init.Coordinates;

			ChildSlot
			[
				SNew(SOverlay)
				+ SOverlay::Slot()
				[
					SNew(SBorder)
					.BorderImage(WhiteBrush())
					.BorderBackgroundColor(FSlateColor(Scrim()))
					.Padding(0.f)
				]
				+ SOverlay::Slot()
				[
					SNew(SScaleBox)
					.Stretch(EStretch::ScaleToFit)
					[
						SNew(SBox)
						.WidthOverride(CanvasWidth)
						.HeightOverride(CanvasHeight)
						.Padding(SheetMargin)
						[
							SNew(SBorder)
							.BorderImage(SheetBrush())
							.Padding(0.f)
							[
								SNew(SWidgetSwitcher)
								.WidgetIndex_Lambda([this]() { return bFiled ? 1 : 0; })
								+ SWidgetSwitcher::Slot()
								[
									BuildReportPage(Copy)
								]
								+ SWidgetSwitcher::Slot()
								[
									BuildAtlasPage(Copy)
								]
							]
						]
					]
				]
			];

			// One-shot (not polling): take keyboard focus once the sheet is first displayed.
			RegisterActiveTimer(0.f, FWidgetActiveTimerDelegate::CreateSP(this, &SSurveyReportView::ClaimInitialFocus));
		}

		virtual bool SupportsKeyboardFocus() const override
		{
			return true;
		}

		virtual FReply OnFocusReceived(const FGeometry&, const FFocusEvent&) override
		{
			Refresh();
			return FReply::Handled();
		}

		virtual void OnFocusLost(const FFocusEvent&) override
		{
			Refresh();
		}

		virtual FReply OnMouseButtonDown(const FGeometry&, const FPointerEvent&) override
		{
			// The veil and sheet are modal: swallow clicks and keep focus here.
			bShowFocus = false;
			Refresh();
			return FReply::Handled().SetUserFocus(SharedThis(this), EFocusCause::Mouse);
		}

		virtual FReply OnMouseWheel(const FGeometry&, const FPointerEvent&) override
		{
			return FReply::Handled();
		}

		virtual FReply OnKeyDown(const FGeometry&, const FKeyEvent& KeyEvent) override
		{
			const ECommand Command = CommandFromKey(KeyEvent);
			if (Command == ECommand::None)
			{
				return FReply::Unhandled();
			}
			Execute(Command);
			return FReply::Handled();
		}

		virtual FNavigationReply OnNavigation(const FGeometry&, const FNavigationEvent& NavigationEvent) override
		{
			// Analog-stick and other generated navigation that did not arrive as a key.
			switch (NavigationEvent.GetNavigationType())
			{
			case EUINavigation::Up:       Execute(ECommand::Up); break;
			case EUINavigation::Down:     Execute(ECommand::Down); break;
			case EUINavigation::Next:     Execute(ECommand::Next); break;
			case EUINavigation::Previous: Execute(ECommand::Previous); break;
			default: break;
			}
			return FNavigationReply::Stop();
		}

	private:
		enum class ECommand : uint8
		{
			None, Back, Up, Down, Next, Previous, Toggle, Activate, PageUp, PageDown, Pick0, Pick1, Pick2, Absorb
		};

		static constexpr int32 FocusFile = 3;
		static constexpr int32 FocusClose = 4;

		TSharedRef<SWidget> BuildHeader(const FText& Heading, const FText& CloseLabel, TSharedPtr<SReportItem>& OutClose)
		{
			const TWeakPtr<SWidget> Self = SharedThis(this);
			return SNew(SVerticalBox)
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(SheetPadding, 20.f, 22.f, 0.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot()
					.FillWidth(1.f)
					.VAlign(VAlign_Center)
					.Padding(0.f, 0.f, 24.f, 0.f)
					[
						MakeText(Heading, Font(TEXT("Bold"), 26), Ink())
					]
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					[
						SNew(SBox)
						.MinDesiredWidth(132.f)
						.HeightOverride(40.f)
						[
							SAssignNew(OutClose, SReportItem)
							.Kind(EItemKind::Secondary)
							.FocusOwner(Self)
							.ShowFocus_Lambda([this]() { return IsFocusVisible(FocusClose); })
							.OnActivated(FSimpleDelegate::CreateSP(this, &SSurveyReportView::OnClosePressed))
							[
								MakeText(CloseLabel, Font(TEXT("Bold"), 15), Ink(), false)
							]
						]
					]
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(SheetPadding, 14.f, SheetPadding, 0.f)
				[
					MakeBar(Bronze(), 0.f, 2.f)
				];
		}

		static TSharedRef<SWidget> MakeCaption(const FText& Caption)
		{
			return SNew(SBox)
				.MinDesiredHeight(CaptionMinHeight)
				.VAlign(VAlign_Top)
				.Padding(0.f, 0.f, 0.f, 6.f)
				[
					MakeText(Caption, Font(TEXT("Bold"), 15), InkSecondary())
				];
		}

		// Left-hand specimen area (560 wide): enlarged core end on the left, smaller source-plan locator on the right.
		// Identical on the report and the archived atlas page.
		TSharedRef<SWidget> BuildDiagramColumn(const FCopy& Copy)
		{
			return SNew(SBox)
				.WidthOverride(DiagramWidth)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot()
					.AutoWidth()
					[
						SNew(SBox)
						.WidthOverride(CorePanelWidth)
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot()
							.AutoHeight()
							[
								MakeCaption(Copy.CoreSection)
							]
							+ SVerticalBox::Slot()
							.FillHeight(1.f)
							[
								SNew(SCoreEndView)
							]
						]
					]
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.Padding(PanelGap, 0.f, 0.f, 0.f)
					[
						SNew(SBox)
						.WidthOverride(LocatorWidth)
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot()
							.AutoHeight()
							[
								MakeCaption(Copy.Section)
							]
							+ SVerticalBox::Slot()
							.AutoHeight()
							[
								SNew(SBox)
								.HeightOverride(LocatorHeight)
								[
									SNew(SSourcePlanView)
								]
							]
						]
					]
				];
		}

		TSharedRef<SWidget> BuildSpecimenBlock(const FCopy& Copy)
		{
			return SNew(SVerticalBox)
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					MakeText(Copy.Specimen, Font(TEXT("Bold"), 19), Ink())
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(0.f, 4.f, 0.f, 0.f)
				[
					MakeText(Copy.Provenance, Font(TEXT("Regular"), 15), InkSecondary())
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(0.f, 6.f, 0.f, 0.f)
				[
					MakeText(Copy.Coordinates, Font(TEXT("Mono"), 15), Ink())
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(0.f, 14.f)
				[
					MakeBar(Rule(), 0.f, 1.25f) // >1 physical px at 0.83x so the rule cannot round away
				];
		}

		TSharedRef<SWidget> BuildReportPage(const FCopy& Copy)
		{
			const TWeakPtr<SWidget> Self = SharedThis(this);

			TSharedRef<SVerticalBox> ChoiceList = SNew(SVerticalBox);
			for (int32 Index = 0; Index < 3; ++Index)
			{
				ChoiceList->AddSlot()
				.AutoHeight()
				.Padding(0.f, Index == 0 ? 0.f : 8.f, 0.f, 0.f)
				[
					SNew(SBox)
					.MinDesiredHeight(50.f)
					[
						SAssignNew(ChoiceItems[Index], SReportItem)
						.Kind(EItemKind::Choice)
						.FocusOwner(Self)
						.IsChosen_Lambda([this, Index]() { return Selected == Index; })
						.ShowFocus_Lambda([this, Index]() { return IsFocusVisible(Index); })
						.OnActivated(FSimpleDelegate::CreateSP(this, &SSurveyReportView::OnChoicePressed, Index))
						[
							MakeText(Copy.Choices[Index], Font(TEXT("Regular"), 17), Ink())
						]
					]
				];
			}

			return SNew(SVerticalBox)
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					BuildHeader(Copy.Title, Copy.Close, ReportCloseItem)
				]
				+ SVerticalBox::Slot()
				.FillHeight(1.f)
				.Padding(SheetPadding, 16.f, SheetPadding, 24.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot()
					.AutoWidth()
					[
						BuildDiagramColumn(Copy)
					]
					+ SHorizontalBox::Slot()
					.FillWidth(1.f)
					.Padding(ColumnGap - FocusRingRoom, 0.f, 0.f, 0.f)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot()
						.FillHeight(1.f)
						[
							SAssignNew(ReportScroll, SScrollBox)
							.Style(&PlainScrollBoxStyle())
							.ScrollBarStyle(&PlainScrollBarStyle())
							.ScrollBarThickness(FVector2D(4.0, 4.0))
							+ SScrollBox::Slot()
							.Padding(FocusRingRoom)
							[
								SNew(SVerticalBox)
								+ SVerticalBox::Slot()
								.AutoHeight()
								[
									BuildSpecimenBlock(Copy)
								]
								+ SVerticalBox::Slot()
								.AutoHeight()
								.Padding(0.f, 0.f, 0.f, 12.f)
								[
									MakeText(Copy.Prompt, Font(TEXT("Regular"), 16), Ink())
								]
								+ SVerticalBox::Slot()
								.AutoHeight()
								[
									ChoiceList
								]
							]
						]
						+ SVerticalBox::Slot()
						.AutoHeight()
						.Padding(FocusRingRoom, 10.f, FocusRingRoom, 0.f)
						[
							SNew(SHorizontalBox)
							.Visibility_Lambda([this]() { return bShowRetry && !bFiled ? EVisibility::Visible : EVisibility::Collapsed; })
							+ SHorizontalBox::Slot()
							.AutoWidth()
							[
								MakeBar(Bronze(), 3.f, 0.f)
							]
							+ SHorizontalBox::Slot()
							.FillWidth(1.f)
							.VAlign(VAlign_Center)
							.Padding(10.f, 2.f, 0.f, 2.f)
							[
								MakeText(Copy.Retry, Font(TEXT("Regular"), 15), Ink())
							]
						]
						+ SVerticalBox::Slot()
						.AutoHeight()
						.Padding(FocusRingRoom, 12.f, FocusRingRoom, FocusRingRoom)
						[
							SNew(SBox)
							.HeightOverride(50.f)
							[
								SAssignNew(FileItem, SReportItem)
								.Kind(EItemKind::Primary)
								.FocusOwner(Self)
								.CanActivate_Lambda([this]() { return Selected != INDEX_NONE && !bFiled; })
								.ShowFocus_Lambda([this]() { return IsFocusVisible(FocusFile); })
								.OnActivated(FSimpleDelegate::CreateSP(this, &SSurveyReportView::OnFilePressed))
								[
									SNew(STextBlock)
									.Text(Copy.File)
									.Font(Font(TEXT("Bold"), 16))
									.ColorAndOpacity_Lambda([this]() { return FSlateColor(Selected != INDEX_NONE ? Paper() : InkSecondary()); })
								]
							]
						]
					]
				];
		}

		TSharedRef<SWidget> BuildAtlasPage(const FCopy& Copy)
		{
			return SNew(SVerticalBox)
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					BuildHeader(Copy.AtlasTitle, Copy.Close, AtlasCloseItem)
				]
				+ SVerticalBox::Slot()
				.FillHeight(1.f)
				.Padding(SheetPadding, 16.f, SheetPadding, 24.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot()
					.AutoWidth()
					[
						BuildDiagramColumn(Copy)
					]
					+ SHorizontalBox::Slot()
					.FillWidth(1.f)
					.Padding(ColumnGap - FocusRingRoom, 0.f, 0.f, 0.f)
					[
						SAssignNew(AtlasScroll, SScrollBox)
						.Style(&PlainScrollBoxStyle())
						.ScrollBarStyle(&PlainScrollBarStyle())
						.ScrollBarThickness(FVector2D(4.0, 4.0))
						+ SScrollBox::Slot()
						.Padding(FocusRingRoom)
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot()
							.AutoHeight()
							[
								BuildSpecimenBlock(Copy)
							]
							+ SVerticalBox::Slot()
							.AutoHeight()
							[
								MakeText(Copy.Finding, Font(TEXT("Bold"), 19), Ink())
							]
							+ SVerticalBox::Slot()
							.AutoHeight()
							.Padding(0.f, 10.f, 0.f, 0.f)
							[
								MakeText(Copy.Evidence, Font(TEXT("Regular"), 16), Ink())
							]
						]
					]
				];
		}

		EActiveTimerReturnType ClaimInitialFocus(double, float)
		{
			if (FSlateApplication::IsInitialized())
			{
				FSlateApplication::Get().SetAllUserFocus(SharedThis(this), EFocusCause::SetDirectly);
			}
			return EActiveTimerReturnType::Stop;
		}

		ECommand CommandFromKey(const FKeyEvent& KeyEvent) const
		{
			const FKey Key = KeyEvent.GetKey();
			// Platform accept/back swaps are covered by GetNavigationActionFromKey below.
			if (Key == EKeys::Escape || Key == EKeys::Gamepad_FaceButton_Right) return ECommand::Back;
			if (Key == EKeys::Up || Key == EKeys::Gamepad_DPad_Up || Key == EKeys::Gamepad_LeftStick_Up) return ECommand::Up;
			if (Key == EKeys::Down || Key == EKeys::Gamepad_DPad_Down || Key == EKeys::Gamepad_LeftStick_Down) return ECommand::Down;
			if (Key == EKeys::Tab) return KeyEvent.IsShiftDown() ? ECommand::Previous : ECommand::Next;
			if (Key == EKeys::SpaceBar) return ECommand::Toggle;
			if (Key == EKeys::Enter || Key == EKeys::Gamepad_FaceButton_Bottom) return ECommand::Activate;
			if (Key == EKeys::PageUp) return ECommand::PageUp;
			if (Key == EKeys::PageDown) return ECommand::PageDown;
			if (Key == EKeys::One || Key == EKeys::NumPadOne) return ECommand::Pick0;
			if (Key == EKeys::Two || Key == EKeys::NumPadTwo) return ECommand::Pick1;
			if (Key == EKeys::Three || Key == EKeys::NumPadThree) return ECommand::Pick2;
			if (Key == EKeys::Left || Key == EKeys::Right || Key == EKeys::Gamepad_DPad_Left || Key == EKeys::Gamepad_DPad_Right) return ECommand::Absorb;

			if (FSlateApplication::IsInitialized())
			{
				const EUINavigationAction Action = FSlateApplication::Get().GetNavigationActionFromKey(KeyEvent);
				if (Action == EUINavigationAction::Back) return ECommand::Back;
				if (Action == EUINavigationAction::Accept) return ECommand::Activate;
			}
			return ECommand::None;
		}

		void Execute(ECommand Command)
		{
			if (Command == ECommand::Back)
			{
				OnClosePressed();
				return;
			}

			bShowFocus = true;
			if (bFiled)
			{
				ExecuteAtlas(Command);
			}
			else
			{
				ExecuteReport(Command);
			}
			Refresh();
		}

		void ExecuteAtlas(ECommand Command)
		{
			Focus = FocusClose;
			switch (Command)
			{
			case ECommand::Up:       ScrollBy(AtlasScroll, -48.f); break;
			case ECommand::Down:     ScrollBy(AtlasScroll, 48.f); break;
			case ECommand::PageUp:   ScrollBy(AtlasScroll, -240.f); break;
			case ECommand::PageDown: ScrollBy(AtlasScroll, 240.f); break;
			case ECommand::Toggle:
			case ECommand::Activate: OnClosePressed(); break;
			default: break;
			}
		}

		void ExecuteReport(ECommand Command)
		{
			const bool bInChoices = Focus >= 0 && Focus < 3;
			const int32 GroupEntry = Selected != INDEX_NONE ? Selected : 0;

			switch (Command)
			{
			case ECommand::Up:
				if (bInChoices)
				{
					if (Selected == INDEX_NONE)  { Select(Focus); }
					else if (Focus > 0)          { Select(--Focus); }
					else                         { Focus = FocusClose; }
				}
				else if (Focus == FocusFile)
				{
					Focus = Selected != INDEX_NONE ? Selected : 2;
				}
				break;

			case ECommand::Down:
				if (bInChoices)
				{
					if (Selected == INDEX_NONE)  { Select(Focus); }
					else if (Focus < 2)          { Select(++Focus); }
					else                         { Focus = FocusFile; }
				}
				else if (Focus == FocusClose)
				{
					Focus = GroupEntry;
				}
				break;

			case ECommand::Next:
				Focus = bInChoices ? FocusFile : (Focus == FocusFile ? FocusClose : GroupEntry);
				break;

			case ECommand::Previous:
				Focus = bInChoices ? FocusClose : (Focus == FocusClose ? FocusFile : GroupEntry);
				break;

			case ECommand::Toggle:
				if (bInChoices)             { Select(Focus); }
				else if (Focus == FocusFile) { FileSelection(); }
				else                         { OnClosePressed(); }
				break;

			case ECommand::Activate:
				if (bInChoices)
				{
					if (Selected == INDEX_NONE) { Select(Focus); }
					Focus = FocusFile;
				}
				else if (Focus == FocusFile) { FileSelection(); }
				else                         { OnClosePressed(); }
				break;

			case ECommand::Pick0: Select(0); Focus = 0; break;
			case ECommand::Pick1: Select(1); Focus = 1; break;
			case ECommand::Pick2: Select(2); Focus = 2; break;

			case ECommand::PageUp:   ScrollBy(ReportScroll, -240.f); break;
			case ECommand::PageDown: ScrollBy(ReportScroll, 240.f); break;
			default: break;
			}

			if (!bFiled && Focus >= 0 && Focus < 3 && ReportScroll.IsValid() && ChoiceItems[Focus].IsValid())
			{
				ReportScroll->ScrollDescendantIntoView(ChoiceItems[Focus], false);
			}
		}

		void Select(int32 Index)
		{
			if (Selected != Index)
			{
				Selected = Index;
				bShowRetry = false;
			}
		}

		void FileSelection()
		{
			if (bFiled || bSubmitting || Selected == INDEX_NONE)
			{
				return;
			}
			bSubmitting = true;
			const bool bAccepted = SubmitFn ? SubmitFn(Selected) : false;
			bSubmitting = false;

			if (bAccepted)
			{
				bFiled = true;           // Submit is never called again from here on.
				bShowRetry = false;
				Focus = FocusClose;
				if (AtlasScroll.IsValid())
				{
					AtlasScroll->SetScrollOffset(0.f);
				}
			}
			else
			{
				bShowRetry = true;       // report stays open; the player can change the observation and file again
				Focus = FocusFile;
			}
			Refresh();
		}

		void OnChoicePressed(int32 Index)
		{
			if (bFiled)
			{
				return;
			}
			bShowFocus = false;
			Select(Index);
			Focus = Index;
			Refresh();
		}

		void OnFilePressed()
		{
			bShowFocus = false;
			Focus = FocusFile;
			FileSelection();
		}

		void OnClosePressed()
		{
			CloseFn.ExecuteIfBound();
		}

		bool IsFocusVisible(int32 Index) const
		{
			return bShowFocus && Focus == Index && HasAnyUserFocusOrFocusedDescendants();
		}

		static void ScrollBy(const TSharedPtr<SScrollBox>& Box, float Delta)
		{
			if (Box.IsValid())
			{
				const float End = FMath::Max(0.f, Box->GetScrollOffsetOfEnd());
				Box->SetScrollOffset(FMath::Clamp(Box->GetScrollOffset() + Delta, 0.f, End));
			}
		}

		void Refresh()
		{
			for (const TSharedPtr<SReportItem>& Item : ChoiceItems)
			{
				if (Item.IsValid()) { Item->Invalidate(EInvalidateWidgetReason::Paint); }
			}
			if (FileItem.IsValid())        { FileItem->Invalidate(EInvalidateWidgetReason::Paint); }
			if (ReportCloseItem.IsValid()) { ReportCloseItem->Invalidate(EInvalidateWidgetReason::Paint); }
			if (AtlasCloseItem.IsValid())  { AtlasCloseItem->Invalidate(EInvalidateWidgetReason::Paint); }
			Invalidate(EInvalidateWidgetReason::Layout);
		}

		TFunction<bool(int32)> SubmitFn;
		FSimpleDelegate CloseFn;

		bool bFiled = false;
		bool bShowRetry = false;
		bool bShowFocus = true;
		bool bSubmitting = false;
		int32 Selected = INDEX_NONE;
		int32 Focus = 0; // 0..2 choices, 3 file, 4 close

		TSharedPtr<SReportItem> ChoiceItems[3];
		TSharedPtr<SReportItem> FileItem;
		TSharedPtr<SReportItem> ReportCloseItem;
		TSharedPtr<SReportItem> AtlasCloseItem;
		TSharedPtr<SScrollBox> ReportScroll;
		TSharedPtr<SScrollBox> AtlasScroll;
	};
} // namespace SurveyReportViewPrivate

TSharedRef<SWidget> MakeSurveyReportView(bool bFiled, FText Coordinates, TFunction<FText(FName)> GetCopy, TFunction<bool(int32)> Submit, FSimpleDelegate Close)
{
	SurveyReportViewPrivate::FInit Init;
	Init.bFiled = bFiled;
	Init.Coordinates = MoveTemp(Coordinates);
	Init.GetCopy = MoveTemp(GetCopy);
	Init.Submit = MoveTemp(Submit);
	Init.Close = MoveTemp(Close);
	return SNew(SurveyReportViewPrivate::SSurveyReportView, Init);
}
