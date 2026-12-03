#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "../SurveyEphemeris.h"
#include "../SurveyJournal.h"
#include "../SurveyTerrain.h"
#include "HAL/FileManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHourJournals,"StarProject.System.OrbitHourJournals",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FHourJournals::RunTest(const FString&)
{
    using namespace SurveyEphemeris;
    const auto Home=ESurveyBody::Meridian;
    auto* Orbit=NewObject<USurveyJournal>();
    Orbit->Version=USurveyJournal::CurrentVersion; Orbit->Generation=1;
    Orbit->Planet=TEXT("Meridian"); Orbit->Flying=true;
    Orbit->Crew.Place=ECrewPlace::Pilot; Orbit->Crew.Seat=1.;
    Orbit->PilotLog.bGearDown=false; Orbit->PilotLog.GearExtension=Orbit->PilotLog.StairExtension=0.;
    Orbit->PilotLanded=Orbit->VesselLanded=false;
    auto& F=Orbit->SystemFlight;
    const auto& B=Body(Home);
    const double R=B.RadiusM+350000.;
    const FState Local{FVector::XAxisVector*R,
        FVector::YAxisVector*(FMath::Sqrt(B.Mu/R)-R*2.*UE_DOUBLE_PI/B.PeriodS)};
    const auto Inertial=FromBody(Home,Local,0.);
    F.Drive=ESurveyDrive::Coast; F.PositionM=Local.PositionM; F.VelocityMS=Local.VelocityMS;
    F.bInertial=true; F.InertialM=Inertial.PositionM; F.InertialMS=Inertial.VelocityMS;
    F.CabinUp=Orbit->PilotLog.HullUp=FVector::XAxisVector;
    Orbit->Pilot=Orbit->Vessel=FSurveyFix::At(Local.PositionM*100.,Home);
    auto* Station=NewObject<USurveyJournal>();
    Station->Version=USurveyJournal::CurrentVersion; Station->Generation=1; Station->Planet=TEXT("Meridian");
    Station->Station.Access=EStationAccess::Interior; Station->Station.WalkerM={15.,0.,SurveyOrbit::EyeM};
    Station->Pilot=Station->Vessel=FSurveyFix::At(SurveyOrbit::FrameM(.18).GetLocation()*100.,Home);
    const FString Directory=FPaths::ProjectSavedDir()/TEXT("Automation/OrbitExamples");
    IFileManager::Get().MakeDirectory(*Directory,true);
    auto Example=[&](USurveyJournal& J,const TCHAR* Name)
    {
        TArray<uint8> Bytes;
        const bool Made=J.Valid() && UGameplayStatics::SaveGameToMemory(&J,Bytes);
        TestTrue(FString(Name)+TEXT(" serializes with the production journal"),Made);
        if(!Made) return;
        const auto* Loaded=Cast<USurveyJournal>(UGameplayStatics::LoadGameFromMemory(Bytes));
        TestTrue(FString(Name)+TEXT(" reopens"),Loaded && Loaded->Valid());
        TestTrue(FString(Name)+TEXT(" written below the isolated automation directory"),
            FFileHelper::SaveArrayToFile(Bytes,*(Directory/(FString(Name)+TEXT(".sav")))));
    };
    Example(*Orbit,TEXT("LowAtmosphericCoast"));
    const double VacuumRadius=B.RadiusM+1000000.;
    const FState VacuumLocal{FVector::XAxisVector*VacuumRadius,
        FVector::YAxisVector*(FMath::Sqrt(B.Mu/VacuumRadius)-VacuumRadius*2.*UE_DOUBLE_PI/B.PeriodS)};
    const auto Vacuum=FromBody(Home,VacuumLocal,0.);
    F.PositionM=VacuumLocal.PositionM; F.VelocityMS=VacuumLocal.VelocityMS;
    F.InertialM=Vacuum.PositionM; F.InertialMS=Vacuum.VelocityMS; F.InertialEpochS=0.;
    Orbit->Pilot=Orbit->Vessel=FSurveyFix::At(VacuumLocal.PositionM*100.,Home);
    Example(*Orbit,TEXT("CircularCoast"));
    Example(*Station,TEXT("StationGallery"));
    const double WatchTime=2250.;
    const auto Primary=Planet(Home,WatchTime),Relay=StationRelative(WatchTime);
    const FVector Outboard=FVector::CrossProduct(Relay.PositionM,Relay.VelocityMS).GetSafeNormal()*140.;
    const FState Witness{Primary.PositionM+Relay.PositionM+Outboard,Primary.VelocityMS+Relay.VelocityMS};
    const auto LocalWitness=InBody(Home,Witness,WatchTime);
    Orbit->EpochSeconds=F.InertialEpochS=WatchTime;
    F.InertialM=Witness.PositionM; F.InertialMS=Witness.VelocityMS;
    F.PositionM=LocalWitness.PositionM; F.VelocityMS=LocalWitness.VelocityMS;
    Orbit->Pilot=Orbit->Vessel=FSurveyFix::At(LocalWitness.PositionM*100.,Home);
    Orbit->ShipForward=Orbit->Forward=BodyRotation(Home,WatchTime).UnrotateVector(-Witness.PositionM.GetSafeNormal());
    F.CabinUp=Orbit->PilotLog.HullUp=FVector::VectorPlaneProject(LocalWitness.PositionM.GetSafeNormal(),Orbit->Forward).GetSafeNormal();
    Example(*Orbit,TEXT("EclipseWatch"));
    return true;
}
#endif
