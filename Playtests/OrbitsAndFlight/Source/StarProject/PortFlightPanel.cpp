#include "PortFlightOperations.h"
#include "HudPen.h"
#include "PortCraftPerformance.h"
#include "SurveyTerrain.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Canvas.h"
#include "Engine/CanvasRenderTarget2D.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/App.h"

namespace
{
// The face is 103 cm wide and 37 cm high. Match its aspect so the bank angle
// and the circular scales survive the mesh's full-width UV mapping.
constexpr int32 PanelWidth=1408,PanelHeight=512;
const FLinearColor Case(.047f,.032f,.019f),Rim(.24f,.17f,.10f),Face(.009f,.008f,.006f);
const FLinearColor Ivory(.98f,.70f,.36f),Amber(1.f,.23f,.012f),Steel(.53f,.39f,.21f);
using Align=FHudPen::EAlign;

void Legend(FHudPen& Pen,const FString& Text,float X,float Y,float Size,FLinearColor Colour=Ivory,Align Anchor=Align::Centre)
{
    Pen.Write(Text,Pen.Instrument(Size/Pen.S),X,Y,Colour,Anchor,0.f);
}

void Dial(FHudPen& Pen,float X,const TCHAR* Name,const FString& Readout,double Value,int32 Maximum)
{
    const FVector2f Centre(X,221.f);
    Pen.Box(X-187,34,374,374,187,Face);
    Pen.Arc(Centre,184,7,0,1,Face);
    Pen.Arc(Centre,179,5,0,1,Rim);
    Pen.Arc(Centre,181,2,.65f,1.11f,Steel);
    Pen.Arc(Centre,175,2,.14f,.63f,Steel);
    auto Direction=[](double Fraction)
    {
        const double Angle=FMath::DegreesToRadians(132.+276.*Fraction);
        return FVector2f(float(FMath::Cos(Angle)),float(FMath::Sin(Angle)));
    };
    for(int32 Mark=0;Mark<=40;++Mark)
    {
        const FVector2f Ray=Direction(Mark/40.);
        const bool Major=Mark%5==0;
        Pen.Line(Centre+Ray*(Major?134.f:146.f),Centre+Ray*158.f,Major?5.f:2.f,Ivory);
        if(Mark%10==0)
        {
            const FVector2f Label=Centre+Ray*108.f;
            Legend(Pen,FString::FromInt(Mark*Maximum/40),Label.X,Label.Y+10,28);
        }
    }
    Legend(Pen,Name,X,276,28,Steel);
    Legend(Pen,Readout,X,365,38);
    const FVector2f Needle=Direction(FMath::Clamp(Value/Maximum,0.,1.));
    Pen.Line(Centre-Needle*22.f,Centre+Needle*142.f,10,Face);
    Pen.Line(Centre-Needle*22.f,Centre+Needle*142.f,6,Amber);
    Pen.Box(X-12,209,24,24,12,Steel);
    Pen.Line({X-5,225},{X+5,217},2,Face);
}

void Horizon(FHudPen& Pen,double Pitch,double Bank)
{
    const FVector2f Centre(704,216);
    const double Angle=FMath::DegreesToRadians(Bank);
    const FVector2f Across(float(FMath::Cos(Angle)),float(-FMath::Sin(Angle)));
    const FVector2f Down(-Across.Y,Across.X);
    const FVector2f Level=Centre+Down*float(6.*Pitch);
    const FLinearColor Sky(.075f,.124f,.133f),Ground(.28f,.104f,.014f);
    Pen.Box(458,94,492,244,0,Sky);
    const FVector2f Left=Level-Across*940.f,Right=Level+Across*940.f;
    const FVector2f Earth[]={Left,Right,Right+Down*1100.f,Left+Down*1100.f};
    Pen.Shape(Earth,Ground);
    Pen.Line(Left,Right,4,Ivory);
    for(int32 Mark=-80;Mark<=80;Mark+=5)
    {
        if(!Mark || FMath::Abs(Pitch-Mark)>25.)continue;
        const FVector2f At=Level-Down*float(Mark*6);
        const float Length=Mark%10==0?41.f:19.f;
        Pen.Line(At-Across*Length,At+Across*Length,3,Ivory);
        if(Mark%10==0)
        {
            const FVector2f Label=At+Across*74.f;
            Legend(Pen,FString::FromInt(Mark),Label.X,Label.Y+9,23);
        }
    }
    // The fixed wing reference stays level with the pilot's seat.
    for(float Side:{-1.f,1.f})
    {
        const FVector2f Inner=Centre+FVector2f(Side*35.f,0);
        const FVector2f Outer=Centre+FVector2f(Side*110.f,0);
        Pen.Line(Inner,Outer,12,Face);
        Pen.Line(Inner,Outer,7,Amber);
        Pen.Line(Inner,Inner+FVector2f(0,15),7,Amber);
    }
    Pen.Diamond(Centre,10,Face);
    Pen.Diamond(Centre,6,Amber);
    // The four sides of the fixed bezel mask the moving card at every bank angle.
    Pen.Box(0,0,458,PanelHeight,0,Case);
    Pen.Box(950,0,PanelWidth-950,PanelHeight,0,Case);
    Pen.Box(458,0,492,94,0,Case);
    Pen.Box(458,338,492,PanelHeight-338,0,Case);
    Pen.Line({458,92},{950,92},4,Rim);
    Pen.Line({458,340},{950,340},4,Rim);
}
}

void APortFlightOperations::FitFlightPanel(UStaticMeshComponent& Cockpit)
{
    if(!FApp::CanEverRender() || !GetWorld()->IsGameWorld())return;
    int32 Slot=INDEX_NONE;
    for(int32 Index=0;Index<Cockpit.GetNumMaterials();++Index)
    {
        const auto* Material=Cockpit.GetMaterial(Index);
        if(Material && Material->GetFName()==TEXT("M_Instruments")){Slot=Index;break;}
    }
    if(Slot==INDEX_NONE)return;
    auto* Display=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Survey/CrewCabin/Finishes/M_DeckDisplay.M_DeckDisplay"));
    if(!Display)return;
    FlightPanel=UCanvasRenderTarget2D::CreateCanvasRenderTarget2D(this,UCanvasRenderTarget2D::StaticClass(),PanelWidth,PanelHeight);
    if(!FlightPanel)return;
    FlightPanel->ClearColor=Face;
    FlightPanel->bForceLinearGamma=true;
    FlightPanel->UpdateResourceImmediate();
    if(!PanelPen)PanelPen=MakeShared<FHudPen>();
    FlightPanel->OnCanvasRenderTargetUpdate.AddDynamic(this,&APortFlightOperations::PaintFlightPanel);
    Reading={};
    FlightPanel->FastUpdateResource();
    auto* Finish=Cockpit.CreateDynamicMaterialInstance(Slot,Display);
    Finish->SetTextureParameterValue(TEXT("DisplayAtlas"),FlightPanel);
    Finish->SetScalarParameterValue(TEXT("Luminance"),1.35f);
}

void APortFlightOperations::ReadFlightPanel(const FPortFlightLog& Flight,double Dt)
{
    NextPanelPaint-=Dt;
    const bool Entering=!Flight.bChase && !bPanelInView;
    bPanelInView=!Flight.bChase;
    if(NextPanelPaint>0. && !Entering)return;
    NextPanelPaint=bPanelInView?.04:.25;

    // Measure against the local vertical even when the apron is far behind the ship.
    const FVector Radial=SurveySystem::LocalCm(SurfaceBody,PlayerRig->GetComponentLocation(),GetWorld());
    const FVector Up=Radial.GetSafeNormal();
    const FVector Speed=GetActorTransform().TransformVectorNoScale(Flight.VelocityMS);
    const FVector Vertical=PlayerRig->GetComponentQuat().UnrotateVector(Up);
    Reading.Powered=true;
    Reading.Pitch=FMath::RadiansToDegrees(FMath::Atan2(Vertical.X,FVector2D(Vertical.Y,Vertical.Z).Size()));
    Reading.Bank=FMath::RadiansToDegrees(FMath::Atan2(-Vertical.Y,Vertical.Z));
    Reading.GroundSpeed=FVector::VectorPlaneProject(Speed,Up).Size();
    Reading.Climb=Speed.Dot(Up);
    Reading.Clearance=FMath::Max(0.,(Radial.Size()-SurveyTerrain::GroundRadius(Up,SurfaceBody))*.01);
    Reading.FuelPercent=100.*Flight.FuelKg/FPortCraftPerformance::Get(Flight.Rig).TankKg;
    FlightPanel->FastUpdateResource();
}

void APortFlightOperations::PaintFlightPanel(UCanvas* Canvas,int32 Width,int32 Height)
{
    if(!Canvas || !PanelPen)return;
    FHudPen& Pen=*PanelPen;
    Pen.Begin(*Canvas);
    Pen.Box(0,0,Width,Height,0,Case);
    if(Reading.Powered) Horizon(Pen,Reading.Pitch,Reading.Bank);
    else Pen.Box(458,94,492,244,4,Face);
    for(float X:{32.f,1376.f})
        for(float Y:{32.f,396.f})
        {
            Pen.Box(X-13,Y-13,26,26,13,Face);
            Pen.Box(X-9,Y-9,18,18,9,Rim);
            Pen.Line({X-5,Y+5},{X+5,Y-5},3,Face);
        }
    const FString Speed=Reading.Powered?FString::Printf(TEXT("%.0f m/s"),Reading.GroundSpeed):FString();
    const FString Fuel=Reading.Powered?FString::Printf(TEXT("%.1f %%"),Reading.FuelPercent):FString();
    Dial(Pen,227,TEXT("GROUND"),Speed,Reading.GroundSpeed,200);
    Dial(Pen,1181,TEXT("FUEL"),Fuel,Reading.FuelPercent,100);
    if(!Reading.Powered)return;
    const FString Body=StaticEnum<ESurveyBody>()->GetNameStringByValue(int64(SurfaceBody)).ToUpper();
    Legend(Pen,Body,458,69,36,Ivory,Align::Left);
    Legend(Pen,FString::Printf(TEXT("%.0f m AGL"),Reading.Clearance),950,69,37,Ivory,Align::Right);
    Legend(Pen,FString::Printf(TEXT("V/S %+.1f m/s"),Reading.Climb),458,380,32,Ivory,Align::Left);
    const bool Moving=Gear>.01 && Gear<.99;
    const TCHAR* GearText=Moving?TEXT("GEAR MOVING"):Gear>=.99?TEXT("GEAR DOWN"):TEXT("GEAR UP");
    Legend(Pen,GearText,950,380,30,Moving?Amber:Ivory,Align::Right);
}
