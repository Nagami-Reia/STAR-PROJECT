#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "../SurveyMode.h"
#include "../SurveyWorld.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "Materials/Material.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "ProceduralMeshComponent.h"
#include "UnrealClient.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGeologicalOrbitReview,"StarProject.Art.GeologicalOrbit",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FGeologicalOrbitReview::RunTest(const FString&)
{
    FString Directory;
    if(!FParse::Value(FCommandLine::Get(),TEXT("GeologyReviewDir="),Directory)) return true;
    UWorld* World=GEngine->GameViewport?GEngine->GameViewport->GetWorld():nullptr;
    auto* Controller=World?World->GetFirstPlayerController():nullptr;
    auto* Pilot=Controller?Cast<ASurveyPawn>(Controller->GetPawn()):nullptr;
    if(!TestNotNull(TEXT("Survey flight world"),Pilot)) return false;
    TActorIterator<ASurveyStar> StarIt(World);
    if(!StarIt) {AddError(TEXT("Survey star not found"));return false;}
    ASurveyStar* Star=*StarIt;
    TArray<ASurveyPlanet*> Planets;
    for(TActorIterator<ASurveyPlanet> It(World);It;++It) Planets.Add(*It);
    if(!TestEqual(TEXT("Four survey worlds in the native map"),Planets.Num(),4)) return false;
    Directory=FPaths::ConvertRelativePathToFull(Directory);
    IFileManager::Get().MakeDirectory(*Directory,true);
    auto* Camera=World->SpawnActor<ACameraActor>();
    Camera->GetCameraComponent()->SetFieldOfView(70.);
    Camera->GetCameraComponent()->SetConstraintAspectRatio(false);
    auto* Previous=Controller->GetViewTarget();
    auto* HUD=Controller->GetHUD();
    const bool bShowHUD=HUD && HUD->bShowHUD;
    const bool bPilotTicked=Pilot->IsActorTickEnabled();
    const ESurveyBody OriginalFrame=Pilot->ReferenceBody();
    Pilot->SetActorTickEnabled(false);
    if(HUD) HUD->bShowHUD=false;
    Controller->SetViewTarget(Camera);
    for(auto* Planet:Planets) Planet->SetAtmosphereActive(false);
    Star->SetSkyGlare(0.f,FVector::ZAxisVector);
    auto After=[](float Seconds,TFunction<void()> Action) {
        FAutomationTestFramework::Get().EnqueueLatentCommand(
            MakeShared<FDelayedFunctionLatentCommand>(MoveTemp(Action),Seconds));
    };
    const TCHAR* Names[]={TEXT("Meridian"),TEXT("Ferrum"),TEXT("Rime"),TEXT("Cinder")};
    for(auto* Planet:Planets)
    {
        const FString Name=Names[uint8(Planet->BodyId)];
        const FVector Centre=Planet->GetActorLocation();
        const FVector Sun=(Star->GetActorLocation()-Centre).GetSafeNormal();
        const FVector East=FVector::CrossProduct(FVector::ZAxisVector,Sun).GetSafeNormal();
        const FVector Direction=(Sun+.56*East+.16*FVector::ZAxisVector).GetSafeNormal();
        const FVector Eye=Centre+Direction*(SurveySystem::RadiusM(Planet->BodyId)*325.);
        After(.06f,[=]{
            Camera->SetActorLocationAndRotation(Eye,FRotationMatrix::MakeFromXZ(-Direction,FVector::ZAxisVector).Rotator());
            Planet->LightOrbitalSurface(Sun);
        });
        After(1.25f,[=,this]{
            TestEqual(Name+TEXT(" is in its orbital LOD"),Planet->FineCount(),0);
            const auto* Tile=Planet->GetTiles()[0].Get();
            UMaterialInterface* Material=Tile->GetMaterial(1);
            TestTrue(Name+TEXT(" draws the shared orbital geological atlas"),Material && Material->GetMaterial()->GetName()==TEXT("M_OrbitalGeology"));
            FScreenshotRequest::RequestScreenshot(Directory/(Name+TEXT(".png")),false,false);
        });
        After(.28f,[]{});
    }
    After(.12f,[=]{
        for(auto* Planet:Planets) Planet->SetAtmosphereActive(Planet->BodyId==OriginalFrame);
        Controller->SetViewTarget(Previous);
        if(HUD) HUD->bShowHUD=bShowHUD;
        Pilot->SetActorTickEnabled(bPilotTicked);
        Camera->Destroy();
    });
    return true;
}
#endif
