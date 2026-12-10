#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "../SurveyMode.h"
#include "../SurveyVessel.h"
#include "../SurveyTerrain.h"
#include "../SurveyWorld.h"
#include "SurveyFlightFixture.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "InputKeyEventArgs.h"
#include "ProceduralMeshComponent.h"
#include "UnrealClient.h"
#if WITH_EDITOR
#include "StaticMeshResources.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPilotTrimSurface,"StarProject.Flight.PilotTrimSurface",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FPilotTrimSurface::RunTest(const FString&)
{
    const auto* Mesh=LoadObject<UStaticMesh>(nullptr,TEXT("/Game/Survey/Vessel/SM_PilotStation"));
    if(!TestNotNull(TEXT("Pilot trim render mesh"),Mesh)) return false;
    const auto& Buffers=Mesh->GetRenderData()->LODResources[0].VertexBuffers;
    int32 Invalid=0;
    for(uint32 I=0;I<Buffers.PositionVertexBuffer.GetNumVertices();++I)
    {
        if(Buffers.StaticMeshVertexBuffer.VertexTangentX(I).SizeSquared()<.5f ||
           Buffers.StaticMeshVertexBuffer.VertexTangentY(I).SizeSquared()<.5f)
        {
            if(Invalid<6) AddInfo(TEXT("Invalid trim basis at ")+Buffers.PositionVertexBuffer.VertexPosition(I).ToString());
            ++Invalid;
        }
    }
    TestEqual(TEXT("Rendered trim vertices support tangent-space normal mapping"),Invalid,0);
    return true;
}
#endif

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
    auto* Backbone=FindObjectFast<UStaticMeshComponent>(Hull->GetOwner(),TEXT("FlightBackbone"));
    if(!TestNotNull(TEXT("Reference airframe"),Backbone) || !TestNotNull(TEXT("Imported hull mesh"),Backbone->GetStaticMesh().Get())) return false;
    const FBox Envelope=Backbone->GetStaticMesh()->GetBoundingBox();
    TestTrue(TEXT("Backbone spans the 19 metre cabin datum"),Envelope.Min.X < -930. && Envelope.Max.X > 930.);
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
    auto Take=[=](const TCHAR* File,FVector Eye,FRotator Aim,float Fov,bool Portrait=false){
        After(.1f,[=]{
            const FTransform Frame=Ship->GetActorTransform();
            auto* Lens=View->GetCameraComponent();
            Lens->SetAspectRatio(Portrait?960.f/1564.f:16.f/9.f);
            Lens->SetConstraintAspectRatio(true);
            Lens->SetFieldOfView(Fov);
            View->SetActorLocationAndRotation(Frame.TransformPosition(Eye),Frame.GetRotation()*Aim.Quaternion());
            PC->SetViewTarget(View);
        });
        After(.8f,[=]{Capture(File);});
    };
    const bool InspectPilot=FParse::Param(FCommandLine::Get(),TEXT("PilotDetailEvidence"));
    PC->GetHUD()->bShowHUD=false;
    Frame({1030,-980,640});
    After(1.f,[=]{Capture(TEXT("VesselAtHangar.png"));});
    if(InspectPilot)
    {
        const auto* Seat=FindObjectFast<UStaticMeshComponent>(Ship,TEXT("PilotStation"));
        if(!TestNotNull(TEXT("Physical pilot station"),Seat) || !TestNotNull(TEXT("Pilot station mesh"),Seat->GetStaticMesh().Get()))
            return false;
        TestTrue(TEXT("Pilot station stays forward of the port vestibule"),Seat->GetStaticMesh()->GetBoundingBox().Min.X>400.);
        Take(TEXT("PilotFront.png"),{622,0,31},FRotator(-9,180,0),FMath::RadiansToDegrees(2.*FMath::Atan(550./560.)));
        Take(TEXT("PilotShoulder.png"),{441.68,41.51,54.47},FRotator(-12.77,-14.07,-19.66),42.13f,true);
        Take(TEXT("PilotControls.png"),{575,5,42},FRotator(-29,134,0),69.f);
        Take(TEXT("HullPanel.png"),{298,-417,58},(FVector(201,-296,22)-FVector(298,-417,58)).Rotation(),63.f);
        Take(TEXT("HullInsert.png"),{240,-605,27},(FVector(214,-310,12)-FVector(240,-605,27)).Rotation(),55.f);
        Take(TEXT("HullDorsal.png"),{-215,-226,327},(FVector(-180,-85,139)-FVector(-215,-226,327)).Rotation(),58.f);
        After(.1f,[=]{View->GetCameraComponent()->SetConstraintAspectRatio(false);View->GetCameraComponent()->SetFieldOfView(90);});
    }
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
                const float Dt=World->GetDeltaSeconds();
                Elapsed+=Pilot->InCabin()?Dt:FMath::Min(Dt,.05f);
                const FVector Eye=Local();
                if(!Reached(Eye) && Elapsed<7.f) return false;
                Input(K,false);
                TestTrue(*FString::Printf(TEXT("Walk %s to destination, eye %s"),*K.ToString(),*Eye.ToString()),Reached(Eye));
                return true;
            }));
    };
    auto* Cover=FindObjectFast<UProceduralMeshComponent>(Ship,TEXT("PortSlidingArmour"));
    if(!TestNotNull(TEXT("Port armour panel"),Cover)) return false;
    TestNull(TEXT("Starboard has no pressure hatch"),FindObjectFast<UProceduralMeshComponent>(Ship,TEXT("StarboardHatch")));
    After(.2f,[=]{PC->SetViewTarget(Pilot);Input(EKeys::F,true);});
    After(.2f,[=,this]{Input(EKeys::F,false);TestFalse(TEXT("No boarding shortcut at spawn"),Pilot->IsFlying() || Pilot->InCabin());});
    After(.1f,[=]{Pilot->SetActorLocation(Ship->GetActorTransform().TransformPosition(FVector(220,300,-45)));});
    After(.2f,[=]{Input(EKeys::F,true);});
    After(.25f,[=,this]{
        Input(EKeys::F,false);
        TestTrue(TEXT("Starboard interaction leaves port sealed"),Cover->GetRelativeLocation().IsNearlyZero() && Door->IsVisible());
        Pilot->ResetDeveloperPosition();
    });
    Walk(EKeys::D,[](FVector Eye){return Eye.Y> -390.;});
    const bool InspectHatch=FParse::Param(FCommandLine::Get(),TEXT("AirframeEvidence"));
    if(InspectHatch)
    {
        After(.1f,[=]{
            const auto T=Ship->GetActorTransform();
            const FVector Eye(320,-925,35),Focus(182,-141,5);
            View->SetActorLocationAndRotation(T.TransformPosition(Eye),FRotationMatrix::MakeFromXZ(T.TransformVector(Focus-Eye),Ship->GetActorUpVector()).Rotator());
            PC->SetViewTarget(View);
        });
        After(.25f,[=]{Capture(TEXT("Port01_Sealed.png"));});
    }
    After(.15f,[=]{Input(EKeys::F,true);});
    FSurveyFlightFixture::When(World,[=]{return Cover->GetRelativeLocation().X< -20.;},[=,this]{
        Input(EKeys::F,false);
        TestTrue(TEXT("Outer armour retracts aft before pressure door moves"),Cover->GetRelativeLocation().X< -1. &&
            Door->GetRelativeLocation().IsNearlyZero() && !Rung->IsVisible());
        TestFalse(TEXT("Opening hatch leaves pilot outside"),Pilot->InCabin());
        if(InspectHatch) Capture(TEXT("Port02_Armour.png"));
    });
    FSurveyFlightFixture::When(World,[=]{return Door->GetRelativeLocation().X< -20.;},[=,this]{
        TestTrue(TEXT("Pressure door moves with armour fully aft"),FMath::IsNearlyEqual(Cover->GetRelativeLocation().X,-289.,.1) &&
            Door->GetRelativeLocation().X< -1.);
        if(InspectHatch) Capture(TEXT("Port03_Hatch.png"));
    });
    FSurveyFlightFixture::When(World,[=]{return Rung->GetCollisionEnabled()==ECollisionEnabled::QueryOnly;},[=,this]{
        TestTrue(TEXT("Clear doorway and solid deployed stairs"),!Door->IsVisible() && Rung->GetCollisionEnabled()==ECollisionEnabled::QueryOnly);
        // Check the open bore through to the aisle while both front skids cycle.
        const FTransform HullFrame=Ship->GetActorTransform();
        const FCollisionQueryParams Query(SCENE_QUERY_STAT(HatchClearance),true,Pilot);
        int32 Rays=0,Blocked=0;
        FString FirstBlocker;
        for(int Step=0;Step<=20;++Step)
        {
            FSurveyFlightFixture::SetGearClearance(*Pilot,FMath::Lerp(240.,1800.,Step/20.));
            for(int X=-88;X<=88;X+=8) for(int Z=-88;Z<=88;Z+=8)
            {
                if(X*X+Z*Z>88*88) continue;
                const FVector From=HullFrame.TransformPosition(FVector(220+X,-172,9+Z));
                const FVector To=HullFrame.TransformPosition(FVector(220+X,90,9+Z));
                FHitResult Hit;
                ++Rays;
                if(World->LineTraceSingleByChannel(Hit,From,To,ECC_GameTraceChannel2,Query))
                {
                    if(!Blocked) FirstBlocker=GetNameSafe(Hit.GetComponent());
                    ++Blocked;
                }
            }
        }
        AddInfo(FString::Printf(TEXT("Port doorway: %d of %d sight lines blocked across 21 gear positions"),Blocked,Rays));
        TestEqual(FString(TEXT("Open port passage stays clear throughout gear travel. First obstruction: "))+FirstBlocker,Blocked,0);
        for(const TCHAR* Name:{TEXT("LandingSkid1"),TEXT("LandingSkid3")})
        {
            const auto* Shoe=FindObjectFast<UProceduralMeshComponent>(Ship,FName(Name));
            if(!TestNotNull(TEXT("Forward skid shoe"),Shoe)) continue;
            // The pressure floor is at -96 cm; the keel under these shoes is below -148 cm.
            const FBox Box=Shoe->CalcBounds(Shoe->GetRelativeTransform()).GetBox();
            TestTrue(TEXT("Stowed shoe and ankle fit inside the belly"),Box.Min.Z>=-148. && Box.Max.Z<-96. &&
                FMath::Max(FMath::Abs(Box.Min.Y),FMath::Abs(Box.Max.Y))<100.);
        }
        for(int I=0;I<6;++I)
        {
            const FName Name(*FString::Printf(TEXT("ForwardSkidBrace%d"),I));
            const auto* Brace=FindObjectFast<UProceduralMeshComponent>(Ship,Name);
            if(TestNotNull(TEXT("Forward skid brace"),Brace))
                TestTrue(TEXT("Stowed brace stays below the cabin floor"),Brace->CalcBounds(Brace->GetRelativeTransform()).GetBox().Max.Z<-96.);
        }
        FHitResult SillHit;
        TestTrue(TEXT("The lower hull encloses the stowed gear bay"),World->LineTraceSingleByChannel(SillHit,
            HullFrame.TransformPosition({285.,-165.,-125.}),HullFrame.TransformPosition({285.,-97.,-125.}),
            ECC_GameTraceChannel2,Query) && SillHit.GetComponent()==Hull);
        FSurveyFlightFixture::SetGearClearance(*Pilot,0.);
        for(double Y:{-119.,119.})
        {
            FHitResult Hit;
            const FVector From=HullFrame.TransformPosition(FVector(284.5,Y,-240.));
            const FVector To=HullFrame.TransformPosition(FVector(284.5,Y,-200.));
            TestTrue(TEXT("Deployed forward sole meets its landing probe"),World->LineTraceSingleByChannel(Hit,From,To,ECC_GameTraceChannel2,Query) &&
                Hit.GetActor()==Ship && Hit.GetComponent()->GetFName()==(Y<0.?TEXT("LandingSkid1"):TEXT("LandingSkid3")) &&
                FMath::IsNearlyEqual(HullFrame.InverseTransformPosition(Hit.ImpactPoint).Z,-220.,.5));
        }
        if(InspectHatch) Capture(TEXT("Port04_Open.png"));
        else Frame({460,-900.,190});
    });
    After(.2f,[=]{Capture(TEXT("VesselHatchOpen.png"));PC->SetViewTarget(Pilot);});
    if(InspectHatch)
    {
        const FVector Eye(200.,-304.,33.),Focus(222.,-137.,-42.);
        auto* Lens=View->GetCameraComponent();
        auto PreviousView=MakeShared<FMinimalViewInfo>();
        After(.1f,[=]{Lens->GetCameraView(0.f,*PreviousView);FSurveyFlightFixture::SetGearClearance(*Pilot,1800.);});
        Take(TEXT("Port05_GearStowed.png"),Eye,(Focus-Eye).Rotation(),69.f);
        After(.15f,[=]{
            Lens->SetFieldOfView(PreviousView->FOV);
            Lens->SetAspectRatio(PreviousView->AspectRatio);
            Lens->SetConstraintAspectRatio(PreviousView->bConstrainAspectRatio);
            FSurveyFlightFixture::SetGearClearance(*Pilot,0.);PC->SetViewTarget(Pilot);
        });
    }
    Walk(EKeys::D,[](FVector Eye){return Eye.Y> -28.;});
    After(.1f,[=,this]{TestTrue(TEXT("Walked aboard through port hatch"),Pilot->InCabin() && !Pilot->IsFlying());});
    Walk(EKeys::A,[](FVector Eye){return Eye.Y< -282.;});
    After(.1f,[=,this]{TestFalse(TEXT("Walked down stairs to pad"),Pilot->InCabin());
        TestTrue(FString::Printf(TEXT("Reached pad height after last tread (%s cm)"),*Local().ToString()),Local().Z< -35.);});
    Walk(EKeys::A,[](FVector Eye){return Eye.Y< -390.;});
    After(.1f,[=]{Input(EKeys::F,true);});
    After(.2f,[=]{Input(EKeys::F,false);});
    After(2.2f,[=,this]{
        TestTrue(TEXT("Ground operator can seal both leaves from the controls"),Door->GetRelativeLocation().IsNearlyZero() && Cover->GetRelativeLocation().IsNearlyZero() && !Rung->IsVisible());
        Input(EKeys::F,true);
    });
    After(.2f,[=]{Input(EKeys::F,false);});
    After(2.25f,[]{});
    Walk(EKeys::D,[](FVector Eye){return Eye.Y> -28.;});
    Walk(EKeys::W,[](FVector Eye){return Eye.X>=420.;});
    After(.1f,[=]{Input(EKeys::F,true);});
    After(.2f,[=,this]{
        Input(EKeys::F,false);TestTrue(TEXT("Take controls only at seat"),Pilot->IsFlying());
        Pilot->SetActorLocation(FVector(1,.45,.2).GetSafeNormal()*(SurveyTerrain::MeanRadius+24000000.));
    });
    if(InspectPilot)
    {
        After(.2f,[=]{
            const auto Up=Ship->GetActorLocation().GetSafeNormal();
            Ship->SetActorRotation(FRotationMatrix::MakeFromZX(Up,Ship->GetActorForwardVector()).ToQuat()*FRotator(-24,0,-8).Quaternion());
        });
        Take(TEXT("FlightStationFront.png"),{622,0,31},FRotator(-9,180,0),FMath::RadiansToDegrees(2.*FMath::Atan(550./560.)));
        Take(TEXT("FlightStationShoulder.png"),{441.68,41.51,54.47},FRotator(-12.77,-14.07,-19.66),42.13f,true);
        After(.1f,[=]{Input(EKeys::K,true);});
        After(.2f,[=]{Input(EKeys::K,false);});
        After(2.1f,[=]{});
        Take(TEXT("WingSkin.png"),{-375,-605,365},(FVector(-402,-627,242)-FVector(-375,-605,365)).Rotation(),75.f);
        Take(TEXT("FlankFinish.png"),{232,-578,16},(FVector(213,-307,12)-FVector(232,-578,16)).Rotation(),68.f);
        After(.1f,[=]{Input(EKeys::K,true);});
        After(.2f,[=]{Input(EKeys::K,false);});
        After(.1f,[=]{View->GetCameraComponent()->SetConstraintAspectRatio(false);View->GetCameraComponent()->SetFieldOfView(90);});
    }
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
    });
    Walk(EKeys::S,[](FVector Eye){return Eye.X<235.;});
    Walk(EKeys::A,[](FVector Eye){return Eye.Y< -60.;});
    After(.1f,[=,this]{
        const FVector Eye=Held->InverseTransformPosition(Pilot->GetActorLocation());
        TestTrue(TEXT("Walk along and across deck"),Eye.X<300 && Eye.Y< -60. && FMath::IsNearlyEqual(Eye.Z,79.,.1));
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
    });
    Walk(EKeys::D,[](FVector Eye){return Eye.Y>=-20.;});
    Walk(EKeys::W,[](FVector Eye){return Eye.X>=420.;});
    After(.1f,[=]{Input(EKeys::F,true);});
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
        // Let the previous axis coast to rest before measuring thrust in isolation.
        After(.4f,[=]{Ship->SetActorRotation(Pose);*Origin=Ship->GetActorLocation();Input(Axis.Key,true);});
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
