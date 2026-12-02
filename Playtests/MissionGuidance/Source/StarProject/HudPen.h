#pragma once

#include "CoreMinimal.h"
#include "Fonts/SlateFontInfo.h"
#include "UObject/StrongObjectPtr.h"

class UCanvas;
class UFont;

// Anti-aliased shapes and runtime-rasterized type on the HUD canvas.
// Positions are pixels. S converts 1080-line design units to pixels.
class FHudPen
{
public:
    enum class EAlign : uint8 { Left, Centre, Right };

    FHudPen();
    void Begin(UCanvas& Target);

    float W=0.f,H=0.f,S=1.f;

    // Type sizes are em heights in design units, so a face keeps its proportions at any resolution.
    FSlateFontInfo Instrument(float Em) const;
    FSlateFontInfo Label(float Em,int32 Tracking=0) const;
    FSlateFontInfo Body(float Em) const;

    float Width(const FString& Text,const FSlateFontInfo& Font) const;
    // Y is the baseline.
    void Write(const FString& Text,const FSlateFontInfo& Font,float X,float Y,FLinearColor Color,EAlign Align=EAlign::Left,float Halo=.5f) const;

    void Shape(TConstArrayView<FVector2f> Convex,FLinearColor Color,float Feather=1.1f) const;
    void Box(float X,float Y,float Width,float Height,float Radius,FLinearColor Color) const;
    void Line(FVector2f A,FVector2f B,float Thickness,FLinearColor Color) const;
    void Diamond(FVector2f Centre,float Radius,FLinearColor Color,float Feather=1.1f) const;
    // Angles run clockwise from twelve o'clock, in turns.
    void Arc(FVector2f Centre,float Radius,float Thickness,float From,float To,FLinearColor Color) const;
    // A dark band that fades out at both ends, behind centred type over bright ground.
    void Band(float X,float Y,float HalfWidth,float HalfHeight,float Alpha) const;

private:
    UCanvas* Canvas=nullptr;
    TSharedPtr<const FCompositeFont> InstrumentFace;
    TStrongObjectPtr<UFont> RuntimeCache;
    struct FPoint { FVector2f P; FLinearColor Color; };
    void Triangles(TConstArrayView<FPoint> Points) const;
};
