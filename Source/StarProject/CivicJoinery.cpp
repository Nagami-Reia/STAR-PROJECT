#include "CivicJoinery.h"
#include "SurveyPort.h"
#include "SurveySettlement.h"
#include "ProceduralMeshComponent.h"
#include "Materials/MaterialInterface.h"
#include "Components/RectLightComponent.h"

namespace
{
// Fabrication dimensions and chamfer radii are in centimetres. Extruding
// the profile keeps a 3 mm edge 3 mm wide on both a jamb and a long handrail.
struct FSection
{
    TArray<FVector> V,N;
    TArray<int32> I;
    TArray<FProcMeshTangent> T;
    void Face(const TArray<FVector>& Polygon,const FVector& Normal,const FVector& Grain)
    {
        const int32 Start=V.Num();
        for(const auto& P:Polygon){V.Add(P);N.Add(Normal);T.Emplace(Grain,false);}
        for(int J=1;J+1<Polygon.Num();++J)I.Append({Start,Start+J+1,Start+J});
    }
    void Bar(FVector A,FVector B,double Width,double Depth,double Bevel)
    {
        const FVector Axis=(B-A).GetSafeNormal();
        const FVector Side=FMath::Abs(Axis.Z)>.98 ? FVector::ForwardVector : FVector::CrossProduct(FVector::UpVector,Axis).GetSafeNormal();
        const FVector Rise=FVector::CrossProduct(Axis,Side).GetSafeNormal();
        const double W=Width*.5,H=Depth*.5,C=FMath::Min3(Bevel,W*.95,H*.95);
        const FVector2D Corners[]={{W-C,H},{-W+C,H},{-W,H-C},{-W,-H+C},{-W+C,-H},{W-C,-H},{W,-H+C},{W,H-C}};
        TArray<FVector> EndA,EndB;
        for(int J=0;J<8;++J){
            const FVector2D P=Corners[J],Q=Corners[(J+1)%8];
            const FVector E=Side*P.X+Rise*P.Y,F=Side*Q.X+Rise*Q.Y;
            const FVector Normal=FVector::CrossProduct(F-E,Axis).GetSafeNormal();
            Face({A+E,A+F,B+F,B+E},Normal,Axis);
            EndA.Insert(A+E,0);EndB.Add(B+E);
        }
        Face(EndA,-Axis,Side);Face(EndB,Axis,Side);
    }
};
struct FKit
{
    FSection Steel,Seal,Coat,Bronze;
    void Install(AActor& Owner)
    {
        auto* Mesh=NewObject<UProceduralMeshComponent>(&Owner,TEXT("CivicEdgeFinishes"));
        Mesh->SetupAttachment(Owner.GetRootComponent());
        Mesh->SetMobility(EComponentMobility::Static);
        Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Mesh->SetCanEverAffectNavigation(false);
        Mesh->SetCastShadow(false);
        Mesh->SetCullDistance(38000.f);
        Owner.AddInstanceComponent(Mesh);
        int Index=0;
        auto Put=[&](const FSection& S,const TCHAR* Path){
            if(S.V.IsEmpty())return;
            Mesh->CreateMeshSection_LinearColor(Index,S.V,S.I,S.N,{},{},S.T,false);
            Mesh->SetMaterial(Index++,LoadObject<UMaterialInterface>(nullptr,Path));
        };
        Put(Steel,TEXT("/Game/Survey/Port/M_Steel"));
        Put(Seal,TEXT("/Game/Survey/Port/M_Rubber"));
        Put(Coat,TEXT("/Game/Survey/Port/M_PolarCeramic"));
        Put(Bronze,TEXT("/Game/Survey/Port/M_Bronze"));
        Mesh->RegisterComponent();
    }
};
void Luminaire(AActor& Owner,FVector P,FVector Direction,float Width,float Flux)
{
    auto* Light=NewObject<URectLightComponent>(&Owner);
    Light->SetupAttachment(Owner.GetRootComponent());
    Light->SetMobility(EComponentMobility::Movable);
    Light->SetRelativeLocationAndRotation(P,Direction.Rotation());
    Light->SetIntensityUnits(ELightUnits::Lumens);
    Light->SetIntensity(Flux);
    Light->SetSourceWidth(Width);Light->SetSourceHeight(12.f);
    Light->SetLightColor(FLinearColor(.77,.91,1.));
    Light->SetAttenuationRadius(1450.f);
    Light->SetSpecularScale(.36f);
    Light->SetCastShadows(false);
    Light->MaxDrawDistance=6000.f;Light->MaxDistanceFadeRange=1200.f;
    Light->RegisterComponent();
}
}
void CivicJoinery::Install(ASurveyPort& Port)
{
    FKit K;
    const FVector Floor=(Port.RailPoint(Port.Spans)-FVector(0,0,.30))*100.;
    // Flush folded edges on the two existing ceramic entrance frames.
    for(double North:{4900.,6900.})for(int Hand:{-1,1}){
        const FVector Foot(Floor.X+Hand*445.,North-46.,Floor.Z);
        for(int Side:{-1,1}){
            const FVector P=Foot+FVector(Side*15.1,0,0);
            K.Seal.Bar(P+FVector(0,0,20),P+FVector(0,0,440),2.4,2.1,.25);
            K.Steel.Bar(P+FVector(-Side*1.2,-.6,0)+FVector(0,0,20),P+FVector(-Side*1.2,-.6,440),2.2,2.2,.35);
        }
    }
    // An open lift portal and its shadow gasket frame the existing call post.
    const FVector Lift(Floor.X+700.,7950.,Floor.Z);
    for(int Hand:{-1,1}){
        const FVector P=Lift+FVector(Hand*175.,0,0);
        K.Coat.Bar(P,P+FVector(0,0,288),18,23,1.6);
        const FVector G=P+FVector(-Hand*7.5,-11.6,0);
        K.Seal.Bar(G,G+FVector(0,0,278),3.6,1.8,.25);
        K.Steel.Bar(G+FVector(Hand*3.2,-.5,0),G+FVector(Hand*3.2,-.5,278),4.,2.4,.4);
    }
    K.Coat.Bar(Lift+FVector(-184,0,288),Lift+FVector(184,0,288),23,18,1.6);
    // Touch rails run just inside the structural glazing rails. Each return
    // bears on its own bracket, clear of the through aisle and rubber treads.
    const FVector Hall=Port.TradeHallLocal()*100.;
    for(int Hand:{-1,1}){
        const FVector A=Hall+FVector(Hand*479,-51000.,101.),B=Hall+FVector(Hand*479,-21000.,101.);
        K.Steel.Bar(A,B,4.8,4.8,1.9);
        const FVector Gasket(Hand*20.8,0,14.);
        K.Seal.Bar(A+Gasket,B+Gasket,2.1,2.4,.32);
        for(int I=0;I<=50;++I){
            const FVector At=FMath::Lerp(A,B,double(I)/50.);
            K.Steel.Bar(At,At+FVector(Hand*17,0,-5.),3.,3.,.55);
        }
    }
    K.Install(Port);
    // Light the floor from the existing jamb strips. The overhead sign sits
    // behind and above each emitter, keeping its dark face legible on approach.
    for(double North:{4900.,6900.})for(int Hand:{-1,1}){
        Luminaire(Port,{Floor.X+Hand*439.,North-53.,Floor.Z+256.},{-Hand*.78,-.20,-1},64,77);
    }
    Luminaire(Port,Lift+FVector(0,-40,275),{0,-.35,-1},320,85);
    Luminaire(Port,Floor+FVector(0,650,630),{0,1,-.72},540,210);
}
void CivicJoinery::InstallCounter(ASurveySettlement& Exchange)
{
    FKit K;
    K.Bronze.Bar({-185,141.9,104.75},{185,141.9,104.75},2.1,2.2,.40);
    K.Seal.Bar({-178,142.,92.2},{178,142.,92.2},2.4,1.7,.25);
    // Recessed reader surround and a removable brushed service fascia.
    K.Steel.Bar({34.5,144.4,110.1},{103.5,144.4,110.1},1.8,1.5,.25);
    for(double X:{-166.,-54.,58.,166.}){
        K.Seal.Bar({X,159.55,16.},{X,159.55,90.},.65,1.2,.12);
    }
    K.Install(Exchange);
    Luminaire(Exchange,{0,175,428},{0,-.10,-1},178,64);
}
