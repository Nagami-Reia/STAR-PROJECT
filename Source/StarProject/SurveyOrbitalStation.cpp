#include "SurveyOrbitalStation.h"
#include "SurveyAtmosphereModel.h"
#include "SurveyPort.h"
#include "SurveyTerrain.h"
#include "ProceduralMeshComponent.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
enum ESkin { Graphite, Ceramic, Copper, Solar, Portholes, SkinCount };
struct FPanels
{
    TArray<FVector> Vertices, Normals;
    TArray<int32> Indices;
    TArray<FVector2D> UV;
    // Dimensions are authored in metres in the station frame.
    void Quad(FVector A, FVector B, FVector C, FVector D)
    {
        const int32 Base = Vertices.Num();
        const FVector Normal = ((B-A) ^ (C-A)).GetSafeNormal();
        for (FVector P : {A,B,C,D}) { Vertices.Add(P*100.); Normals.Add(Normal); }
        Indices.Append({Base,Base+2,Base+1,Base,Base+3,Base+2});
        UV.Append({{0,0},{1,0},{1,1},{0,1}});
    }
};

struct FStationBuilder
{
    FPanels Skin[SkinCount];

    // Revolve a closed section (axial offset, radius) about local X.
    void Revolve(ESkin Material, const FTransform& Frame, const TArray<FVector2D>& Profile,
        int Steps=48, double Start=0., double Sweep=360.)
    {
        auto Point = [&](FVector2D P, double Angle) {
            return Frame.TransformPosition(FVector(P.X,P.Y*FMath::Cos(Angle),P.Y*FMath::Sin(Angle)));
        };
        for (int I=0; I<Steps; ++I) {
            const double A=FMath::DegreesToRadians(Start+Sweep*I/Steps);
            const double B=FMath::DegreesToRadians(Start+Sweep*(I+1)/Steps);
            for (int J=0; J<Profile.Num(); ++J) {
                const FVector2D P=Profile[J], Q=Profile[(J+1)%Profile.Num()];
                Skin[Material].Quad(Point(P,A),Point(P,B),Point(Q,B),Point(Q,A));
            }
        }
    }

    // A sleeve with an open bore. Also used for collars, spars and tank jackets.
    void Sleeve(ESkin Material, FVector A, FVector B, double Radius, double Wall)
    {
        const FVector Axis=B-A;
        const FTransform Frame(Axis.Rotation(),A);
        const double L=Axis.Size(), R=Radius, Bore=R-Wall;
        Revolve(Material,Frame,{{0,R},{L,R},{L,Bore},{0,Bore}},24);
    }

    void EquipmentCase(FVector Center, FVector HalfSize)
    {
        // A removable, bevelled octagonal fairing around a service pallet.
        for (int Side=0; Side<8; ++Side) {
            auto Corner=[&](int I,double X,double Scale) {
                const double A=(I+.5)*UE_DOUBLE_PI/4.;
                return Center+FVector(X,Scale*HalfSize.Y*FMath::Cos(A),Scale*HalfSize.Z*FMath::Sin(A));
            };
            for (int End : {-1,1}) {
                const double X=End*HalfSize.X;
                FVector A=Corner(Side,X,.8), B=Corner(Side+1,X,.8);
                FVector C=Corner(Side+1,X-End*1.5,1.), D=Corner(Side,X-End*1.5,1.);
                if (End>0) Skin[Ceramic].Quad(D,C,B,A);
                else Skin[Ceramic].Quad(A,B,C,D);
            }
            const double L=HalfSize.X-1.5;
            Skin[Graphite].Quad(Corner(Side,-L,1.),Corner(Side+1,-L,1.),
                                Corner(Side+1,L,1.),Corner(Side,L,1.));
        }
    }

    void Build()
    {
        Sleeve(Ceramic,{-159,0,0},{175,0,0},9.,.65);
        for (int X=-157; X<175; X+=12)
            Sleeve(Graphite,{double(X),0,0},{X+1.4,0,0},9.65,.75);

        for (int Deck=0; Deck<3; ++Deck) {
            const double X=-110.+64.*Deck;
            const FTransform Frame(FQuat::Identity,FVector(X,0,0));
            // Bevelled outer hull and inward-facing liner bound an empty annular deck.
            Revolve(Graphite,Frame,{{-8,70},{-6,72},{6,72},{8,70},{8,60},{6,58},{-6,58},{-8,60}},96);
            Revolve(Ceramic,Frame,{{-7,60},{-6,59},{6,59},{7,60},{7,70},{6,71},{-6,71},{-7,70}},96);
            for (int Bay=0; Bay<24; ++Bay) {
                const double Start=Bay*15.;
                Revolve(Bay%6==0?Copper:Ceramic,Frame,{{-5,72.15},{5,72.15},{5,71.9},{-5,71.9}},4,Start,14.);
                Revolve(Portholes,Frame,{{8.05,67},{8.05,64.8},{7.96,64.8},{7.96,67}},3,Start+2.,10.);
            }
            for (int Arm=0; Arm<4; ++Arm) {
                const double Angle=UE_DOUBLE_PI*(.5*Arm+.08);
                const FVector Ray(0,FMath::Cos(Angle),FMath::Sin(Angle));
                const FVector Center(X,0,0);
                Sleeve(Ceramic,Center+Ray*9.,Center+Ray*58.,3.5,.35);
                Sleeve(Graphite,Center+Ray*10.+FVector(9,0,0),Center+Ray*55.,1.,.2);
            }
        }

        // Service pallets sit on parallel longerons between the three hubs.
        for (int Side : {-1,1}) {
            const double Y=Side*25.;
            Sleeve(Graphite,{-117,Y,4},{25,Y,4},2.,.3);
            for (double X : {-110.,-46.,18.}) {
                Sleeve(Ceramic,{X,Side*8.,2},{X,Y,4},2.,.3);
                EquipmentCase({X,Y,4},{9.,7.,6.});
                for (double Offset : {-4.,0.,4.})
                    Sleeve(Ceramic,{X+Offset,Y,-6},{X+Offset,Y,0},1.6,.2);
            }
            for (double X : {-78.,-14.}) {
                EquipmentCase({X,Y,4},{19.,5.6,5.});
                for (double Offset : {-14.,0.,14.})
                    EquipmentCase({X+Offset,Y,4},{2.2,6.,5.5});
            }
        }

        // Four open arc assemblies on the neck, each supported by a pair of struts.
        for (int I=0; I<4; ++I) {
            const double Start=I*90.+18.;
            Revolve(Graphite,FTransform(FQuat::Identity,FVector(72,0,0)),
                {{-4,33},{4,33},{4,29},{-4,29}},12,Start,48.);
            for (double Deg : {Start+5.,Start+43.}) {
                const double A=FMath::DegreesToRadians(Deg);
                const FVector Ray(0,FMath::Cos(A),FMath::Sin(A));
                Sleeve(Copper,FVector(72,0,0)+Ray*9.,FVector(72,0,0)+Ray*30.,1.1,.15);
            }
        }
        for (double X : {-154.,42.,102.}) {
            for (int I=0; I<6; ++I) {
                const double A=I*UE_DOUBLE_PI/3.;
                const FVector Base(X,11.8*FMath::Cos(A),11.8*FMath::Sin(A));
                Sleeve(Ceramic,Base,Base+FVector(21,0,0),3.15,.35);
                for (double Offset : {.5,17.5})
                    Sleeve(Graphite,Base+FVector(Offset,0,0),Base+FVector(Offset+2.,0,0),3.45,.4);
            }
        }
        // Twin tiled solar wings with exposed booms and copper bus bars.
        for (int Side : {-1,1}) {
            for (double X : {139.,155.})
                Sleeve(Copper,{X,Side*8.,0},{X,Side*85.,0},.65,.12);
            for (int Tile=0; Tile<11; ++Tile) {
                const double Y=Side*(10.+Tile*6.8), End=Y+Side*6.45;
                for (int Cell=0; Cell<4; ++Cell) {
                    const double X=138.+Cell*4.6;
                    FVector A(X,Y,.2),B(X+4.45,Y,.2),C(X+4.45,End,.2),D(X,End,.2);
                    Skin[Solar].Quad(A,B,C,D);
                    Skin[Solar].Quad(D,C,B,A);
                }
            }
        }
    }
};
}

ASurveyOrbitalStation::ASurveyOrbitalStation()
{
    PrimaryActorTick.bCanEverTick=true;
    Hull=CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("StationShell"));
    SetRootComponent(Hull);
    Hull->SetMobility(EComponentMobility::Movable);
    Hull->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    Hull->SetCollisionResponseToAllChannels(ECR_Block);
    const TCHAR* Names[]={TEXT("Vessel/M_Composite"),TEXT("Port/M_ZincCladding"),TEXT("Port/M_Bronze"),TEXT("Port/M_SolarRibbon"),TEXT("Port/M_Pane")};
    for (int I=0; I<SkinCount; ++I) {
        ConstructorHelpers::FObjectFinder<UMaterialInterface> Mat(*FString::Printf(TEXT("/Game/Survey/%s"),Names[I]));
        Hull->SetMaterial(I,Mat.Object);
    }
}

void ASurveyOrbitalStation::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    FStationBuilder Builder;
    Builder.Build();
    for (int I=0; I<SkinCount; ++I) {
        const FPanels& P=Builder.Skin[I];
        Hull->CreateMeshSection_LinearColor(I,P.Vertices,P.Indices,P.Normals,P.UV,{},{},I!=Portholes);
    }
}

void ASurveyOrbitalStation::InitializeOrbit(const ASurveyPort& Port)
{
    const FVector Up=Port.StationExit(true).GetSafeNormal();
    Datum=Up*(SurveyTerrain::GroundRadius(Up)+DatumClearanceCm);
    East=(FVector::ZAxisVector ^ Up).GetSafeNormal();
    const double HeightM=(Datum.Size()-SurveyTerrain::MeanRadius)*.01;
    const double Gravity=SurveyAtmosphere::GravityAtAltitude(SurveyAtmosphere::GetPlanet(0),HeightM);
    AngularSpeed=FMath::Sqrt(Gravity/(Datum.Size()*.01));
    Phase=0.;
    SetActorTransform(FrameAtPhase(Phase));
}

FTransform ASurveyOrbitalStation::FrameAtPhase(double Radians) const
{
    const FVector Up=Datum.GetSafeNormal();
    const double C=FMath::Cos(Radians), S=FMath::Sin(Radians);
    const FVector Radial=Up*C+East*S;
    return FTransform(FRotationMatrix::MakeFromZX(Radial,East*C-Up*S).ToQuat(),Radial*Datum.Size());
}

void ASurveyOrbitalStation::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (AngularSpeed<=0.) return;
    Phase=FMath::Fmod(Phase+DeltaSeconds*AngularSpeed,2.*UE_DOUBLE_PI);
    SetActorTransform(FrameAtPhase(Phase));
}
