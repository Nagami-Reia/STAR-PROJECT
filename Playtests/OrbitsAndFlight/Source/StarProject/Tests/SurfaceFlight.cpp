#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "../SurveyMode.h"
#include "CrewTestDrive.h"
#include "../SurveyShip.h"
#include "../SurveyFlightDynamics.h"
#include "../SurveyTerrain.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/StaticMesh.h"
#include "Components/StaticMeshComponent.h"
#include "Components/CapsuleComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "PhysicsEngine/BodySetup.h"
#include "UObject/GarbageCollection.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "InputKeyEventArgs.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSurfaceFlightTest, "StarProject.Flight.SurfaceRoundTrip",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FSurfaceFlightTest::RunTest(const FString& Parameters)
{
    UWorld* World = GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
    APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
    ASurveyPawn* Pilot = Controller ? Cast<ASurveyPawn>(Controller->GetPawn()) : nullptr;
    if (!TestNotNull(TEXT("Default map spawns the survey pilot"), Pilot)) return false;
    TActorIterator<ASurveyShip> Ships(World);
    if (!TestTrue(TEXT("The survey ship is present"), static_cast<bool>(Ships))) return false;
    ASurveyShip* Ship = *Ships;
    auto* Exterior = Cast<UStaticMeshComponent>(Ship->GetDefaultSubobjectByName(TEXT("ArticulatedFuselage")));
    auto* ParkedHull = Cast<UStaticMeshComponent>(Ship->GetDefaultSubobjectByName(TEXT("Exterior")));
    auto* Cockpit = Cast<UStaticMeshComponent>(Ship->GetDefaultSubobjectByName(TEXT("Cockpit")));
    if (!TestTrue(TEXT("Exterior, cockpit and parked contact meshes loaded"), Exterior && Exterior->GetStaticMesh() &&
        Cockpit && Cockpit->GetStaticMesh() && ParkedHull && ParkedHull->GetStaticMesh())) return false;
    auto CheckShipView = [this,Exterior,Cockpit,ParkedHull](bool bAboard)
    {
        TestFalse(TEXT("The pressure shell and its glazing render from both sides"), bool(Exterior->bHiddenInGame));
        TestFalse(TEXT("The physical cabin remains visible through its doorway"), bool(Cockpit->bHiddenInGame));
        TestEqual(TEXT("Parked hull blocks the field trace while the pilot is outside"), ParkedHull->IsQueryCollisionEnabled() &&
            ParkedHull->GetCollisionResponseToChannel(ECC_GameTraceChannel1)==ECR_Block, !bAboard);
        TestFalse(TEXT("Cockpit does not obstruct its own pilot"), Cockpit->IsQueryCollisionEnabled());
    };
    CheckShipView(false);
    const FVector Start = Pilot->GetActorLocation();
    const FVector Stand=Ship->GetActorLocation();
    const FVector LocalUp=SurveySystem::LocalCm(Pilot->ReferenceBody(),Stand).GetSafeNormal();
    struct FExitWalk
    {
        FVector Start=FVector::ZeroVector,Direction=FVector::ZeroVector;
        FKey Key=EKeys::W;
        double GameStart=0.,RealStart=0.,TimedDistance=-1.;
    };
    const auto Walk=MakeShared<FExitWalk>();
    auto Input = [Controller](FKey Key, bool Down)
    {
        Controller->InputKey(FInputKeyEventArgs::CreateSimulated(
            Key, Down ? IE_Pressed : IE_Released, Down ? 1.f : 0.f));
    };
    auto After = [](float Seconds, TFunction<void()> Action)
    {
        FAutomationTestFramework::Get().EnqueueLatentCommand(
            MakeShared<FDelayedFunctionLatentCommand>(MoveTemp(Action), Seconds));
    };
    // A prior journey may have just disembarked, with the steps still unfolding.
    After(1.1f,[=,this] {
        TestTrue(TEXT("Boarding begins with the stairs fully down"),Ship->Hardware.Stair>.99);
    });
    FCrewTestDrive::Queue(*this,Pilot,true);
    After(.03f,[=,this] {
        TestTrue(TEXT("Climb and take the seat at spawn"),Pilot->IsFlying());
        CheckShipView(true);
        Input(EKeys::SpaceBar,true);
    });
    After(.22f,[=,this] {
        TestTrue(TEXT("Lift is interlocked while the boarding stair folds"),Ship->Hardware.Stair>.06 && Pilot->SurfaceClearance()<300.);
    });
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FUntilCommand>([=]{
        return Pilot->Altitude()>500. && Pilot->HullClearanceM()>1.0;
    },[this]{AddError(TEXT("The launch did not clear the pad under continuous lift"));return true;},7.f));
    After(.03f,[=,this] {
        Input(EKeys::SpaceBar,false);
        TestTrue(TEXT("Ascend above the landing clearance"),Pilot->Altitude()>500.);
        TestTrue(TEXT("Hull clearance rises above the pad after liftoff"),Pilot->HullClearanceM()>.25);
        Input(EKeys::LeftShift,true);
    });
    After(.96f,[=] { Input(EKeys::LeftShift,false); });
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FUntilCommand>([=]{
        return FVector::VectorPlaneProject(Ship->GetActorLocation()-Stand,LocalUp).Size()>3500.;
    },[this]{AddError(TEXT("Timed out flying 35 metres from the stand"));return true;},14.f));
    After(.03f,[=] {
        Input(EKeys::LeftAlt,true);
        Input(EKeys::LeftControl,true);
    });
    After(14.f,[=,this] {
        Input(EKeys::LeftControl,false);
        Input(EKeys::LeftAlt,false);
        TestTrue(TEXT("Chaos carries the landed ship with the gear deployed"),Ship->GearSupported() && Ship->Hardware.Gear>.99);
        const double Indicated=Pilot->HullClearanceM();
        AddInfo(FString::Printf(TEXT("Landed ship: origin above field %.2f cm, indicated hull AGL %.2f m, speed %.2f m/s"),
            Pilot->SurfaceClearance(),Indicated,Pilot->GetSystemFlight().VelocityMS.Size()));
        if(Pilot->ReferenceBody()==ESurveyBody::Meridian)
        {
            const FVector Local=SurveySystem::LocalCm(ESurveyBody::Meridian,Ship->GetActorLocation());
            if(Local.X>0.)
                AddInfo(FString::Printf(TEXT("Meridian landing relative to field origin: east %.2f m, north %.2f m"),
                    SurveySystem::RadiusM(ESurveyBody::Meridian)*Local.Y/Local.X,SurveySystem::RadiusM(ESurveyBody::Meridian)*Local.Z/Local.X));
        }
        TestEqual(TEXT("Hull clearance over the landing surface in metres"),Indicated,0.,.12);
    });
    FCrewTestDrive::Queue(*this,Pilot,false);
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FUntilCommand>([=]{
        return Ship->BootSupported() && Ship->WalkerBody->GetPhysicsLinearVelocity().Size()<22.;
    },[this]{ AddError(TEXT("The boots did not settle after stepping off the access stair")); return true; },5.f));
    auto CheckFooting=[=,this](const TCHAR* Phase)
    {
        const FVector Eye=Pilot->GetActorLocation();
        const FVector Up=SurveySystem::LocalCm(Pilot->ReferenceBody(),Eye).GetSafeNormal();
        const FVector SolverEye=Eye-Ship->PhysicsOrigin;
        FHitResult Floor;
        FCollisionQueryParams Query(SCENE_QUERY_STAT(RoundTripFooting),false,Ship);
        const bool Hit=World->LineTraceSingleByChannel(Floor,SolverEye,SolverEye-Up*260.,ECC_GameTraceChannel2,Query);
        if(!TestTrue(FString::Printf(TEXT("%s boots have a physical support surface"),Phase),Hit)) return;
        // The rounded sole of the capsule contacts a slope to one side of the radial foot ray.
        const double Alignment=Floor.ImpactNormal.Dot(Up);
        const double SurfaceHeight=(SolverEye-Floor.ImpactPoint).Dot(Up);
        const double StandingHeight=175.+Ship->WalkerBody->GetScaledCapsuleRadius()*(1./FMath::Max(.01,Alignment)-1.);
        AddInfo(FString::Printf(TEXT("%s eye over %s: physical %.2f cm, standing %.2f cm, field trace %.2f cm, sole support %d, floor alignment %.4f"),
            Phase,*GetNameSafe(Floor.GetComponent()),SurfaceHeight,StandingHeight,Pilot->SurfaceClearance(),Ship->BootSupported(),Alignment));
        TestEqual(FString::Printf(TEXT("%s physical eye clearance in centimetres"),Phase),SurfaceHeight,StandingHeight,3.);
    };
    After(.03f,[=,this] {
        TestFalse(TEXT("Disembark on foot"),Pilot->IsFlying());
        CheckShipView(false);
        TestTrue(TEXT("Land away from the launch site"),FVector::Dist(Start,Pilot->GetActorLocation())>1500.);
        CheckFooting(TEXT("Standing"));
        Walk->Start=Pilot->GetActorLocation();
        const FVector Up=SurveySystem::LocalCm(Pilot->ReferenceBody(),Walk->Start).GetSafeNormal();
        const FVector Forward=FVector::VectorPlaneProject(Pilot->GetActorForwardVector(),Up).GetSafeNormal();
        const FVector Right=Up.Cross(Forward);
        const FVector Centre=Walk->Start-Ship->PhysicsOrigin-Up*79.;
        FCollisionQueryParams Query(SCENE_QUERY_STAT(RoundTripExitPath),false,Ship);
        FString Barriers;
        // Keep the lower 28 cm free for a walkable kerb, and check the suited torso
        // in the same local collision scene as the live walker.
        const TPair<FKey,FVector> Routes[]={{EKeys::W,Forward},{EKeys::D,Right},{EKeys::A,-Right}};
        for(const auto& Route:Routes)
        {
            FHitResult Hit;
            if(World->SweepSingleByChannel(Hit,Centre,Centre+Route.Value*125.,FQuat::FindBetweenNormals(FVector::UpVector,Up),
                ECC_GameTraceChannel2,FCollisionShape::MakeCapsule(27.f,68.f),Query) && Hit.ImpactNormal.Dot(Up)<.64 &&
                (Hit.bStartPenetrating || Hit.ImpactNormal.Dot(Route.Value)<-.1))
            {
                Barriers+=FString::Printf(TEXT("%s %s %.1f cm, "),*Route.Key.ToString(),*GetNameSafe(Hit.GetComponent()),Hit.Distance);
                continue;
            }
            Walk->Key=Route.Key; Walk->Direction=Route.Value; break;
        }
        AddInfo(FString::Printf(TEXT("Landing exit path: %s; obstructions: %s"),*Walk->Key.ToString(),Barriers.IsEmpty()?TEXT("none"):*Barriers));
        if(!TestFalse(TEXT("An open walking route leads away from the access stair"),Walk->Direction.IsNearlyZero())) return;
        Walk->GameStart=World->GetTimeSeconds(); Walk->RealStart=FPlatformTime::Seconds();
        Input(Walk->Key,true);
    });
    auto DistanceWalked=[=]{return (Pilot->GetActorLocation()-Walk->Start).Dot(Walk->Direction);};
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FUntilCommand>([=,this]{
        if(!Walk->Direction.IsNearlyZero() && Walk->TimedDistance<0. && FPlatformTime::Seconds()-Walk->RealStart>=1.1)
        {
            Walk->TimedDistance=DistanceWalked();
            AddInfo(FString::Printf(TEXT("Landing walk at 1.1 wall seconds: %.2f cm after %.3f simulation seconds"),
                Walk->TimedDistance,World->GetTimeSeconds()-Walk->GameStart));
        }
        return Walk->Direction.IsNearlyZero() || DistanceWalked()>=105. || World->GetTimeSeconds()-Walk->GameStart>=2.5;
    },8.f));
    After(.01f,[=,this] {
        if(Walk->Direction.IsNearlyZero()) return;
        const bool Held=Controller->IsInputKeyDown(Walk->Key);
        Input(Walk->Key,false);
        const FVector Velocity=Ship->WalkerBody->GetPhysicsLinearVelocity();
        AddInfo(FString::Printf(TEXT("Landing walk %s: %.2f cm in %.3f simulation / %.3f wall seconds, forward speed %.2f m/s, key held %d, boot support %d"),
            *Walk->Key.ToString(),DistanceWalked(),World->GetTimeSeconds()-Walk->GameStart,FPlatformTime::Seconds()-Walk->RealStart,
            Velocity.Dot(Walk->Direction)*.01,Held,Ship->BootSupported()));
        TestTrue(TEXT("Walk one metre across the landing site under player input"),Held && DistanceWalked()>100.);
        CheckFooting(TEXT("Walking"));
    });
    return true;
}

namespace
{
// Drive the normal flight system over several world ticks. Each fixture is a normal
// survey-channel scene object, with the same geometry lookup used in civilian ports.
class FContactRun : public IAutomationLatentCommand
{
public:
    FContactRun(FAutomationTestBase& Test,UWorld& World,bool Wall)
        :Check(Test),W(&World),bWall(Wall){}
    virtual bool Update() override
    {
        if(!Ship)
        {
            Up=FVector(1.,.032,.015).GetSafeNormal();
            Forward=FVector::VectorPlaneProject(FVector::YAxisVector,Up).GetSafeNormal();
            Level=FRotationMatrix::MakeFromZX(Up,Forward).ToQuat();
            const double Ground=SurveyTerrain::GroundRadius(Up,ESurveyBody::Meridian);
            Base=Up*(Ground+7500.);
            Pad=W->SpawnActor<AStaticMeshActor>();
            auto* Part=Pad->GetStaticMeshComponent();
            Part->SetMobility(EComponentMobility::Movable);
            Part->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube")));
            Part->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
            Part->SetCollisionResponseToChannel(ECC_GameTraceChannel1,ECR_Block);
            const FQuat Rotation=bWall?Level:Level*FRotator(0.,0.,14.).Quaternion();
            Pad->SetActorTransform(FTransform(Rotation,bWall?Base+Forward*2200.:Base,
                bWall?FVector(1.,36.,36.):FVector(55.,42.,.40)));
            Position=bWall?Base+Forward*850.:Base+Up*950.;
            Velocity=bWall?Forward*7.:-Up*3.5;
            Hull=Level;
            Ship=W->SpawnActor<ASurveyShip>(Position,Hull.Rotator());
            Ship->SetPilotAboard(true);
            Ship->Hardware.Restore(1.,0.,true,false);
            Started=W->GetTimeSeconds();
        }
        SurveyFlight::FControls Controls;
        // Maintain a nose-on approach to the wall with the same precision RCS used at a berth.
        Controls.Precision=bWall || LiftStarted>0.;
        Controls.DampRates=Controls.Precision; // The inclined-deck drop exercises unpowered, unassisted contact.
        Controls.Translation.X=bWall?1.:0.;
        Controls.Translation.Z=LiftStarted>0.?1.:0.;
        const auto Air=SurveyFlight::StandardAir(ESurveyBody::Meridian,Position*.01);
        Ship->Fly(ESurveyBody::Meridian,Position,Hull,Velocity,FVector::ZeroVector,Controls,Air,false,W->GetDeltaSeconds());
        Ship->SetActorLocationAndRotation(Position,Hull);
        if(Ship->ContactCount)
        {
            PeakImpact=FMath::Max(PeakImpact,Ship->LastImpactMS);
            const double Alignment=FMath::Abs(Ship->LastContactNormal.Dot(bWall?Forward:Up));
            if(bWall?Alignment>.94:(Alignment>.89 && Alignment<.993)) bExpectedFace=true;
        }
        const double Now=W->GetTimeSeconds();
        if(Now-Started<3.6) return false;
        const double Along=(Position-Base).Dot(bWall?Forward:Up)*.01;
        if(LiftStarted>0.)
        {
            if(Now-LiftStarted<1.1) return false;
            const double Reading=Ship->GroundClearanceM(7500.+Along*100.,Up);
            Check.AddInfo(FString::Printf(TEXT("Lift over 75 m raised deck: AGL %.2f m, radial travel %.2f m"),Reading,Along-LandingAlong));
            Check.TestTrue(TEXT("Clearance tracks liftoff above the same deck"),Reading>.35 && Reading<5. && Along-LandingAlong>.35);
            Ship->Destroy(); Pad->Destroy();
            return true;
        }
        Check.AddInfo(FString::Printf(TEXT("%s | %u Chaos contact events | normal %s | position %.2f m | velocity %.2f m/s | forward %.2f m/s | peak recorded contact %.2f m/s"),
            bWall?TEXT("Side wall"):TEXT("14 degree landing deck"),Ship->ContactCount,*Ship->LastContactNormal.ToString(),
            Along,Velocity.Size(),Velocity.Dot(Forward),PeakImpact));
        Check.TestTrue(TEXT("Hull contacts registered on the specified face"),bExpectedFace);
        Check.TestTrue(TEXT("Rigid hull stayed on the incident side of the structure"),
            bWall?(Along>5. && Along<21.5):(Along>1. && Along<4.5));
        if(bWall) Check.TestTrue(TEXT("Wall arrested forward travel while the thrusters remained on"),FMath::Abs(Velocity.Dot(Forward))<1.);
        else
        {
            const double Reading=Ship->GroundClearanceM(7500.+Along*100.,Up);
            Check.AddInfo(FString::Printf(TEXT("Touchdown on 75 m raised deck: AGL %.2f m"),Reading));
            Check.TestTrue(TEXT("Landing gear indicates contact on the raised inclined deck"),Reading<.18);
            LandingAlong=Along;
            LiftStarted=Now;
            return false;
        }
        Ship->Destroy(); Pad->Destroy();
        return true;
    }
private:
    FAutomationTestBase& Check;
    UWorld* W;
    bool bWall,bExpectedFace=false;
    ASurveyShip* Ship=nullptr;
    AStaticMeshActor* Pad=nullptr;
    FVector Up,Forward,Base,Position,Velocity=FVector::ZeroVector;
    FQuat Hull,Level;
    double Started=0.,PeakImpact=0.,LiftStarted=0.,LandingAlong=0.;
};
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSurveyHullContacts,"StarProject.Flight.ChaosContacts",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FSurveyHullContacts::RunTest(const FString&)
{
    UWorld* World=GEngine->GameViewport?GEngine->GameViewport->GetWorld():nullptr;
    if(!TestNotNull(TEXT("Game world"),World)) return false;
    for(bool Wall:{false,true}) FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FContactRun>(*this,*World,Wall));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSurveyFlightMechanisms,"StarProject.Flight.RetractableHardware",
    EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FSurveyFlightMechanisms::RunTest(const FString&)
{
    auto* World=GEngine->GameViewport?GEngine->GameViewport->GetWorld():nullptr;
    if(!TestNotNull(TEXT("Survey world"),World)) return false;
    auto* Ship=World->SpawnActor<ASurveyShip>();
    auto Mesh=[&](const TCHAR* Name){return CastChecked<UStaticMeshComponent>(Ship->GetDefaultSubobjectByName(FName(Name)));};
    auto* Stair=Mesh(TEXT("LowerStair"));
    auto* Leg=Mesh(TEXT("NosePortLeg"));
    auto* Jet=Mesh(TEXT("Exhaust0"));
    TestTrue(TEXT("Foldable crew stair and four landing legs have authored meshes"),Stair->GetStaticMesh() && Leg->GetStaticMesh());
    Ship->SetPilotAboard(true);
    Ship->SetChaseView(true);
    Ship->Hardware.Advance(.28);
    TestTrue(TEXT("Stair hinge moves through a partial fold"),Ship->Hardware.Stair>.1 && Ship->Hardware.Stair<.9 &&
        !Stair->GetRelativeRotation().IsNearlyZero());
    Ship->Hardware.Advance(1.);
    TestTrue(TEXT("Stair clears the doorway with the shoes still down"),!Stair->IsVisible() && Leg->IsVisible());
    FVector Position=FVector::XAxisVector*(SurveyTerrain::GroundRadius(FVector::XAxisVector,ESurveyBody::Meridian)+10000.);
    FQuat Pose=FRotationMatrix::MakeFromZX(FVector::XAxisVector,FVector::YAxisVector).ToQuat();
    FVector Velocity=FVector::ZeroVector;
    SurveyFlight::FControls Controls;
    Controls.Throttle=1.;
    Ship->Fly(ESurveyBody::Meridian,Position,Pose,Velocity,FVector::ZeroVector,Controls,
        SurveyFlight::StandardAir(ESurveyBody::Meridian,Position*.01),false,1./60.);
    auto* Body=Mesh(TEXT("FlightDynamics"));
    auto ContactCounts=[&](){
        int32 Steps=0,Feet=0,CandidateSteps=0,CandidateFeet=0;
        for(int32 I=0;I<Body->GetBodySetup()->AggGeom.ConvexElems.Num();++I)
        {
            const FVector C=Body->GetBodySetup()->AggGeom.ConvexElems[I].CalcAABB(FTransform::Identity,FVector::OneVector).GetCenter();
            const bool Enabled=Body->BodyInstance.GetShapeCollisionEnabled(I)!=ECollisionEnabled::NoCollision;
            if(C.Y>150. && C.Y<=421. && FMath::Abs(C.X-99.)<28. && C.Z<0.){++CandidateSteps; Steps+=int32(Enabled);}
            if(C.Z < -95. && FMath::Abs(C.Y)>105. && FMath::Abs(C.Y)<180. && (C.X < -425. || (C.X>148. && C.X<270.))){++CandidateFeet; Feet+=int32(Enabled);}
        }
        TestEqual(TEXT("Eight boarding contact shapes identified"),CandidateSteps,8);
        TestEqual(TEXT("Eight undercarriage contact shapes identified"),CandidateFeet,8);
        return FIntPoint(Steps,Feet);
    };
    TestEqual(TEXT("Boarding steps release their collision"),ContactCounts(),FIntPoint(0,8));
    const double GearDownClearance=Ship->GroundClearanceM(1500.,FVector::ZAxisVector);
    Ship->Hardware.ToggleGear(true);
    TestTrue(TEXT("Gear lever is interlocked while weight rests on the shoes"),Ship->Hardware.bGearDown);
    Ship->Hardware.SurfaceFlight();
    TestTrue(TEXT("Liftoff leaves the gear down until the pilot selects up"),Ship->Hardware.bGearDown);
    Ship->Hardware.ToggleGear(false);
    Ship->Hardware.SetPower(.9,.3);
    for(int I=0;I<18;++I) Ship->Tick(.12f);
    TestTrue(TEXT("Closed gear and a lit main nozzle in flight"),!Leg->IsVisible() && Jet->IsVisible() &&
        Jet->GetRelativeScale3D().X>3. && Jet->GetRelativeRotation().Vector().X<-.99);
    Ship->Hardware.SetPower(.9,.3,30000.);
    Ship->Hardware.Advance(.2);
    const FVector NozzleScale=Jet->GetRelativeScale3D();
    auto* Stream=Cast<UMaterialInstanceDynamic>(Jet->GetMaterial(0));
    const float Air=Stream?Stream->K2_GetScalarParameterValue(TEXT("AmbientAir")):0.f;
    Ship->Hardware.SetPower(.9,.3,0.);
    Ship->Hardware.Advance(.2);
    TestTrue(TEXT("Falling pressure expands the free jet downstream and keeps its nozzle attachment fixed"),
        Stream && Air>.50f && Stream->K2_GetScalarParameterValue(TEXT("AmbientAir"))<.001f &&
        Jet->GetRelativeScale3D().Equals(NozzleScale,.00001));
    CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS, true);
    TestTrue(TEXT("Powered ship retains its engine, material and landing gear after garbage collection"),
        IsValid(Jet) && IsValid(Jet->GetMaterial(0)) && IsValid(Leg) && Leg->GetOwner()==Ship);
    TestEqual(TEXT("Retracted legs release all eight flight contacts"),ContactCounts(),FIntPoint(0,0));
    const double GearUpClearance=Ship->GroundClearanceM(1500.,FVector::ZAxisVector);
    const double WingtipClearance=Ship->GroundClearanceM(1500.,FVector::YAxisVector);
    TestTrue(TEXT("Clearance accounts for both leg travel and the wingtip in a steep bank"),
        GearUpClearance>GearDownClearance+.30 && WingtipClearance<GearUpClearance-3.);
    Ship->Hardware.Transit(0.,0.);
    for(int I=0;I<5;++I) Ship->Tick(.12f);
    TestFalse(TEXT("Unpowered coasting extinguishes the exhaust"),Jet->IsVisible());
    Ship->Hardware.SurfaceFlight();
    TestFalse(TEXT("Reentry and approach preserve the pilot gear selection"),Ship->Hardware.bGearDown);
    Ship->Hardware.ToggleGear(false);
    for(int I=0;I<18;++I) Ship->Tick(.12f);
    TestTrue(TEXT("Feet deploy on approach with the access stairs locked"),Leg->IsVisible() && !Stair->IsVisible());
    TestEqual(TEXT("Landing restores foot contact"),ContactCounts(),FIntPoint(0,8));
    Ship->Destroy();
    return true;
}
#endif
