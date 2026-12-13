#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "../SurveyRegolith.h"
#include "../SurveyScene.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRegolithMotion,"StarProject.Physics.LooseSurfaceGrains",
    EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FRegolithMotion::RunTest(const FString&)
{
    FSurveyGrain Vacuum;
    Vacuum.P=FVector(0.,0.,1.);Vacuum.V=FVector(2.,0.,2.);
    FSurveyGrain Cinder=Vacuum,Meridian=Vacuum;
    const FVector Wind(0.,12.,0.);
    constexpr double Duration=.6,Gravity=3.37;
    const FVector Analytic=Vacuum.P+Vacuum.V*Duration-FVector::UpVector*(.5*Gravity*Duration*Duration);
    Vacuum.Advance(Gravity,0.,Wind,Duration);
    Cinder.Advance(Gravity,.0017,Wind,Duration);
    Meridian.Advance(Gravity,.570,Wind,Duration);
    const double ThinError=FVector::Dist(Cinder.P,Analytic);
    TestTrue(TEXT("Vacuum follows the exact parabola"),FVector::Dist(Vacuum.P,Analytic)<1.e-9);
    TestTrue(TEXT("Cinder grains follow a near-ballistic arc"),ThinError<.002);
    TestTrue(TEXT("Dense gas carries more dust crosswind"),Meridian.P.Y>150.*Cinder.P.Y && Meridian.P.Y>.10);
    FSurveyGrain Falling;
    Falling.P=FVector(0.,0.,.20);Falling.V=FVector(1.,0.,-2.);
    bool Bounced=false,Moving=true;
    for(int I=0;I<720 && Moving;++I)
    {
        const FVector Old=Falling.V;
        Moving=Falling.Advance(Gravity,0.,FVector::ZeroVector,1./180.);
        if(!Bounced && Old.Z<0. && Falling.V.Z>0.)
        {
            Bounced=true;
            TestTrue(TEXT("Ground rebound dissipates normal and tangential energy"),
                Falling.V.Z<=(-Old.Z+Gravity/180.)*.201 && Falling.V.X<.51 && Falling.P.Z>=Falling.RadiusM);
        }
    }
    TestTrue(TEXT("Grains eventually settle onto the ground and stop ticking"),Bounced && !Moving);
    auto* World=GEngine->GameViewport?GEngine->GameViewport->GetWorld():nullptr;
    if(!TestNotNull(TEXT("Packaged world"),World)) return false;
    auto* Scene=World->GetSubsystem<USurveyScene>();
    const auto Previous=Scene->Resident;
    const auto Body=ESurveyBody::Cinder;
    Scene->ShowBody(Body);
    auto* Host=World->SpawnActor<AActor>();
    auto* Chips=NewObject<USurveyRegolith>(Host);
    Host->SetRootComponent(Chips);Host->AddInstanceComponent(Chips);Chips->RegisterComponent();
    const FVector Point(134.,-214.,400.);
    Chips->Disturb(Body,Point,FVector::UpVector,2.4,.0017,Wind,Gravity);
    Chips->LeavePrint(Body,Point,FVector::ForwardVector,FVector::UpVector,2.);
    Chips->LeavePrint(Body,Point+FVector(200.,0.,0.),FVector::ForwardVector,FVector::UpVector,4.,true);
    TestEqual(TEXT("Two independent ground impressions"),Chips->PrintCount(),2);
    FTransform Initial,Later;
    const bool Visible=Chips->GetInstanceTransform(0,Initial,true);
    Chips->TickComponent(.06f,LEVELTICK_All,nullptr);
    TestTrue(TEXT("Disturbing soil creates visible moving pieces of the local rock"),
        Visible && Chips->GetInstanceTransform(0,Later,true) && Chips->MovingGrains()>=8 &&
        Chips->GetMaterial(0) && Later.GetLocation().Z>Initial.GetLocation().Z);
    Scene->ShowBody(ESurveyBody::Meridian);
    Chips->TickComponent(.01f,LEVELTICK_All,nullptr);
    TestTrue(TEXT("Grains clear on departure from their own world"),Chips->GetInstanceCount()==0 && !Chips->IsComponentTickEnabled());
    TestEqual(TEXT("Ground impressions clear on departure"),Chips->PrintCount(),0);
    Host->Destroy();Scene->ShowBody(Previous);
    AddInfo(FString::Printf(TEXT("After 0.6 s in a 12 m/s crosswind Cinder displacement from vacuum %.3f mm, dense-air lateral drift %.4f m"),ThinError*1000.,Meridian.P.Y));
    return true;
}
#endif
