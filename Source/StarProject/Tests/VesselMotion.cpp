#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "SurveyFlightFixture.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/WidgetComponent.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "ImageUtils.h"
#include "ProceduralMeshComponent.h"
#include "UnrealClient.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVesselMotion,"StarProject.Flight.CockpitMotion",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FVesselMotion::RunTest(const FString&)
{
    UWorld* World=GEngine->GameViewport?GEngine->GameViewport->GetWorld():nullptr;
    APlayerController* PC=World?World->GetFirstPlayerController():nullptr;
    ASurveyPawn* Pilot=PC?Cast<ASurveyPawn>(PC->GetPawn()):nullptr;
    if(!TestNotNull(TEXT("Pilot"),Pilot)) return false;
    AActor* Ship=nullptr;
    for(TActorIterator<AActor> It(World);It;++It)
        if(FindObjectFast<UProceduralMeshComponent>(*It,TEXT("SurveyVesselHull"))) {Ship=*It;break;}
    if(!TestNotNull(TEXT("Vessel"),Ship)) return false;
    auto* Glass=FindObjectFast<UWidgetComponent>(Ship,TEXT("CockpitHologram"));
    if(!TestNotNull(TEXT("Holographic sight"),Glass)) return false;
    auto Key=[PC](FKey K,bool Down){PC->InputKey(FInputKeyEventArgs::CreateSimulated(K,Down?IE_Pressed:IE_Released,Down?1.f:0.f));};
    auto After=[](float Sec,TFunction<void()> F){ FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FDelayedFunctionLatentCommand>(MoveTemp(F),Sec)); };
    Pilot->ResetDeveloperPosition(); FSurveyFlightFixture::AtSeat(Pilot);
    Key(EKeys::F,true);
    After(.2f,[=]{
        Key(EKeys::F,false);
        Pilot->SetActorLocation(FVector(.91,.28,-.3).GetSafeNormal()*174.e6);
    });
    FString Dir;
    FParse::Value(FCommandLine::Get(),TEXT("MotionFrames="),Dir);
    if(!Dir.IsEmpty()) IFileManager::Get().MakeDirectory(*Dir,true);
    auto Handle=MakeShared<FDelegateHandle>();
    auto Count=MakeShared<int32>(0);
    if(!Dir.IsEmpty()) *Handle=UGameViewportClient::OnScreenshotCaptured().AddLambda(
        [=](int W,int H,const TArray<FColor>& Pixels){
            FImageUtils::SaveImageByExtension(*(Dir/FString::Printf(TEXT("%03d.jpg"),(*Count)++)),FImageView(Pixels.GetData(),W,H),98);
        });
    After(.25f,[=,this]{TestTrue(TEXT("Seated at orbital altitude"),Pilot->IsFlying());});
    const TCHAR* Legs[]={TEXT("stationary"),TEXT("precision lift"),TEXT("strafe"),TEXT("straight"),
        TEXT("straight cruise"),TEXT("cruise turn"),TEXT("turn after releasing Shift")};
    for(int Leg=0;Leg<UE_ARRAY_COUNT(Legs);++Leg)
    {
        auto Error=MakeShared<double>(0.);
        auto SightError=MakeShared<double>(0.);
        auto RotationError=MakeShared<double>(0.);
        auto Start=MakeShared<FVector>();
        FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FFunctionLatentCommand>([=,Frames=0]() mutable {
            if(Frames==0){
                *Start=Ship->GetActorLocation();
                Key(EKeys::SpaceBar,Leg==1);Key(EKeys::LeftAlt,Leg==1);Key(EKeys::D,Leg==2);
                Key(EKeys::W,Leg>=3);Key(EKeys::LeftShift,Leg==4 || Leg==5);
            }
            if(Leg>=5) PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::MouseX,IE_Axis,World->GetDeltaSeconds()*600.,1));
            const APlayerCameraManager* Camera=PC->PlayerCameraManager;
            const FVector Eye=Ship->GetActorTransform().InverseTransformPosition(Camera->GetCameraLocation());
            *Error=FMath::Max(*Error,FVector::Distance(Eye,SurveyVessel::SeatEye));
            *RotationError=FMath::Max(*RotationError,FMath::RadiansToDegrees(Ship->GetActorQuat().AngularDistance(Camera->GetCameraRotation().Quaternion())));
            int32 W,H;
            PC->GetViewportSize(W,H);
            FVector2D Pixel;
            const bool Visible=PC->ProjectWorldLocationToScreen(Glass->GetComponentLocation(),Pixel);
            *SightError=FMath::Max(*SightError,Visible?FVector2D::Distance(Pixel,FVector2D(W*.5,H*.5)):double(W));
            if(!Dir.IsEmpty()) FScreenshotRequest::RequestScreenshot(false);
            return ++Frames>=36;
        }));
        After(.03f,[=,this]{
            const double Travel=FVector::Dist(*Start,Ship->GetActorLocation());
            AddInfo(FString::Printf(TEXT("%s travel %.2f cm, max eye-to-seat %.5f cm, view rotation %.5f deg, sight offset %.3f px"),
                Legs[Leg],Travel,*Error,*RotationError,*SightError));
            TestTrue(TEXT("Camera samples this frame's seat"),*Error<.05);
            TestTrue(TEXT("View rotates with hull"),*RotationError<.005);
            TestTrue(TEXT("Holographic sight stays centred"),*SightError<.1);
            TestTrue(TEXT("Flight input advances hull"),Leg==0?Travel<.01:Travel>1.);
        });
    }
    After(.1f,[=]{
        for(FKey K:{EKeys::LeftShift,EKeys::W,EKeys::D,EKeys::SpaceBar,EKeys::LeftAlt}) Key(K,false);
        if(Handle->IsValid()) UGameViewportClient::OnScreenshotCaptured().Remove(*Handle);
        Pilot->ResetDeveloperPosition();
    });
    return true;
}
#endif
