#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "../StationResidence.h"
#include "../SurveyMode.h"
#include "../SurveyJournal.h"
#include "../SurveyOrbitalStation.h"
#include "Components/RectLightComponent.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "InputKeyEventArgs.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/FileHelper.h"

using namespace StationLife;
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStationLifeSystemsTest,"StarProject.Orbit.StationLifeSystems",EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FStationLifeSystemsTest::RunTest(const FString&)
{
    auto* W=GEngine->GameViewport->GetWorld();TActorIterator<ASurveyOrbitalStation> Station(W);
    if(!Station || !Station->Residence->Ready())return false;
    auto& R=*Station->Residence;const auto& Plan=R.Layout();const auto Original=R.SavedState();
    FString LegacyPath;
    if(FParse::Value(FCommandLine::Get(),TEXT("ResidenceLegacy="),LegacyPath)) {
        TArray<uint8> Bytes;
        USurveyJournal* J=FFileHelper::LoadFileToArray(Bytes,*LegacyPath)?
            Cast<USurveyJournal>(UGameplayStatics::LoadGameFromMemory(Bytes)):nullptr;
        if(TestTrue(TEXT("Pre-residence journal is valid in the installed game"),J && J->Valid())) {
            R.Restore(J->Residence);
            const auto& State=R.SavedState();
            TestTrue(TEXT("Old position remains valid and missing facilities initialize to clean midday defaults"),
                J->Pilot.Valid() && J->Vessel.Valid() && State.Seat.IsNone() && State.Tray==EStationTray::None &&
                State.Settings.IsEmpty() && State.ClockSeconds==43200. && !R.Setting(TEXT("A22E/LAMP01")));
            AddInfo(FString::Printf(TEXT("Loaded original journal version %d generation %lld from %s"),J->Version,J->Generation,*FPaths::GetCleanFilename(LegacyPath)));
        }
    }
    for(int Zone:{1,2})for(int Index=-21;Index<=21;++Index)for(int Side:{-1,1}) {
        const FBay Bay{Zone,Index,Side};const FString Id=Bay.Address();
        if(!TestTrue(Id+TEXT(" has its service and drinking points"),Plan.Find(Bay.Key(TEXT("LOCKER"))) && Plan.Find(Bay.Key(TEXT("WATER")))))continue;
        if(Bay.Bunks())TestTrue(Id+TEXT(" independently equipped berths and adjacent wet service"),
            Plan.Find(Bay.Key(TEXT("LAMP"),1)) && Plan.Find(Bay.Key(TEXT("CURTAIN"),1)) && Plan.Find(Bay.Key(TEXT("BED"),1)) &&
            Plan.Find(Bay.Key(TEXT("WC"))) && Plan.Find(Bay.Key(TEXT("SHOWER"))) && Plan.Find(Bay.Key(TEXT("LINEN"))));
        if(Bay.Dining())TestTrue(Id+TEXT(" tray circuit"),Plan.Find(Bay.Key(TEXT("TRAYS"))) &&
            Plan.Find(Bay.Key(TEXT("SERVE"))) && Plan.Find(Bay.Key(TEXT("TABLE"))) && Plan.Find(Bay.Key(TEXT("RETURN"))));
        TestTrue(Id+TEXT(" clear / single / paired glass agrees with room schedule"),
            (Plan.Find(Bay.Key(TEXT("WINDOW")))!=nullptr)==(Bay.WindowSeats()>0) &&
            (Plan.Find(Bay.Key(TEXT("WINDOW"),1))!=nullptr)==(Bay.WindowSeats()==2));
    }
    TestEqual(TEXT("Every interactive address is unique"),Plan.DeviceIndex.Num(),Plan.Devices.Num());
    for(double H:{0.,7.,9.2,9.6,10.,12.,17.1,22.1}) {
        const auto Phase=ShiftAt(3600.*H);
        const bool Correct=H==0. || H==22.1?Phase==EShift::Quiet:H==7.?Phase==EShift::Breakfast:
            H==9.2?Phase==EShift::Clearing:H==9.6?Phase==EShift::Cleaning:H==10.?Phase==EShift::Standby:
            H==12.?Phase==EShift::Lunch:Phase==EShift::Supper;
        TestTrue(FString::Printf(TEXT("Independent station clock at %.1f h"),H),Correct);
    }
    R.Restore(FStationLifeState());
    FString Reply;
    auto Use=[&](const TCHAR* Id) {
        const auto* D=Plan.Find(Id);return D && R.Use(*D,D->Approach,Reply);
    };
    TestTrue(TEXT("Meal requires a tray and clean hands"),!Use(TEXT("B22E/SERVE01")) && !Use(TEXT("B22E/TRAYS01")));
    TestTrue(TEXT("A second tray cannot be collected or served twice"),Use(TEXT("B22E/GALLEYBASIN01")) && Use(TEXT("B22E/TRAYS01")) &&
        !Use(TEXT("B22E/TRAYS01")) && Use(TEXT("B22E/SERVE01")) && !Use(TEXT("B22E/SERVE01")));
    TestTrue(TEXT("Eating requires a table"),!R.Eat(Reply) && Use(TEXT("B22E/TABLE01")) && R.Eat(Reply) && !R.Eat(Reply));
    R.Stand();
    TestTrue(TEXT("Returning twice leaves exactly one empty hand"),Use(TEXT("B22E/RETURN01")) && !Use(TEXT("B22E/RETURN01")) && R.SavedState().Tray==EStationTray::None);
    TestTrue(TEXT("Adjacent reading lamp and curtain have independent state"),Use(TEXT("A22E/LAMP01")) && Use(TEXT("A22E/CURTAIN01")) &&
        !R.Setting(TEXT("A22E/LAMP02")) && !R.Setting(TEXT("A22E/CURTAIN02")));
    TestTrue(TEXT("W-17 follows receiving, stores, purifier and recycling"),Use(TEXT("D01/PARCEL01")) && !Use(TEXT("B22E/PURIFIER01")) &&
        Use(TEXT("B22E/STORES01")) && Use(TEXT("B22E/PURIFIER01")) && Use(TEXT("B22E/RECYCLE01")) && !Use(TEXT("D01/PARCEL01")));
    auto Quiet=R.SavedState();Quiet.ClockSeconds=23.*3600.;R.Restore(Quiet);
    TestTrue(TEXT("Night service provides a packed meal from the galley"),Use(TEXT("B22E/GALLEYBASIN01")) && Use(TEXT("B22E/TRAYS01")) &&
        Use(TEXT("B22E/SERVE01")) && Reply.Contains(TEXT("Packed")));
    TInlineComponentArray<URectLightComponent*> Lamps(*Station);
    TestEqual(TEXT("Exactly 48 reusable real rectangular lights serve the two half discs"),
        Lamps.FilterByPredicate([&](const auto* L){return L->GetAttachParent()==Station->ResidenceParent(1);}).Num(),48);
    AddInfo(FString::Printf(TEXT("Verified 172 addresses, %d facilities, %d instances and %d physical signs."),Plan.Devices.Num(),Plan.Props.Num(),Plan.Signs.Num()));
    R.Restore(Original);return true;
}

namespace
{
class FRestartRun final : public IAutomationLatentCommand
{
    FAutomationTestBase& T;ASurveyPawn& P;ASurveyOrbitalStation& S;APlayerController& PC;
    double Age=0.;int Step=0;
    void Key(FKey K,bool Down){PC.InputKey(FInputKeyEventArgs::CreateSimulated(K,Down?IE_Pressed:IE_Released,Down?1.:0.));}
public:
    FRestartRun(FAutomationTestBase& Test,ASurveyPawn& Pawn,ASurveyOrbitalStation& Station):
        T(Test),P(Pawn),S(Station),PC(*CastChecked<APlayerController>(Pawn.GetController())){}
    bool Update()override {
        Age+=P.GetWorld()->GetDeltaSeconds();if(Age<.55)return false;Age=0.;
        const auto& R=*S.Residence;const auto& St=R.SavedState();
        const auto* Seat=R.Layout().Find(TEXT("B22E/TABLE01"));if(!Seat)return true;
        if(Step==0) {
            T.TestTrue(TEXT("A new game process restores the occupied B table in the current rotor frame"),
                P.StationRegion()==2 && St.Seat==Seat->Id && S.WheelFrame().InverseTransformPosition(P.GetActorLocation()).Equals(Seat->Seated,.3));
            T.TestTrue(TEXT("Serialized meal, source, A locker, privacy and independent lamps survive restart"),
                St.Tray==EStationTray::Served && St.TraySource==TEXT("B22E/TRAYS01") && R.Setting(TEXT("A22E/LOCKER01")) &&
                R.Setting(TEXT("A22E/CURTAIN01")) && R.Setting(TEXT("A22E/LAMP01")) && !R.Setting(TEXT("A22E/LAMP02")));
            Key(EKeys::E,true);
        } else if(Step==1) {
            Key(EKeys::E,false);T.TestTrue(TEXT("Saved meal remains usable"),St.Tray==EStationTray::Used);Key(EKeys::F,true);
        } else {
            Key(EKeys::F,false);FHitResult H;
            const FVector Up=P.GetActorUpVector(),Eye=P.GetActorLocation();
            T.TestTrue(TEXT("Standing after restart lands on the moving floor"),St.Seat.IsNone() &&
                P.GetWorld()->LineTraceSingleByChannel(H,Eye-Up*150.,Eye-Up*200.,ECC_GameTraceChannel1) &&
                FMath::Abs((Eye-H.ImpactPoint).Dot(Up)-175.)<1.5);
            return true;
        }
        ++Step;return false;
    }
};
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStationLifeRestartTest,"StarProject.Orbit.StationLifeRestart",EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FStationLifeRestartTest::RunTest(const FString&)
{
    auto* W=GEngine->GameViewport->GetWorld();TActorIterator<ASurveyOrbitalStation> S(W);
    auto* P=Cast<ASurveyPawn>(W->GetFirstPlayerController()->GetPawn());if(!S || !P)return false;
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FRestartRun>(*this,*P,**S));return true;
}
#endif
