#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "../SurveyWorld.h"
#include "../SurveyMode.h"
#include "../SurveyTerrain.h"
#include "Camera/CameraActor.h"
#include "GameFramework/HUD.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "ProceduralMeshComponent.h"
#include "UnrealClient.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSurveySystemTest,"StarProject.System.SceneFoundation",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FSurveySystemTest::RunTest(const FString& Parameters)
{
    UWorld* World=GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
    if(!TestNotNull(TEXT("Loaded game world"),World)) return false;
    TestTrue(TEXT("Authored survey map"),World->GetMapName().EndsWith(TEXT("SurveySystem")));
    TActorIterator<ASurveyStar> Stars(World);
    ASurveyPlanet* Planet = nullptr;
    TSet<ESurveyBody> Available;
    for (TActorIterator<ASurveyPlanet> It(World); It; ++It)
    {
        Available.Add(It->BodyId);
        TestTrue(TEXT("Planet mesh is at its system centre"), It->GetActorLocation().Equals(SurveySystem::StageCentreM(It->BodyId,World)*100.,1.));
        if (It->BodyId == ESurveyBody::Meridian) Planet = *It;
    }
    if(!Stars || !Planet) { AddError(TEXT("Missing authored bodies")); return false; }
    ASurveyStar* Star=*Stars;
    ++Stars;
    TestFalse(TEXT("One star"),bool(Stars));
    TestEqual(TEXT("Landable planets in the system"),Available.Num(),SurveySystem::LandableBodies);
    const FVector LightDir=Star->Sunlight->GetForwardVector();
    auto* PC=World->GetFirstPlayerController();
    const ASurveyPawn* Observer=PC?Cast<ASurveyPawn>(PC->GetPawn()):nullptr;
    if(!TestNotNull(TEXT("Local observer"),Observer)) return false;
    const FVector Focus=Observer->ReferenceBody()==ESurveyBody::DeepSpace?Observer->GetActorLocation():
        SurveySystem::StageCentreM(Observer->ReferenceBody(),World)*100.;
    const FVector ToStar=(Star->VisiblePosition()-Focus).GetSafeNormal();
    TestTrue(TEXT("Light arrives from photosphere"),FVector::DotProduct(LightDir,ToStar)<-.9999);
    TestTrue(TEXT("Shadow-casting positive light"),Star->Sunlight->Intensity>0 && Star->Sunlight->CastShadows);
    TestTrue(TEXT("Emitting sphere has its own material"),Star->Photosphere->GetMaterial(0)->GetName()==TEXT("M_Photosphere"));
    Planet->SelectDetail(FVector(SurveyTerrain::MeanRadius+200,0,0));
    const int Near=Planet->FineCount();
    TestTrue(TEXT("Surface mixes near and far tiles"),Near>0 && Near<96);
    Planet->SelectDetail(FVector(SurveyTerrain::MeanRadius*3.,0,0));
    TestEqual(TEXT("Orbit selects all coarse tiles"),Planet->FineCount(),0);
    int FineTriangles=0, FarTriangles=0;
    for(const auto& Tile:Planet->GetTiles())
    {
        const auto* Fine=Tile->GetProcMeshSection(0);
        const auto* Far=Tile->GetProcMeshSection(1);
        if(!Fine || !Far) { AddError(TEXT("Missing tile section")); return false; }
        FineTriangles+=Fine->ProcIndexBuffer.Num()/3;
        FarTriangles+=Far->ProcIndexBuffer.Num()/3;
        TestTrue(TEXT("Only fine surface participates in collision"),Fine->bEnableCollision && !Far->bEnableCollision);
        // Every fine perimeter position must actually occur on a far triangle.
        TSet<FVector> Used;
        for(uint32 Index:Far->ProcIndexBuffer) Used.Add(Far->ProcVertexBuffer[Index].Position);
        for(int I=0;I<25;++I)
            for(int J:{I,600+I,I*25,I*25+24})
                if(!Used.Contains(Fine->ProcVertexBuffer[J].Position))
                    { AddError(TEXT("LOD boundary position lost")); return false; }
    }
    TestTrue(TEXT("Orbit submits less than a quarter of the surface triangles"),FarTriangles*4<FineTriangles);
    AddInfo(FString::Printf(TEXT("Surface near tiles %d, orbit near tiles 0, triangles full %d / orbit %d"),Near,FineTriangles,FarTriangles));
    auto* Camera=World->SpawnActor<ACameraActor>();
    AActor* Previous=PC->GetViewTarget();
    const bool ShowHUD=PC->GetHUD()->bShowHUD;
    PC->GetHUD()->bShowHUD=false;
    PC->SetViewTarget(Camera);
    auto Frame=[Camera](FVector Eye,FVector LookAt)
    {
        Camera->SetActorLocationAndRotation(Eye,(LookAt-Eye).Rotation());
    };
    auto After=[](float Dt,TFunction<void()> Fn) {
        FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FDelayedFunctionLatentCommand>(MoveTemp(Fn),Dt));
    };
    auto Capture=[](const TCHAR* Name) {
        FScreenshotRequest::RequestScreenshot(FString(Name),false,false);
    };
    Frame(FVector(2.64,1.2,-.64)*SurveyTerrain::MeanRadius,FVector::ZeroVector);
    After(.7f,[=,this]{TestEqual(TEXT("Runtime orbital LOD"),Planet->FineCount(),0);Capture(TEXT("SurveyOrbit.png"));});
    After(.3f,[=]{Frame(-ToStar*(2.92*SurveyTerrain::MeanRadius),FVector::ZeroVector);});
    After(.7f,[=]{Capture(TEXT("SurveyNight.png"));});
    After(.3f,[=]{Frame(Star->GetActorLocation()-ToStar*Star->Radius*3.8,Star->GetActorLocation());});
    After(.7f,[=]{Capture(TEXT("SurveyPhotosphere.png"));});
    After(.3f,[=]{
        const FVector Up=FVector::XAxisVector;
        Camera->SetActorLocationAndRotation(Up*(SurveyTerrain::MeanRadius+280.), FRotationMatrix::MakeFromZX(Up,FVector::YAxisVector).Rotator());
    });
    After(.7f,[=,this]{TestTrue(TEXT("Return to local fine terrain"),Planet->FineCount()>0);Capture(TEXT("SurveyLanding.png"));});
    After(.3f,[=]{PC->SetViewTarget(Previous);PC->GetHUD()->bShowHUD=ShowHUD;Camera->Destroy();});
    return true;
}
#endif
