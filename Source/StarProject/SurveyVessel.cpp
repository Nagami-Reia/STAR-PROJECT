#include "SurveyVessel.h"
#include "ProceduralMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/TextRenderComponent.h"
#include "Materials/MaterialInterface.h"
#include "GameFramework/Actor.h"

namespace
{
enum Finish { Alloy, Composite, Glass, Lamp, Amber, Paint, Stencil, Cover, Rubber, Enamel, FinishCount };
struct FSurface
{
    TArray<FVector> Positions, Normals;
    TArray<int32> Indices;
    TArray<FVector2D> UV;
    TArray<FProcMeshTangent> Tangents;
};

struct FBuilder
{
    FSurface Surfaces[FinishCount];

    void Quad(Finish M, FVector A, FVector B, FVector C, FVector D)
    {
        auto& S = Surfaces[M];
        const int I = S.Positions.Num();
        const FVector N = FVector::CrossProduct(B-A,C-A).GetSafeNormal();
        S.Positions.Append({A,B,C,D});
        S.Normals.Append({N,N,N,N});
        S.Indices.Append({I,I+2,I+1,I,I+3,I+2});
        if(M==Paint || M==Enamel)
        {
            // Continuous world-scale UVs across coplanar triangles and plate seams.
            const FVector Abs=N.GetAbs();
            for(FVector V : {A,B,C,D})
            {
                const FVector2D UV=Abs.Z>=Abs.Y && Abs.Z>=Abs.X ? FVector2D(V.X,V.Y) :
                    Abs.Y>=Abs.X ? FVector2D(V.X,-V.Z) : FVector2D(V.Y,-V.Z);
                S.UV.Add(UV/240.);
            }
        }
        else S.UV.Append({{0,0},{1,0},{1,1},{0,1}});
    }

    // Extrude a convex outline. Front, back and edge faces retain flat facet normals.
    void Plate(Finish M, TArray<FVector> P, FVector Depth)
    {
        for(int I=1; I+1<P.Num(); ++I)
        {
            Quad(M,P[0],P[I],P[I+1],P[I+1]);
            Quad(M,P[0]+Depth,P[I+1]+Depth,P[I]+Depth,P[I]+Depth);
        }
        for(int I=0; I<P.Num(); ++I)
        {
            const FVector A=P[I], B=P[(I+1)%P.Num()];
            Quad(M,B,A,A+Depth,B+Depth);
        }
    }

    void Beam(Finish M, FVector A, FVector B, double Width, double Height)
    {
        const FVector Axis=(B-A).GetSafeNormal();
        const FVector Right=FVector::CrossProduct(FMath::Abs(Axis.Z)>.95 ? FVector::XAxisVector : FVector::ZAxisVector,Axis).GetSafeNormal()*Width*.5;
        const FVector Up=FVector::CrossProduct(Axis,Right).GetSafeNormal()*Height*.5;
        Plate(M,{A+Right+Up,A+Right-Up,A-Right-Up,A-Right+Up},B-A);
    }

    void Ring(Finish M,FVector Center,FVector Axis,double Outer,double Inner,double Length)
    {
        FVector U,V;
        Axis.FindBestAxisVectors(U,V);
        for(int I=0; I<32; ++I)
        {
            auto Radial=[&](int K){const double T=K*UE_TWO_PI/32.;return U*FMath::Cos(T)+V*FMath::Sin(T);};
            const FVector A=Radial(I), B=Radial(I+1), End=Center+Axis*Length;
            Quad(M,Center+A*Outer,Center+B*Outer,End+B*Outer,End+A*Outer);
            Quad(M,End+A*Outer,End+B*Outer,End+B*Inner,End+A*Inner);
            Quad(M,End+A*Inner,End+B*Inner,Center+B*Inner,Center+A*Inner);
            Quad(M,Center+B*Outer,Center+A*Outer,Center+A*Inner,Center+B*Inner);
        }
    }

    // Local U/V axes point along the print and up the service face.
    void ServiceCover(FVector C,FVector U,FVector V,double W,double H)
    {
        const FVector N=FVector::CrossProduct(U,V);
        const FVector2D Perimeter[]={{-.93,-1},{.93,-1},{1,-.86},{1,.86},{.93,1},{-.93,1},{-1,.86},{-1,-.86}};
        auto Point=[&](const FVector2D& P,double Border,double Lift){
            return C+U*(P.X*(W+Border))+V*(P.Y*(H+Border))+N*Lift;
        };
        for(int I=0;I<8;++I)
        {
            const auto A=Perimeter[I],B=Perimeter[(I+1)%8];
            Quad(Rubber,Point(A,1.3,0),Point(B,1.3,0),Point(B,.32,.65),Point(A,.32,.65));
            Quad(Alloy,Point(A,.32,.65),Point(B,.32,.65),Point(B,0,1.1),Point(A,0,1.1));
            Quad(Cover,C+N*1.1,Point(A,0,1.1),Point(B,0,1.1),C+N*1.1);
            Surfaces[Cover].Tangents.Append({FProcMeshTangent(-U,false),FProcMeshTangent(-U,false),
                FProcMeshTangent(-U,false),FProcMeshTangent(-U,false)});
            auto& UV=Surfaces[Cover].UV;
            UV.SetNum(UV.Num()-4);
            UV.Append({{.5,.5},{.5-.5*A.X,.5-.5*A.Y},{.5-.5*B.X,.5-.5*B.Y},{.5,.5}});
        }
    }

    // Eight-facet closed fairing through cross-sections (X, centre Z, half width, half height).
    struct FSection { double X, CentreZ, HalfWidth, HalfHeight; };
    void Fairing(double CentreY,std::initializer_list<FSection> Sections)
    {
        TArray<FVector> Prev;
        for(FSection Section : Sections)
        {
            TArray<FVector> Loop;
            for(FVector2D Corner : {FVector2D(-.72,1),FVector2D(.72,1),FVector2D(1,.48),FVector2D(1,-.50),
                FVector2D(.70,-1),FVector2D(-.70,-1),FVector2D(-1,-.50),FVector2D(-1,.48)})
                Loop.Emplace(Section.X,CentreY+Section.HalfWidth*Corner.X,Section.CentreZ+Section.HalfHeight*Corner.Y);
            if(Prev.IsEmpty()) Plate(Composite,Loop,{1,0,0});
            else for(int J=0;J<8;++J)
            {
                const int K=(J+1)%8;
                Quad(J==3 || J==4 || J==5?Composite:Paint,Prev[J],Prev[K],Loop[K],Loop[J]);
            }
            Prev=MoveTemp(Loop);
        }
        Plate(Composite,Prev,{-1,0,0});
    }

    UProceduralMeshComponent* Install(AActor& Ship,const TCHAR* Name, ECollisionChannel Channel=ECC_MAX)
    {
        auto* Mesh=NewObject<UProceduralMeshComponent>(&Ship,Name);
        Mesh->SetupAttachment(Ship.GetRootComponent());
        Mesh->SetCollisionEnabled(Channel==ECC_MAX ? ECollisionEnabled::NoCollision : ECollisionEnabled::QueryOnly);
        Mesh->SetCollisionResponseToAllChannels(ECR_Ignore);
        if(Channel!=ECC_MAX) Mesh->SetCollisionResponseToChannel(Channel,ECR_Block);
        const TCHAR* Paths[]={TEXT("/Game/Survey/Vessel/M_Alloy"),TEXT("/Game/Survey/Vessel/M_Composite"),
            TEXT("/Game/Survey/Vessel/M_PressureGlass"),TEXT("/Game/Survey/Port/M_IceLight"),TEXT("/Game/Survey/Port/M_AmberLight"),
            TEXT("/Game/Survey/Vessel/M_ServicePaint"),TEXT("/Game/Survey/Vessel/M_ServiceStencil"),
            TEXT("/Game/Survey/Vessel/M_ServiceCover"),TEXT("/Game/Survey/Vessel/M_MouldedRubber"),TEXT("/Game/Survey/Vessel/M_HullEnamel")};
        for(int I=0; I<FinishCount; ++I)
        {
            const auto& S=Surfaces[I];
            if(S.Positions.IsEmpty()) continue;
            Mesh->CreateMeshSection_LinearColor(I,S.Positions,S.Indices,S.Normals,S.UV,{},S.Tangents,Channel!=ECC_MAX);
            Mesh->SetMaterial(I,LoadObject<UMaterialInterface>(nullptr,Paths[I]));
        }
        Mesh->RegisterComponent();
        return Mesh;
    }
};
}

void SurveyVessel::Build(AActor& Ship,TArray<TObjectPtr<UProceduralMeshComponent>>& LadderStages,TArray<TObjectPtr<UProceduralMeshComponent>>& Doors)
{
    FBuilder H;
    // Each section traces the lower chine, shoulder and roof. The forward
    // pressure shell is hollow, with continuous glazing above the sill.
    struct FStation { double X,Width,Base,Sill,Roof,RoofWidth; };
    const FStation Stations[]={
        {-865,133,-85,45,102,102},{-675,175,-106,66,135,112},
        {-145,157,-110,71,150,91},{95,149,-110,68,151,95},
        {351,149,-110,68,151,95},{565,134,-108,28,149,87},
        {851,76,-85,-29,-4,48},{950,20,-59,-38,-26,13}};
    auto Loop=[](FStation S,TArray<FVector>& P){
        for(auto YZ : TArray<FVector2D>{{-S.Width*.72,S.Base},{S.Width*.72,S.Base},{S.Width,S.Sill},
            {S.RoofWidth,S.Roof},{-S.RoofWidth,S.Roof},{-S.Width,S.Sill}})
            P.Emplace(S.X,YZ.X,YZ.Y);
    };
    TArray<FVector> Last;
    for(int I=0; I<UE_ARRAY_COUNT(Stations); ++I)
    {
        TArray<FVector> P; Loop(Stations[I],P);
        if(I==0 || I==UE_ARRAY_COUNT(Stations)-1)
            H.Plate(Composite,P,FVector(I==0?1.:-1.,0,0));
        if(I>0) for(int J=0; J<6; ++J)
        {
            const int K=(J+1)%6;
            const bool Pane=I>=5 && I<=6 && J>=2 && J<=4;
            // The circular vestibules replace both side facets of this cabin section.
            if(I!=4 || J==0 || J==3)
                H.Quad(Pane?Glass:(J==0?Composite:Enamel),Last[J],Last[K],P[K],P[J]);
            if(I>=4 && J!=0 && !(I==4 && (J==2 || J==5)))
            {
                // Terminate the longitudinal rails inside the nose cap.
                const FVector RailEnd=I==UE_ARRAY_COUNT(Stations)-1 ? FMath::Lerp(P[J],Last[J],.05) : P[J];
                H.Beam(I>=6?Composite:Alloy,Last[J],RailEnd,I>=6?3.6:5.,I>=6?4.:5.);
                if(I==5) H.Beam(Alloy,P[J],P[K],6,6);
            }
        }
        Last=MoveTemp(P);
    }
    // Armoured bow, canopy crown and the stepped heat-exchanger housing on the spine.
    // A pitched nose cap gathers both windshield sills into one broad leading panel.
    H.Plate(Enamel,{{945,-17,-26},{910,-32,-16},{859,-46,-4},{841,-44,1},
        {841,44,1},{859,46,-4},{910,32,-16},{945,17,-26}},{0,0,-4});
    H.Fairing(0,{{949,-31,20,5},{891,-18,35,4},{861,-8,45,4}});
    H.Fairing(0,{{565,148,64,4},{425,151,89,8},{350,151,91,10},{259,145,68,5}});
    H.Fairing(0,{{198,126,53,5},{74,146,86,16},{-156,158,114,25},{-387,166,104,32},{-668,136,85,26},{-796,110,79,8}});
    for(int I=0;I<10;++I)
        H.Beam(Composite,{-207.-I*18,-49,187.+I*.9},{-207.-I*18,49,187.+I*.9},5,3);
    H.Plate(Composite,{{94,-114,-96},{710,-82,-96},{785,0,-96},{710,82,-96},{94,114,-96}},{0,0,-7});
    H.Plate(Composite,{{95,-140,-95},{95,140,-95},{95,94,149},{95,-94,149}},{-8,0,0});
    for(double S : {-1.,1.})
    {
        const FVector Axis(0,S,0);
        const FVector Door(220,S*149,9);
        // Bridge the rectangular cabin section to an open circular bore. Include
        // the four corners and side chine in the angular subdivision.
        TArray<double> Angles;
        for(int I=0;I<48;++I) Angles.Add(I*UE_TWO_PI/48.);
        for(double X:{95.,351.}) for(double Z:{-110.,68.,151.})
            Angles.Add(FMath::Fmod(UE_TWO_PI+FMath::Atan2(Z-9.,X-220.),UE_TWO_PI));
        Angles.Sort();
        auto Rim=[&](double A,int Edge){
            const double DX=FMath::Cos(A),DZ=FMath::Sin(A);
            if(Edge==1) return Door+FVector(111.*DX,S*2.,111.*DZ);
            if(Edge==2) return Door+FVector(94.*DX,-S*46.,94.*DZ);
            const double T=FMath::Min((DX<0?125.:131.)/FMath::Max(.00001,FMath::Abs(DX)),
                (DZ<0?119.:142.)/FMath::Max(.00001,FMath::Abs(DZ)));
            const double Z=9.+DZ*T;
            const double Width=Z<=68.?FMath::Lerp(149.*.72,149.,(Z+110.)/178.):FMath::Lerp(149.,95.,(Z-68.)/83.);
            return FVector(220.+T*DX,S*Width,Z);
        };
        for(int I=0;I<Angles.Num();++I)
        {
            const double A=Angles[I],B=Angles[(I+1)%Angles.Num()];
            H.Quad(Enamel,Rim(A,0),Rim(B,0),Rim(B,1),Rim(A,1));
            H.Quad(Alloy,Rim(A,1),Rim(B,1),Rim(B,2),Rim(A,2));
        }
        // Cast adapter: alternating load-bearing quadrants and exposed gaps around the pressure seal.
        auto Collar=[&](double A,double R,double Lift){return Door+FVector(R*FMath::Cos(A),S*Lift,R*FMath::Sin(A));};
        for(int Arc=0;Arc<4;++Arc)
            for(int Segment=0;Segment<8;++Segment)
            {
                const double A=Arc*UE_HALF_PI+.10+Segment*.17, B=A+.17;
                H.Quad(Enamel,Collar(A,119,-7),Collar(B,119,-7),Collar(B,115,6),Collar(A,115,6));
                H.Quad(Alloy,Collar(A,115,6),Collar(B,115,6),Collar(B,112,7),Collar(A,112,7));
            }
        H.Ring(Alloy,Door,Axis,116,96,7);
        H.Ring(Composite,Door+Axis*7,Axis,111,97,3);
        H.Ring(Alloy,Door+Axis*10,Axis,101,96,2);
        for(int I=0;I<12;++I)
        {
            const double A=UE_TWO_PI*I/12.;
            const FVector Lug=Door+FVector(106.*FMath::Cos(A),S*11,106.*FMath::Sin(A));
            const FVector Tangent(-FMath::Sin(A),0,FMath::Cos(A));
            H.Beam(Composite,Lug-Tangent*6.,Lug+Tangent*6.,3,4);
            H.Ring(Alloy,Lug+Axis*2,Axis,2.6,1.2,1.2);
        }
        const FVector Terminal=Door+FVector(-122,S*2,-18);
        H.Plate(Composite,{Terminal+FVector(-10,0,-20),Terminal+FVector(10,0,-20),
            Terminal+FVector(10,0,20),Terminal+FVector(-10,0,20)},Axis*3);
        H.Beam(Lamp,Terminal+Axis*4-FVector(6,0,0),Terminal+Axis*4+FVector(6,0,0),2,4);
        FBuilder Sill;
        Sill.Plate(Alloy,{{178,S*88,-96},{262,S*88,-96},{262,S*166,-96},{178,S*166,-96}},{0,0,-5});
        for(double Y : {108.,119.,130.,141.,152.})
            Sill.Beam(Composite,{182,S*Y,-95},{258,S*Y,-95},3,2);
        Sill.Install(Ship,S<0?TEXT("PortThreshold"):TEXT("StarboardThreshold"),ECC_GameTraceChannel3);
        // Recessed inner seal, sill lamps and grip handles visible when walking through the bore.
        H.Ring(Composite,Door-Axis*43,Axis,100,94,5);
        for(double X : {-1.,1.})
        {
            const FVector Grip=Door+FVector(X*95,-S*25,5);
            H.Beam(Alloy,Grip-FVector(0,0,19),Grip+FVector(0,0,19),5,5);
            for(double Z : {-19.,19.}) H.Beam(Composite,Grip+FVector(0,0,Z),Grip+FVector(X*8,0,Z),6,6);
            H.Beam(Amber,{220+X*49,S*127,-80},{220+X*49,S*149,-80},3,2);
        }
        H.ServiceCover({36,S*151,44},{-S,0,0},{0,0,1},36,18);
        FBuilder Leaf;
        Leaf.Ring(Paint,Door-Axis*5,Axis,98,0,7);
        Leaf.Ring(Alloy,Door+Axis*2,Axis,93,85,2);
        Leaf.Ring(Rubber,Door+Axis*3,Axis,69,0,3);
        Leaf.Ring(Paint,Door+Axis*6,Axis,61,0,2);
        Leaf.Ring(Alloy,Door+Axis*8,Axis,19,12,2);
        // Inside release and recessed concentric seal are visible from the aisle.
        Leaf.Ring(Rubber,Door-Axis*5,-Axis,92,83,2.5);
        Leaf.Ring(Alloy,Door-Axis*7,-Axis,31,27,2);
        Leaf.Beam(Amber,Door-Axis*11-FVector(18,0,4),Door-Axis*11+FVector(18,0,4),5,6);
        // The release legend travels on the door leaf and faces the standing passenger.
        Doors.Add(Leaf.Install(Ship,S<0?TEXT("PortHatch"):TEXT("StarboardHatch"),ECC_GameTraceChannel2));
        auto* Legend=NewObject<UTextRenderComponent>(&Ship,S<0?TEXT("PortExitLegend"):TEXT("StarboardExitLegend"));
        Legend->SetupAttachment(Doors.Last());
        Legend->SetRelativeLocationAndRotation(Door-Axis*10+FVector(0,0,38),(-Axis).Rotation());
        Legend->SetHorizontalAlignment(EHTA_Center);
        Legend->SetVerticalAlignment(EVRTA_TextCenter);
        Legend->SetText(FText::FromString(S<0?TEXT("EXIT   /   PORT"):TEXT("EXIT   /   STBD")));
        Legend->SetWorldSize(6.f);
        Legend->SetTextMaterial(LoadObject<UMaterialInterface>(nullptr,TEXT("/Engine/EngineMaterials/UnlitText")));
        Legend->SetTextRenderColor(FColor(156,191,183));
        Legend->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Legend->SetCastShadow(false);
        Legend->RegisterComponent();
        // Stowed blades lie parallel to the nacelles and overlap fore-to-aft.
        for(double Tier : {-1.,1.})
        {
            auto W=[&](double X,double Y,double Lift){return FVector(X,S*Y,Tier*(91.+Lift));};
            H.Plate(Enamel,{W(44,142,0),W(-155,247,7),W(-663,292,12),W(-863,247,15),
                W(-744,202,10),W(-324,179,3)},FVector(0,0,-Tier*14.));
            H.Plate(Composite,{W(-55,159,7),W(-234,219,14),W(-676,259,21),W(-787,245,22),W(-628,221,18)},FVector(0,0,-Tier*5));
            H.Beam(Alloy,W(-104,177,8),W(-754,249,20),4,4);
            for(int I=0;I<9;++I)
                H.Beam(Alloy,W(-433-I*23,221+I*2,19),W(-449-I*23,246+I*2,19),4,3);
            H.Ring(Alloy,W(-99,178,8),FVector(0,0,Tier),27,18,5);
        }
        // Layered cheek armour leaves a narrow shadow line above the nose rail.
        auto Cheek=[&](double X,double Y,double Z){return FVector(X,S*Y,Z);};
        H.Plate(Paint,{Cheek(927,24,-24),Cheek(754,104,0),Cheek(411,157,28),
            Cheek(344,159,13),Cheek(462,138,-21),Cheek(846,54,-42)},FVector(0,-S*8,-8));
        H.Beam(Alloy,Cheek(884,48,-30),Cheek(434,150,10),3,4);
        H.Quad(Stencil,Cheek(450,157,27),Cheek(376,161,24),Cheek(376,161,7),Cheek(450,157,10));
        for(int I=0;I<7;++I) H.Beam(Composite,Cheek(485+I*16,148-I*2,10-I),
            Cheek(497+I*16,148-I*2,1-I),3,2);
        H.Plate(Paint,{Cheek(-150,155,96),Cheek(-310,200,125),Cheek(-746,209,120),
            Cheek(-841,166,85),Cheek(-650,147,71)},FVector(0,-S*10,-11));
        for(int I=0;I<5;++I) H.Beam(Composite,Cheek(-443-I*41,177,116),Cheek(-463-I*41,198,121),6,6);
        H.Fairing(S*177.,{{-58,56,7,10},{-169,63,35,38},{-371,68,58,43},{-669,68,63,48},{-822,52,49,35}});
        H.Fairing(S*102.,{{-165,131,14,12},{-305,164,42,41},{-450,169,43,40},{-670,136,36,29},{-795,104,18,12}});
        for(int I=0;I<6;++I)
        {
            const double X=-456.-I*32.;
            H.Beam(Composite,{X,S*238,51},{X-10,S*239,83},9,5);
            H.Beam(Alloy,{X-3,S*240,52},{X-12,S*240,79},2.5,2.5);
        }
        H.Quad(Stencil,{-463,S*241.,83},{-560,S*241.,83},{-560,S*241.,59},{-463,S*241.,59});
        // Twin recessed exhaust bells, jackets, longitudinal conduits and hot rings.
        const FVector Exhaust(-850,S*92,8), Back(-1,0,0);
        H.Ring(Composite,Exhaust+Back*2,Back,79,52,72);
        H.Ring(Alloy,Exhaust+Back*9,Back,84,74,11);
        H.Ring(Alloy,Exhaust+Back*44,Back,78,69,9);
        H.Ring(Rubber,Exhaust+Back*18,Back,55,0,3);
        H.Ring(Lamp,Exhaust+Back*22,Back,47,40,2);
        for(int I=0;I<14;++I)
        {
            const double A=UE_TWO_PI*I/14.,B=A+UE_TWO_PI/14.-.024;
            auto Petal=[&](double T,double R,double Axial){return Exhaust+FVector(-Axial,R*FMath::Cos(T),R*FMath::Sin(T));};
            H.Quad(Enamel,Petal(A,83,20),Petal(B,83,20),Petal(B,69,100),Petal(A,69,100));
            H.Quad(Alloy,Petal(A,69,100),Petal(B,69,100),Petal(B,64,99),Petal(A,64,99));
            H.Quad(Composite,Petal(A,64,99),Petal(B,64,99),Petal(B,50,34),Petal(A,50,34));
            H.Quad(Alloy,Petal(A,83,20),Petal(A,69,100),Petal(A,64,99),Petal(A,72,20));
        }
        for(double Z : {-1.,1.})
        {
            H.Beam(Composite,{-795,S*149,8+Z*61},{-869,S*142,8+Z*49},16,13);
            H.Beam(Alloy,{-808,S*153,8+Z*63},{-867,S*147,8+Z*50},5,5);
        }
        for(int I=0;I<6;++I) H.Ring(Alloy,{-580.-I*38,S*92,65},Back,74,61,13);
        H.Beam(Alloy,{-820,S*88,115},{-126,S*97,154},23,22);
        H.Beam(Composite,{-657,S*72,162},{-283,S*76,202},42,40);
        H.Beam(Alloy,{-492,S*77,209},{-297,S*76,222},12,15);
        H.Beam(Alloy,{-325,S*76,225},{-297,S*76,225},12,10);
        // Deployed composite ladder sleeves and alloy rungs nest below each hatch.
        for(int I=0;I<4;++I)
        {
            FBuilder Steps;
            const FVector Step(220,S*(173+I*21),-107-I*32);
            Steps.Beam(Alloy,Step-FVector(47,0,0),Step+FVector(47,0,0),27,6);
            for(int Groove=-1;Groove<=1;++Groove)
                Steps.Beam(Rubber,Step+FVector(-40,Groove*6.,3.2),Step+FVector(40,Groove*6.,3.2),2,1);
            for(double X : {-46.,46.})
                Steps.Beam(Composite,Step+FVector(X,-S*14,20),Step+FVector(X,S*10,-15),11-I,11-I);
            LadderStages.Add(Steps.Install(Ship,*FString::Printf(TEXT("Ladder_%s_%d"),S<0?TEXT("Port"):TEXT("Starboard"),I),ECC_GameTraceChannel3));
        }
        // Landing skids support the closed hull independently of ladder deployment.
        for(double X : {-540.,320.})
        {
            H.Beam(Alloy,{X,S*80,-99},{X-42,S*119,-211},18,19);
            H.Beam(Composite,{X+46,S*67,-86},{X-30,S*115,-196},15,16);
            H.Beam(Alloy,{X-80,S*75,-101},{X-46,S*118,-201},7,9);
            H.Ring(Alloy,{X-41,S*124,-199},Axis,12,5,5);
            H.Beam(Composite,{X-108,S*119,-213},{X+37,S*119,-213},30,14);
        }
        H.Beam(Lamp,{120,S*93,-84},{421,S*93,-84},4,3);
        H.Beam(Alloy,{606,S*59,-85},{646,S*59,16},12,14);
        H.Beam(Alloy,{520,S*32,-54},{520,S*32,-29},6,8);
        H.Beam(Composite,{508,S*32,-27},{551,S*32,-27},10,7);
        H.Beam(Composite,{157,S*60,-95},{438,S*60,-95},4,2);
    }
    // Raised non-slip deck tiles with a recessed joint and directional tread at each threshold.
    for(int I=0;I<5;++I)
    {
        const double X=115.+I*67.;
        H.Plate(Rubber,{{X+4,-49,-94},{X+58,-49,-94},{X+63,-43,-94},{X+63,43,-94},
            {X+58,49,-94},{X+4,49,-94},{X,43,-94},{X,-43,-94}},{0,0,-1.8});
    }
    for(double S : {-1.,1.})
    {
        H.ServiceCover({98,S*64,44},{0,1,0},{0,0,1},36,18);
        H.Beam(Composite,{115,S*70,137},{410,S*70,139},12,6);
        H.Beam(Lamp,{180,S*69,132},{262,S*69,133},3.5,1.4);
        H.Beam(Amber,{212,S*78,-92},{228,S*78,-92},3,1.6);
        // Insulated cockpit kick panels catch the interior reading light below the window sill.
        H.Plate(Composite,{{350,S*118.,-83},{553,S*105.,-83},{557,S*120.,10},
            {410,S*132.,33},{350,S*135.,37}},{0,S*4.,0});
        H.Beam(Alloy,{358,S*116.,-70},{540,S*105.,-70},3.,3.);
        H.Beam(Amber,{348,S*113.,-69},{362,S*112.,-69},3.,2.);
        H.Beam(Composite,{300,S*101.,128},{328,S*113.,92},8.,9.);
        // Load rails and shoulder bolsters round the back of the flight seat.
        H.Beam(Alloy,{498,S*27,-65},{484,S*23,15},4.5,6);
        H.Beam(Rubber,{504,S*23,-38},{495,S*20,17},11,14);
        H.Beam(Composite,{494,S*23,-41},{482,S*21,14},5,8);
    }
    H.Plate(Enamel,{{492,-18,-43},{492,18,-43},{481,19,10},{479,13,20},{479,-13,20},{481,-19,10}},{4,0,1});
    H.ServiceCover({486,0,-16},{0,-1,0},{-.18,0,.984},13,12);
    H.Beam(Rubber,{493,-17,28},{493,17,28},15,21);
    // Broad headliner ribs end outside the standing route and carry the paired lamp housings.
    for(double X : {137.,314.,415.})
        H.Beam(Composite,{X,-70,143},{X,70,143},6,4);
    H.Plate(Rubber,{{115,-63,147},{409,-68,147},{470,-45,146},{470,45,146},
        {409,68,147},{115,63,147}},{0,0,3});
    // Pilot's station, with a clear standing aisle behind the seat.
    H.Beam(Alloy,{540,0,-94},{540,0,-58},17,22);
    H.Beam(Composite,{508,0,-55},{560,0,-55},55,14);
    H.Beam(Composite,{507,0,-54},{496,0,23},52,12);
    // Three inset instrument screens face the seated pilot. Keep the panel
    // below the horizon so the wraparound windshield stays clear.
    H.Beam(Composite,{651,-86,16},{651,86,16},26,13);
    H.Plate(Composite,{{635,-23,14},{635,23,14},{641.5,23,32},{641.5,-23,32}},{4,0,-1});
    for(int Side : {-1,1})
    {
        const FTransform Mount=InstrumentMount(Side);
        auto Face=[&](double U,double V,double Depth=0.){return Mount.TransformPosition(FVector(Depth,-U,V));};
        // Chamfered die-cast surround, recessed dark face, side keys and mounting rails.
        H.Plate(Alloy,{Face(-33,-17),Face(-30,-20),Face(30,-20),Face(33,-17),
            Face(33,17),Face(30,20),Face(-30,20),Face(-33,17)},-Mount.GetUnitAxis(EAxis::X)*3.5);
        H.Plate(Composite,{Face(-27.5,-16.3,.3),Face(27.5,-16.3,.3),Face(27.5,16.3,.3),Face(-27.5,16.3,.3)},
            -Mount.GetUnitAxis(EAxis::X)*.25);
        for(int End:{-1,1})
        {
            for(int Row=0;Row<5;++Row)
            {
                const double V=-10.+Row*5.;
                H.Beam(Composite,Face(End*28.4,V,.7),Face(End*31.5,V,.7),1.6,2.4);
                H.Beam(Row==3?Amber:Alloy,Face(End*29.2,V,1.8),Face(End*30.7,V,1.8),.45,.5);
            }
            H.Beam(Alloy,Face(End*21,-16,-2),Face(End*21,-24,-8),2.8,3.3);
            H.Beam(Composite,Face(End*21,-24,-8),{656,Side*61.,-19},3.2,4.);
        }
        // Paired lower canopy struts converge on the centre glare shield.
        H.Beam(Alloy,{615,Side*104.,39},{672,Side*66.,22},3.3,3.7);
        H.Beam(Composite,{614,Side*104.,40},{671,Side*66.,23},1.3,1.4);
        H.Beam(Alloy,{671,Side*66.,21},{652,Side*52.,14},3.5,3.2);
        H.Beam(Lamp,{670,Side*65.,21},{667,Side*62.,18},.8,.8);
    }
    const FTransform Scope=BearingScopeMount();
    const FVector Normal=Scope.GetUnitAxis(EAxis::X);
    H.Ring(Composite,Scope.GetLocation()-Normal*2.4,Normal,9.4,0.,2.4);
    H.Ring(Alloy,Scope.GetLocation(),Normal,9.3,8.1,.45);
    H.Beam(Composite,{633,0,3},Scope.GetLocation()-Normal*3.,14.,7.);
    H.Beam(Composite,{499,0,17},{496,0,36},35,11);
    H.Install(Ship,TEXT("SurveyVesselHull"),ECC_GameTraceChannel2);
    auto* Light=NewObject<UPointLightComponent>(&Ship,TEXT("CabinReadingLight"));
    Light->SetupAttachment(Ship.GetRootComponent());
    Light->SetRelativeLocation(FVector(363,0,112));
    Light->SetIntensity(510.f);
    Light->SetSpecularScale(.18f);
    Light->SetSourceRadius(22.f);
    Light->SetAttenuationRadius(630.f);
    Light->SetLightColor(FLinearColor(.82f,.91f,1.f));
    Light->SetCastShadows(true);
    Light->RegisterComponent();
}
