#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "../SurveyMode.h"
#include "CrewTestDrive.h"
#include "../SurveyTerrain.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/StaticMesh.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "InputKeyEventArgs.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRockLanding,"StarProject.Interaction.RockLanding",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FRockLanding::RunTest(const FString&)
{
    auto* World=GEngine->GameViewport->GetWorld();
    auto* PC=World->GetFirstPlayerController();
    auto* Pawn=CastChecked<ASurveyPawn>(PC->GetPawn());
    ASurveyShip* Ship=nullptr;
    for(TActorIterator<ASurveyShip> It(World);It;++It)
        if(It->GetActorLocation().Equals(Pawn->ShipPosition(),1.)) {Ship=*It;break;}
    if(!TestNotNull(TEXT("Landed vessel is present"),Ship)) return false;
    const FVector Previous=Pawn->GetActorLocation();
    const FTransform PreviousShip=Ship->GetActorTransform();
    // Park a broad instance of the production slab in an isolated patch of terrain.
    const FVector Up=FVector(1,-.32,.1).GetSafeNormal();
    const FVector Base=Up*SurveyTerrain::GroundRadius(Up);
    auto* Rock=World->SpawnActor<AStaticMeshActor>();
    auto* Mesh=Rock->GetStaticMeshComponent();
    Mesh->SetMobility(EComponentMobility::Movable);
    Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Game/Survey/Geology/BrokenSlab")));
    Mesh->SetCollisionProfileName(TEXT("BlockAll"));
    Mesh->SetCollisionResponseToChannel(ECC_GameTraceChannel1,ECR_Block);
    Rock->SetActorTransform(FTransform(FRotationMatrix::MakeFromZ(Up).ToQuat(),Base,FVector(16,16,8)));
    FHitResult Top;
    if(!World->LineTraceSingleByChannel(Top,Base+Up*1500.,Base, ECC_GameTraceChannel1) || Top.GetActor()!=Rock)
        {Rock->Destroy();AddError(TEXT("Cannot find the test slab"));return false;}
    const FVector Surface=Top.ImpactPoint;
    auto Key=[=](FKey K,bool Down){PC->InputKey(FInputKeyEventArgs::CreateSimulated(K,Down?IE_Pressed:IE_Released,Down?1.f:0.f));};
    auto After=[](float Time,TFunction<void()> F){FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FDelayedFunctionLatentCommand>(MoveTemp(F),Time));};
    auto Approach=[=](FVector Start,FVector LandingUp)
    {
        const FVector Along=FVector::VectorPlaneProject(Ship->GetActorForwardVector(),LandingUp).GetSafeNormal();
        const FRotator Level=FRotationMatrix::MakeFromZX(LandingUp,Along).Rotator();
        // Install the same initial attitude a pilot on a level final approach would use.
        Ship->SetActorRotation(Level);
        Pawn->SetActorLocationAndRotation(Start,Level);
        if(!Ship->Hardware.bGearDown) Key(EKeys::G,true);
        Key(EKeys::LeftAlt,true); Key(EKeys::LeftControl,true);
    };
    auto WaitForLanding=[=,this](const TCHAR* Label)
    {
        After(.14f,[=]{Key(EKeys::G,false);});
        FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FUntilCommand>([=]{
            return Ship->Hardware.Gear>.98 && Ship->GearSupported() && Pawn->GetSystemFlight().VelocityMS.Size()<.8;
        },[=,this]{
            AddError(FString::Printf(TEXT("%s landing: gear %.3f, contacts %d, speed %.3f m/s, clearance %.2f m"),
                Label,Ship->Hardware.Gear,Ship->GearSupported(),Pawn->GetSystemFlight().VelocityMS.Size(),Pawn->HullClearanceM()));
            return true;
        },14.f));
        After(.05f,[=,this]{
            Key(EKeys::LeftAlt,false);Key(EKeys::LeftControl,false);
            AddInfo(FString::Printf(TEXT("%s: gear %.3f, contacts %d, speed %.3f m/s, hull clearance %.2f m"),
                Label,Ship->Hardware.Gear,Ship->GearSupported(),Pawn->GetSystemFlight().VelocityMS.Size(),Pawn->HullClearanceM()));
        });
    };
    // Reproduce an overlapping contact at a rock lip, then use normal player input.
    Pawn->SetActorLocation(Surface+Up*115.);
    const auto Takeoff=MakeShared<FVector>();
    const auto WalkFrom=MakeShared<FVector>();
    After(.9,[=,this]{
        TestTrue(TEXT("Recover eye height after intersecting a slab"),Pawn->GetActorLocation().Size()>Surface.Size()+165.);
        *Takeoff=Pawn->GetActorLocation();
        Key(EKeys::SpaceBar,true);
    });
    After(.10,[=,this]{
        Key(EKeys::SpaceBar,false);
        TestTrue(TEXT("Feet stay on the rock through the countermovement"),FMath::Abs((Pawn->GetActorLocation()-*Takeoff).Dot(Up))<5.);
    });
    After(.62,[=,this]{
        const double Rise=(Pawn->GetActorLocation()-*Takeoff).Dot(Up);
        AddInfo(FString::Printf(TEXT("Suited hop from rock %.2f cm above takeoff"),Rise));
        TestTrue(TEXT("A tap launches the walker after the plant"),Rise>35. && Rise<86.);
    });
    // Allow the physical jump and its subsequent contact impulse to settle.
    After(4.5,[=,this]{
        FHitResult Foot;
        const FVector Eye=Pawn->GetActorLocation();
        const bool Hit=World->LineTraceSingleByChannel(Foot,Eye,Eye-Up*240.,ECC_GameTraceChannel1);
        const double Vertical=Hit?FVector::Dist(Eye,Foot.ImpactPoint):0.;
        // A capsule touches an incline off centre. Its vertical eye height includes
        // the extra radius from the sloping support plane.
        const double Cos=Hit?FMath::Max(.30,Foot.ImpactNormal.Dot(Up)):1.;
        const double Standing=175.+29.*(1./Cos-1.);
        AddInfo(FString::Printf(TEXT("Slab support %s, eye height %.2f cm, expected %.2f cm, vertical speed %.2f m/s"),
            *GetNameSafe(Foot.GetActor()),Vertical,Standing,Pawn->GetSystemFlight().VelocityMS.Dot(Up)));
        TestTrue(TEXT("Landed back on the slab"),Hit && Foot.GetActor()==Rock && FMath::Abs(Vertical-Standing)<10. &&
            FMath::Abs(Pawn->GetSystemFlight().VelocityMS.Dot(Up))<.30);
        *WalkFrom=Eye;
        Key(EKeys::W,true);
    });
    auto DistanceWalked=[=]{return FVector::VectorPlaneProject(Pawn->GetActorLocation()-*WalkFrom,Up).Size();};
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FUntilCommand>([=]{return DistanceWalked()>95.;},3.5f));
    After(.03,[=,this]{
        Key(EKeys::W,false);
        AddInfo(FString::Printf(TEXT("Walk on rock %.2f cm, speed %.2f m/s"),DistanceWalked(),Pawn->GetSystemFlight().VelocityMS.Size()));
        TestTrue(TEXT("Walk on the slab"),DistanceWalked()>90.);
    });
    FCrewTestDrive::Queue(*this,Pawn,true);
    After(.08,[=,this]{TestTrue(TEXT("Board for slab approach"),Pawn->IsFlying());Approach(Surface+Up*700.,Up);});
    WaitForLanding(TEXT("Slab"));
    FCrewTestDrive::Queue(*this,Pawn,false);
    After(.18,[=,this]{TestFalse(TEXT("Leave a ship landed on a raised rock"),Pawn->IsFlying());TestTrue(TEXT("Boots reach the raised slab"),Pawn->GetActorLocation().Size()>Base.Size()+240.);});
    FCrewTestDrive::Queue(*this,Pawn,true);
    After(.08,[=,this]{
        TestTrue(TEXT("Reboard from rock"),Pawn->IsFlying());
        const FVector OriginalUp=PreviousShip.GetLocation().GetSafeNormal();
        Approach(PreviousShip.GetLocation()+OriginalUp*170.,OriginalUp);
    });
    WaitForLanding(TEXT("Apron"));
    FCrewTestDrive::Queue(*this,Pawn,false);
    After(.15,[=]{Rock->Destroy();Pawn->SetActorLocation(Previous);});
    return true;
}
#endif
