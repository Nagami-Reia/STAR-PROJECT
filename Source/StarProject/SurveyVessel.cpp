#include "SurveyVessel.h"
#include "ProceduralMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Components/TextRenderComponent.h"
#include "Materials/MaterialInterface.h"
#include "GameFramework/Actor.h"

namespace
{
enum Finish { Alloy, Composite, Glass, Lamp, Amber, Paint, Stencil, Cover, Rubber, Enamel, Slate, PositionLight, PressureFace, Avionics, FinishCount };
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
    bool bPaintForwardHardware=false;

    void Quad(Finish M, FVector A, FVector B, FVector C, FVector D)
    {
        const FVector N=FVector::CrossProduct(B-A,C-A).GetSafeNormal();
        // The forward-facing metal caps share the registered bow finish. Keep
        // glazing, seals, upholstery and emissive lenses on their own materials.
        const bool Metal=M==Alloy || M==Paint || M==Enamel || M==Composite;
        if(bPaintForwardHardware && Metal && FMath::Min3(A.X,B.X,C.X)>395. && FMath::Abs(N.X)>.38)
            M=Avionics;
        auto& S=Surfaces[M];
        const int I=S.Positions.Num();
        S.Positions.Append({A,B,C,D});
        S.Normals.Append({N,N,N,N});
        S.Indices.Append({I,I+2,I+1,I,I+3,I+2});
        if(M==Avionics)
        {
            // Frontal atlas tile on the outer walls of the instrument housings.
            for(const FVector& P:{A,B,C,D})
            {
                const double Scale=.563389/(1.-P.X/4114.86);
                const double U=(515.-Scale*P.Y)/1030.,V=(318.54-Scale*P.Z-135.)/297.;
                S.UV.Emplace((3.+U)*.25,V*.5);
            }
        }
        else if(M==PressureFace)
        {
            for(const FVector& P:{A,B,C,D})
            {
                const double U=.5+(P.X-220.)*(N.Y>0.?1.:-1.)/124.;
                S.UV.Emplace((2.+U)*.25,(1.5-(P.Z-9.)/124.)*.5);
            }
        }
        else if(M==Paint || M==Enamel)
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
            TEXT("/Game/Survey/Vessel/M_ServiceCover"),TEXT("/Game/Survey/Vessel/M_MouldedRubber"),TEXT("/Game/Survey/Vessel/M_HullEnamel"),TEXT("/Game/Survey/Vessel/M_FlightArmour"),TEXT("/Game/Survey/Vessel/M_PositionLight"),TEXT("/Game/Survey/Vessel/M_FlightShell"),TEXT("/Game/Survey/Vessel/M_FlightShell")};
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

struct FSkidBrace
{
    Finish Surface;
    FVector Mount,Joint;
    double Width,Height;
};
// Deployed mounting points relative to the skid station, mirrored across the keel.
const FSkidBrace SkidBraces[]={
    {Alloy,{0,80,-99},{-42,119,-211},18,19},
    {Composite,{46,67,-86},{-30,115,-196},15,16},
    {Alloy,{-80,75,-101},{-46,118,-201},7,9}
};
}

FTransform SurveyVessel::WingPose(int Index,double Deployment)
{
    const double Side=Index<2?-1.:1.;
    const bool Upper=(Index%2)==0;
    const FVector Pivot(60.,Side*(Upper?234.:214.),Upper?116.:-42.);
    const FQuat Drop(FVector::ForwardVector,FMath::DegreesToRadians(Side*(Upper?-13.:2.)));
    const FQuat Sweep(FVector::UpVector,FMath::DegreesToRadians(Side*(Upper?39.:36.)));
    const FQuat Feather(FVector(.77,-Side*.62,-.16).GetSafeNormal(),FMath::DegreesToRadians(-Side*(Upper?40.:12.)));
    const FQuat Rotation=FQuat::Slerp(Sweep*Drop*Feather,FQuat::Identity,Deployment).GetNormalized();
    return FTransform(Rotation,Pivot-Rotation.RotateVector(Pivot));
}

void SurveyVessel::SetLandingGearPose(const TArray<TObjectPtr<UProceduralMeshComponent>>& Skids,
    const TArray<TObjectPtr<UProceduralMeshComponent>>& ForwardBraces,double Stow)
{
    const FQuat AftFold(FVector::RightVector,FMath::DegreesToRadians(63.*Stow));
    for(int I=0;I<Skids.Num();++I)
    {
        const double Side=I<2?-1.:1.;
        if(I%2==0)
        {
            const FVector Hinge(-540.,Side*80.,-99.);
            Skids[I]->SetRelativeTransform(FTransform(AftFold,Hinge-AftFold.RotateVector(Hinge)+FVector(0,0,21.*Stow)));
            continue;
        }
        // The forward shoe and ankle stay level as they retract into the belly.
        // Each telescoping brace keeps its upper mount and follows its own shoe joint.
        const FVector Travel=FVector(45.,-Side*40.,80.)*Stow;
        Skids[I]->SetRelativeLocation(Travel);
        const FVector Mirror(1.,Side,1.);
        for(int J=0;J<UE_ARRAY_COUNT(SkidBraces);++J)
        {
            const FSkidBrace& Brace=SkidBraces[J];
            // All three sockets sit on the underside of the cabin floor beam.
            const FVector Mount(320.+Brace.Mount.X,Side*Brace.Mount.Y,-110.);
            const FVector Joint=FVector(320.,0.,0.)+Brace.Joint*Mirror+Travel;
            const FVector Rest=(Brace.Joint-Brace.Mount)*Mirror,Span=Joint-Mount;
            const FVector Right=FVector::UpVector^Rest;
            const FQuat Swing=FRotationMatrix::MakeFromXY(Span,Right).ToQuat();
            ForwardBraces[(I/2)*UE_ARRAY_COUNT(SkidBraces)+J]->SetRelativeTransform(
                FTransform(Swing,Mount,FVector(Span.Size()/Rest.Size(),1.,1.)));
        }
    }
}

void SurveyVessel::Build(AActor& Ship,TArray<TObjectPtr<UProceduralMeshComponent>>& LadderStages,
    TObjectPtr<UProceduralMeshComponent>& DoorLeaf,TObjectPtr<UProceduralMeshComponent>& Armour,
    TArray<TObjectPtr<UStaticMeshComponent>>& Wings,TArray<TObjectPtr<UProceduralMeshComponent>>& Skids,
    TArray<TObjectPtr<UProceduralMeshComponent>>& ForwardBraces)
{
    auto InstallPlate=[&](const TCHAR* Part,USceneComponent* Parent)
    {
        const FString Name=FString(TEXT("Flight"))+Part;
        auto* Mesh=NewObject<UStaticMeshComponent>(&Ship,FName(*Name));
        Mesh->SetupAttachment(Parent);
        Mesh->SetMobility(EComponentMobility::Movable);
        Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,*(TEXT("/Game/Survey/Vessel/SM_")+Name)));
        Mesh->SetCollisionResponseToAllChannels(ECR_Ignore);
        Mesh->SetCollisionResponseToChannel(ECC_GameTraceChannel2,ECR_Block);
        Mesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
        Mesh->RegisterComponent();
        return Mesh;
    };
    InstallPlate(TEXT("Backbone"),Ship.GetRootComponent());
    for(const TCHAR* Wing:{TEXT("PortUpper"),TEXT("PortLower"),TEXT("StarboardUpper"),TEXT("StarboardLower")})
        Wings.Add(InstallPlate(Wing,Ship.GetRootComponent()));
    for(int I=0;I<Wings.Num();++I)
    {
        FBuilder Lenses;
        const double Side=I<2?-1.:1.;
        const bool Upper=(I%2)==0;
        const FVector Tip(Upper?-961.:-837.,Side*(Upper?1104.:816.),Upper?366.:-91.);
        const FVector Along=Upper?FVector(.78,-Side*.62,-.14):FVector(.99,-Side*.12,.04);
        const FVector Out=FVector(-Along.Y,Along.X,0.).GetSafeNormal()*Side;
        Lenses.Beam(Composite,Tip-Along*9.,Tip+Along*77.,9.,5.);
        for(int Lens=0;Lens<3;++Lens)
            Lenses.Beam(Lamp,Tip+Along*(Lens*15.)+FVector(0,0,3),Tip+Along*(Lens*15.+12.)+FVector(0,0,3),6.,3.);
        Lenses.Beam(PositionLight,Tip+Along*49.+Out*2.,Tip+Along*70.+Out*2.,7.,6.);
        if(!Upper)
        {
            // Slung optical head and two damping links under the secondary foil.
            const FVector Mount(-280.,Side*416.,-109.);
            Lenses.Beam(Composite,Mount+FVector(-38,0,0),Mount+FVector(39,0,0),19,11);
            for(double X:{-18.,16.})
                Lenses.Beam(Alloy,Mount+FVector(X,0,0),Mount+FVector(2,Side*4.,-43.),4.,5.);
            Lenses.Ring(Alloy,Mount+FVector(0,0,-48),FVector(1,0,0),12.,7.,13.);
            Lenses.Beam(Composite,Mount+FVector(-25,0,-49),Mount+FVector(-2,0,-47),13.,15.);
        }
        auto* Lights=Lenses.Install(Ship,*FString::Printf(TEXT("WingtipLenses%d"),I));
        Lights->AttachToComponent(Wings[I],FAttachmentTransformRules::KeepRelativeTransform);
    }
    FBuilder H;
    H.bPaintForwardHardware=true;
    // Each section traces the lower chine, shoulder and roof. The forward
    // pressure shell is hollow, with continuous glazing above the sill.
    struct FStation { double X,Width,Base,Sill,Roof,RoofWidth; };
    const FStation Stations[]={
        {-865,133,-85,45,102,102},{-675,175,-106,66,135,112},
        {-145,157,-110,71,150,91},{95,149,-110,68,151,95},
        {351,149,-110,68,140,95},{565,134,-108,28,105,87},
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
        if(I==UE_ARRAY_COUNT(Stations)-1)
            H.Plate(Composite,P,FVector(I==0?1.:-1.,0,0));
        if(I>=4) for(int J=0; J<6; ++J)
        {
            const int K=(J+1)%6;
            const bool Pane=I>=5 && I<=6 && J>=2 && J<=4;
            // The port vestibule replaces the port side facets. Starboard is continuous armour.
            if(I!=4 || J<=3)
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
    // Sloped chin guard and the two recessed markers below the forward keel.
    H.Plate(Avionics,{{643,-50,-142},{643,50,-142},{677,26,-113},{677,-26,-113}},{-17,0,2});
    for(double Side:{-1.,1.})
    {
        H.Quad(Avionics,{643,Side*50,-142},{677,Side*26,-113},{555,Side*28,-116},{567,Side*46,-141});
        H.Plate(Avionics,{{638,Side*54,-141},{638,Side*70,-140},{665,Side*69,-117},
            {665,Side*54,-118}},{-15,0,2});
    }
    H.Fairing(0,{{566,104,56,4},{425,126,79,7},{350,139,88,8},{259,145,68,5}});
    // Raised dorsal cassettes straddle the recessed service spine.
    for(int I=0;I<5;++I)
    {
        const double X=94.-I*54.;
        H.Plate(Composite,{{X-44,-43,154},{X+2,-38,156},{X+2,38,156},{X-44,43,154}},{0,0,-6});
        H.Beam(Alloy,{X-42,-33,155},{X-42,33,155},2.,1.5);
    }
    H.Plate(Composite,{{94,-114,-96},{710,-82,-96},{785,0,-96},{710,82,-96},{94,114,-96}},{0,0,-7});
    H.Plate(Composite,{{95,-140,-95},{95,140,-95},{95,94,149},{95,-94,149}},{-8,0,0});
    for(double S : {-1.,1.})
    {
        const FVector Axis(0,S,0);
        const FVector Door(220,S*149,9);
        if(S<0.)
        {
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
            // Close the gap below the sill between the imported keel and the pressure shell.
            H.Quad(Composite,{95,-176.*.69,-152},{351,-154.*.69,-148},
                {351,-149.*.72,-110},{95,-149.*.72,-110});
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
            Sill.Install(Ship,TEXT("PortThreshold"),ECC_GameTraceChannel3);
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
            Leaf.Ring(PressureFace,Door+Axis*6,Axis,61,0,2);
            for(double Side:{-1.,1.})
            {
                const FVector Catch=Door+FVector(Side*76,0,0)+Axis*5.;
                Leaf.Beam(Composite,Catch,Catch+FVector(Side*13,0,0),8.,24.);
                for(int I=-2;I<=2;++I)
                    Leaf.Beam(Alloy,Catch+Axis*4.+FVector(0,0,I*3),Catch+Axis*4.+FVector(Side*6,0,I*3),1.4,1.2);
            }
            Leaf.Ring(PressureFace,Door-Axis*6.,-Axis,60.,0.,2.);

            Leaf.Ring(Alloy,Door+Axis*8,Axis,19,12,2);
            // Inside release and recessed concentric seal are visible from the aisle.
            Leaf.Ring(Rubber,Door-Axis*5,-Axis,92,83,2.5);
            Leaf.Ring(Alloy,Door-Axis*7,-Axis,31,27,2);
            Leaf.Beam(Amber,Door-Axis*11-FVector(18,0,4),Door-Axis*11+FVector(18,0,4),5,6);
            // The release legend travels on the door leaf and faces the standing passenger.
            DoorLeaf=Leaf.Install(Ship,TEXT("PortHatch"),ECC_GameTraceChannel2);
            auto* Legend=NewObject<UTextRenderComponent>(&Ship,TEXT("PortExitLegend"));
            Legend->SetupAttachment(DoorLeaf);
            Legend->SetRelativeLocationAndRotation(Door-Axis*10+FVector(0,0,38),(-Axis).Rotation());
            Legend->SetHorizontalAlignment(EHTA_Center);
            Legend->SetVerticalAlignment(EVRTA_TextCenter);
            Legend->SetText(FText::FromString(TEXT("EXIT   /   PORT")));
            Legend->SetWorldSize(6.f);
            Legend->SetTextMaterial(LoadObject<UMaterialInterface>(nullptr,TEXT("/Engine/EngineMaterials/UnlitText")));
            Legend->SetTextRenderColor(FColor(156,191,183));
            Legend->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Legend->SetCastShadow(false);
            Legend->RegisterComponent();
            FBuilder Skin;
            // Two pressed facets meet at the chine. The rim overlaps the entire
            // pressure seal, including its upper lugs when the outer latch is shut.
            auto SkinPoint=[](double X,double Z){
                return FVector(220.+X,-174.+.065*FMath::Max(0.,Z-26.)+.038*FMath::Max(0.,-Z),9.+Z);
            };
            auto Panel=[&](Finish M,std::initializer_list<FVector2D> Outline,double Lift)
            {
                TArray<FVector> Points;
                for(FVector2D Q:Outline) Points.Add(SkinPoint(Q.X,Q.Y)+FVector(0,-Lift,0));
                Skin.Plate(M,Points,{0,5,0});
            };
            Panel(Slate,{{-132,-70},{-79,-123},{84,-123},{133,-76},{133,22},{-132,22}},0);
            Panel(Slate,{{-132,22},{133,22},{133,75},{76,126},{-78,126},{-132,78}},0);
            Panel(Enamel,{{-119,32},{118,32},{101,50},{-88,56},{-120,51}},2);
            Panel(Composite,{{-115,-72},{97,-72},{119,-49},{-86,-53}},2);
            Skin.Beam(Alloy,SkinPoint(-110,17),SkinPoint(106,17),2.,2.);
            for(double X:{-102.,96.}) for(double Z:{-73.,82.})
                Skin.Ring(Alloy,SkinPoint(X,Z)-FVector(0,2,0),Axis,2.6,1.3,1.3);
            Skin.Quad(Stencil,SkinPoint(-98,98)+Axis*2,SkinPoint(-42,98)+Axis*2,
                SkinPoint(-42,83)+Axis*2,SkinPoint(-98,83)+Axis*2);
            Armour=Skin.Install(Ship,TEXT("PortSlidingArmour"),ECC_GameTraceChannel2);
            InstallPlate(TEXT("PortFairing"),Armour);
        }
        // Layered cheek armour leaves a narrow shadow line above the nose rail.
        auto Cheek=[&](double X,double Y,double Z){return FVector(X,S*Y,Z);};
        H.Plate(Paint,{Cheek(927,24,-24),Cheek(754,104,0),Cheek(411,157,28),
            Cheek(344,159,13),Cheek(462,138,-21),Cheek(846,54,-42)},FVector(0,-S*8,-8));
        H.Beam(Alloy,Cheek(884,48,-30),Cheek(434,150,10),3,4);
        H.Quad(Stencil,Cheek(450,157,27),Cheek(376,161,24),Cheek(376,161,7),Cheek(450,157,10));
        for(int I=0;I<7;++I) H.Beam(Composite,Cheek(485+I*16,148-I*2,10-I),
            Cheek(497+I*16,148-I*2,1-I),3,2);
        // Recessed load spindle and fixed bearing races beneath the folding roots.
        for(double Z:{-44.,112.})
        {
            H.Ring(Composite,{60.,S*207.,Z},Axis,33.,17.,29.);
            H.Ring(Alloy,{60.,S*233.,Z},Axis,24.,18.,3.5);
        }
        // Deployed composite ladder sleeves and alloy rungs nest below each hatch.
        if(S<0.) for(int I=0;I<4;++I)
        {
            FBuilder Steps;
            const FVector Step(220,S*(173+I*21),-107-I*32);
            Steps.Beam(Alloy,Step-FVector(47,0,0),Step+FVector(47,0,0),27,6);
            for(int Groove=-1;Groove<=1;++Groove)
                Steps.Beam(Rubber,Step+FVector(-40,Groove*6.,3.2),Step+FVector(40,Groove*6.,3.2),2,1);
            for(double X : {-46.,46.})
                Steps.Beam(Composite,Step+FVector(X,-S*14,20),Step+FVector(X,S*10,-15),11-I,11-I);
            LadderStages.Add(Steps.Install(Ship,*FString::Printf(TEXT("Ladder_Port_%d"),I),ECC_GameTraceChannel3));
        }
        // Landing skids support the closed hull independently of ladder deployment.
        for(double X : {-540.,320.})
        {
            FBuilder Leg;
            for(const FSkidBrace& Brace:SkidBraces)
            {
                if(X<0.)
                {
                    const FVector Origin(X,0.,0.),Mirror(1.,S,1.);
                    Leg.Beam(Brace.Surface,Origin+Brace.Mount*Mirror,Origin+Brace.Joint*Mirror,Brace.Width,Brace.Height);
                }
                else
                {
                    FBuilder Link;
                    Link.Beam(Brace.Surface,FVector::ZeroVector,FVector::ForwardVector*FVector::Dist(Brace.Mount,Brace.Joint),Brace.Width,Brace.Height);
                    ForwardBraces.Add(Link.Install(Ship,*FString::Printf(TEXT("ForwardSkidBrace%d"),ForwardBraces.Num()),ECC_GameTraceChannel2));
                }
            }
            Leg.Ring(Alloy,{X-41,S*124,-199},Axis,12,5,5);
            Leg.Beam(Composite,{X-108,S*119,-213},{X+37,S*119,-213},30,14);
            Skids.Add(Leg.Install(Ship,*FString::Printf(TEXT("LandingSkid%d"),Skids.Num()),ECC_GameTraceChannel2));
        }
        H.Beam(Lamp,{120,S*93,-84},{421,S*93,-84},4,3);
        H.Beam(Alloy,{606,S*59,-85},{646,S*59,16},12,14);
        H.Beam(Alloy,{520,S*32,-54},{520,S*32,-29},6,8);
        H.Beam(Composite,{508,S*32,-27},{551,S*32,-27},10,7);
        H.Beam(Composite,{157,S*60,-95},{438,S*60,-95},4,2);
    }
    SetLandingGearPose(Skids,ForwardBraces,0.);
    // A continuous inner pressure liner closes the far side of the vestibule.
    // Its locker and status panel face the port entrance across the aisle.
    H.Plate(Slate,{{97,100,-97},{349,100,-97},{349,141,63},{97,141,63}},{0,4,0});
    H.Plate(Slate,{{97,141,63},{349,141,63},{349,90,137},{97,90,137}},{0,4,0});
    H.Plate(Composite,{{156,99,-69},{276,99,-69},{288,99,-53},{288,99,73},
        {276,99,89},{158,99,89},{146,99,75},{146,99,-52}},{0,9,0});
    H.Plate(Slate,{{160,97,-53},{268,97,-53},{277,97,-43},{277,97,21},
        {160,97,21},{150,97,11},{150,97,-41}},{0,3,0});
    H.ServiceCover({214,96,-16},{1,0,0},{0,0,1},38,22);
    H.Plate(Rubber,{{167,96,37},{266,96,37},{266,96,78},{167,96,78}},{0,4,0});
    H.Beam(Lamp,{181,95,65},{219,95,65},1.9,1.9);
    H.Beam(Alloy,{181,95,56},{249,95,56},1.3,1.3);
    H.Beam(Amber,{249,95,65},{253,95,65},2.,2.);
    for(double Z:{-41.,-27.,-13.,1.,15.})
        H.Beam(Composite,{295,111,Z},{325,111,Z+5},3.,3.);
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
    }
    // Broad headliner ribs end outside the standing route and carry the paired lamp housings.
    for(double X : {137.,314.,415.})
        H.Beam(Composite,{X,-70,143},{X,70,143},6,4);
    H.Plate(Rubber,{{115,-63,147},{409,-68,147},{470,-45,146},{470,45,146},
        {409,68,147},{115,63,147}},{0,0,3});
    auto* Station=NewObject<UStaticMeshComponent>(&Ship,TEXT("PilotStation"));
    Station->SetupAttachment(Ship.GetRootComponent());
    Station->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Game/Survey/Vessel/SM_PilotStation")));
    Station->SetCollisionResponseToAllChannels(ECR_Ignore);
    Station->SetCollisionResponseToChannel(ECC_GameTraceChannel2,ECR_Block);
    Station->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    Station->SetLightingChannels(false,true,false);
    Station->RegisterComponent();
    // Three inset instrument screens face the seated pilot. Keep the panel
    // below the horizon so the wraparound windshield stays clear.
    H.bPaintForwardHardware=false;
    const FTransform Landing=LandingMount();
    TArray<FVector> Annunciator;
    for(FVector2D P : {FVector2D(-18,-4),{-16,-6},{16,-6},{18,-4},{18,4},{16,6},{-16,6},{-18,4}})
        Annunciator.Add(Landing.TransformPosition(FVector(0,P.X,P.Y)));
    H.Beam(Composite,{654,-29,3},{654,25,3},5,3);
    H.Plate(Rubber,Annunciator,-3.*Landing.GetUnitAxis(EAxis::X));
    for(int Side : {-1,1})
    {
        const FTransform Mount=InstrumentMount(Side);
        auto Face=[&](double U,double V,double Depth=0.){return Mount.TransformPosition(FVector(Depth,-U,V));};
        H.Beam(Composite,{649,Side*87.,-13},Face(0,-13,-5),8.,7.);
        H.Beam(Alloy,{638,Side*83.,-12},Face(Side*21,-18,-4),3.,3.);
        // Chamfered die-cast surround, recessed dark face, side keys and mounting rails.
        H.Plate(Rubber,{Face(-33,-17),Face(-30,-20),Face(30,-20),Face(33,-17),
            Face(33,17),Face(30,20),Face(-30,20),Face(-33,17)},-Mount.GetUnitAxis(EAxis::X)*3.5);
        H.Plate(Composite,{Face(-27.5,-16.3,.3),Face(27.5,-16.3,.3),Face(27.5,16.3,.3),Face(-27.5,16.3,.3)},
            -Mount.GetUnitAxis(EAxis::X)*.25);
        H.Plate(Avionics,{Face(-30,-15,-4.4),Face(-26,-18,-4.4),Face(26,-18,-4.4),Face(30,-14,-4.4),
            Face(30,14,-4.4),Face(26,18,-4.4),Face(-26,18,-4.4),Face(-30,14,-4.4)},Mount.GetUnitAxis(EAxis::X)*.6);
        for(double V:{-10.,-6.,-2.})
            H.Beam(Composite,Face(-16,V,-5.),Face(16,V,-5.),1.4,1.3);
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
        for(int Switch=0;Switch<4;++Switch)
        {
            const double U=-17.+Switch*11.;
            H.Beam(Composite,Face(U-3,-18.4,1.),Face(U+3,-18.4,1.),1.7,1.2);
            H.Beam(Switch==3?Amber:Lamp,Face(U-1.7,-18.3,1.7),Face(U+1.7,-18.3,1.7),.48,.45);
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
    H.Beam(Composite,{654,16,3},Scope.GetLocation()-Normal*3.,12.,5.);
    H.Install(Ship,TEXT("SurveyVesselHull"),ECC_GameTraceChannel2);
    // A local console downlight reaches the upholstery and control collars in shadow.
    auto* TaskLight=NewObject<UPointLightComponent>(&Ship,TEXT("PilotStationDownlight"));
    TaskLight->SetupAttachment(Ship.GetRootComponent());
    TaskLight->SetRelativeLocation(FVector(584.,0.,87.));
    TaskLight->SetIntensityUnits(ELightUnits::Lumens);
    TaskLight->SetLightingChannels(false,true,false);
    TaskLight->SetIntensity(62.f);
    TaskLight->SetLightColor(FLinearColor(1.f,.94f,.86f));
    TaskLight->SetSourceRadius(11.f);
    TaskLight->SetAttenuationRadius(150.f);
    TaskLight->SetSpecularScale(.36f);
    TaskLight->SetCastShadows(true);
    TaskLight->RegisterComponent();
    auto* Fill=NewObject<UPointLightComponent>(&Ship,TEXT("PilotInstrumentBounce"));
    Fill->SetupAttachment(Ship.GetRootComponent());
    Fill->SetRelativeLocation(FVector(598.,0.,5.));
    Fill->SetLightingChannels(false,true,false);
    Fill->SetIntensityUnits(ELightUnits::Lumens);
    Fill->SetIntensity(22.f);
    Fill->SetSourceRadius(15.f);
    Fill->SetAttenuationRadius(175.f);
    Fill->SetSpecularScale(.28f);
    Fill->SetLightColor(FLinearColor(.62f,.76f,1.f));
    Fill->SetCastShadows(true);
    Fill->RegisterComponent();
    for(int Side:{-1,1})
    {
        UPointLightComponent* SillLight=NewObject<UPointLightComponent>(&Ship,Side<0?TEXT("PortSeatRailLight"):TEXT("StarboardSeatRailLight"));
        SillLight->SetupAttachment(Ship.GetRootComponent());
        SillLight->SetRelativeLocation(FVector(467.,Side*48.,59.));
        SillLight->SetLightingChannels(false,true,false);
        SillLight->SetIntensityUnits(ELightUnits::Lumens);
        SillLight->SetIntensity(25.f);
        SillLight->SetLightColor(FLinearColor(.90f,.94f,1.f));
        SillLight->SetSourceRadius(8.f);
        SillLight->SetAttenuationRadius(110.f);
        SillLight->SetSpecularScale(.23f);
        SillLight->SetCastShadows(true);
        SillLight->RegisterComponent();
    }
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
