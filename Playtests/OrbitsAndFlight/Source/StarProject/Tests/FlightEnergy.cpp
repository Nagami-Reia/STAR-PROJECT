#include "Misc/AutomationTest.h"
#include "../SurveyEphemeris.h"
#include "../SurveyScene.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "../SurveyFlightDynamics.h"
#include "../SurveyShip.h"
#include "../SurveyMode.h"
#include "../SurveyTerrain.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"

namespace
{
struct FCraft
{
    ASurveyShip* Actor=nullptr;
    FVector Position=FVector::ZeroVector,Velocity=FVector::ZeroVector;
    FQuat Hull=FQuat::Identity;
    SurveyFlight::FControls Controls;
};

class FFlightEnergyRun : public IAutomationLatentCommand
{
public:
    FFlightEnergyRun(FAutomationTestBase& InTest,UWorld& World):Test(InTest),W(World) {}

    bool Update() override
    {
        const FVector Up=FVector::XAxisVector, East=FVector::YAxisVector;
        if(!Climb.Actor)
        {
            const double StartRadius=SurveyTerrain::GroundRadius(Up,ESurveyBody::Meridian)+400000.;
            auto Start=[&](FCraft& Craft,FVector Forward,FVector CabinUp,double Speed)
            {
                Craft.Position=Up*StartRadius;
                Craft.Hull=FRotationMatrix::MakeFromXZ(Forward,CabinUp).ToQuat();
                Craft.Velocity=Forward*Speed;
                Craft.Actor=W.SpawnActor<ASurveyShip>(Craft.Position,Craft.Hull.Rotator());
                Craft.Actor->SetPilotAboard(true);
                Craft.Actor->Hardware.Restore(0.,0.,false,false);
            };
            Start(Climb,Up,East,80.);
            Start(Dive,-Up,East,80.);
            Start(Roll,East,Up,0.);
            Start(Boost,East,Up,225.);
            Roll.Controls.Stick.X=1.;
            Boost.Controls.Throttle=1.;
            Boost.Controls.Boost=true;
            PreviousRoll=Roll.Hull;
            StartTime=W.GetTimeSeconds();
        }
        for(FCraft* Craft:{&Climb,&Dive,&Roll,&Boost})
        {
            auto Air=SurveyFlight::StandardAir(ESurveyBody::Meridian,Craft->Position*.01);
            Air.Wind=FVector::ZeroVector;
            Craft->Actor->Fly(ESurveyBody::Meridian,Craft->Position,Craft->Hull,Craft->Velocity,
                FVector::ZeroVector,Craft->Controls,Air,false,FMath::Clamp(W.GetDeltaSeconds(),.001f,.12f));
            Craft->Actor->SetActorLocationAndRotation(Craft->Position,Craft->Hull);
            if(Craft==&Boost) Sound=FMath::Sqrt(1.33*Air.PressurePa/Air.DensityKgM3);
        }
        FQuat Turn=PreviousRoll.Inverse()*Roll.Hull;
        if(Turn.W<0.) Turn=Turn*-1.;
        TotalRoll-=FMath::RadiansToDegrees(Turn.ToRotationVector().X);
        PreviousRoll=Roll.Hull;
        if(W.GetTimeSeconds()-StartTime<18.) return false;

        Test.AddInfo(FString::Printf(TEXT("Chaos | engines off, 80.00 m/s start | climb %.2f m/s | dive %.2f m/s"
            " | sustained right roll %.1f deg | boost 225.00 to %.2f m/s (local sound %.2f m/s, Mach %.2f)"),
            Climb.Velocity.Size(),Dive.Velocity.Size(),TotalRoll,Boost.Velocity.Size(),Sound,Boost.Velocity.Size()/Sound));
        Test.TestTrue(TEXT("Climbing trades kinetic energy for altitude"),Climb.Velocity.Size()<77.);
        Test.TestTrue(TEXT("The matched descending hull gains speed under gravity"),Dive.Velocity.Size()>83.);
        Test.TestTrue(TEXT("Sustained aileron command rolls past one full revolution"),TotalRoll>362.);
        Test.TestTrue(TEXT("Powered atmospheric acceleration passes the local speed of sound"),Boost.Velocity.Size()>1.1*Sound);
        for(FCraft* Craft:{&Climb,&Dive,&Roll,&Boost}) Craft->Actor->Destroy();
        return true;
    }
private:
    FAutomationTestBase& Test;
    UWorld& W;
    FCraft Climb,Dive,Roll,Boost;
    FQuat PreviousRoll=FQuat::Identity;
    double TotalRoll=0.,Sound=1.,StartTime=0.;
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSurveyEnergy,"StarProject.Flight.ChaosEnergyAndFullRoll",
    EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FSurveyEnergy::RunTest(const FString&)
{
    auto* World=GEngine->GameViewport?GEngine->GameViewport->GetWorld():nullptr;
    if(!TestNotNull(TEXT("Running survey world"),World)) return false;
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FFlightEnergyRun>(*this,*World));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSurveyManualAscent,"StarProject.Flight.ManualAscent",
    EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FSurveyManualAscent::RunTest(const FString&)
{
    SurveyFlight::FControls C;
    constexpr double Dt=.05;
    for(int I=0;I<40;++I) SurveyFlight::MoveThrottle(C.Throttle,C.Boost,true,false,Dt);
    SurveyFlight::MoveThrottle(C.Throttle,C.Boost,false,false,Dt);
    TestTrue(TEXT("Throttle reaches full power and leaves boost engaged on release"),C.Throttle==1. && C.Boost);
    double Throttle=C.Throttle;
    bool Boost=C.Boost;
    SurveyFlight::MoveThrottle(Throttle,Boost,false,true,Dt);
    TestTrue(TEXT("The first throttle-down input cuts boost"),Throttle<1. && !Boost);

    const double Radius=SurveySystem::RadiusM(ESurveyBody::Meridian);
    FSurveySystemFlight Flight;
    Flight.Drive=ESurveyDrive::Coast;
    Flight.PositionM=FVector::XAxisVector*(Radius+4.);
    const auto Hull=FRotationMatrix::MakeFromXZ(FVector::XAxisVector,FVector::ZAxisVector).ToQuat();
    double Seconds=0.,FirstSonic=-1.,PeakMach=0.;
    while(Flight.PositionM.Size()-Radius<SurveyFlight::OrbitalEntryM && Seconds<300.)
    {
        auto Air=SurveyFlight::StandardAir(ESurveyBody::Meridian,Flight.PositionM);
        const auto Gravity=SurveyEphemeris::GravityInBody(ESurveyBody::Meridian,{Flight.PositionM,Flight.VelocityMS},Seconds);
        const auto Forces=SurveyFlight::Loads(Hull,Flight.VelocityMS,Gravity,Air,C,0.,true,Dt);
        SurveySystem::AdvanceManual(Flight,Forces.Acceleration,Dt);
        const double Sound=FMath::Sqrt(1.33*Air.PressurePa/Air.DensityKgM3);
        const double Mach=Flight.VelocityMS.Size()/Sound;
        PeakMach=FMath::Max(PeakMach,Mach);
        if(FirstSonic<0. && Mach>=1.) FirstSonic=Seconds;
        Seconds+=Dt;
    }
    AddInfo(FString::Printf(TEXT("Powered manual vertical ascent from rest | sonic at %.1f s | %.0f km in %.1f s"
        " | %.1f m/s at inertial handoff | peak atmospheric Mach %.2f"),FirstSonic,
        (Flight.PositionM.Size()-Radius)*.001,Seconds,Flight.VelocityMS.Size(),PeakMach));
    TestTrue(TEXT("Actual survey planet atmosphere permits a supersonic powered ascent"),FirstSonic>0.);
    TestTrue(TEXT("Finite engine thrust carries the ship through the atmosphere into the orbital frame"),
        Flight.PositionM.Size()-Radius>=SurveyFlight::OrbitalEntryM);
    const auto Vacuum=SurveyFlight::Loads(Hull,FVector(2300.,0.,0.),FVector::ZeroVector,{}, {},0.,true,Dt);
    TestTrue(TEXT("Unpowered vacuum motion at orbital speed has no aerodynamic or speed-hold force"),Vacuum.Acceleration.IsZero());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSurveyFlightHandoff,"StarProject.Flight.OrbitalFrameContinuity",
    EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FSurveyFlightHandoff::RunTest(const FString&)
{
    auto* World=GEngine->GameViewport?GEngine->GameViewport->GetWorld():nullptr;
    auto* PC=World?World->GetFirstPlayerController():nullptr;
    if(!TestNotNull(TEXT("Running survey controller"),PC)) return false;
    auto* Pilot=World->SpawnActor<ASurveyPawn>();
    auto* Ship=Pilot->Ship.Get();
    Pilot->SetActorTickEnabled(false);
    Pilot->bCheckpointEnabled=false;
    Pilot->SetPilotControl(true);
    Ship->Hardware.Restore(0.,0.,false,false);
    const double Radius=SurveySystem::RadiusM(ESurveyBody::Meridian);
    const FVector Up=FVector::XAxisVector;
    const FQuat Outbound=FRotationMatrix::MakeFromXZ(Up,FVector::YAxisVector).ToQuat();
    const FVector ExitM=Up*(Radius+SurveyFlight::OrbitalEntryM+1.);
    Ship->SetActorLocationAndRotation(ExitM*100.,Outbound);
    Pilot->SetActorLocationAndRotation(ExitM*100.,Outbound);
    Pilot->SystemFlight.VelocityMS=Up*1800.;
    Pilot->PilotLog.Throttle=1.;
    Pilot->PilotLog.bBoost=true;
    Pilot->HandleDriveKeys(*PC);
    TestTrue(TEXT("Manual ascent enters inertial flight without engaging cruise"),Pilot->SystemFlight.Drive==ESurveyDrive::Coast);
    TestTrue(TEXT("Outbound frame preserves propulsion, velocity and position"),
        Pilot->PilotLog.bBoost && Pilot->PilotLog.Throttle==1. && Pilot->SystemFlight.PositionM.Equals(ExitM,.001) &&
        Pilot->SystemFlight.VelocityMS.Equals(Up*1800.,.001));
    Pilot->PilotLog.Throttle=0.; Pilot->PilotLog.bBoost=false;
    const FVector EntryM=Up*(Radius+SurveyFlight::OrbitalReturnM+1.);
    const FVector Incident=-Up*1200.+FVector::YAxisVector*95.;
    const FQuat Inbound=FRotationMatrix::MakeFromXZ(Incident,FVector::ZAxisVector).ToQuat();
    Pilot->Heading=Inbound.GetForwardVector();
    Pilot->SystemFlight.CabinUp=Inbound.GetUpVector();
    Pilot->SystemFlight.PositionM=EntryM;
    Pilot->SystemFlight.VelocityMS=Incident;
    const auto Epoch=USurveyScene::Time(World);
    const auto Inertial=SurveyEphemeris::FromBody(ESurveyBody::Meridian,{EntryM,Incident},Epoch);
    Pilot->SystemFlight.InertialM=Inertial.PositionM;
    Pilot->SystemFlight.InertialMS=Inertial.VelocityMS;
    World->GetSubsystem<USurveyScene>()->Seconds=Epoch+.025;
    Pilot->TickTransfer(*PC,.025,false);
    TestTrue(TEXT("Inbound transfer rejoins atmosphere before terrain contact"),Pilot->SystemFlight.Drive==ESurveyDrive::Local);
    TestTrue(TEXT("Reentry preserves attitude and incident velocity"),
        Pilot->GetActorQuat().Equals(Inbound,.001) && Pilot->SystemFlight.VelocityMS.Equals(Incident,1.));
    const FVector Before=Pilot->SystemFlight.VelocityMS;
    Pilot->TickLocalFlight(*PC,.01,Pilot->GetActorLocation(),FVector2D::ZeroVector);
    TestTrue(TEXT("Incoming hull gives the same velocity to Chaos"),Ship->HasLocalDynamics() &&
        Pilot->SystemFlight.VelocityMS.Equals(Before,.15));
    AddInfo(FString::Printf(TEXT("250 km outbound to inertial at 1800 m/s; 180 km inbound to Chaos, %.2f m/s before and %.2f m/s after"),
        Before.Size(),Pilot->SystemFlight.VelocityMS.Size()));
    Ship->Destroy();
    Pilot->Destroy();
    return true;
}
#endif
