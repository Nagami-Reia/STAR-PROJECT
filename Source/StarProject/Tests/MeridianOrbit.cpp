#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "../SurveyOrbitalStation.h"
#include "../SurveyPort.h"
#include "../SurveyTerrain.h"
#include "Camera/CameraActor.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "GameFramework/HUD.h"
#include "UnrealClient.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMeridianOrbitTest,"StarProject.Orbit.MeridianStation",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FMeridianOrbitTest::RunTest(const FString&)
{
    UWorld* World=GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
    if (!TestNotNull(TEXT("Game world"),World)) return false;
    TActorIterator<ASurveyOrbitalStation> Stations(World);
    TActorIterator<ASurveyPort> Ports(World);
    if (!Stations || !Ports) { AddError(TEXT("Missing station or city")); return false; }
    ASurveyOrbitalStation* Station=*Stations;
    ++Stations;
    TestFalse(TEXT("One orbital station"),bool(Stations));
    const FVector City=(*Ports)->StationExit(true).GetSafeNormal();
    const FVector Datum=Station->FrameAtPhase(0.).GetLocation();
    TestTrue(TEXT("Datum directly above civic centre"),City.Equals(Datum.GetSafeNormal(),1.e-9));
    TestEqual(TEXT("Datum height above city terrain (cm)"),Datum.Size()-SurveyTerrain::GroundRadius(City),22000000.,.01);
    for (int I=0; I<=32; ++I) {
        const auto Frame=Station->FrameAtPhase(I*UE_DOUBLE_PI/16.);
        TestEqual(TEXT("Circular radius"),Frame.GetLocation().Size(),Datum.Size(),.01);
        TestTrue(TEXT("Long axis tangent"),FMath::Abs(Frame.GetUnitAxis(EAxis::X) | Frame.GetLocation().GetSafeNormal())<1.e-9);
    }
    TestTrue(TEXT("Closed orbit"),Datum.Equals(Station->FrameAtPhase(2.*UE_DOUBLE_PI).GetLocation(),.01));
    AddInfo(FString::Printf(TEXT("Radius %.3f km, period %.2f min"),Datum.Size()/1.e5,Station->PeriodSeconds()/60.));
    const FTransform Frame=Station->GetActorTransform();
    auto Trace=[&](FVector A,FVector B) {
        FHitResult Hit;
        return World->LineTraceSingleByChannel(Hit,Frame.TransformPosition(A*100.),Frame.TransformPosition(B*100.),
            ECC_Visibility,FCollisionQueryParams(NAME_None,true)) && Hit.GetActor()==Station;
    };
    // Keep the bore and an axial slice through every annular deck free for future rooms.
    TestFalse(TEXT("Continuous axial bore"),Trace({-158,1,1},{174,1,1}));
    for (double X : {-110.,-46.,18.}) {
        TestFalse(TEXT("12 m clear inside ring"),Trace({X-6.,65.,0},{X+6.,65.,0}));
        TestTrue(TEXT("Ring shell encloses reserved deck"),Trace({X+10.,65.,0},{X,65.,0}));
    }
    auto* PC=World->GetFirstPlayerController();
    auto* Camera=World->SpawnActor<ACameraActor>();
    auto* Previous=PC->GetViewTarget();
    const bool ShowHUD=PC->GetHUD()->bShowHUD;
    PC->GetHUD()->bShowHUD=false;
    Camera->AttachToActor(Station,FAttachmentTransformRules::KeepRelativeTransform);
    const FVector Eye(15700.,22300.,17600.);
    Camera->SetActorRelativeLocation(Eye);
    Camera->SetActorRelativeRotation((-Eye).Rotation());
    PC->SetViewTarget(Camera);
    auto After=[](float Seconds,TFunction<void()> Fn) {
        FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FDelayedFunctionLatentCommand>(MoveTemp(Fn),Seconds));
    };
    After(1.f,[=,this]{
        TestTrue(TEXT("Station advances along orbit"),FVector::Dist(Frame.GetLocation(),Station->GetActorLocation())>100.);
        FScreenshotRequest::RequestScreenshot(TEXT("MeridianOrbitalStation.png"),false,false);
    });
    After(.6f,[=]{ PC->SetViewTarget(Previous); PC->GetHUD()->bShowHUD=ShowHUD; Camera->Destroy(); });
    return true;
}
#endif
