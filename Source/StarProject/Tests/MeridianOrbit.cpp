#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "../SurveyOrbitalStation.h"
#include "../SurveyPort.h"
#include "SurveyFlightFixture.h"
#include "InputKeyEventArgs.h"
#include "../MeridianStationMesh.h"
#include "../MeridianBerth.h"
#include "ProceduralMeshComponent.h"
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
    auto* Hull=CastChecked<UProceduralMeshComponent>(Station->GetRootComponent());
    double MinX=0.,MaxX=0.,MaxRadius=0.;
    for(auto* Part : {Hull,Station->RotorMesh()}) for(int I=0;I<Part->GetNumSections();++I)
        for(const auto& Vertex:Part->GetProcMeshSection(I)->ProcVertexBuffer) {
            const FVector P=Vertex.Position*.01;
            MinX=FMath::Min(MinX,P.X); MaxX=FMath::Max(MaxX,P.X);
            MaxRadius=FMath::Max(MaxRadius,FMath::Sqrt(P.Y*P.Y+P.Z*P.Z));
        }
    TestEqual(TEXT("Actual rendered axial span in metres"),MaxX-MinX,11000.,.02);
    TestEqual(TEXT("Actual maximum disc radius in metres"),MaxRadius,2000.,.02);
    auto WheelTrace=[&](FVector A,FVector B) {
        const FTransform Relative=Station->WheelFrame().GetRelativeTransform(Frame);
        return Trace(Relative.TransformPosition(A*100.)*.01,Relative.TransformPosition(B*100.)*.01);
    };
    for(double Side : {-1.,1.}) {
        TestFalse(TEXT("Unbridged gravity disc gap"),WheelTrace({-400,0,Side*1600},{400,0,Side*1600}));
        TestTrue(TEXT("Sector pressure wall"),WheelTrace({-300,Side*1660,0},{0,Side*1660,0}));
        TestFalse(TEXT("Living volume inside sector"),WheelTrace({-60,Side*1660,0},{60,Side*1660,0}));
    }
    TestFalse(TEXT("Open bearing bore"),Trace({-450,2,1},{1400,2,1}));
    TestFalse(TEXT("Daylight between long forward blades"),Trace({-4200,0,0},{-1100,0,0}));
    for(double X : {400.,420.}) for(double Y : {280.,320.}) {
        TestFalse(TEXT("Clear vertical final approach"),Trace({X,Y,900},{X,Y,92}));
        TestTrue(TEXT("Landing deck supports the skids"),Trace({X,Y,92},{X,Y,88}));
    }
    TestFalse(TEXT("Unobstructed side approach to apron"),Trace({410,1600,110},{410,270,110}));
    const auto WorldPoint=[&](FVector M){return Frame.TransformPosition(M*100.);};
    using namespace MeridianStation;
    for(double Offset : {-1.25,0.,1.25}) {
        FHitResult Body;
        const double X=PadCenterX+Offset;
        auto Blocked=[&](double From,double To) {return World->SweepSingleByChannel(Body,WorldPoint({X,From,DeckZ+1.09}),
            WorldPoint({X,To,DeckZ+1.09}),Frame.GetRotation(),ECC_GameTraceChannel1,FCollisionShape::MakeCapsule(32.f,75.f));};
        Station->RestoreAirlock(0.,false);
        TestFalse(TEXT("Suited walker clears open apron portal"),Blocked(180,148.));
        TestTrue(TEXT("Pressure door seals receiving from vacuum"),Blocked(148.,140.));
        Station->RestoreAirlock(MeridianBerth::CabinPa,true);
        TestTrue(TEXT("Apron door seals the pressurized chamber"),Blocked(159.,150.));
        TestFalse(TEXT("Suited walker clears pressurized gallery and first room"),Blocked(150.,40.6));
        for(double Y : {156.,148.,103.,55.02,54.98,52.02,51.98,40.6}) {
            FHitResult Floor;
            const bool Hit=World->LineTraceSingleByChannel(Floor,WorldPoint({X,Y,DeckZ+.4}),
                WorldPoint({X,Y,DeckZ-.9}),ECC_GameTraceChannel1);
            TestTrue(TEXT("Finished floor continuously carries the boots across the apron seam"),
                Hit && Floor.GetActor()==Station && FMath::IsNearlyEqual(Frame.InverseTransformPosition(Floor.ImpactPoint).Z,
                DeckZ*100.+2.5,.5) && Floor.ImpactNormal.Dot(Frame.GetUnitAxis(EAxis::Z))>.99);
        }
    }
    Station->RestoreAirlock(0.,false);
    TestTrue(TEXT("Gallery has a ceiling"),Trace({410,105,92},{410,105,95}));
    TestTrue(TEXT("Receiving room has a ceiling"),Trace({410,45,92},{410,45,96}));
    for(double Side : {-1.,1.}) {
        TestTrue(TEXT("Gallery side wall blocks at shoulder height"),Trace({410,103,91.5},{410+Side*4.2,103,91.5}));
        TestTrue(TEXT("Receiving room side wall blocks at shoulder height"),Trace({410,50.5,91.5},{410+Side*8.,50.5,91.5}));
    }
    TestTrue(TEXT("Room rear wall closes the station interior"),Trace({416,37,92},{416,33,92}));
    TestTrue(TEXT("Manifest desk blocks the walker's body"),Trace({410,41,91.1},{410,38,91.1}));
    TestTrue(TEXT("Q2 points to the outboard side before crossing the ring"),
        Station->DockCue(WorldPoint({-730,8,-14982})).Leg==EMeridianDockLeg::ClearRing);
    TestTrue(TEXT("Outboard gate leads to the elevated apron entry"),
        Station->DockCue(WorldPoint({860,1200,-2200})).Leg==EMeridianDockLeg::Entry);
    TestTrue(TEXT("Elevated entry joins inbound centreline"),
        Station->DockCue(WorldPoint({820,1050,410})).Leg==EMeridianDockLeg::Final);
    const auto OffsetCue=Station->DockCue(WorldPoint({469,555,158}));
    TestTrue(TEXT("Displaced inbound pilot receives pad and signed cross-track correction"),
        OffsetCue.Leg==EMeridianDockLeg::Berth && FMath::IsNearlyEqual(OffsetCue.CrossTrackM,59.,.01) &&
        OffsetCue.Target.Equals(WorldPoint({410,300,90}),.1));
    AddInfo(FString::Printf(TEXT("Measured length %.2f m, radius %.2f m"),MaxX-MinX,MaxRadius));
    auto* PC=World->GetFirstPlayerController();
    auto* Camera=World->SpawnActor<ACameraActor>();
    auto* Previous=PC->GetViewTarget();
    const bool ShowHUD=PC->GetHUD()->bShowHUD;
    PC->GetHUD()->bShowHUD=false;
    Camera->AttachToActor(Station,FAttachmentTransformRules::KeepRelativeTransform);
    auto View=[Camera](FVector Eye,FVector LookAt,float Roll=0.f){
        Camera->SetActorRelativeLocation(Eye*100.);
        FRotator Aim=(LookAt-Eye).Rotation(); Aim.Roll=Roll;
        Camera->SetActorRelativeRotation(Aim);
    };
    View({4080,6070,3800},{1310,0,0},-11);
    PC->SetViewTarget(Camera);
    auto After=[](float Seconds,TFunction<void()> Fn) {
        FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FDelayedFunctionLatentCommand>(MoveTemp(Fn),Seconds));
    };
    auto Capture=[](const TCHAR* Name){FScreenshotRequest::RequestScreenshot(FString(Name),false,false);};
    After(1.f,[=,this]{
        TestTrue(TEXT("Station remains at the civic datum"),Station->GetActorLocation().Equals(Datum,.01));
        Capture(TEXT("MeridianOrbitalStation.png"));
    });
    After(.4f,[=]{View({-4900,-4300,3450},{-720,0,0},-17);});
    After(.6f,[=]{Capture(TEXT("MeridianStationFork.png"));});
    After(.4f,[=]{View({535,487,213},{407,221,100});});
    After(.6f,[=]{Capture(TEXT("MeridianStationApron.png"));});
    After(.4f,[=]{View({398,184,95.8},{385,149,105.5});});
    After(.6f,[=]{Capture(TEXT("MeridianStationTransfer.png"));});
    After(.4f,[=]{ PC->SetViewTarget(Previous); PC->GetHUD()->bShowHUD=ShowHUD; Camera->Destroy(); });
    // Stage the production vessel above the apron, then use the normal pilot
    // descent and disembark inputs so the real skid/support queries run.
    auto* Pilot=CastChecked<ASurveyPawn>(PC->GetPawn());
    AActor* Ship=nullptr;
    for(TActorIterator<AActor> It(World);It;++It)
        if(FindObjectFast<UProceduralMeshComponent>(*It,TEXT("SurveyVesselHull"))) { Ship=*It; break; }
    if(!TestNotNull(TEXT("Survey ship"),Ship)) return false;
    auto Key=[PC](FKey K,bool Down) {
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(K,Down?IE_Pressed:IE_Released,Down?1.f:0.f));
    };
    After(.1f,[=]{ Pilot->CloseNavigation();Pilot->ResetDeveloperPosition(); FSurveyFlightFixture::AtSeat(Pilot); Key(EKeys::F,true); });
    After(.18f,[=,this]{
        Key(EKeys::F,false);
        TestTrue(TEXT("Pilot boards for final approach"),Pilot->IsFlying());
        const FVector Approach=Frame.TransformPosition(FVector(410,300,103)*100.);
        Ship->SetActorLocationAndRotation(Approach,Frame.GetRotation());
        Pilot->SetActorLocationAndRotation(Approach,Frame.GetRotation());
        Key(EKeys::LeftControl,true);
    });
    After(.85f,[=,this]{
        Key(EKeys::LeftControl,false);
        TestTrue(TEXT("Production landing gear on orbital apron"),Pilot->IsShipLanded());
        Key(EKeys::F,true);
    });
    After(.22f,[=,this]{
        Key(EKeys::F,false);
        TestTrue(TEXT("Pilot leaves seat in landed ship"),Pilot->InCabin());
    });
    auto Walk=[=,this](FKey Direction,TFunction<bool(FVector)> Reached) {
        After(.05f,[=]{Key(Direction,true);});
        FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FFunctionLatentCommand>(
            [=,this,Elapsed=0.]() mutable {
                Elapsed+=World->GetDeltaSeconds();
                const FVector Eye=Ship->GetActorTransform().InverseTransformPosition(Pilot->GetActorLocation());
                if(!Reached(Eye) && Elapsed<5.) return false;
                Key(Direction,false);
                TestTrue(*FString::Printf(TEXT("Walk to hatch / apron at %s"),*Eye.ToString()),Reached(Eye));
                return true;
            }));
    };
    Walk(EKeys::S,[](FVector Eye){return Eye.X<=225.;});
    Walk(EKeys::A,[](FVector Eye){return Eye.Y<= -78.;});
    After(.05f,[=]{Key(EKeys::F,true);});
    After(.15f,[=]{Key(EKeys::F,false);});
    After(2.4f,[]{});
    Walk(EKeys::A,[](FVector Eye){return Eye.Y<= -390.;});
    After(.5f,[=,this]{
        TestFalse(TEXT("Pilot walks out onto Dock 01"),Pilot->InCabin() || Pilot->IsFlying());
        const FVector Eye=Frame.InverseTransformPosition(Pilot->GetActorLocation())*.01;
        TestTrue(TEXT("Pilot stands on orbital apron"),FMath::Abs(Eye.Z-91.75)<.1 && FMath::Abs(Eye.Y-300)<12.);
        Pilot->ResetDeveloperPosition();
    });
    return true;
}
#endif
