#include "HudPen.h"
#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Font.h"
#include "Fonts/CompositeFont.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Misc/Paths.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"

namespace
{
constexpr float PointsPerPixel=72.f/96.f;
TSharedRef<FSlateFontMeasure> Measure() { return FSlateApplication::Get().GetRenderer()->GetFontMeasureService(); }
}

FHudPen::FHudPen()
{
    InstrumentFace=MakeShared<FStandaloneCompositeFont>(NAME_None,FPaths::ProjectContentDir()/TEXT("SurveyData/Fonts/SurveyInstrument.ttf"),
        EFontHinting::Default,EFontLoadingPolicy::LazyLoad);
    // Canvas text asks a font object which glyph cache to use, even when a Slate face is supplied.
    RuntimeCache.Reset(NewObject<UFont>(GetTransientPackage()));
    RuntimeCache->FontCacheType=EFontCacheType::Runtime;
}

void FHudPen::Begin(UCanvas& Target)
{
    Canvas=&Target;
    W=Target.ClipX;
    H=Target.ClipY;
    S=FMath::Max(.70f,FMath::Min(H/1080.f,W/1500.f));
}

FSlateFontInfo FHudPen::Instrument(float Em) const
{
    return FSlateFontInfo(InstrumentFace,FMath::RoundToFloat(Em*S)*PointsPerPixel);
}

FSlateFontInfo FHudPen::Label(float Em,int32 Tracking) const
{
    FSlateFontInfo Font=FCoreStyle::GetDefaultFontStyle("BoldCondensed",FMath::RoundToFloat(Em*S)*PointsPerPixel);
    Font.LetterSpacing=Tracking;
    return Font;
}

FSlateFontInfo FHudPen::Body(float Em) const
{
    return FCoreStyle::GetDefaultFontStyle("Regular",FMath::RoundToFloat(Em*S)*PointsPerPixel);
}

namespace
{
// The canvas ignores Slate letter spacing, so it is measured and applied here.
float Spacing(const FSlateFontInfo& Font) { return Font.LetterSpacing*Font.Size/(1000.f*PointsPerPixel); }
}

float FHudPen::Width(const FString& Text,const FSlateFontInfo& Font) const
{
    FSlateFontInfo Plain=Font;
    Plain.LetterSpacing=0;
    return FVector2f(Measure()->Measure(Text,Plain)).X+Spacing(Font)*FMath::Max(0,Text.Len()-1);
}

void FHudPen::Write(const FString& Text,const FSlateFontInfo& Font,float X,float Y,FLinearColor Color,EAlign Align,float Halo) const
{
    if(Text.IsEmpty() || Color.A<=.004f) return;
    const auto Service=Measure();
    if(Align!=EAlign::Left) X-=Width(Text,Font)*(Align==EAlign::Centre?.5f:1.f);
    const float Top=Y-Service->GetMaxCharacterHeight(Font)-Service->GetBaseline(Font);
    const FVector2D Position(FMath::RoundToFloat(X),FMath::RoundToFloat(Top));
    const FText Value=FText::FromString(Text);
    auto Pass=[&](FVector2D Offset,FLinearColor Ink)
    {
        FCanvasTextItem Item(Position+Offset,Value,Font,Ink);
        Item.Font=RuntimeCache.Get();
        Item.HorizSpacingAdjust=Spacing(Font);
        Canvas->DrawItem(Item);
    };
    if(Halo>0.f)
    {
        // A tight edge keeps thin strokes readable on a bright sky. The wider ring softens it into a glow.
        const FLinearColor Dark(.004f,.007f,.010f,1.f);
        const float Near=FMath::Max(1.f,1.15f*S),Far=FMath::Max(2.f,2.7f*S),Strength=Halo*Color.A*Color.A;
        for(int32 I=0;I<8;++I)
        {
            const float A=I*UE_PI*.25f;
            const FVector2D D(FMath::Cos(A),FMath::Sin(A));
            Pass(D*Far,Dark.CopyWithNewOpacity(.11f*Strength));
            Pass(D*Near,Dark.CopyWithNewOpacity(.34f*Strength));
        }
    }
    Pass(FVector2D::ZeroVector,Color);
}

void FHudPen::Triangles(TConstArrayView<FPoint> Points) const
{
    TArray<FCanvasUVTri> List;
    List.Reserve(Points.Num()/3);
    for(int32 I=0;I+2<Points.Num();I+=3)
    {
        FCanvasUVTri& T=List.AddDefaulted_GetRef();
        T.V0_Pos=FVector2D(Points[I].P); T.V0_Color=Points[I].Color;
        T.V1_Pos=FVector2D(Points[I+1].P); T.V1_Color=Points[I+1].Color;
        T.V2_Pos=FVector2D(Points[I+2].P); T.V2_Color=Points[I+2].Color;
    }
    if(List.IsEmpty()) return;
    FCanvasTriangleItem Item(List,GWhiteTexture);
    Item.BlendMode=SE_BLEND_Translucent;
    Canvas->DrawItem(Item);
}

void FHudPen::Shape(TConstArrayView<FVector2f> P,FLinearColor Color,float Feather) const
{
    const int32 N=P.Num();
    if(N<3 || Color.A<=.004f) return;
    float Area=0.f;
    for(int32 I=0;I<N;++I) Area+=FVector2f::CrossProduct(P[I],P[(I+1)%N]);
    const float Side=Area>=0.f?1.f:-1.f;
    TArray<FVector2f,TInlineAllocator<24>> In,Out;
    for(int32 I=0;I<N;++I)
    {
        const FVector2f A=(P[I]-P[(I+N-1)%N]).GetSafeNormal(),B=(P[(I+1)%N]-P[I]).GetSafeNormal();
        const FVector2f NormalA(A.Y*Side,-A.X*Side),NormalB(B.Y*Side,-B.X*Side);
        const FVector2f Mitre=(NormalA+NormalB)/FMath::Max(.35f,1.f+FVector2f::DotProduct(NormalA,NormalB));
        In.Add(P[I]-Mitre*(.5f*Feather));
        Out.Add(P[I]+Mitre*(.5f*Feather));
    }
    const FLinearColor Clear=Color.CopyWithNewOpacity(0.f);
    TArray<FPoint,TInlineAllocator<200>> Mesh;
    for(int32 I=1;I+1<N;++I) { Mesh.Add({In[0],Color}); Mesh.Add({In[I],Color}); Mesh.Add({In[I+1],Color}); }
    for(int32 I=0;I<N;++I)
    {
        const int32 J=(I+1)%N;
        Mesh.Add({In[I],Color}); Mesh.Add({Out[I],Clear}); Mesh.Add({Out[J],Clear});
        Mesh.Add({In[I],Color}); Mesh.Add({Out[J],Clear}); Mesh.Add({In[J],Color});
    }
    Triangles(Mesh);
}

void FHudPen::Box(float X,float Y,float BoxWidth,float BoxHeight,float Radius,FLinearColor Color) const
{
    Radius=FMath::Min3(Radius,BoxWidth*.5f,BoxHeight*.5f);
    TArray<FVector2f,TInlineAllocator<24>> P;
    const FVector2f Corners[]={{X+BoxWidth-Radius,Y+Radius},{X+BoxWidth-Radius,Y+BoxHeight-Radius},{X+Radius,Y+BoxHeight-Radius},{X+Radius,Y+Radius}};
    for(int32 C=0;C<4;++C)
        for(int32 I=0;I<=3;++I)
        {
            const float A=(C-1+I/3.f)*UE_HALF_PI;
            P.Add(Corners[C]+Radius*FVector2f(FMath::Cos(A),FMath::Sin(A)));
        }
    Shape(P,Color);
}

void FHudPen::Line(FVector2f A,FVector2f B,float Thickness,FLinearColor Color) const
{
    const FVector2f Along=(B-A).GetSafeNormal(),Across=FVector2f(-Along.Y,Along.X)*(.5f*Thickness);
    if(Along.IsNearlyZero()) return;
    const FVector2f P[]={A-Across,B-Across,B+Across,A+Across};
    Shape(P,Color);
}

void FHudPen::Diamond(FVector2f C,float R,FLinearColor Color,float Feather) const
{
    const FVector2f P[]={C+FVector2f(0.f,-R),C+FVector2f(R,0.f),C+FVector2f(0.f,R),C+FVector2f(-R,0.f)};
    Shape(P,Color,Feather);
}

void FHudPen::Arc(FVector2f C,float R,float Thickness,float From,float To,FLinearColor Color) const
{
    if(To<=From || Color.A<=.004f) return;
    const int32 Steps=FMath::Max(3,FMath::CeilToInt((To-From)*FMath::Max(28.f,R*1.5f)));
    const FLinearColor Clear=Color.CopyWithNewOpacity(0.f);
    const float Half=.5f*Thickness;
    const float Radii[]={R-Half-.55f,R-Half+.55f,R+Half-.55f,R+Half+.55f};
    TArray<FPoint> Mesh;
    Mesh.Reserve(Steps*18);
    auto At=[&](int32 I,int32 Ring)
    {
        const float A=(From+(To-From)*I/Steps)*UE_TWO_PI;
        return FPoint{C+Radii[Ring]*FVector2f(FMath::Sin(A),-FMath::Cos(A)),Ring==0 || Ring==3?Clear:Color};
    };
    for(int32 I=0;I<Steps;++I)
        for(int32 Ring=0;Ring<3;++Ring)
        {
            Mesh.Add(At(I,Ring)); Mesh.Add(At(I+1,Ring)); Mesh.Add(At(I+1,Ring+1));
            Mesh.Add(At(I,Ring)); Mesh.Add(At(I+1,Ring+1)); Mesh.Add(At(I,Ring+1));
        }
    Triangles(Mesh);
}

void FHudPen::Band(float X,float Y,float HalfWidth,float HalfHeight,float Alpha) const
{
    if(Alpha<=.004f) return;
    // Opacity falls off along both axes, so no edge reads as a panel.
    constexpr int32 Columns=20,Rows=10;
    auto At=[&](int32 I,int32 J)
    {
        const float U=2.f*I/Columns-1.f,V=2.f*J/Rows-1.f;
        const float A=FMath::Square(FMath::Cos(U*UE_HALF_PI)),B=FMath::Square(FMath::Cos(V*UE_HALF_PI));
        return FPoint{{X+U*HalfWidth,Y+V*HalfHeight},FLinearColor(.006f,.010f,.014f,Alpha*A*B)};
    };
    TArray<FPoint> Mesh;
    Mesh.Reserve(Columns*Rows*6);
    for(int32 I=0;I<Columns;++I)
        for(int32 J=0;J<Rows;++J)
        {
            Mesh.Add(At(I,J)); Mesh.Add(At(I+1,J)); Mesh.Add(At(I+1,J+1));
            Mesh.Add(At(I,J)); Mesh.Add(At(I+1,J+1)); Mesh.Add(At(I,J+1));
        }
    Triangles(Mesh);
}
