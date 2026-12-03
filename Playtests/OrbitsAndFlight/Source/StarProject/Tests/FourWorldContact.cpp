#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "../SurveyTerrain.h"
#include "../SurveyScene.h"
#include "../SurveyWorld.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "ProceduralMeshComponent.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFourWorldContact,"StarProject.Terrain.FourWorldContact",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FFourWorldContact::RunTest(const FString&)
{
    UWorld* World=GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
    if(!TestNotNull(TEXT("Packaged survey world"),World)) return false;
    int32 Count=0;
    auto* Scene=World->GetSubsystem<USurveyScene>();
    const auto OriginalBody=Scene->Resident;
    for(TActorIterator<ASurveyPlanet> It(World); It; ++It)
    {
        ASurveyPlanet* P=*It;
        const ESurveyBody Body=P->BodyId;
        Scene->ShowBody(Body);
        const FVector Centre=P->GetActorLocation();
        FCollisionQueryParams Query(SCENE_QUERY_STAT(FourWorldSurfaceContact),true);
        Query.bReturnFaceIndex=true;
        for(TActorIterator<AActor> Other(World); Other; ++Other) if(*Other!=P) Query.AddIgnoredActor(*Other);
        TArray<FVector> Sites={FVector::ZAxisVector,-FVector::ZAxisVector,FVector(1,1,-.4).GetSafeNormal(),
            FVector(-1,-1,1).GetSafeNormal(),FVector(-.69,.56,-.37).GetSafeNormal(),FVector(.23,.69,.31).GetSafeNormal()};
        if(Body==ESurveyBody::Meridian)
        {
            for(const FVector2D& EN : {FVector2D(0,8000),FVector2D(-10000,1000),FVector2D(6500,2000),FVector2D(20900,-4500)})
                Sites.Add(FVector(1500000.,EN.X,EN.Y).GetSafeNormal());
            for(const FVector2D& EN : {FVector2D(0,0),FVector2D(15038,25),FVector2D(21200,1350)})
            {
                const FVector Direction=FVector(1500000.,EN.X,EN.Y).GetSafeNormal();
                TestTrue(TEXT("Landing apron, Exchange and quarry keep their surveyed grade"),
                    FMath::Abs(SurveyTerrain::GroundRadius(Direction,Body)-SurveyTerrain::BaseGroundRadius(Direction,Body))<.02);
            }
        }
        for(const FVector& N:Sites)
        {
            const double Ground=SurveyTerrain::GroundRadius(N,Body);
            const FVector Eye=Centre+N*(Ground+175.);
            P->PrepareSurfaceAt(Eye,true);
            FHitResult Hit;
            const bool HitGround=World->LineTraceSingleByChannel(Hit,Eye+N*480.,Eye-N*2000.,ECC_Visibility,Query);
            const FString Site=FString::Printf(TEXT("Body %d at %s"),uint8(Body),*N.ToCompactString());
            if(!TestTrue(Site+TEXT(" has collidable streamed ground"),HitGround)) continue;
            const double ErrorCm=FMath::Abs((Hit.ImpactPoint-Centre).Size()-Ground);
            if(ErrorCm>=1.) AddInfo(FString::Printf(TEXT("%s contact difference %.3f cm, face %d, component %s"),
                *Site,ErrorCm,Hit.FaceIndex,*GetNameSafe(Hit.GetComponent())));
            TestTrue(Site+TEXT(" renderer, collision and foot sampler agree within 2 cm"),ErrorCm<2.);
            TestTrue(Site+TEXT(" resolves onto a local terrain patch"),Hit.GetComponent() && Hit.GetComponent()->GetName().StartsWith(TEXT("LocalTerrain_")));
            FVector Right,Forward;
            N.FindBestAxisVectors(Right,Forward);
            for (const FVector& Shift : {Right*6.,Right*(-6.),Forward*30.,Forward*(-30.)})
            {
                const FVector Side=(N*Ground+Shift).GetSafeNormal();
                const double Surface=SurveyTerrain::GroundRadius(Side,Body);
                FHitResult Nearby;
                const bool bNearby=World->LineTraceSingleByChannel(Nearby,Centre+Side*(Surface+650.),Centre+Side*(Surface-1800.),ECC_Visibility,Query);
                TestTrue(Site+TEXT(" adjacent foot placement matches the surface"),bNearby && FMath::Abs((Nearby.ImpactPoint-Centre).Size()-Surface)<2.);
            }
            if(auto* Mesh=Cast<UProceduralMeshComponent>(Hit.GetComponent()))
            {
                const auto* Top=Mesh->GetProcMeshSection(0);
                if(Top && Top->ProcVertexBuffer.Num()>SurveyTerrain::DetailTileCells+1)
                {
                    const double Edge=FVector::Dist(Top->ProcVertexBuffer[0].Position,Top->ProcVertexBuffer[1].Position)*.01;
                    TestTrue(Site+TEXT(" samples walking terrain at intervals below 30 m"),Edge>1. && Edge<30.);
                }
            }
            P->PrepareSurfaceAt(Centre+N*(Ground+2000000.),true);
            P->PrepareSurfaceAt(Eye,true);
            FHitResult Repeat;
            TestTrue(Site+TEXT(" preserves contact after releasing and streaming again"),
                World->LineTraceSingleByChannel(Repeat,Eye+N*480.,Eye-N*2000.,ECC_Visibility,Query) &&
                FVector::Dist(Hit.ImpactPoint,Repeat.ImpactPoint)<2.);
            ++Count;
        }
        P->PrepareSurfaceAt(Centre+Sites[0]*(SurveySystem::RadiusM(Body)*100.+2000000.),true);
    }
    Scene->ShowBody(OriginalBody);
    TestEqual(TEXT("Six sites on each planet and four wild sites around Meridian spaceport"),Count,28);
    return true;
}
#endif
