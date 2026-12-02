#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "../SurveyOrbitalStation.h"
#include "../SurveyJournal.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOrbitalRendezvous,"StarProject.Station.OrbitalRendezvous",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FOrbitalRendezvous::RunTest(const FString&)
{
    constexpr double Phase=.69,Delta=.04;
    const FTransform Frame=SurveyOrbit::FrameM(Phase);
    const FVector Point=Frame.TransformPosition(SurveyOrbit::StagingM());
    const FVector Numerical=(SurveyOrbit::FrameM(SurveyOrbit::StepPhase(Phase,Delta)).TransformPosition(SurveyOrbit::StagingM())-
        SurveyOrbit::FrameM(SurveyOrbit::StepPhase(Phase,-Delta)).TransformPosition(SurveyOrbit::StagingM()))/(2.*Delta);
    TestTrue(TEXT("Circular orbit stays 350 km above Meridian"),FMath::Abs(Frame.GetLocation().Size()-SurveyOrbit::RadiusM())<.001);
    TestTrue(TEXT("Berth velocity matches displaced orbit positions"),Numerical.Equals(SurveyOrbit::VelocityMS(Phase,SurveyOrbit::StagingM()),.001));
    TestTrue(TEXT("Station frame round trip preserves sub-centimetre coordinates"),
        Frame.InverseTransformPosition(Point).Equals(SurveyOrbit::StagingM(),.00001));
    for(auto Body : {ESurveyBody::Meridian,ESurveyBody::Cinder})
    {
        FSurveySystemFlight Flight;
        Flight.Course=ESurveyBody::Meridian;
        Flight.bCoursePlotted=true;
        Flight.Drive=ESurveyDrive::Cruise;
        Flight.PositionM=SurveySystem::CentreM(Body)+SurveySystem::DefaultLandingDirection(Body)*(SurveySystem::RadiusM(Body)+1600.);
        double Time=Phase;
        bool Arrived=false;
        for(int32 Step=0;Step<9000 && !Arrived;++Step)
        {
            Time=SurveyOrbit::StepPhase(Time,.05);
            Arrived=SurveyOrbit::Intercept(Flight,Time,.05);
        }
        TestTrue(TEXT("Planet departure intercepts the moving berth staging point"),Arrived &&
            Flight.PositionM.Equals(SurveyOrbit::FrameM(Time).TransformPosition(SurveyOrbit::StagingM()),.01));
        TestTrue(TEXT("Ship matches orbital velocity at the rendezvous"),Flight.VelocityMS.Equals(SurveyOrbit::VelocityMS(Time,SurveyOrbit::StagingM()),.01));
    }
    FStationVisit V;
    V.Access=EStationAccess::Approach;
    V.ShipM=FVector(-1.,.1,0.);
    TestTrue(TEXT("Slow aligned coupling inside the berth"),V.CanCouple());
    V.ViewYaw=10.; TestFalse(TEXT("Angular misalignment rejects coupling"),V.CanCouple());
    V.ViewYaw=0.; V.ShipM.Y=.9; TestFalse(TEXT("Lateral misalignment rejects coupling"),V.CanCouple());
    V.ShipM.Y=0.; V.RelativeMS=FVector(2.,0.,0.); TestFalse(TEXT("Excess closing rate rejects coupling"),V.CanCouple());
    V.bBraking=true;
    for(int32 Step=0;Step<25;++Step) V.AdvanceRelative(FVector::ZeroVector,false,.05);
    TestTrue(TEXT("Braking arrests station-relative motion"),V.RelativeMS.IsZero() && !V.bBraking && V.CanCouple());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStationInterior,"StarProject.Station.AirlockAndArchive",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FStationInterior::RunTest(const FString&)
{
    UWorld* World=GEngine->GameViewport?GEngine->GameViewport->GetWorld():nullptr;
    if(!TestNotNull(TEXT("Packaged survey world"),World)) return false;
    TActorIterator<ASurveyOrbitalStation> Stations(World);
    if(!TestTrue(TEXT("Orbital facility installed in the map"),bool(Stations))) return false;
    auto* Site=*Stations;
    FStationVisit V;
    V.Access=EStationAccess::OuterLock;
    Site->PositionFor(V,SurveyOrbit::FrameM(V.PhaseRad).GetLocation());
    const FVector First(6.5,0.,SurveyOrbit::EyeM),Hall(16.5,0.,SurveyOrbit::EyeM);
    TestTrue(TEXT("Closed pressure door stops a walking body"),Site->MoveInside(First,Hall).X<9.6);
    V.Access=EStationAccess::CyclingIn;
    V.CycleRemaining=SurveyOrbit::CycleSeconds;
    TestEqual(TEXT("Access lock starts at the coupled cabin pressure"),V.LockPressurePa(),SurveyOrbit::CabinPressurePa);
    V.AdvanceCycle(2.);
    TestTrue(TEXT("Closed lock is reducing pressure toward the station"),V.LockPressurePa()>SurveyOrbit::InteriorPressurePa &&
        V.LockPressurePa()<SurveyOrbit::CabinPressurePa && V.Cycling());
    auto* Journal=NewObject<USurveyJournal>();
    Journal->Version=USurveyJournal::CurrentVersion;
    Journal->Generation=1;
    Journal->Station=V;
    TArray<uint8> Bytes;
    if(TestTrue(TEXT("Interrupted pressure cycle is a valid journal"),Journal->Valid() && UGameplayStatics::SaveGameToMemory(Journal,Bytes)))
    {
        const auto* Reopened=Cast<USurveyJournal>(UGameplayStatics::LoadGameFromMemory(Bytes));
        TestTrue(TEXT("Pressure direction, remaining time and orbital phase survive serialization"),Reopened && Reopened->Valid() &&
            Reopened->Station.Access==EStationAccess::CyclingIn && Reopened->Station.CycleRemaining==2.5 && Reopened->Station.PhaseRad==V.PhaseRad);
    }
    V.AdvanceCycle(2.5);
    TestEqual(TEXT("Inner hatch opens at station pressure"),V.LockPressurePa(),SurveyOrbit::InteriorPressurePa);
    Site->PositionFor(V,SurveyOrbit::FrameM(V.PhaseRad).GetLocation());
    const FVector Turn(20.6,0.,SurveyOrbit::EyeM),Counter(20.6,10.2,SurveyOrbit::EyeM);
    TestTrue(TEXT("Open pressure door admits a walking body"),Site->MoveInside(First,Hall).Equals(Hall,.02));
    TestTrue(TEXT("Clear floor to the turn and archive counter"),Site->MoveInside(Hall,Turn).Equals(Turn,.02) &&
        Site->MoveInside(Turn,Counter).Equals(Counter,.02));
    TestTrue(TEXT("Walker cannot pass through the archive counter"),Site->MoveInside(Counter,Counter+FVector(0.,2.8,0.)).Y<11.3);
    V.WalkerM=Counter;
    TestTrue(TEXT("Filed survey records are reachable from the public side of the counter"),V.AtArchive());
    V.WalkerM=First; V.Access=EStationAccess::CyclingOut; V.CycleRemaining=1.; V.AdvanceCycle(1.);
    TestTrue(TEXT("Outbound lock returns to the coupled ship"),V.Access==EStationAccess::ReturnLock && V.InLock());
    return true;
}
#endif
