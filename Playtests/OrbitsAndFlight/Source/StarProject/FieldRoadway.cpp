#include "SurveyFieldDistrict.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"

namespace
{
struct FRoadSection
{
    TArray<FVector> Positions,Normals;
    TArray<int32> Indices;
    TArray<FVector2D> UV;

    void Quad(FVector A,FVector B,FVector C,FVector D)
    {
        // Input runs along the road first, then across it. Unreal's front face is clockwise.
        const int32 V=Positions.Num();
        Positions.Append({A*100.,B*100.,C*100.,D*100.});
        const FVector N=FVector::CrossProduct(B-A,D-A).GetSafeNormal();
        Normals.Append({N,N,N,N});
        for(const FVector P:{A,B,C,D}) UV.Add(FVector2D(P.X,P.Y)*.5);
        Indices.Append({V,V+2,V+1,V,V+3,V+2});
    }
};
struct FRoadStation { FVector2D Centre; double HalfWidth; };
}

void ASurveyFieldDistrict::BuildRoadSurface()
{
    FRoadSection Sections[3]; // running surface, aggregate shoulders and inset drainage
    auto Grade=[&](FVector2D XY)
    {
        const double Native=FloorM(XY.X,XY.Y)+.095;
        if(XY.X<20. && FMath::Abs(XY.Y)<5.)
            return FMath::Lerp(FloorM(0.,0.)+.12,Native,FMath::SmoothStep(14.5,20.,XY.X));
        if(XY.X>53. && XY.X<73. && FMath::Abs(XY.Y)<8.25)
            return FMath::Lerp(Native,FloorM(65.,0.)+.145,FMath::SmoothStep(53.,57.5,XY.X));
        if(XY.X>62. && XY.X<68. && XY.Y>=8.25 && XY.Y<11.)
            return FMath::Lerp(FloorM(65.,0.)+.145,Native,FMath::SmoothStep(8.25,11.,XY.Y));
        return Native;
    };
    auto Ribbon=[&](std::initializer_list<FRoadStation> Controls,bool Sheltered=false)
    {
        const TArray<FRoadStation> Nodes(Controls);
        const FVector2D Forward=(Nodes.Last().Centre-Nodes[0].Centre).GetSafeNormal();
        const FVector2D Across(-Forward.Y,Forward.X);
        const double Cuts[]={-1.,-.94,-.90,-.80,0.,.80,.90,.94,1.};
        TArray<FVector> Previous;
        double Travel=0.;
        for(int32 I=1;I<Nodes.Num();++I)
        {
            const auto& A=Nodes[I-1];const auto& B=Nodes[I];
            const double Length=FVector2D::Distance(A.Centre,B.Centre);
            const int Count=FMath::Max(1,FMath::CeilToInt(Length/1.5));
            for(int K=I==1?0:1;K<=Count;++K)
            {
                const double T=double(K)/Count;
                const FVector2D Middle=FMath::Lerp(A.Centre,B.Centre,T);
                const double Width=FMath::Lerp(A.HalfWidth,B.HalfWidth,T);
                TArray<FVector> Row;
                for(const double U:Cuts)
                {
                    const FVector2D XY=Middle+Across*(U*Width);
                    double Z=Grade(XY);
                    // Crown tapers to zero at a butt joint. Gutters drain to the shoulder.
                    const double Fade=FMath::Min3(1.,(Travel+Length*T)*.7,
                        FVector2D::Distance(Middle,Nodes.Last().Centre)*.7);
                    Z+=Fade*(Sheltered?.002:.006)*Width*(1.-FMath::Abs(U));
                    if(FMath::IsNearlyEqual(FMath::Abs(U),.94)) Z-=.018*Fade;
                    Row.Add(FVector(XY,Z));
                }
                if(!Previous.IsEmpty())
                {
                    for(int J=0;J<Row.Num()-1;++J)
                    {
                        const int Material=J==1 || J==6?2:J==0 || J==7?1:0;
                        Sections[Material].Quad(Previous[J],Row[J],Row[J+1],Previous[J+1]);
                    }
                    const FVector Under(0.,0.,-.48);
                    Sections[1].Quad(Previous[0]+Under,Row[0]+Under,Row[0],Previous[0]);
                    Sections[1].Quad(Previous.Last(),Row.Last(),Row.Last()+Under,Previous.Last()+Under);
                }
                Previous=MoveTemp(Row);
            }
            Travel+=Length;
        }
    };
    Ribbon({{{14.5,0.},3.25},{{26.,0.},3.25},{{34.,0.},10.5},{{47.5,0.},10.5},
        {{53.7,0.},3.2},{{57.82,0.},2.80}});
    // The northern office door opens directly onto the shoulder of the field road.
    Ribbon({{{65.,7.90},2.45},{{65.,9.90},2.45}},true);
    Ribbon({{{61.9,12.},2.10},{{68.,12.},2.10},{{79.,12.784},2.10},
        {{110.,14.52},2.10},{{149.,16.704},2.10},{{153.9,16.979},2.10}});
    if(Body==ESurveyBody::Ferrum)
    {
        Ribbon({{{73.5,2.},2.125},{{127.8,2.},2.125},{{136.5,2.},2.125}},true);
        for(const double X:{73.5,136.5})
        {
            const double Edge=12.+.056*(X-65.)-2.10;
            Ribbon({{{X,4.125},2.4},{{X,Edge},2.4}},true);
        }
    }
    RoadSurface->ClearAllMeshSections();
    const TCHAR* Names[]={Body==ESurveyBody::Rime?TEXT("Concrete"):TEXT("Asphalt"),
        Body==ESurveyBody::Cinder?TEXT("Asphalt"):TEXT("Concrete"),TEXT("Alloy")};
    for(int I=0;I<3;++I)
    {
        auto& S=Sections[I];
        RoadSurface->CreateMeshSection(I,S.Positions,S.Indices,S.Normals,S.UV,{},{},true);
        const FString Path=FString::Printf(TEXT("/Game/Survey/Port/M_%s.M_%s"),Names[I],Names[I]);
        RoadSurface->SetMaterial(I,LoadObject<UMaterialInterface>(nullptr,*Path));
    }
}
