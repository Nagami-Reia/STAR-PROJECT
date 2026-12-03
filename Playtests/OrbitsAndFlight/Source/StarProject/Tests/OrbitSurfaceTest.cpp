#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "../ApproachSurface.h"
#include "../SurveyWorld.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "ProceduralMeshComponent.h"

namespace
{
double LowestRadius(const FVector& A,const FVector& B,const FVector& C)
{
    return FMath::ClosestPointOnTriangleToPoint(FVector::ZeroVector,A,B,C).Size();
}

// Cancel opposite edges. A split on just one side leaves unmatched edges.
bool HasOnlyGridBoundary(TConstArrayView<int32> Indices,int W,int H)
{
    TSet<FIntPoint> Open;
    for(int I=0;I<Indices.Num();I+=3)
        for(int K=0;K<3;++K)
        {
            const int A=Indices[I+K],B=Indices[I+(K+1)%3];
            if(A==B || Open.Contains(FIntPoint(A,B))) return false;
            if(!Open.Remove(FIntPoint(B,A))) Open.Add(FIntPoint(A,B));
        }
    for(int X=0;X<W-1;++X)
    {
        const int B=X+(H-1)*W;
        if(!Open.Remove(FIntPoint(X+1,X)) || !Open.Remove(FIntPoint(B,B+1))) return false;
    }
    for(int Y=0;Y<H-1;++Y)
    {
        const int A=Y*W,B=A+W-1;
        if(!Open.Remove(FIntPoint(A,A+W)) || !Open.Remove(FIntPoint(B+W,B))) return false;
    }
    return Open.IsEmpty();
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOrbitSurfaceTest,"StarProject.System.OrbitSurfaceClearance",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FOrbitSurfaceTest::RunTest(const FString& Parameters)
{
    // Three adjacent patches plus a partial last row and column. Only the first
    // patch spans enough arc for the old long edge to cut the atmosphere floor.
    constexpr double R=490000000.,Floor=R-200000.;
    const FVector Origin(R,0,0);
    for(int Step:{2,4})
    {
        const int W=3*Step+2,H=Step+2;
        TArray<FVector> V;
        for(int Y=0;Y<H;++Y)
            for(int X=0;X<W;++X)
            {
                const double U=X<=Step?.064*X/Step:.064+.001*(X-Step);
                V.Add(FVector(1.,U,.001*Y).GetSafeNormal()*R-Origin);
            }
        const double Bad=LowestRadius(Origin+V[0],Origin+V[Step],Origin+V[W+1]);
        TestTrue(TEXT("Detect a crossing with all vertices above the floor"),Bad<Floor);
        auto Triangles=OrbitSurfaceIndices(V,W,H,Step,Origin,Floor);
        TestTrue(TEXT("Mixed patch retains simplification"),Triangles.Num()<6*(W-1)*(H-1));
        TestTrue(TEXT("Mixed and partial blocks share every boundary edge"),HasOnlyGridBoundary(Triangles,W,H));
        for(int I=0;I<Triangles.Num();I+=3)
        {
            const double Low=LowestRadius(Origin+V[Triangles[I]],Origin+V[Triangles[I+1]],Origin+V[Triangles[I+2]]);
            TestTrue(TEXT("No long chord survives across the sphere"),Low>Floor);
        }
        Triangles.RemoveAt(0,3);
        TestFalse(TEXT("A missing triangle leaves unmatched edges"),HasOnlyGridBoundary(Triangles,W,H));
    }

    UWorld* World=GEngine && GEngine->GameViewport?GEngine->GameViewport->GetWorld():nullptr;
    if(!TestNotNull(TEXT("Loaded planetary scene"),World)) return false;
    TSet<ESurveyBody> Bodies;
    for(TActorIterator<ASurveyPlanet> Planet(World);Planet;++Planet)
    {
        Bodies.Add(Planet->BodyId);
        const double Bottom=double(Planet->Atmosphere->BottomRadius)*100000.;
        for(int Level:{0,1})
        {
            double Least=TNumericLimits<double>::Max();
            int Count=0,Below=0;
            for(const auto& Tile:Planet->GetTiles())
            {
                const FProcMeshSection* Section=Tile->GetProcMeshSection(Level);
                if(!Section || Section->ProcIndexBuffer.IsEmpty())
                {
                    AddError(TEXT("Missing terrain triangles"));
                    return false;
                }
                const auto& Id=Section->ProcIndexBuffer;
                const auto& V=Section->ProcVertexBuffer;
                const FTransform Local=Tile->GetRelativeTransform();
                auto P=[&](int I){return Local.TransformPosition(V[Id[I]].Position);};
                for(int I=0;I<Id.Num();I+=3)
                {
                    const double Gap=LowestRadius(P(I),P(I+1),P(I+2))-Bottom;
                    if(!FMath::IsFinite(Gap) || Gap<=0.) ++Below;
                    Least=FMath::Min(Least,Gap);
                    ++Count;
                }
            }
            AddInfo(FString::Printf(TEXT("World %d LOD %d: %d triangles, minimum clearance %.3f m, %d intersections"),
                int(Planet->BodyId),Level,Count,Least*.01,Below));
            TestTrue(TEXT("All rendered triangles clear the atmosphere floor"),Count>0 && Below==0);
        }
    }
    TestEqual(TEXT("Checked every landable world"),Bodies.Num(),int32(SurveySystem::LandableBodies));
    return true;
}
#endif
