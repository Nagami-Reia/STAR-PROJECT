#include "ApproachSurface.h"
#include "SurveyTerrain.h"
#include "ProceduralMeshComponent.h"

namespace
{
TArray<double> Samples(int From,int Count,ESurveyBody Body)
{
    TArray<double> Axis;
    for(int Cell=From;Cell<From+Count;++Cell)
    {
        const int Pieces=SurveyTerrain::ApproachSubdivisions(Cell,Body);
        for(int K=0;K<Pieces;++K)Axis.Add(Cell+double(K)/Pieces);
    }
    Axis.Add(From+Count);
    return Axis;
}
}

TArray<int32> OrbitSurfaceIndices(TConstArrayView<FVector> Vertices,int Width,int Height,
    int Step,const FVector& Origin,double FloorRadiusCm)
{
    check((Step==2 || Step==4) && Vertices.Num()==Width*Height);
    const int Cols=FMath::DivideAndRoundUp(Width-1,Step);
    const int Rows=FMath::DivideAndRoundUp(Height-1,Step);
    TBitArray<> Merge(false,Cols*Rows);
    const int Mid=(Width+1)*(Step/2);
    const int Starts[]={0,Width*Step,(Width+1)*Step,Step};
    const int Steps[]={Width,1,-Width,-1};
    const int Neighbours[]={-1,Cols,1,-Cols};

    // A chord can dip under the atmosphere even when both endpoints clear it.
    // For each side, put its whole rim and the fan centre above one tangent
    // plane. Their convex hull then clears the sphere with either edge split.
    // Allow ten metres for rounding in the large procedural vertex buffers.
    const double Clearance=FloorRadiusCm+1000.;
    auto CanMerge=[&](int Base)
    {
        const FVector Centre=Origin+Vertices[Base+Mid];
        for(int Side=0;Side<4;++Side)
        {
            const int A=Base+Starts[Side],Delta=Steps[Side];
            const FVector Normal=(Origin*2.+Vertices[A]+Vertices[A+Step*Delta]).GetSafeNormal();
            if(Centre.Dot(Normal)<Clearance) return false;
            for(int K=0;K<=Step;++K)
                if((Origin+Vertices[A+K*Delta]).Dot(Normal)<Clearance) return false;
        }
        return true;
    };
    for(int Y=0;Y+Step<Height;Y+=Step)
        for(int X=0;X+Step<Width;X+=Step)
            Merge[(Y/Step)*Cols+X/Step]=CanMerge(Y*Width+X);

    TArray<int32> Indices;
    for(int Y=0;Y<Height-1;Y+=Step)
        for(int X=0;X<Width-1;X+=Step)
        {
            const int Block=(Y/Step)*Cols+X/Step,Base=Y*Width+X;
            if(!Merge[Block])
            {
                for(int J=Y;J<FMath::Min(Y+Step,Height-1);++J)
                    for(int I=X;I<FMath::Min(X+Step,Width-1);++I)
                    {
                        const int A=J*Width+I;
                        Indices.Append({A,A+Width,A+1,A+1,A+Width,A+Width+1});
                    }
                continue;
            }
            // A dense neighbour or tile border needs every original edge point.
            const bool Border[]={X==0,Y+Step==Height-1,X+Step==Width-1,Y==0};
            for(int Side=0;Side<4;++Side)
            {
                const bool Split=Border[Side] || !Merge[Block+Neighbours[Side]];
                const int Advance=Split?1:Step;
                for(int K=0;K<Step;K+=Advance)
                {
                    const int A=Base+Starts[Side]+K*Steps[Side];
                    Indices.Append({Base+Mid,A,A+Advance*Steps[Side]});
                }
            }
        }
    return Indices;
}

void BuildApproachSurface(UProceduralMeshComponent& Tile,ESurveyBody Body,int Face,int X0,int Y0,
    int Count,const FVector& Origin,double FloorRadiusCm,UMaterialInterface* Material)
{
    const auto X=Samples(X0,Count,Body),Y=Samples(Y0,Count,Body);
    const int W=X.Num(),H=Y.Num();
    const FVector O=Origin*.01;
    const FVector Phase(FMath::Fmod(O.X,1024.),FMath::Fmod(O.Y,1024.),FMath::Fmod(O.Z,1024.));
    const double Datum=SurveySystem::RadiusM(Body)*100.;
    TArray<FVector> V,N;
    TArray<FLinearColor> Colors;
    TArray<FVector2D> XY,Z,Rxy,Rz;
    TArray<int32> Fine;
    for(double Across:Y)
        for(double Along:X)
        {
            const FVector P=SurveyTerrain::ApproachVertex(Face,Along,Across,Body),Up=P.GetSafeNormal();
            const FVector Delta=P-Origin,Normal=SurveyTerrain::Normal(Up,Body),UV=(Delta*.01+Phase)/32.;
            V.Add(Delta);N.Add(Normal);XY.Emplace(UV.X,UV.Y);Z.Emplace(UV.Z,32.);
            Rxy.Emplace(Up.X,Up.Y);Rz.Emplace(Up.Z,1.);
            Colors.Add(SurveyTerrain::Albedo(Body,Up,Normal,P.Size()-Datum));
        }
    for(int J=0;J<H-1;++J)
        for(int I=0;I<W-1;++I)
        {
            const int A=J*W+I;
            Fine.Append({A,A+W,A+1,A+1,A+W,A+W+1});
        }
    const TArray<int32> Far=OrbitSurfaceIndices(V,W,H,2,Origin,FloorRadiusCm);
    Tile.SetRelativeLocation(Origin);
    Tile.CreateMeshSection_LinearColor(1,V,Far,N,XY,Z,Rxy,Rz,Colors,{},false);
    Tile.CreateMeshSection_LinearColor(0,V,Fine,N,XY,Z,Rxy,Rz,Colors,{},true);
    Tile.SetMaterial(0,Material);Tile.SetMaterial(1,Material);Tile.SetMeshSectionVisible(1,false);
}
