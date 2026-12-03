#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "../SurveyJournal.h"
#include "../SurveyTerrain.h"
#include "Kismet/GameplayStatics.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FInterplanetaryCoordinates, "StarProject.Flight.InterplanetaryCoordinates",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FInterplanetaryCoordinates::RunTest(const FString&)
{
    using namespace SurveySystem;
    const FVector PadM = FVector::XAxisVector * (RadiusM(ESurveyBody::Meridian) + 1100.);
    const FVector FerrumM = StageCentreM(ESurveyBody::Ferrum) - FVector::XAxisVector *
        (SurveyTerrain::GroundRadius(-FVector::XAxisVector, ESurveyBody::Ferrum)*.01 + ArrivalClearanceM);
    TestTrue(TEXT("Ferrum world and local coordinates round trip at centimetre precision"),
        WorldCm(ESurveyBody::Ferrum,LocalCm(ESurveyBody::Ferrum,FerrumM*100.)).Equals(FerrumM*100.,.01));
    const FSurveyFix Site = FSurveyFix::At(FerrumM*100.,ESurveyBody::Ferrum);
    TestTrue(TEXT("Ferrum fix resolves on its own planet"), Site.Valid() && Site.Resolve().Equals(FerrumM*100.,.01));

    FSurveySystemFlight Flight;
    Flight.bCoursePlotted=true;
    Flight.Drive=ESurveyDrive::Cruise;
    Flight.PositionM=PadM;
    for (int32 I=0; I<6000 && ReferenceAt(Flight.PositionM)!=ESurveyBody::DeepSpace; ++I)
        AdvanceCruise(Flight,FerrumM,.05);
    TestTrue(TEXT("Cruise exits Meridian into an inertial reference frame"), ReferenceAt(Flight.PositionM)==ESurveyBody::DeepSpace);
    TestTrue(TEXT("Outbound velocity closes the destination"), ClosingSpeed(Flight.PositionM,Flight.VelocityMS,FerrumM)>1000.);
    Flight.Drive=ESurveyDrive::Braking;
    for (int32 I=0; I<200; ++I) AdvanceManual(Flight,FVector::ZeroVector,.05);
    TestTrue(TEXT("Braking reaches rest in deep space"), Flight.VelocityMS.IsZero() && Flight.Drive==ESurveyDrive::Coast);
    const FVector Rest=Flight.PositionM;
    AdvanceManual(Flight,FVector::ZeroVector,.2);
    TestTrue(TEXT("Stopped ship holds its unmarked system coordinate"), Rest==Flight.PositionM);
    AdvanceManual(Flight,FVector::ZAxisVector,.25);
    const FVector OffCourse=Flight.VelocityMS;
    AdvanceManual(Flight,FVector::ZeroVector,.25);
    TestTrue(TEXT("Released lateral thrust retains inertial velocity"), OffCourse==Flight.VelocityMS && OffCourse.Z>0.);

    USurveyJournal* Journal=NewObject<USurveyJournal>();
    Journal->Version=USurveyJournal::CurrentVersion;
    Journal->Generation=3;
    Journal->Flying=true;
    Journal->SystemFlight=Flight;
    Journal->Pilot=Journal->Vessel=FSurveyFix::At(Flight.PositionM*100.,ESurveyBody::DeepSpace);
    TArray<uint8> Bytes;
    if (!TestTrue(TEXT("Deep-space save serializes"),Journal->Valid() && UGameplayStatics::SaveGameToMemory(Journal,Bytes))) return false;
    const auto* Saved=Cast<USurveyJournal>(UGameplayStatics::LoadGameFromMemory(Bytes));
    TestTrue(TEXT("System position and velocity survive serialization to a new journal"),
        Saved && Saved->Valid() && Saved->SystemFlight.PositionM==Flight.PositionM &&
        Saved->SystemFlight.VelocityMS==OffCourse && Saved->Pilot.Body==ESurveyBody::DeepSpace);

    // Crossing the target plane while drifting must not snap an off-axis ship to the site.
    FSurveySystemFlight Flyby=Flight;
    Flyby.Drive=ESurveyDrive::Cruise;
    const FVector SideTarget=Flyby.PositionM+FVector(160.,0.,0.);
    Flyby.VelocityMS=FVector(100000.,30000.,0.);
    TestFalse(TEXT("A fast lateral flyby remains in flight"),AdvanceCruise(Flyby,SideTarget,.04));
    TestFalse(TEXT("Residual velocity precludes early arrival"),AdvanceCruise(Flyby,SideTarget,.01));

    auto CompleteLeg=[&](const FVector& Destination)
    {
        Flight.Drive=ESurveyDrive::Cruise;
        for (int32 I=0; I<6000; ++I)
        {
            const double BeforeSpeed=Flight.VelocityMS.Size();
            const double BeforeRange=FVector::Dist(Flight.PositionM,Destination);
            if (AdvanceCruise(Flight,Destination,.05))
            {
                TestTrue(TEXT("Manual handover follows a settled approach"),BeforeSpeed<=5. && BeforeRange<=5.);
                return true;
            }
        }
        return false;
    };
    TestTrue(TEXT("Guided flight arrives above Ferrum"),CompleteLeg(FerrumM) && Flight.PositionM.Equals(FerrumM,.01) &&
        ReferenceAt(Flight.PositionM)==ESurveyBody::Ferrum);
    Flight.Course=ESurveyBody::Meridian;
    TestTrue(TEXT("Return arrives above the original Meridian pad"),CompleteLeg(PadM) && Flight.PositionM.Equals(PadM,.01));
    return true;
}
#endif
