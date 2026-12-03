#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "../SurveyMode.h"
#include "../SurveyShip.h"
#include "../SurveySuit.h"
#include "../CrewStairs.h"
#include "../SurveyTerrain.h"
#include "../SurveyAtmosphereModel.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "InputKeyEventArgs.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCrewBoardingReachTest,"StarProject.Crew.BoardingReachAndStairDirection",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FCrewBoardingReachTest::RunTest(const FString&)
{
    using namespace CrewStairs;
    TestTrue(TEXT("Chair can be reached from both owner checkpoint positions"),
        WithinSeat({334.96,60.95,-29.}) && WithinSeat({420.,-13.70,-29.}));
    TestTrue(TEXT("A pilot can turn beside either side of the backrest"),WithinSeat({335.,-17.,-29.}) && WithinSeat({357.,65.,-29.}));
    TestFalse(TEXT("Pressing at the hatch cannot take the pilot seat"),WithinSeat(Landing));
    const FVector Lean(5.,-35.,0.);
    TestTrue(TEXT("Normal climbing preserves the pilot eye motion"),LandingEyeOffset(Lean,.5).Equals(Lean,.001));
    TestTrue(TEXT("A closed door stays beyond the near plane when reaching for the latch"),
        Landing.Y+LandingEyeOffset(Lean,1.).Y>125.+7.2+16.);
    TestTrue(TEXT("An open hatch preserves the same eye offset on both sides of the sill"),
        LandingEyeOffset(Lean,1.,1.).Equals(Lean,.001));
    const FVector Approach(0.,-1.,0.);
    TestTrue(TEXT("The planted boot faces the stairs until its own sidestep"),
        DoorBootFacing(Approach,DoorFootTravel(.08,0)).Equals(Approach,.001));
    TestTrue(TEXT("Each shoe finishes the sidestep facing across the landing"),
        DoorBootFacing(Approach,1.).Equals(-FVector::ForwardVector,.001));
    TestTrue(TEXT("Look at the handle during the swing"),HandleGaze(1.,.7,.34)>.7);
    TestTrue(TEXT("Release the handle gaze before the last frame"),HandleGaze(1.,1.7,.99)==0.);
    const FVector SideBoom(-174.,146.,32.);
    const FVector Framed=LandingBoom(SideBoom,1.);
    TestTrue(TEXT("The landing camera clears the open leaf without shortening the boom"),
        Landing.X+Framed.X>54. && FMath::IsNearlyEqual(Framed.Size(),SideBoom.Size(),.001));
    TestTrue(TEXT("The lower stair camera keeps its bearing"),LandingBoom(SideBoom,.25).Equals(SideBoom,.001));
    TestTrue(TEXT("An apron camera passing across the rail clears its tube"),
        ClearApronRail({38.5,331.,-58.}).Z>RailCentre(331.).Z+30.);
    TestTrue(TEXT("Hatch is reachable from interior and exterior floor"),WithinHatch({93.,70.,-29.}) && WithinHatch(Landing));
    TestTrue(TEXT("Approach from another surface at threshold height can board"),OnLanding({108.,157.,-31.}));
    TestFalse(TEXT("Ground directly below the upper hatch is not a doorstep"),OnLanding({108.,157.,-220.}));
    const FVector RockApproach(85.64,355.6,-136.);
    const double Exposed=GroundEntry(RockApproach);
    TestTrue(TEXT("A rock meeting the stair halfway exposes a usable boarding tread"),Exposed>.20 && Exposed<.70 &&
        (BetweenTreads(Exposed)+ApproachOffset(RockApproach,Exposed)).Equals(RockApproach,.001));
    TestTrue(TEXT("Passed underneath a tread stays on the ground"),GroundEntry(RockApproach-FVector::UpVector*100.)<0.);
    TestTrue(TEXT("The bottom rail remains reachable from the lower edge of a sloping slab"),
        GroundEntry({88.986,457.417,-254.629})==0. && GroundEntry({88.986,457.417,-275.})<0.);
    FCrewStairExtension Extension;
    const FVector ApronOffset(8.,32.,1.);
    TestTrue(TEXT("Trailing boot keeps its apron contact for the first step"),
        EntryFootOffset(Tread(0)+ApronOffset,.12,0,Extension).Equals(ApronOffset,.001));
    TestTrue(TEXT("Leading boot has no apron offset after landing on the tread"),
        EntryFootOffset(Tread(0)+ApronOffset,.125,1,Extension).IsNearlyZero());
    Extension.Risers=12;
    Extension.Up=FVector(0.,.417,.909).GetSafeNormal();
    Extension.Outward=FVector(0.,Extension.Up.Z,-Extension.Up.Y);
    Extension.Bottom=Extension.Top+330.*Extension.Outward-276.7*Extension.Up;
    FVector Surface;
    TestTrue(TEXT("Stair probe measures an independent 12 cm sole gap on the second grating"),
        TreadContact(Tread(2)+FVector(0.,0.,12.),Extension,Surface) && Surface.Equals(Tread(2),.001));
    TestFalse(TEXT("There is no supporting grating beyond the outer cheek"),
        TreadContact(FVector(149.,410.,-195.),Extension,Surface));
    TestTrue(TEXT("The lower flight measures the gap normal to the tilted tread"),
        TreadContact(Extension.Tread(7)+Extension.Up*8.,Extension,Surface) &&
        Surface.Equals(Extension.Tread(7),.001));
    TestTrue(TEXT("The second step has one swing foot and one planted foot"),
        !PlantedOnStair(.19,0,0.,Extension) && PlantedOnStair(.19,1,0.,Extension));
    bool Supported=true;
    for(int Sample=0;Sample<=200;++Sample)
    {
        const double T=Sample/200.;
        const double Top=(7.+T)/8.,Bottom=-(Extension.Risers-1.+T)/8.;
        Supported&=PlantedOnStair(Top,0,0.,Extension) || PlantedOnStair(Top,1,0.,Extension);
        Supported&=PlantedOnStair(Bottom,0,0.,Extension) || PlantedOnStair(Bottom,1,0.,Extension);
        Supported&=PlantedOnStair(1.,0,T,Extension) || PlantedOnStair(1.,1,T,Extension);
        const double Left=DoorFootTravel(T,0),Right=DoorFootTravel(T,1);
        Supported&=(Left==0. || Left==1. || Right==0. || Right==1.);
        Supported&=FMath::Min(BootOnStairs(Top,0).Z,BootOnStairs(Top,1).Z)<=Landing.Z+.01;
    }
    TestTrue(TEXT("At least one boot supports the last stride and both directions of the door sidestep"),Supported);
    bool Settles=true;
    for(double Hz:{30.,60.,120.})
    {
        for(int Sample=-1199;Sample<800;++Sample)
        {
            double Phase=Sample/800.;
            for(int Tick=0;Tick<Hz*.35;++Tick)
            {
                const double Next=RestOnStairs(Phase,Extension,1./Hz);
                Settles&=FMath::Abs(Next-Phase)<=1./(3.5*Hz)+1.e-7;
                Phase=Next;
            }
            Settles&=PlantedOnStair(Phase,0,1.,Extension) && PlantedOnStair(Phase,1,1.,Extension)
                && FMath::IsNearlyEqual(RestOnStairs(Phase,Extension,1./Hz),Phase,1.e-9);
        }
    }
    TestTrue(TEXT("Stopping between treads brings both boots to rest on either flight at 30, 60 and 120 Hz"),Settles);
    double Backing=.8374568952;
    for(int Tick=0;Tick<24;++Tick)Backing=RestOnStairs(Backing,Extension,1./65.);
    TestTrue(TEXT("The backing foot lands on the seventh tread when movement stops"),
        FMath::IsNearlyEqual(Backing,.875,1.e-9) &&
        FMath::IsNearlyEqual(BootOnStairs(Backing,1).Z,Tread(7).Z,.001));
    const double BottomPhase=-double(Extension.Risers)/8.;
    const auto BottomAccess=ReachableStep(Extension.Bottom+Extension.Outward*18.,Extension);
    TestTrue(TEXT("A high-side landing has a reachable physical lower flight and a continuous upper joint"),
        BottomAccess.IsSet() && BottomAccess.GetValue()==BottomPhase && BetweenTreads(BottomPhase,Extension).Equals(Extension.Bottom,.001) &&
        BetweenTreads(-.0001,Extension).Equals(BetweenTreads(.0001,Extension),.1));
    const FVector Contact=BootOnStairs(BottomPhase,0,-Extension.Outward,Extension);
    TestTrue(TEXT("Boots and handrail follow the gravity-levelled landing"),
        FMath::Abs((Contact-Extension.Bottom).Dot(Extension.Up))<.01 &&
        FMath::IsNearlyEqual((ExtensionRail(BottomPhase,Extension)-Extension.Bottom).Dot(Extension.Up),86.,.01));
    FSurveyCrewLog SavedLowerTread;SavedLowerTread.Place=ECrewPlace::Stairs;SavedLowerTread.Stair=BottomPhase+.25;
    TestTrue(TEXT("A stopped pilot on the added flight can save and reload its signed tread"),SavedLowerTread.Valid());
    TestTrue(TEXT("Forward walks up when facing inward and down when facing outward"),
        StepDirection({0.,-1.,0.})==1. && StepDirection({0.,1.,0.})==-1.);
    const FVector Bottom(93.,469.,-216.),Top(101.,164.,-29.);
    TestTrue(TEXT("Foot and upper portal transfer preserve the actual approach position"),
        (BetweenTreads(0.)+ApproachOffset(Bottom,0.)).Equals(Bottom,.001) &&
        (BetweenTreads(1.)+ApproachOffset(Top,1.)).Equals(Top,.001));
    TestTrue(TEXT("Left/right boots swap physical sides when facing downhill"),
        BootOnStairs(.4,0,{0.,1.,0.}).X>BootOnStairs(.4,1,{0.,1.,0.}).X);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCrewTraversalTest,"StarProject.Crew.PressureSuitAndFooting",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FCrewTraversalTest::RunTest(const FString&)
{
    UWorld* World=GEngine->GameViewport?GEngine->GameViewport->GetWorld():nullptr;
    auto* PC=World?World->GetFirstPlayerController():nullptr;
    auto* P=PC?Cast<ASurveyPawn>(PC->GetPawn()):nullptr;
    if(!TestNotNull(TEXT("Surveyor possessed by native controller"),P)) return false;
    auto* Suit=P->Suit.Get();
    auto* Ship=P->Ship.Get();
    if(!Ship || !Suit || !TestNotNull(TEXT("Weighted EVA model loaded"),Suit->GetSkinnedAsset()))return false;
    const auto* Mesh=Cast<USkeletalMesh>(Suit->GetSkinnedAsset());
    const double Height=Mesh->GetImportedBounds().BoxExtent.Z*2.;
    TestTrue(TEXT("Full astronaut measures between 1.67 and 2.02 metres"),Height>167. && Height<202.);
    for(auto Name:{TEXT("pelvis"),TEXT("head"),TEXT("thigh_l"),TEXT("calf_r"),TEXT("foot_l"),TEXT("hand_l"),TEXT("hand_r")})
        TestTrue(FString::Printf(TEXT("Skinned joint present %s"),Name),Suit->GetBoneIndex(Name)>=0);
    for(auto Name:{TEXT("PressureHatch"),TEXT("LatchSpindle"),TEXT("UpperStair"),TEXT("LowerStair")})
    {
        auto* Part=Cast<UStaticMeshComponent>(Ship->GetDefaultSubobjectByName(Name));
        TestTrue(FString::Printf(TEXT("Movable authored mesh loaded %s"),Name),Part && Part->GetStaticMesh());
    }
    auto* Body=Cast<UCapsuleComponent>(Ship->GetDefaultSubobjectByName(TEXT("SuitedWalker")));
    if(!TestNotNull(TEXT("Suit locomotion has a Chaos capsule"),Body))return false;
    const auto Start=MakeShared<FVector>();
    const auto Stop=MakeShared<FVector>();
    const auto Up=MakeShared<FVector>();
    auto Key=[PC](FKey K,bool Down){PC->InputKey(FInputKeyEventArgs::CreateSimulated(K,Down?IE_Pressed:IE_Released,Down?1.f:0.f));};
    auto After=[](float Seconds,TFunction<void()> F)
    {FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FDelayedFunctionLatentCommand>(MoveTemp(F),Seconds));};
    const auto ShoulderView=MakeShared<bool>(false);
    const auto WalkHeading=MakeShared<FVector>();
    const auto LookingSince=MakeShared<double>(0.);
    const auto ReleasedAt=MakeShared<double>(0.);
    const auto EyeYaw=[P]
    {
        const FVector UpAxis=P->GetActorUpVector();
        const FVector Ahead=FVector::VectorPlaneProject(P->Heading,UpAxis).GetSafeNormal();
        const FVector Look=FVector::VectorPlaneProject(P->Camera->GetForwardVector(),UpAxis).GetSafeNormal();
        return FMath::RadiansToDegrees(FMath::Atan2(UpAxis.Dot(FVector::CrossProduct(Ahead,Look)),Ahead.Dot(Look)));
    };
    After(.4f,[=]{
        *ShoulderView=P->Crew.bShoulder;
        if(*ShoulderView) Key(EKeys::F1,true);
    });
    After(.12f,[=]{
        if(*ShoulderView) Key(EKeys::F1,false);
        *WalkHeading=P->Heading;
        *LookingSince=World->GetTimeSeconds();
        Key(EKeys::C,true);
    });
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FUntilCommand>([=]{
        if(P->FreeLook.X>=79.99 || World->GetTimeSeconds()-*LookingSince>2.)return true;
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::MouseX,IE_Axis,500.f,1));
        return false;
    },8.f));
    After(.12f,[=,this]{
        AddInfo(FString::Printf(TEXT("First-person held C with raw mouse axis: offset %.2f, camera %.2f degrees, heading dot %.6f"),
            P->FreeLook.X,EyeYaw(),WalkHeading->Dot(P->Heading)));
        TestTrue(TEXT("The mouse turns the eye to the first-person neck limit"),P->FreeLook.X>=78. && P->FreeLook.X<=80.01 &&
            EyeYaw()>=78. && EyeYaw()<=80.01);
        TestTrue(TEXT("Free look preserves the direction of travel"),WalkHeading->Dot(P->Heading)>.999);
        *ReleasedAt=World->GetTimeSeconds();
        Key(EKeys::C,false);
    });
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FUntilCommand>([=]{
        return (!P->bLookingAround && FMath::Abs(EyeYaw())<2.) || World->GetTimeSeconds()-*ReleasedAt>=1.25;
    },8.f));
    After(.01f,[=,this]{
        AddInfo(FString::Printf(TEXT("Released C: offset %.2f, camera %.2f degrees after %.3f simulation seconds"),
            P->FreeLook.X,EyeYaw(),World->GetTimeSeconds()-*ReleasedAt));
        TestTrue(TEXT("Releasing C returns the eye to the direction of travel"),!P->bLookingAround &&
            FMath::Abs(P->FreeLook.X)<2. && FMath::Abs(EyeYaw())<2. && WalkHeading->Dot(P->Heading)>.999);
        if(*ShoulderView) Key(EKeys::F1,true);
    });
    After(.12f,[=]{if(*ShoulderView) Key(EKeys::F1,false);});
    After(1.2f,[=,this]{
        *Start=P->GetActorLocation(); *Up=P->GetActorUpVector();
        TestTrue(TEXT("Chaos is simulating the player's body"),Body->IsSimulatingPhysics());
        TestTrue(TEXT("Suit and occupant mass in kilograms"),FMath::IsNearlyEqual(double(Body->GetMass()),128.,.5));
        TestTrue(TEXT("Boots supported before walking"),Ship->BootSupported());
        Key(EKeys::F,true);
    });
    After(.2f,[=,this]{
        Key(EKeys::F,false);TestFalse(TEXT("Pressing F across the apron cannot take the pilot seat"),P->IsFlying());
        Key(EKeys::W,true);
    });
    After(1.1f,[=,this]{
        Key(EKeys::W,false);
        TestTrue(TEXT("Player input accelerates an actual rigid body"),FVector::VectorPlaneProject(Body->GetPhysicsLinearVelocity(),*Up).Size()>70.);
        TestTrue(TEXT("Body moved across the apron"),FVector::VectorPlaneProject(P->GetActorLocation()-*Start,*Up).Size()>65.);
    });
    const auto Peak=MakeShared<double>(0.);
    const auto LeftFloor=MakeShared<double>(-1.);
    const auto AirSeconds=MakeShared<double>(0.);
    After(.7f,[=,this]{
        TestTrue(TEXT("Releasing walk brakes the suited body"),Body->GetPhysicsLinearVelocity().Size()<30.);
        *Stop=P->GetActorLocation();
        Key(EKeys::SpaceBar,true);
    });
    After(.10f,[=,this]{
        Key(EKeys::SpaceBar,false);
        TestTrue(TEXT("A short tap starts a supported countermovement"),Ship->BootSupported() && Ship->JumpGather()>0.);
    });
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FUntilCommand>([=]{
        const double Rise=(P->GetActorLocation()-*Stop).Dot(*Up);
        if(!Ship->BootSupported())
        {
            if(*LeftFloor<0.)*LeftFloor=World->GetTimeSeconds();
            *Peak=FMath::Max(*Peak,Rise);
            *AirSeconds=World->GetTimeSeconds()-*LeftFloor;
        }
        return *Peak>5. && Ship->BootSupported() && FMath::Abs(Rise)<3. && FMath::Abs(Body->GetPhysicsLinearVelocity().Dot(*Up))<20.;
    },[this]{AddError(TEXT("Did not regain stable support after the jump"));return true;},5.f));
    After(.02f,[=,this]{
        const double G=100.*SurveyAtmosphere::GravityAtAltitude(SurveyAtmosphere::GetPlanet(0),0.);
        TestTrue(TEXT("The physical capsule reaches its local ballistic apex"),FMath::Abs(*Peak-185.*185./(2.*G))<7.);
        TestTrue(TEXT("The suited jump lasts the Meridian ballistic flight time"),FMath::Abs(*AirSeconds-2.*185./G)<.20);
        AddInfo(FString::Printf(TEXT("Measured EVA jump apex %.1f cm, airborne %.3f s"),*Peak,*AirSeconds));
        TestTrue(TEXT("Planetary gravity returns the suit to a supporting surface"),Ship->BootSupported());
        AddInfo(FString::Printf(TEXT("Astronaut height %.1f cm | %d joints | %.1f kg capsule | final speed %.2f cm/s"),
            Height,Suit->GetNumBones(),Body->GetMass(),Body->GetPhysicsLinearVelocity().Size()));
    });
    After(.08f,[=,this]{
        // Recreate a body teleported on the same deck while the caller correctly sends no new panels.
        auto* Fixture=World->SpawnActor<ASurveyShip>();
        const FVector Stand(0.,0.,175.),Moved(54.,0.,175.);
        FVector V=FVector::ZeroVector;
        TArray<FTransform> Floor={FTransform(FQuat::Identity,FVector(0.,0.,-5.),FVector(4.,4.,.1))};
        Fixture->WalkDeck(Stand,FVector::ZeroVector,1./60.,99,Floor,V,212.);
        Fixture->WalkDeck(Moved,FVector::ZeroVector,1./60.,99,{},V,212.);
        auto* Capsule=CastChecked<UCapsuleComponent>(Fixture->GetDefaultSubobjectByName(TEXT("SuitedWalker")));
        FCollisionQueryParams Q(SCENE_QUERY_STAT(DeckRelocationRegression),false);
        Q.AddIgnoredComponent(Capsule);
        FHitResult FloorHit;
        const FVector Centre=Capsule->GetComponentLocation();
        TestTrue(TEXT("Existing deck remains solid after a same-layout capsule relocation"),
            World->LineTraceSingleByChannel(FloorHit,Centre,Centre-FVector::UpVector*110.,ECC_GameTraceChannel2,Q) && FloorHit.ImpactNormal.Z>.95);
        const FVector Recovered=Fixture->WalkDeck(FVector(54.,0.,-65.),FVector::ZeroVector,1./60.,99,{},V,212.);
        TestTrue(TEXT("Interrupted deck save below the floor recovers onto actual support"),Recovered.Z>=174. && Recovered.Z<177.);
        Fixture->StopWalking();
        const FVector N=SurveySystem::LocalCm(ESurveyBody::Meridian,*Start).GetSafeNormal();
        const FVector Under=SurveySystem::WorldCm(ESurveyBody::Meridian,N*(SurveyTerrain::GroundRadius(N)-120.));
        const FVector Above=Fixture->Walk(ESurveyBody::Meridian,Under,FVector::ZeroVector,false,1./60.,V);
        FHitResult Surface;
        FCollisionQueryParams SurfaceQuery(SCENE_QUERY_STAT(RecoveredBootSupport),false,Fixture);
        const bool OnApron=World->LineTraceSingleByChannel(Surface,Above+N*20.,Under,ECC_GameTraceChannel1,SurfaceQuery) &&
            !Surface.bStartPenetrating && Surface.ImpactNormal.Dot(N)>.65;
        const FVector Support=OnApron?Surface.ImpactPoint:Under+N*120.;
        const double RecoveredEye=(Above-Support).Dot(N);
        AddInfo(FString::Printf(TEXT("Restored walker support %s, eye %.2f cm, horizontal shift %.2f cm"),
            *GetNameSafe(Surface.GetComponent()),RecoveredEye,FVector::VectorPlaneProject(Above-Under,N).Size()));
        TestTrue(TEXT("A missed ground contact recovers above the terrain on the same radial"),
            RecoveredEye>=172. && RecoveredEye<=182. && FVector::VectorPlaneProject(Above-Under,N).Size()<4.);
        Fixture->StopWalking();
        Fixture->Destroy();
    });
    for(bool Sprint:{false,true})
    {
        const auto Direction=MakeShared<FVector>();
        const auto Liftoff=MakeShared<FVector>();
        const auto Approach=MakeShared<double>(0.);
        After(.50f,[=]{
            Key(EKeys::W,true);
            if(Sprint)Key(EKeys::LeftShift,true);
        });
        After(1.25f,[=]{
            *Direction=FVector::VectorPlaneProject(P->Heading,*Up).GetSafeNormal();
            *Approach=Body->GetPhysicsLinearVelocity().Dot(*Direction);
            Key(EKeys::SpaceBar,true);
        });
        FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FUntilCommand>([=]{
            return !Ship->BootSupported() && Body->GetPhysicsLinearVelocity().Dot(*Up)>100.;
        },3.f));
        After(.01f,[=,this]{
            const double Launch=Body->GetPhysicsLinearVelocity().Dot(*Direction);
            TestTrue(TEXT("The airborne capsule retains its measured approach speed"),
                *Approach>(Sprint?280.:100.) && FMath::IsNearlyEqual(Launch,*Approach,*Approach*.12));
            *Liftoff=P->GetActorLocation();
            Key(EKeys::SpaceBar,false);Key(EKeys::W,false);
            if(Sprint)Key(EKeys::LeftShift,false);
        });
        FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FUntilCommand>([=]{
            return Ship->BootSupported() && FMath::Abs(Body->GetPhysicsLinearVelocity().Dot(*Up))<25.;
        },4.f));
        After(.01f,[=,this]{
            const double Distance=(P->GetActorLocation()-*Liftoff).Dot(*Direction);
            AddInfo(FString::Printf(TEXT("%s jump: approach %.1f cm/s, forward travel %.1f cm"),
                Sprint?TEXT("Running"):TEXT("Walking"),*Approach,Distance));
            const double G=SurveyAtmosphere::GravityAtAltitude(SurveyAtmosphere::GetPlanet(0),0.);
            const double FlightTime=2.*1.85/G;
            TestTrue(TEXT("Released boots carry the measured approach speed through the local gravity arc"),
                FMath::IsNearlyEqual(Distance,*Approach*FlightTime,*Approach*FlightTime*.12));
        });
    }
    return true;
}
#endif

