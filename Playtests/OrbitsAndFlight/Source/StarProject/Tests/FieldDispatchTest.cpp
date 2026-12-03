#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "../PortFlightLog.h"
#include "../PortCraftPerformance.h"
#include "../SurveyJournal.h"
#include "Kismet/GameplayStatics.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FColdCoreRoute,"StarProject.Campaign.ColdstepSampleTransport",
    EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FColdCoreRoute::RunTest(const FString&)
{
    FFieldDispatch Coast,Active;
    Coast.Cool(20.);
    // Independent DOP853 solution of the coupled case, glass and sealed water inventory.
    TestTrue(TEXT("The unpowered case and pane agree with the independent coupled integration"),
        FMath::Abs(129.662422-Coast.CoreK)<.002 && FMath::Abs(246.421497-Coast.Window.PaneK)<.025 &&
        FMath::Abs(8.24869617e-6-Coast.Window.IceKg)<.012e-6);
    Active.bCooler=true;Active.Cool(20.);
    TestTrue(TEXT("Cooling preserves the core and consumes stored electrical energy"),Active.CoreK<Coast.CoreK && Active.BatteryWh<11. && Active.BatteryWh>0.);
    Active.BatteryWh=0.;const double Cold=Active.CoreK;
    Active.Cool(10.);
    TestTrue(TEXT("An empty battery cannot run the compressor"),Active.CoreK>Cold && Active.BatteryWh==0.);
    FPortFlightLog F;
    F.Start(PortFlight::LocalContract(ESurveyBody::Rime),ESurveyBody::Rime,false);
    TestTrue(TEXT("The field dispatcher issues the Wisp and its finite pack"),F.Rig==1 && F.FuelKg==FPortCraftPerformance::Get(1).TankKg && !F.ReleasePulse(true));
    for(int I=0;I<50;++I)F.AdvanceField(.1,true,true,0);
    TestEqual(TEXT("The sledge releases the core"),F.Leg,1);
    const double Check=F.Samples.CheckpointK;
    for(int I=0;I<1400 && F.InFlight();++I)F.AdvanceField(.1,false,false,0);
    TestTrue(TEXT("An uncooled sample is rejected at its transport limit"),F.Phase==EPortFlightPhase::Missed && F.Samples.CoreK>=FFieldDispatch::LimitK);
    F.Start(F.Contract,F.Body,true);
    TestTrue(TEXT("Retry restores the sealed case and its original battery"),F.Leg==1 && F.Samples.CoreK==Check && F.Samples.BatteryWh==11.);
    F.Samples.bCooler=true;
    for(int I=0;I<290;++I)F.AdvanceField(.1,false,false,0);
    auto* Journal=NewObject<USurveyJournal>();Journal->PortFlight=F;
    TArray<uint8> Bytes;
    if(TestTrue(TEXT("A cold case and its compressor can be checkpointed"),UGameplayStatics::SaveGameToMemory(Journal,Bytes)))
    {
        const auto* Reopened=Cast<USurveyJournal>(UGameplayStatics::LoadGameFromMemory(Bytes));
        TestTrue(TEXT("The thermal state and switch survive serialization"),Reopened && Reopened->PortFlight.Samples.bCooler &&
            Reopened->PortFlight.Samples.CoreK==F.Samples.CoreK && Reopened->PortFlight.Samples.BatteryWh==F.Samples.BatteryWh);
    }
    for(int I=0;I<110;++I)F.AdvanceField(.1,true,true,0);
    TestTrue(TEXT("Both rift handovers reach the archive with a valid sample"),F.Phase==EPortFlightPhase::Safe && (F.Completed&8) && F.Valid());
    AddInfo(FString::Printf(TEXT("Uncooled case at 20 s %.4f K; archive %.4f K, %.4f Wh"),Coast.CoreK,F.Samples.CoreK,F.Samples.BatteryWh));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShelfRoute,"StarProject.Campaign.AshgateGroundSounding",
    EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FShelfRoute::RunTest(const FString&)
{
    FPortFlightLog F;F.Start(PortFlight::LocalContract(ESurveyBody::Cinder),ESurveyBody::Cinder,false);
    TestTrue(TEXT("Ashgate issues its loaded recovery carrier"),F.Rig==2 && F.FuelKg==FPortCraftPerformance::Get(2).TankKg);
    F.AdvanceField(2.,true,false,0);
    TestEqual(TEXT("A moving ship cannot load the probe"),F.Samples.ProbeSeconds,0.);
    F.AdvanceField(.7,true,true,0);const double Previous=F.Samples.PenetrationM;
    F.AdvanceField(.8,false,true,0);
    TestTrue(TEXT("An unloaded rod relaxes"),Previous>F.Samples.PenetrationM && F.Samples.ProbeSeconds==0.);
    for(int I=0;I<200;++I)F.AdvanceField(.1,true,true,0);
    TestTrue(TEXT("Three load tests wait for a road decision"),F.InFlight() && F.Samples.HasReading(2));
    if(!F.Samples.HasReading(2))return false;
    const auto Reads=F.Samples.SoundingsM;
    TestTrue(TEXT("The same force probes a hard insert, competent shelf and yielding toe"),Reads[0]<.00057 && Reads[1]>.004 && Reads[1]<.00410 && Reads[2]>.021 && Reads[2]<.0226);
    F.AdvanceField(.1,false,true,2);
    TestTrue(TEXT("Clearing the more compliant shelf suspends the haul"),F.Phase==EPortFlightPhase::Missed);
    F.Start(F.Contract,F.Body,true);
    TestTrue(TEXT("The last checkpoint retains the two previous readings"),F.Leg==2 && F.Samples.SoundingsM.Num()==2 && F.Samples.Recommendation==0);
    for(int I=0;I<55;++I)F.AdvanceField(.1,true,true,0);
    F.AdvanceField(.1,false,true,1);
    TestTrue(TEXT("The firm-shelf clearance returns all readings to dispatch"),F.Phase==EPortFlightPhase::Safe && (F.Completed&16) && F.Valid());
    AddInfo(FString::Printf(TEXT("90 N penetration: insert %.3f mm, west %.3f mm, east %.3f mm"),Reads[0]*1000.,Reads[1]*1000.,Reads[2]*1000.));
    return true;
}
#endif
