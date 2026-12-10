#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "SurveyFlightFixture.h"
#include "../SurveyAtmosphereModel.h"
#include "../SurveyOrbitalStation.h"
#include "../SurveyOrbitSystem.h"
#include "../SurveyTerrain.h"
#include "../StationCity.h"
#include "../MeridianStationMesh.h"
#include "Engine/GameViewportClient.h"
#include "Kismet/GameplayStatics.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalGravityTest,"StarProject.Physics.PersonalGravity",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPersonalGravityTest::RunTest(const FString&)
{
    auto* World=GEngine->GameViewport?GEngine->GameViewport->GetWorld():nullptr;
    auto* PC=World?World->GetFirstPlayerController():nullptr;
    auto* Pilot=PC?Cast<ASurveyPawn>(PC->GetPawn()):nullptr;
    if(!TestNotNull(TEXT("Player"),Pilot) || !TestNotNull(TEXT("Atlas"),Pilot->OrbitSystem.Get()) ||
        !TestNotNull(TEXT("Station"),Pilot->OrbitalStation.Get()))return false;
    Pilot->ResetDeveloperPosition();
    auto& System=*Pilot->OrbitSystem;
    const FVector Up=FVector(.45,-.68,.57).GetSafeNormal();
    int Planets=0;
    for(int I=0;I<System.Orbits().Num();++I) {
        const auto& Orbit=System.Orbits()[I];
        if(Orbit.Kind!=EAtlasBody::Planet)continue;
        ++Planets;
        const auto& Model=SurveyAtmosphere::GetPlanet(Orbit.Profile);
        const FVector Center=System.Position(I,System.Seconds());
        const double Radius=I==System.Meridian()?SurveyTerrain::GroundRadius(Up):Orbit.RadiusKm*1.e5;
        const FVector Start=Center+Up*(Radius+3000.);
        Pilot->TeleportDeveloper(Start);
        const auto G=Pilot->GravityAt(Start);
        const double Expected=100.*SurveyAtmosphere::GravityAtAltitude(Model,(Radius+3000.-Orbit.RadiusKm*1.e5)*.01);
        TestTrue(Orbit.Name+TEXT(" radial field"),G.Zone==ESurveyGravity::Planet && G.Up.Equals(Up,.00001));
        Pilot->Tick(.5f);
        const double Drop=(Start-Pilot->GetActorLocation()).Dot(Up);
        TestEqual(Orbit.Name+TEXT(" measured free-fall displacement (cm)"),Drop,.125*Expected,.10);
        AddInfo(FString::Printf(TEXT("%s: g %.3f m/s2, fall in 0.5 s %.2f cm"),*Orbit.Name,Expected*.01,Drop));
        if(I!=System.Meridian()) {
            const FVector Foot=Pilot->GetActorLocation(),Ship=Pilot->ShipPosition();
            System.Tick(.25f);
            TestTrue(TEXT("Distant ship and astronaut have independent planetary frames"),
                (Pilot->GetActorLocation()-Foot).Equals(System.Position(I,System.Seconds())-Center,.02) &&
                Pilot->ShipPosition().Equals(Ship,.02));
            for(int Step=0;Step<70;++Step)Pilot->Tick(.1f);
            TestEqual(Orbit.Name+TEXT(" boots settle on surface"),Pilot->GroundClearanceAt(Pilot->GetActorLocation()),175.,.15);
        }
    }
    TestEqual(TEXT("All four playable planets exercised"),Planets,4);

    const auto& Home=SurveyAtmosphere::GetPlanet(0);
    const double Edge=(Home.RadiusKm+SurveyAtmosphere::SampleOptics(Home,0.,0.).TopKm())*1.e5;
    Pilot->TeleportDeveloper(Up*(Edge-50.));
    Pilot->PersonVelocity=Up*600.;
    Pilot->Tick(.25f);
    TestTrue(TEXT("Continuous ascent enters zero g"),Pilot->GravityAt(Pilot->GetActorLocation()).Zone==ESurveyGravity::Space);
    const FVector Coasting=Pilot->PersonVelocity,AtEdge=Pilot->GetActorLocation();
    Pilot->Tick(.5f);
    TestTrue(TEXT("Vacuum coasts without input"),Pilot->GetActorLocation().Equals(AtEdge+.5*Coasting,.02));
    Pilot->PersonVelocity=-Up*700.;
    Pilot->Tick(1.f);
    TestTrue(TEXT("Descending across the atmospheric edge resumes free fall"),
        Pilot->GravityAt(Pilot->GetActorLocation()).Zone==ESurveyGravity::Planet && Pilot->PersonVelocity.Dot(Up)<-730.);
    const FVector Falling=Pilot->GetActorLocation();
    Pilot->OpenNavigation();
    Pilot->Tick(.25f);
    TestTrue(TEXT("An open navigation book preserves free fall"),(Falling-Pilot->GetActorLocation()).Dot(Up)>180.);
    Pilot->CloseNavigation();

    const FQuat Rolled=FRotationMatrix::MakeFromZX(Up,FVector::YAxisVector).ToQuat()*FQuat(FVector::XAxisVector,1.1);
    Pilot->Ship->SetActorLocationAndRotation(Up*(Edge+2.e6),Rolled);
    const auto Hull=Pilot->Ship->GetActorTransform();
    Pilot->TeleportDeveloper(Hull.TransformPosition(SurveyVessel::AisleEye+FVector(0,0,38.)),Hull.GetUnitAxis(EAxis::X));
    Pilot->Tick(.1f);
    const FVector Inside=Hull.InverseTransformPosition(Pilot->GetActorLocation());
    TestTrue(TEXT("Automatic cabin entry aligns gravity with the rolled deck"),Pilot->InCabin() &&
        Pilot->GetActorUpVector().Equals(Hull.GetUnitAxis(EAxis::Z),.00001));
    TestEqual(TEXT("Unsupported cabin occupant falls at standard gravity"),Inside.Z,SurveyVessel::AisleEye.Z+38.-4.905,.02);
    Pilot->Tick(.4f);
    TestEqual(TEXT("Cabin floor supports the occupant in orbit"),
        Hull.InverseTransformPosition(Pilot->GetActorLocation()).Z,SurveyVessel::AisleEye.Z,.02);

    // A real player save must resume motion even when the astronaut is far from the ship.
    Pilot->TeleportDeveloper(Up*(Edge+45000.));
    Pilot->PersonVelocity={210.,-135.,78.};
    {
        TGuardValue<FString> Profile(Pilot->Profile,TEXT("SurveyTest_Physics_")+FGuid::NewGuid().ToString());
        TGuardValue<bool> Saving(Pilot->bCheckpointEnabled,true);
        TGuardValue<int64> Generation(Pilot->SaveGeneration,0);
        const FVector Eye=Pilot->GetActorLocation(),Drift=Pilot->PersonVelocity;
        TestTrue(TEXT("Save an independently drifting astronaut"),Pilot->WriteCheckpoint());
        Pilot->ResetDeveloperPosition();
        TestTrue(TEXT("Restore astronaut checkpoint"),Pilot->ContinueCheckpoint());
        Pilot->Tick(.25f);
        TestTrue(TEXT("Restored astronaut continues the saved trajectory"),Pilot->GetActorLocation().Equals(Eye+.25*Drift,.03));
        UGameplayStatics::DeleteGameInSlot(Pilot->Profile+TEXT("1"),0);
    }
    auto* Station=Pilot->OrbitalStation.Get();
    const auto Dock=Station->GetActorTransform();
    auto DockPoint=[Dock](double Y,double H) {
        return Dock.TransformPosition(FVector(MeridianStation::PadCenterX,Y,MeridianStation::DeckZ+H)*100.);
    };
    TestTrue(TEXT("Lift and moving train each supply an interior frame"),
        Station->GravityAt(Station->CarFrame().TransformPosition({0,0,175})).Zone==ESurveyGravity::Lift &&
        Station->GravityAt(Station->City->TrainFrame().TransformPosition({0,0,175})).Zone==ESurveyGravity::Train);
    Pilot->TeleportDeveloper(DockPoint(400.,6.),Dock.GetUnitAxis(EAxis::Y));
    Pilot->Tick(.5f);
    TestEqual(TEXT("Station apron gravity measured independently of planetary gravity"),
        (DockPoint(400.,6.)-Pilot->GetActorLocation()).Dot(Dock.GetUnitAxis(EAxis::Z)),.125*FSurveyGravity::Standard,.05);
    Pilot->TeleportDeveloper(DockPoint(409.,1.75),Dock.GetUnitAxis(EAxis::Y));
    auto Key=[PC](FKey K,bool Down){PC->InputKey(FInputKeyEventArgs::CreateSimulated(K,Down?IE_Pressed:IE_Released,Down?1.f:0.f));};
    auto After=[World](float T,TFunction<void()> F){FSurveyFlightFixture::AfterSimulation(World,T,MoveTemp(F));};
    auto Depth=[=]{return Dock.InverseTransformPosition(Pilot->GetActorLocation()).Y*.01;};
    Key(EKeys::W,true);
    auto LeftAt=MakeShared<FVector>(),Drift=MakeShared<FVector>();
    auto LeftTime=MakeShared<double>();
    FSurveyFlightFixture::When(World,[=]{return Depth()>413.;},[=,this]{
        Key(EKeys::W,false);
        TestTrue(TEXT("Walking over the real apron edge releases station gravity"),
            Depth()>413. && Pilot->GravityAt(Pilot->GetActorLocation()).Zone==ESurveyGravity::Space);
        *LeftAt=Pilot->GetActorLocation();*Drift=Pilot->PersonVelocity;*LeftTime=World->GetTimeSeconds();
    });
    After(.35f,[=,this]{
        const double T=World->GetTimeSeconds()-*LeftTime;
        TestTrue(TEXT("Walking momentum persists outside the station"),Drift->Size()>400. &&
            Pilot->GetActorLocation().Equals(*LeftAt+*Drift*T,1.));
        Key(EKeys::S,true);
    });
    FSurveyFlightFixture::When(World,[=]{return Depth()<409.;},[=,this]{
        Key(EKeys::S,false);
        TestTrue(TEXT("Suit thrust returns to the station gravity field"),Depth()<409. &&
            Pilot->GravityAt(Pilot->GetActorLocation()).Zone==ESurveyGravity::Dock);
    },6.);
    After(.35f,[=,this]{
        TestEqual(TEXT("Returned boots rest on Dock 01"),Dock.InverseTransformPosition(Pilot->GetActorLocation()).Z*.01,
            MeridianStation::DeckZ+1.75,.05);
        const FTransform Yard=MeridianCity::YardFrame()*Station->WheelFrame();
        const FVector Approach=Yard.TransformPosition({17365.,1000.,175.});
        Pilot->TeleportDeveloper(Approach,-Yard.GetUnitAxis(EAxis::X));
        TestTrue(TEXT("Approach to the rotating yard starts in open space"),
            Pilot->StationRegion()==INDEX_NONE && Pilot->GravityAt(Approach).Zone==ESurveyGravity::Space);
        Pilot->PersonVelocity=Station->WheelVelocityAt(Approach)+Yard.GetUnitAxis(EAxis::X)*350.;
    });
    FSurveyFlightFixture::When(World,[=]{return Pilot->StationRegion()==2;},[=,this]{
        TestTrue(TEXT("Entering the yard by position attaches the rotating habitat"),Pilot->StationRegion()==2);
        Key(EKeys::W,true);
    });
    FSurveyFlightFixture::When(World,[=]{return Pilot->StationRegion()==INDEX_NONE;},[=,this]{
        Key(EKeys::W,false);
        const FVector Eye=Pilot->GetActorLocation();
        TestTrue(TEXT("Open yard edge releases the rotating frame"),Pilot->GravityAt(Eye).Zone==ESurveyGravity::Space);
        const FVector Tangent=Station->WheelVelocityAt(Eye);
        TestEqual(TEXT("Release inherits the spinning deck speed"),Pilot->PersonVelocity.Dot(Tangent.GetSafeNormal()),Tangent.Size(),150.);
        *LeftAt=Eye;*Drift=Pilot->PersonVelocity;*LeftTime=World->GetTimeSeconds();
    });
    After(.35f,[=,this]{
        TestTrue(TEXT("Released astronaut travels along the wheel tangent"),
            Pilot->GetActorLocation().Equals(*LeftAt+*Drift*(World->GetTimeSeconds()-*LeftTime),3.));
        Pilot->ResetDeveloperPosition();
        Pilot->Ship->SetActorLocationAndRotation(Up*(Edge+2.e6),Rolled);
        Pilot->bHatchOpen=true;Pilot->AccessPose=Pilot->FullTravel;Pilot->UpdateVesselMechanisms(0.f);
        Pilot->EnterCabin({220.,SurveyVessel::AirlockSillY+1.,SurveyVessel::AisleEye.Z});
        Pilot->HullVelocity=-Rolled.GetRightVector()*15000.;
        Key(EKeys::A,true);
    });
    FSurveyFlightFixture::When(World,[=]{return !Pilot->InCabin();},[=,this]{
        Key(EKeys::A,false);
        const FVector Relative=Rolled.UnrotateVector(Pilot->PersonVelocity-Pilot->HullVelocity);
        TestTrue(TEXT("Open hatch transfers vessel and walking velocities once"),
            Pilot->HullVelocity.Size()>10000. && Relative.Equals({0,-220.,0},1.));
        *LeftAt=Pilot->GetActorLocation();*Drift=Pilot->PersonVelocity;*LeftTime=World->GetTimeSeconds();
    });
    After(.25f,[=,this]{
        const FVector Eye=Pilot->GetActorLocation();
        const double Range=FVector::Dist(Eye,Pilot->ShipPosition());
        const double Difference=(Pilot->PersonVelocity-Pilot->HullVelocity).Size();
        const double Error=FVector::Dist(Eye,*LeftAt+*Drift*(World->GetTimeSeconds()-*LeftTime));
        AddInfo(FString::Printf(TEXT("Coasting beside the braking hull: range %.2f cm, relative speed %.2f cm/s, trajectory error %.3f cm"),
            Range,Difference,Error));
        TestTrue(TEXT("The hull remains nearby while slowing"),Range<1800. && Difference>700.);
        TestTrue(TEXT("The astronaut stays on the release trajectory"),!Pilot->InCabin() && Error<2.);
        Pilot->ResetDeveloperPosition();
    });
    return true;
}
#endif
