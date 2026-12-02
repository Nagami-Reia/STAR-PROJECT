#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "../SurveyJournal.h"
#include "Kismet/GameplayStatics.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FQuarryJournal, "StarProject.Journal.QuarryMigration",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FQuarryJournal::RunTest(const FString&)
{
    USurveyJournal* Old = NewObject<USurveyJournal>();
    Old->Generation = 5;
    FSurveyMark Dispatch;
    Dispatch.Name = TEXT("User renamed the route");
    Dispatch.Source = TEXT("Exchange dispatch");
    FSurveyMark Sample;
    Sample.Name = TEXT("My field record");
    Sample.Source = TEXT("Quarry core record");
    Sample.Fix.Direction = FVector(1., .014, .0009).GetSafeNormal();
    Old->Marks = {Dispatch, Sample};
    Old->Destination = 21;
    TArray<uint8> Bytes;
    if (!TestTrue(TEXT("Serialize original journal"), UGameplayStatics::SaveGameToMemory(Old, Bytes))) return false;
    auto* Loaded = Cast<USurveyJournal>(UGameplayStatics::LoadGameFromMemory(Bytes));
    if (!TestTrue(TEXT("Read version one and original selection"), Loaded && Loaded->Valid() &&
        Loaded->Version == 1 && Loaded->Destination == 21 && Loaded->Marks[1].Name == Sample.Name)) return false;
    const auto OldState = Loaded->RestoreCommission();
    TestTrue(TEXT("Historic record retains its core and dispatch; field observation remains open"),
        OldState.bHasCore && OldState.bAccepted && !OldState.bObserved && !OldState.CanFile() &&
        OldState.SampleCounter.Direction.Equals(Sample.Fix.Direction, 1.e-12));
    Loaded->Version = USurveyJournal::CurrentVersion;
    Loaded->QuarryCommission = OldState;
    Loaded->QuarryCommission.Finding = EQuarryFinding::ColumnarBasalt;
    TestFalse(TEXT("Inconsistent filed report is rejected for checkpoint fallback"), Loaded->Valid());
    Loaded->QuarryCommission.bObserved = true;
    Loaded->QuarryCommission.Exposure = Sample.Fix;
    Loaded->QuarryCommission.Exposure.Height = 119.;
    Bytes.Reset();
    if (!TestTrue(TEXT("Serialize archived evidence"), UGameplayStatics::SaveGameToMemory(Loaded, Bytes))) return false;
    auto* Filed = Cast<USurveyJournal>(UGameplayStatics::LoadGameFromMemory(Bytes));
    TestTrue(TEXT("Read current filed choice and the surveyed face"), Filed && Filed->Valid() &&
        Filed->RestoreCommission().IsFiled() && Filed->QuarryCommission.Exposure.Height == 119.);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSurveyCheckpointIntegrity, "StarProject.Journal.CheckpointIntegrity",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FSurveyCheckpointIntegrity::RunTest(const FString&)
{
    const FString Slot=TEXT("SurveyTest_Integrity_")+FGuid::NewGuid().ToString(EGuidFormats::Digits);
    auto* Journal=NewObject<USurveyJournal>();
    Journal->Version=USurveyJournal::CurrentVersion;
    Journal->Generation=9;
    if (!TestTrue(TEXT("Write rotating checkpoint payload"),Journal->WriteSlot(Slot))) return false;
    const auto* Loaded=USurveyJournal::ReadSlot(Slot);
    TestTrue(TEXT("Read current journal with its integrity record"),Loaded && Loaded->Generation==9);
    const auto* Standard=Cast<USurveyJournal>(UGameplayStatics::LoadGameFromSlot(Slot,0));
    TestTrue(TEXT("A complete checkpoint remains readable with the engine's save API"),Standard && Standard->Generation==9);
    TArray<uint8> Whole;
    if (TestTrue(TEXT("Read stored checkpoint bytes"),UGameplayStatics::LoadDataFromSlot(Whole,Slot,0)) && Whole.Num()>16)
    {
        TArray<uint8> Changed=Whole;
        Changed.Last()^=1;
        UGameplayStatics::SaveDataToSlot(Changed,Slot,0);
        TestNull(TEXT("Mismatched checksum is discarded"),USurveyJournal::ReadSlot(Slot));
        Whole.SetNum(Whole.Num()-3);
        UGameplayStatics::SaveDataToSlot(Whole,Slot,0);
        TestNull(TEXT("Incomplete write is discarded"),USurveyJournal::ReadSlot(Slot));
    }
    UGameplayStatics::SaveGameToSlot(Journal,Slot,0);
    const auto* Previous=USurveyJournal::ReadSlot(Slot);
    TestTrue(TEXT("Earlier unsealed engine checkpoints still load"),Previous && Previous->Generation==9);
    UGameplayStatics::DeleteGameInSlot(Slot,0);
    return true;
}
#endif
