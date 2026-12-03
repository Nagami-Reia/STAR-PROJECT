#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "../CivilShiftCrew.h"
#include "../SurveyPort.h"
#include "../SurveyScene.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/StaticMesh.h"
#include "PhysicsEngine/BodySetup.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "ProceduralMeshComponent.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCivicPromenadeReview,"StarProject.Settlement.CivicPromenadeAndServiceCourt",
    EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FCivicPromenadeReview::RunTest(const FString&)
{
    auto* W=GEngine->GameViewport?GEngine->GameViewport->GetWorld():nullptr;
    if(!TestNotNull(TEXT("Packaged world"),W)) return false;
    TActorIterator<ASurveyPort> Ports(W);
    if(!TestTrue(TEXT("Resident port"),bool(Ports))) return false;
    auto& Port=**Ports;const FTransform Frame=Port.GetActorTransform();
    auto* Scene=W->GetSubsystem<USurveyScene>();const auto Previous=Scene->Resident;
    Scene->ShowBody(ESurveyBody::Meridian);
    int32 Hits=0;
    for(const double X:{-220.,-39.,58.,121.})
        for(const double N:{-77.,-21.,19.,73.})
        {
            // Query the street itself, including ground under the depot roof and car.
            const FVector A=Frame.TransformPosition(FVector(ASurveyPort::CityStation+X,N,550.)*100.);
            const FVector B=Frame.TransformPosition(FVector(ASurveyPort::CityStation+X,N,-550.)*100.);
            FHitResult Hit;bool Found=false;
            for(auto* Part:Port.GetComponentsByTag(UProceduralMeshComponent::StaticClass(),TEXT("CivicPromenade")))
                if(CastChecked<UProceduralMeshComponent>(Part)->LineTraceComponent(Hit,A,B,
                    FCollisionQueryParams(SCENE_QUERY_STAT(SurveyCivicPaving),true))) {Found=true;break;}
            Hits+=Found?1:0;
        }
    TestEqual(TEXT("Both footways, road and forecourt reach every surveyed cross section"),Hits,16);
    const auto Props=Port.GetComponentsByTag(UStaticMeshComponent::StaticClass(),TEXT("StreetFurnishing"));
    TestTrue(TEXT("Street shelters, work sites and memorial are physically present"),Props.Num()>=6);
    TInlineComponentArray<UCivilShiftCrew*> Shifts(&Port);
    TestTrue(TEXT("Public couriers, counter staff, repair crew and lamp keeper work the two public routes"),Shifts.Num()>=7);
    const auto Counters=Port.GetComponentsByTag(UStaticMeshComponent::StaticClass(),TEXT("PublicCounter"));
    TestEqual(TEXT("The airport and three station frontages install their own public counter"),Counters.Num(),4);
    TSet<FName> Workshops;
    for(const auto* Component:Counters)
    {
        const auto* Mesh=CastChecked<UStaticMeshComponent>(Component);
        if(Mesh->GetStaticMesh()) Workshops.Add(Mesh->GetStaticMesh()->GetFName());
        TestTrue(TEXT("The service counter body has physical collision"),Mesh->GetCollisionEnabled()!=ECollisionEnabled::NoCollision);
    }
    TestEqual(TEXT("A scale desk and a lock shop have separately modelled bodies"),Workshops.Num(),2);
    const auto Frontages=Port.GetComponentsByTag(UStaticMeshComponent::StaticClass(),TEXT("OccupiedFrontage"));
    TSet<FName> Types;
    for(auto* Item:Frontages)
    {
        auto* Surface=CastChecked<UStaticMeshComponent>(Item);
        if(Surface->GetStaticMesh())Types.Add(Surface->GetStaticMesh()->GetFName());
        if(Surface->GetStaticMesh() && Surface->GetStaticMesh()->GetFName()==TEXT("FreightArcade"))
        {
            const auto& Base=Surface->GetComponentTransform();
            FCollisionQueryParams Query(SCENE_QUERY_STAT(PublicArcadePassage),false);
            if(auto* PC=W->GetFirstPlayerController())Query.AddIgnoredActor(PC->GetPawn());
            const auto Capsule=FCollisionShape::MakeCapsule(28.,78.);
            const FQuat Body=Base.GetRotation();FHitResult Hit;
            const bool Obstructed=W->SweepSingleByChannel(Hit,Base.TransformPosition(FVector(0.,-520.,126.)),
                Base.TransformPosition(FVector(0.,338.,126.)),Body,ECC_GameTraceChannel1,Capsule,Query);
            if(Obstructed)AddInfo(FString::Printf(TEXT("Arcade at %s struck %s on %s"),
                *Surface->GetRelativeLocation().ToCompactString(),*GetNameSafe(Hit.GetComponent()),*GetNameSafe(Hit.GetActor())));
            TestFalse(TEXT("An upright visitor can cross the central bay from the real public footway"),Obstructed);
            const bool Column=Surface->SweepComponent(Hit,Base.TransformPosition(FVector(246.,-510.,130.)),
                Base.TransformPosition(FVector(246.,0.,130.)),Body,Capsule,false);
            TestTrue(TEXT("Its neighbouring stone column stops the same capsule"),Column);
        }
        TestTrue(TEXT("Municipal frontage keeps all three installed LODs and its walkable hulls"),
            Surface->GetStaticMesh() && Surface->GetStaticMesh()->GetNumLODs()==3 &&
            Surface->GetCollisionResponseToChannel(ECC_GameTraceChannel1)==ECR_Block);
    }
    TestEqual(TEXT("Two courts and the opposite street have eight lower-floor buildings"),Frontages.Num(),8);
    TestEqual(TEXT("Parcels, the pump yard and the arcade have distinct construction"),Types.Num(),3);
    Scene->ShowBody(Previous);
    AddInfo(FString::Printf(TEXT("%d pavement contacts, %d installed street props, %d civilian work assignments"),Hits,Props.Num(),Shifts.Num()));
    return true;
}
#endif
