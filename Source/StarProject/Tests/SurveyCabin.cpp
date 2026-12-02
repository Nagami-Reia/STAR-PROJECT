#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "../SurveyMode.h"
#include "../SurveyVessel.h"
#include "../SurveyTerrain.h"
#include "../SurveyWorld.h"
#include "Camera/CameraActor.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "InputKeyEventArgs.h"
#include "ProceduralMeshComponent.h"
#include "UnrealClient.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSurveyCabinTest,"StarProject.Flight.PressurizedCabin",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FSurveyCabinTest::RunTest(const FString&)
{
    auto* World=GEngine->GameViewport?GEngine->GameViewport->GetWorld():nullptr;
    auto* PC=World?World->GetFirstPlayerController():nullptr;
    auto* Pilot=PC?Cast<ASurveyPawn>(PC->GetPawn()):nullptr;
    if(!TestNotNull(TEXT("Survey pilot"),Pilot)) return false;
    UProceduralMeshComponent* Hull=nullptr;
    for(TActorIterator<AActor> It(World);It;++It)
        if((Hull=FindObjectFast<UProceduralMeshComponent>(*It,TEXT("SurveyVesselHull")))) break;
    if(!TestNotNull(TEXT("Flight hull"),Hull)) return false;
    const FVector HullSize=Hull->CalcBounds(FTransform::Identity).BoxExtent*2.;
    AddInfo(FString::Printf(TEXT("Hull envelope (cm) %s"),*HullSize.ToString()));
    TestTrue(TEXT("19 x 5.84 x 4.5 metre folded hull"),HullSize.Equals(FVector(1900,584,450),.05));
    TestTrue(TEXT("See-through cockpit laminate"),Hull->GetMaterial(2) && IsTranslucentBlendMode(Hull->GetMaterial(2)->GetBlendMode()));
    auto Input=[PC](FKey Key,bool Down){
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(Key,Down?IE_Pressed:IE_Released,Down?1.f:0.f));
    };
    auto After=[](float Time,TFunction<void()> Action){
        FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FDelayedFunctionLatentCommand>(MoveTemp(Action),Time));
    };
    Pilot->ResetDeveloperPosition();
    auto* Ship=Hull->GetOwner();
    auto* View=World->SpawnActor<ACameraActor>();
    auto Frame=[=](FVector Eye){
        const FTransform T=Ship->GetActorTransform();
        View->SetActorLocationAndRotation(T.TransformPosition(Eye),FRotationMatrix::MakeFromXZ(T.TransformVector(-Eye),Ship->GetActorUpVector()).Rotator());
        PC->SetViewTarget(View);
    };
    auto Capture=[=](const TCHAR* File){
        const FTransform HullFrame=Ship->GetActorTransform();
        const auto* Manager=PC->PlayerCameraManager.Get();
        UE_LOG(LogTemp,Display,TEXT("Vessel camera %s eye_cm=%s local_rotation=%s horizontal_fov=%.2f"),
            File,*HullFrame.InverseTransformPosition(Manager->GetCameraLocation()).ToString(),
            *(HullFrame.GetRotation().Inverse()*Manager->GetCameraRotation().Quaternion()).Rotator().ToString(),
            Manager->GetFOVAngle());
        FScreenshotRequest::RequestScreenshot(FString(File),false,false);
    };
    PC->GetHUD()->bShowHUD=false;
    Frame({1030,-980,640});
    After(1.f,[=]{Capture(TEXT("VesselAtHangar.png"));});
    if(FParse::Param(FCommandLine::Get(),TEXT("InspectVessel")))
    {
        After(.2f,[]{}); // Allow the front still to resolve before moving the camera.
        // Low eye-level orbit and grazing view of the removable hatch-actuator cover.
        FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FFunctionLatentCommand>(
            [=,Time=0.,LastSector=-1]() mutable {
                Time+=World->GetDeltaSeconds();
                const double Angle=UE_TWO_PI*Time/8.;
                Frame({1450.*FMath::Cos(Angle),1020.*FMath::Sin(Angle),-40.});
                const int Sector=FMath::FloorToInt(Time);
                if(Sector<8 && Sector!=LastSector)
                {
                    FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("VesselWalkaround%d.png"),Sector),false,false);
                    LastSector=Sector;
                }
                return Time>=8.;
            }));
        After(.1f,[=]{
            const auto T=Ship->GetActorTransform();
            const FVector Eye(143,-248,85),Target(36,-151,44);
            View->SetActorLocationAndRotation(T.TransformPosition(Eye),FRotationMatrix::MakeFromXZ(T.TransformVector(Target-Eye),Ship->GetActorUpVector()).Rotator());
        });
        After(.5f,[=]{Capture(TEXT("VesselServiceCover.png"));});
    }
    auto* Door=FindObjectFast<UProceduralMeshComponent>(Ship,TEXT("PortHatch"));
    auto* Rung=FindObjectFast<UProceduralMeshComponent>(Ship,TEXT("Ladder_Port_3"));
    if(!TestNotNull(TEXT("Sliding side door"),Door) || !TestNotNull(TEXT("Telescopic boarding stair"),Rung)) return false;
    auto Local=[=]{return Ship->GetActorTransform().InverseTransformPosition(Pilot->GetActorLocation());};
    auto Walk=[=,this](FKey K,TFunction<bool(FVector)> Reached)
    {
        After(.05f,[=]{Input(K,true);});
        FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FFunctionLatentCommand>(
            [=,this,Elapsed=0.f]() mutable {
                Elapsed+=World->GetDeltaSeconds();
                const FVector Eye=Local();
                if(!Reached(Eye) && Elapsed<7.f) return false;
                Input(K,false);
                TestTrue(*FString::Printf(TEXT("Walk %s to destination, eye %s"),*K.ToString(),*Eye.ToString()),Reached(Eye));
                return true;
            }));
    };
    auto* Opposite=FindObjectFast<UProceduralMeshComponent>(Ship,TEXT("StarboardHatch"));
    After(.2f,[=]{PC->SetViewTarget(Pilot);Input(EKeys::F,true);});
    After(.2f,[=,this]{Input(EKeys::F,false);TestFalse(TEXT("No boarding shortcut at spawn"),Pilot->IsFlying() || Pilot->InCabin());});
    if(FParse::Param(FCommandLine::Get(),TEXT("InspectVessel")))
    {
        // Complete one on-foot circuit with normal ground collision before using either portal.
        Walk(EKeys::W,[](FVector P){return P.X>1090.;});
        Walk(EKeys::A,[](FVector P){return P.Y< -480.;});
        Walk(EKeys::S,[](FVector P){return P.X< -1100.;});
        Walk(EKeys::D,[](FVector P){return P.Y>460.;});
        Walk(EKeys::W,[](FVector P){return P.X>220.;});
    }
    for(int Side : {1,-1})
    {
        auto* Leaf=Side>0?Opposite:Door;
        auto* Other=Side>0?Door:Opposite;
        const FKey In=Side>0?EKeys::A:EKeys::D,Out=Side>0?EKeys::D:EKeys::A;
        After(.1f,[=]{
            Pilot->ResetDeveloperPosition();
            Pilot->SetActorLocation(Ship->GetActorTransform().TransformPosition(FVector(220,Side*300,-45)));
        });
        After(1.7f,[=]{Input(EKeys::X,true);});
        After(.15f,[=,this]{Input(EKeys::X,false);TestFalse(TEXT("X cannot board from outside"),Pilot->InCabin());Input(EKeys::F,true);});
        After(.15f,[=,this]{Input(EKeys::F,false);TestFalse(TEXT("Opening hatch leaves pilot outside"),Pilot->InCabin() || Pilot->IsFlying());});
        After(1.7f,[=,this]{
            TestTrue(TEXT("One hatch open, opposite hatch closed"),!Leaf->IsVisible() && Other->IsVisible());
            Frame({460,Side*900.,190});Capture(TEXT("VesselHatchOpen.png"));
        });
        Walk(In,[=](FVector Eye){return Eye.Y*Side<28.;});
        After(.1f,[=,this]{TestTrue(TEXT("Walked through open hatch onto deck"),Pilot->InCabin() && !Pilot->IsFlying());PC->SetViewTarget(Pilot);});
        if(Side==1)
        {
            Walk(Out,[=](FVector Eye){return Eye.Y*Side>275.;});
            After(.1f,[=,this]{TestFalse(TEXT("Walked down stairs to pad"),Pilot->InCabin()); TestTrue(TEXT("Reached pad height"),Local().Z< -35.);});
        }
    }
    Walk(EKeys::W,[](FVector Eye){return Eye.X>=420.;});
    After(.1f,[=]{Input(EKeys::F,true);});
    After(.2f,[=,this]{
        Input(EKeys::F,false);TestTrue(TEXT("Take controls only at seat"),Pilot->IsFlying());
        Pilot->SetActorLocation(FVector(1,.45,.2).GetSafeNormal()*(SurveyTerrain::MeanRadius+24000000.));
    });
    After(.3f,[=]{Frame({1030,-980,640});});
    After(1.f,[=]{Capture(TEXT("VesselExterior.png"));});
    After(.25f,[=]{Frame({-1160,-990,600});});
    After(1.f,[=]{Capture(TEXT("VesselStern.png"));});
    if(FParse::Param(FCommandLine::Get(),TEXT("InspectVessel")))
    {
        After(.1f,[=]{
            TActorIterator<ASurveyStar> Stars(World);
            if(!Stars) return;
            const FVector ToSun=((*Stars)->GetActorLocation()-Ship->GetActorLocation()).GetSafeNormal();
            Frame(-Ship->GetActorQuat().UnrotateVector(ToSun)*1920.+FVector(35,-74,60));
        });
        After(.6f,[=]{Capture(TEXT("VesselSolarLimb.png"));});
        After(.15f,[=]{
            const auto T=Ship->GetActorTransform();
            const FVector Eye(-1090,-194,73),Focus(-905,-90,9);
            View->SetActorLocationAndRotation(T.TransformPosition(Eye),FRotationMatrix::MakeFromXZ(T.TransformVector(Focus-Eye),Ship->GetActorUpVector()).Rotator());
        });
        After(.6f,[=]{Capture(TEXT("VesselNozzleDetail.png"));});
        After(.2f,[=]{
            const auto T=Ship->GetActorTransform();
            const FVector Eye(303,19,79),Focus(204,-144,7);
            View->SetActorLocationAndRotation(T.TransformPosition(Eye),FRotationMatrix::MakeFromXZ(T.TransformVector(Focus-Eye),Ship->GetActorUpVector()).Rotator());
        });
        After(.6f,[=]{Capture(TEXT("VesselExitDetail.png"));});
    }
    After(.25f,[=]{PC->SetViewTarget(Pilot);Input(EKeys::X,true);});
    auto Held=MakeShared<FTransform>();
    After(.3f,[=,this]{
        Input(EKeys::X,false);*Held=Ship->GetActorTransform();
        TestTrue(TEXT("Standing in orbit"),Pilot->InCabin() && !Pilot->IsFlying());
        TestTrue(TEXT("Standing eye 175 cm above deck"),Held->InverseTransformPosition(Pilot->GetActorLocation()).Equals(SurveyVessel::AisleEye,.1));
        Input(EKeys::S,true);Input(EKeys::D,true);
    });
    After(1.1f,[=,this]{
        Input(EKeys::S,false);Input(EKeys::D,false);
        const FVector Eye=Held->InverseTransformPosition(Pilot->GetActorLocation());
        TestTrue(TEXT("Walk along and across deck"),Eye.X<300 && Eye.Y>60. && FMath::IsNearlyEqual(Eye.Z,79.,.1));
        TestTrue(TEXT("Ship holds position and attitude"),Held->Equals(Ship->GetActorTransform(),.001));
        Input(EKeys::F,true);
    });
    After(.2f,[=,this]{
        Input(EKeys::F,false);TestTrue(TEXT("Airborne hatch retains pilot"),Pilot->InCabin());
        Capture(TEXT("VesselCabin.png"));
        if(FParse::Param(FCommandLine::Get(),TEXT("VerifyCabinCheckpoint")))
        {
            const FVector Eye=Pilot->GetActorLocation();
            TestTrue(TEXT("Save airborne cabin"),Pilot->WriteCheckpoint());
            Pilot->ResetDeveloperPosition();
            TestTrue(TEXT("Restore airborne cabin"),Pilot->ContinueCheckpoint() && Pilot->InCabin());
            TestTrue(TEXT("Restored standing position"),Eye.Equals(Pilot->GetActorLocation(),.1));
        }
        Input(EKeys::W,true);Input(EKeys::A,true);
    });
    After(.42f,[=]{Input(EKeys::A,false);});
    After(1.3f,[=]{Input(EKeys::W,false);Input(EKeys::F,true);});
    After(.3f,[=,this]{
        Input(EKeys::F,false);TestTrue(TEXT("Return to flight station"),Pilot->IsFlying());
        TestTrue(TEXT("Seating preserves hovering hull"),Held->Equals(Ship->GetActorTransform(),.01));
        Capture(TEXT("VesselPilot.png"));Input(EKeys::SpaceBar,true);
    });
    After(.4f,[=,this]{
        Input(EKeys::SpaceBar,false);
        TestTrue(TEXT("Flight controls resume"),FVector::Dist(Held->GetLocation(),Pilot->ShipPosition())>10.);
    });
    const FQuat Pose=FRotator(58.,31.,127.).Quaternion();
    for(const auto& Axis : {TPair<FKey,FVector>(EKeys::W,FVector::ForwardVector),
        TPair<FKey,FVector>(EKeys::S,-FVector::ForwardVector),TPair<FKey,FVector>(EKeys::D,FVector::RightVector),
        TPair<FKey,FVector>(EKeys::A,-FVector::RightVector),TPair<FKey,FVector>(EKeys::SpaceBar,FVector::UpVector),
        TPair<FKey,FVector>(EKeys::LeftControl,-FVector::UpVector)})
    {
        auto Origin=MakeShared<FVector>();
        After(.1f,[=]{Ship->SetActorRotation(Pose);*Origin=Ship->GetActorLocation();Input(Axis.Key,true);});
        After(.25f,[=,this]{
            Input(Axis.Key,false);
            const FVector Direction=(Ship->GetActorLocation()-*Origin).GetSafeNormal();
            TestTrue(*FString::Printf(TEXT("Body-relative translation %s"),*Axis.Key.ToString()),
                Direction.Dot(Pose.RotateVector(Axis.Value))>.999 && Ship->GetActorQuat().Equals(Pose,.001));
        });
    }
    After(.2f,[=]{Pilot->ResetDeveloperPosition();PC->GetHUD()->bShowHUD=true;View->Destroy();});
    return true;
}
#endif
