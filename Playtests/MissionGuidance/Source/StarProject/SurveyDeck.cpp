#include "SurveyDeck.h"
#include "SurveyTerrain.h"
#include "SurveyWeather.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Canvas.h"
#include "Engine/StaticMesh.h"
#include "CanvasItem.h"
#include "Engine/CanvasRenderTarget2D.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
const FLinearColor Black(.004f,.006f,.005f,1.f), Green(.34f,.95f,.47f,1.f), Dim(.09f,.30f,.14f,1.f),
    Amber(.98f,.57f,.20f,1.f), Ink(.86f,.84f,.66f,1.f), Soft(.28f,.27f,.21f,1.f);
struct FInk
{
    UCanvas* C;
    void Line(double X,double Y,double U,double V,FLinearColor Col,float Weight=1.f) const
    { C->K2_DrawLine(FVector2D(X,Y),FVector2D(U,V),Weight,Col); }
    void Rect(double X,double Y,double W,double H,FLinearColor Col) const
    {
        FCanvasTileItem Item(FVector2D(X,Y),FVector2D(W,H),Col);
        Item.BlendMode=SE_BLEND_Opaque;C->DrawItem(Item);
    }
    void Text(double X,double Y,const FString& S,FLinearColor Col,float Scale=.84f,bool Centre=false) const
    {
        if(!GEngine || S.IsEmpty())return;
        FCanvasTextItem Item(FVector2D(X,Y),FText::FromString(S),GEngine->GetSmallFont(),Col);
        Item.Scale=FVector2D(Scale);Item.bCentreX=Centre;Item.bCentreY=true;
        Item.bOutlined=false;C->DrawItem(Item);
    }
    void Circle(double X,double Y,double R,FLinearColor Col) const
    {
        for(int I=0;I<64;++I)
        {const double A=I*UE_TWO_PI/64.,B=(I+1)*UE_TWO_PI/64.;
         Line(X+R*FMath::Sin(A),Y-R*FMath::Cos(A),X+R*FMath::Sin(B),Y-R*FMath::Cos(B),Col);}
    }
    void Radial(double X,double Y,double Angle,double Inner,double Outer,FLinearColor Col,float Weight=1.f) const
    {
        const double A=FMath::DegreesToRadians(Angle),S=FMath::Sin(A),N=-FMath::Cos(A);
        Line(X+Inner*S,Y+Inner*N,X+Outer*S,Y+Outer*N,Col,Weight);
    }
    void Bar(double X,double Y,double W,double H,const TCHAR* Name,double V) const
    {
        Text(X,Y+H*.5,Name,Green,1.06f);
        const double Left=X+49.,Span=W-92.;
        Line(Left,Y,Left+Span,Y,Dim);Line(Left,Y+H,Left+Span,Y+H,Dim);
        for(int I=0;I<24;++I)
            Rect(Left+I*Span/24.,Y+1,Span/24.-1.,H-2,V>double(I)/24.?Green:Dim*.45f);
        Text(X+W-37,Y+H*.5,FString::Printf(TEXT("%.0f"),V*100.),Green,1.02f);
    }
};
double Clamp01(double X){return FMath::Clamp(X,0.,1.);}
FVector2D PanelCoordinate(FVector Aim)
{
    const FVector D=FRotator(-19.,0.,0.).UnrotateVector(Aim);
    if(D.X<=0.)return FVector2D(-1.,-1.);
    const double Tan=FMath::Tan(FMath::DegreesToRadians(46.));
    return {836.*(1.+D.Y/(D.X*Tan)),470.5*(1.-D.Z/(D.X*Tan)*1672./941.)};
}
double RackDepth(FVector2D Pixel)
{
    return 499.-28.*FMath::Pow(FMath::Abs(Pixel.X/836.-1.),1.65)-11.5*(Pixel.Y-300.)/450.-5.45;
}
}

void USurveyDeck::Install(UStaticMeshComponent* Cabin)
{
    if(!Cabin || !GetWorld() || !GetWorld()->IsGameWorld())return;
    auto Bind=[Cabin](FName Slot)
    {
        int32 I=Cabin->GetMaterialIndex(Slot);
        if(I==INDEX_NONE && Cabin->GetStaticMesh())
            for(int32 N=0;N<Cabin->GetNumMaterials();++N)
                if(Cabin->GetMaterial(N) && Cabin->GetMaterial(N)->GetFName()==Slot){I=N;break;}
        return I==INDEX_NONE?nullptr:Cabin->CreateDynamicMaterialInstance(I);
    };
    Displays=Bind(TEXT("M_DeckDisplay"));Combiner=Bind(TEXT("M_DeckHud"));
    if(!Displays)return;
    Atlas=UCanvasRenderTarget2D::CreateCanvasRenderTarget2D(this,UCanvasRenderTarget2D::StaticClass(),1024,1024);
    if(!Atlas)return;
    Atlas->ClearColor=FLinearColor::Black;Atlas->bForceLinearGamma=true;Atlas->UpdateResourceImmediate();
    Atlas->OnCanvasRenderTargetUpdate.AddDynamic(this,&USurveyDeck::Draw);
    Displays->SetTextureParameterValue(TEXT("DisplayAtlas"),Atlas);
    if(Combiner)Combiner->SetTextureParameterValue(TEXT("DisplayAtlas"),Atlas);
    SetLight();Atlas->UpdateResource();
}
void USurveyDeck::SetLight()
{
    const float Levels[]={.75f,1.65f,3.0f};
    if(Displays)Displays->SetScalarParameterValue(TEXT("Luminance"),Levels[Light]);
    if(Combiner)Combiner->SetScalarParameterValue(TEXT("Luminance"),Levels[Light]*1.55f);
}
void USurveyDeck::Read(const FDeckReading& R,double Dt)
{
    Data=R;
    if(!Atlas)return;
    NextPaint-=Dt;NextMap-=Dt;NextSample-=Dt;
    if(NextPaint>0.)return;
    NextPaint=.105;
    if(NextSample<=0.)
    {
        NextSample=.5;for(int I=0;I<47;++I)Trace[I]=Trace[I+1];Trace[47]=R.Climb;
    }
    if(!R.Surface)bMapValid=false;
    else if(NextMap<=0. || !bMapValid || GridBody!=R.Body || GridRange!=MapRangeKm())UpdateMap();
    Atlas->UpdateResource();
}
void USurveyDeck::UpdateMap()
{
    NextMap=.8;
    const double Radius=SurveyTerrain::GroundRadius(Data.Radial,Data.Body)*.01,Range=MapRangeKm()*1000.;
    if(bMapValid && GridBody==Data.Body && GridRange==MapRangeKm() && Radius*FVector::Dist(GridOrigin,Data.Radial)<Range*.03)return;
    GridOrigin=Data.Radial;GridRange=MapRangeKm();GridBody=Data.Body;bMapValid=true;
    const FVector East=SurveyWeather::EastAt(GridOrigin),North=FVector::CrossProduct(GridOrigin,East).GetSafeNormal();
    for(int Y=0;Y<Grid;++Y)for(int X=0;X<Grid;++X)
    {
        const FVector P=(GridOrigin+(East*(2.*X/(Grid-1)-1.)+North*(1.-2.*Y/(Grid-1)))*(Range/Radius)).GetSafeNormal();
        Heights[Y*Grid+X]=SurveyTerrain::GroundRadius(P,Data.Body)*.01-Radius;
    }
}
void USurveyDeck::CycleRange(int Direction){RangeIndex=(RangeIndex+Direction+UE_ARRAY_COUNT(Ranges))%UE_ARRAY_COUNT(Ranges);NextMap=0.;}
FVector USurveyDeck::AimFromEye(FVector Origin,FVector Direction)
{
    const FVector Rest(398.,0.,139.);
    if(Direction.X<=.05 || Origin.Equals(Rest,.01)) return Direction;
    double Depth=487.;
    FVector Ray;
    for(int I=0;I<6;++I)
    {
        Ray=Origin+Direction*((Depth-Origin.X)/Direction.X)-Rest;
        FVector2D Pixel=PanelCoordinate(Ray);
        Pixel.X=FMath::Clamp(Pixel.X,0.,1672.); Pixel.Y=FMath::Clamp(Pixel.Y,0.,941.);
        Depth=RackDepth(Pixel);
    }
    return Ray.GetSafeNormal();
}
TOptional<FVector> USurveyDeck::ButtonContact(FVector Aim) const
{
    FVector2D Point=PanelCoordinate(Aim);
    double& U=Point.X;double& V=Point.Y;
    auto In=[&](double L,double T,double R,double B){return U>=L && U<=R && V>=T && V<=B;};
    if(In(788,288,894,403))
    {
        U=805.+35.*FMath::Clamp(int((U-788.)/35.),0,2);V=303.+28.*FMath::Clamp(int((V-288.)/28.),0,3);
    }
    else if(In(707,289,766,405) || In(904,289,959,405))
    {
        U=U<836.?736.:930.;V=303.+28.*FMath::Clamp(int((V-289.)/28.),0,3);
    }
    else
    {
        double L,T,R,B;
        if(In(982,235,1270,465)){L=1028.;T=263.;R=1226.;B=433.;}
        else if(In(410,235,692,465)){L=458.;T=263.;R=654.;B=434.;}
        else if(In(710,433,955,603)){L=757.;T=463.;R=911.;B=567.;}
        else return {};
        U=U<(L+R)*.5?L-24.:R+24.;
        double Step=(B-T-26.)/4.;V=T+13.+Step*FMath::Clamp(FMath::RoundToInt((V-T-13.)/Step),0,4);
    }
    // Centimetres in the carrier frame. The curved equipment rack is formed at these same stations in the DCC.
    const double Tan=FMath::Tan(FMath::DegreesToRadians(46.));
    const FVector Ray=FRotator(-19.,0.,0.).RotateVector(FVector(1.,(U/836.-1.)*Tan,(1.-V/470.5)*Tan*941./1672.));
    const double PanelX=RackDepth({U,V});
    return FVector(398.,0.,139.)+Ray*((PanelX-398.)/Ray.X);
}
void USurveyDeck::Use(FVector Aim)
{
    const FVector2D P=PanelCoordinate(Aim);
    const double U=P.X,V=P.Y;
    auto In=[&](double L,double T,double R,double B){return U>=L && U<=R && V>=T && V<=B;};
    if(In(788,288,894,403))
    {
        const int Col=FMath::Clamp(FMath::FloorToInt((U-788)/35.),0,2),Row=FMath::Clamp(FMath::FloorToInt((V-288)/28.),0,3);
        if(Row==3 && Col==0)Entry.Reset();
        else if(Row==3 && Col==2){if(!Entry.IsEmpty())Course=FCString::Atoi(*Entry)%360;Entry.Reset();}
        else {if(Entry.Len()>=3)Entry.Reset();Entry+=FString::FromInt(Row==3?0:Row*3+Col+1);}
    }
    else if(In(707,289,766,405))
    {
        const int Row=FMath::Clamp(int((V-289)/28),0,3);
        if(Row==3){Light=(Light+1)%3;SetLight();}
        else LeftPage=Row==1?TEXT("WPT"):Row==2?TEXT("HDG"):TEXT("NAV");
    }
    else if(In(904,289,959,405))
    {
        const int Row=FMath::Clamp(int((V-289)/28),0,3);
        if(Row==1)CycleRange(1);else RightPage=Row==2?TEXT("ENV"):Row==3?TEXT("SYS"):TEXT("TERR");
    }
    else if(In(982,235,1270,465)){CycleRange(U<1126?-1:1);RightPage=TEXT("TERR");}
    else if(In(410,235,692,465)){LeftPage=LeftPage==TEXT("NAV")?TEXT("WPT"):TEXT("NAV");}
    else if(In(710,433,955,603)){Light=(Light+1)%3;SetLight();}
    NextPaint=0.;
}
void USurveyDeck::Draw(UCanvas* Canvas,int32 Width,int32 Height)
{
    if(!Canvas || Width!=1024 || Height!=1024)return;
    ++PaintCount;
    const FInk P{Canvas};P.Rect(0,0,1024,1024,Black);
    const double Heading=Data.Heading;
    P.Text(12,17,LeftPage.ToString(),Green,1.28);P.Text(194,17,FString::Printf(TEXT("HDG %03d"),FMath::RoundToInt(Heading)%360),Green,1.10);
    const double X=158,Y=154,R=109;
    P.Circle(X,Y,R,Dim);P.Circle(X,Y,R*.49,Dim*.40f);
    static const TCHAR* Compass[]={TEXT("N"),TEXT("E"),TEXT("S"),TEXT("W")};
    for(int I=0;I<72;++I)
    {
        const double A=5.*I-Heading;P.Radial(X,Y,A,I%6?(I%2?R-4:R-7):R-12,R,I%6?Dim:Green);
        if(I%6==0)
        {
            const double Rad=FMath::DegreesToRadians(A);
            const FString Label=I%18==0?FString(Compass[I/18]):FString::FromInt(5*I);
            P.Text(X+.79*R*FMath::Sin(Rad),Y-.79*R*FMath::Cos(Rad),Label,Green,.95f,true);
        }
    }
    P.Radial(X,Y,Course-Heading,21,R-12,Green,1.8f);
    P.Radial(X,Y,Course-Heading+180.,29,R-18,Dim,1.4f);
    P.Radial(X,Y,Course-Heading-2.,R-17,R-8,Green,2.f);
    P.Radial(X,Y,Course-Heading+2.,R-17,R-8,Green,2.f);
    if(Data.HasTarget)P.Radial(X,Y,Data.Bearing-Heading,70,103,Amber,3.f);
    P.Line(X,Y-9,X-7,Y+7,Ink,2);P.Line(X,Y-9,X+7,Y+7,Ink,2);P.Line(X-7,Y+7,X+7,Y+7,Ink);
    P.Text(12,289,FString::Printf(TEXT("CRS %03d"),Course),Green);
    P.Text(133,289,Data.HasTarget?FString::Printf(TEXT("WPT %.1f KM"),Data.RangeKm):TEXT("WPT ---"),Green);
    if(LeftPage==TEXT("WPT"))P.Text(16,43,Data.HasTarget?FString::Printf(TEXT("BRG %03.0f"),Data.Bearing):TEXT("NO FIX"),Amber);
    if(LeftPage==TEXT("HDG"))P.Text(16,43,TEXT("COURSE BUG"),Green);
    P.Text(331,16,RightPage.ToString(),Amber,1.12);
    if(RightPage==TEXT("TERR"))
    {
        if(bMapValid)
        {
            double Lo=Heights[0],Hi=Lo;
            for(double V:Heights){Lo=FMath::Min(Lo,V);Hi=FMath::Max(Hi,V);}
            const double Steps[]={1.,2.,5.,10.,20.,50.,100.,200.,500.,1000.,2000.};
            double Interval=Steps[UE_ARRAY_COUNT(Steps)-1];for(double S:Steps)if(S>=(Hi-Lo)/24.){Interval=S;break;}
            const double Cell=273./(Grid-1);
            const FLinearColor GridInk(.088f,.061f,.031f,1.f);
            for(int N=0;N<=4;++N)
            {
                const double Pos=273.*N/4.;
                P.Line(341.+Pos,30.,341.+Pos,303.,GridInk);P.Line(341.,30.+Pos,614.,30.+Pos,GridInk);
            }
            for(int J=0;J<Grid-1;++J)for(int I=0;I<Grid-1;++I)
            {
                const double A[4]={Heights[J*Grid+I],Heights[J*Grid+I+1],Heights[(J+1)*Grid+I+1],Heights[(J+1)*Grid+I]};
                static const FVector2D Corners[]={{0,0},{1,0},{1,1},{0,1}};
                double Min=FMath::Min(FMath::Min(A[0],A[1]),FMath::Min(A[2],A[3])),Max=FMath::Max(FMath::Max(A[0],A[1]),FMath::Max(A[2],A[3]));
                for(int L=FMath::CeilToInt(Min/Interval);L<=FMath::FloorToInt(Max/Interval);++L)
                {
                    const double Level=L*Interval;FVector2D Hit[4];int N=0;
                    for(int E=0;E<4;++E)
                    {
                        const int K=(E+1)%4;
                        if((A[E]<=Level && A[K]>Level)||(A[K]<=Level && A[E]>Level))
                            Hit[N++]=FVector2D(341+I*Cell,30+J*Cell)+Cell*FMath::Lerp(Corners[E],Corners[K],(Level-A[E])/(A[K]-A[E]));
                    }
                    for(int K=1;K<N;K+=2)P.Line(Hit[K-1].X,Hit[K-1].Y,Hit[K].X,Hit[K].Y,L%4?FLinearColor(.35,.17,.048):Amber,L%4?.9f:1.6f);
                }
            }
            P.Radial(478,167,Heading,-4,11,Green,2.f);
        }
        else P.Text(480,156,TEXT("NO SURFACE"),Amber,1.f,true);
        P.Text(330,308,FString::Printf(TEXT("%.1f KM"),MapRangeKm()),Amber);
    }
    else if(RightPage==TEXT("ENV"))
    {
        P.Text(338,69,FString::Printf(TEXT("AIR   %.1f KPA"),Data.AirKPa),Amber,1.3);
        P.Text(338,132,Data.AirKPa>0.?FString::Printf(TEXT("TEMP  %.0f K"),Data.AirK):TEXT("TEMP  ---"),Amber,1.3);
        P.Text(338,195,FString::Printf(TEXT("GRAV  %.2f M/S2"),Data.Gravity),Amber,1.3);
    }
    else
    {
        P.Bar(333,65,286,13,TEXT("MAIN"),Data.Main);P.Bar(333,129,286,13,TEXT("LIFT"),Data.Lift);
        P.Bar(333,193,286,13,TEXT("GEAR"),Data.Gear);
    }
    P.Bar(648,10,241,13,TEXT("MAIN"),Data.Main);P.Bar(648,40,241,13,TEXT("LIFT"),Data.Lift);
    P.Bar(648,71,241,13,TEXT("GEAR"),Data.Gear);
    for(int J=-1;J<=1;++J)P.Line(652,126+J*18,889,126+J*18,J?Dim*.44f:Dim);
    for(int I=0;I<=4;++I)P.Line(652+I*59,96,652+I*59,153,Dim*.44f);
    for(int I=1;I<48;++I)P.Line(652+(I-1)*5.,126.-FMath::Clamp(Trace[I-1],-35.,35.),652+I*5.,126.-FMath::Clamp(Trace[I],-35.,35.),Green,1.7);
    P.Text(650,157,TEXT("V/S"),Green,.64);
    P.Text(647,186,Entry.IsEmpty()?FString::Printf(TEXT("CRS %03d"),Course):TEXT("CRS ")+Entry,Green,1.02);
    P.Text(772,186,FString::Printf(TEXT("GS %.0f"),Data.Speed),Green,1.02);
    P.Text(647,218,Data.Surface?FString::Printf(TEXT("AGL %.0f M"),Data.Clearance):TEXT("AGL ---"),Green,1.);
    P.Text(772,218,FString::Printf(TEXT("V/S %+.1f"),Data.Climb),Green,1.);
    P.Text(8,335,TEXT("ENGINE"),Amber,1.0);P.Bar(7,366,171,10,TEXT("MAIN"),Data.Main);
    P.Bar(7,407,171,10,TEXT("LIFT"),Data.Lift);
    P.Text(193,338,TEXT("U/C"),Green,.9);P.Text(193,379,Data.Gear>.98?TEXT("DOWN"):Data.Gear<.02?TEXT("UP"):TEXT("TRAVEL"),Data.Gear>.98?Green:Amber);
    P.Text(193,418,FString::Printf(TEXT("STEP %.0f"),Data.Stair*100.),Green,.77);
    const FLinearColor Hud(.33f,.97f,.53f);
    P.Text(650,260,FString::Printf(TEXT("%.0f"),Data.Speed),Hud,1.22);P.Text(650,282,TEXT("M/S"),Hud,.68);
    P.Text(863,260,Data.Surface?FString::Printf(TEXT("%.0f"),Data.Clearance):TEXT("---"),Hud,1.22);P.Text(863,282,TEXT("AGL M"),Hud,.68);
    P.Line(753,298,781,298,Hud,1.8);P.Line(801,298,829,298,Hud,1.8);P.Line(781,298,791,303,Hud);P.Line(791,303,801,298,Hud);
    static const TCHAR* Labels[]={TEXT("CAB"),TEXT("ATT"),TEXT("V/S"),TEXT("AGL"),TEXT("BANK"),TEXT("PITCH"),TEXT("HDG")};
    static const TCHAR* Units[]={TEXT("KPA"),TEXT(""),TEXT("M/S"),TEXT("M"),TEXT("DEG"),TEXT("DEG"),TEXT("DEG")};
    static const double Low[]={0.,-90.,-40.,0.,-90.,-90.,0.},High[]={120.,90.,40.,1000.,90.,90.,360.};
    const double Val[]={Data.CabinKPa-Data.AirKPa,Data.Pitch,Data.Climb,Data.Clearance,Data.Bank,Data.Pitch,Data.Heading};
    for(int I=0;I<7;++I)
    {
        const double C=I*128.+64.,V=576.;
        if(I==1)
        {
            const double Roll=FMath::DegreesToRadians(-Data.Bank),T=FMath::Clamp(Data.Pitch,-45.,45.)*.82;
            for(int J=-47;J<=47;++J)
            {
                const double Len=FMath::Sqrt(48.*48.-J*J),Cs=FMath::Cos(Roll),Sn=FMath::Sin(Roll);
                P.Line(C-Len*Cs-J*Sn,V-Len*Sn+J*Cs,C+Len*Cs-J*Sn,V+Len*Sn+J*Cs,
                    J<T?FLinearColor(.075,.25,.36):FLinearColor(.34,.16,.059),1.8);
            }
            const double Cs=FMath::Cos(Roll),Sn=FMath::Sin(Roll);
            for(int J=-3;J<=3;++J)
            {
                const double PitchLine=T-J*9.1,Half=J==0?28.:(FMath::Abs(J)%2?7.:13.);
                if(FMath::Abs(PitchLine)>37.)continue;
                P.Line(C-PitchLine*Sn-Half*Cs,V+PitchLine*Cs-Half*Sn,
                       C-PitchLine*Sn+Half*Cs,V+PitchLine*Cs+Half*Sn,Ink,1.4f);
            }
            for(int Mark=-60;Mark<=60;Mark+=15)P.Radial(C,V,Mark,Mark%30?43.:40.,46.,Ink);
            P.Line(C-23,V,C-5,V,Ink,2);P.Line(C+5,V,C+23,V,Ink,2);
        }
        else
        {
            for(int J=0;J<=40;++J)P.Radial(C,V,-132.+264.*J/40.,J%5?48:43,52,J%5?Soft:Ink,1.3);
            for(int J=0;J<5;++J)
            {
                const double A=FMath::DegreesToRadians(-132.+66.*J);
                P.Text(C+34*FMath::Sin(A),V-34*FMath::Cos(A),FString::FromInt(FMath::RoundToInt(FMath::Lerp(Low[I],High[I],J*.25))),Ink,.63,true);
            }
            P.Radial(C,V,-132.+264.*Clamp01((Val[I]-Low[I])/(High[I]-Low[I])),-8,42,Ink,2.3f);
        }
        P.Text(C,V+22,Labels[I],Ink,.54,true);
        if(I!=1)P.Text(C,V+33,Units[I],Ink,.43,true);
    }
}

