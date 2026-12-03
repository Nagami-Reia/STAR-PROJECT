#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "../SurveyFieldDistrict.h"
#include "../SurveyScene.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "ProceduralMeshComponent.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGradedStreets,"StarProject.Settlement.FieldRoadJoints",
    EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FGradedStreets::RunTest(const FString&)
{
    UWorld* World=GEngine->GameViewport?GEngine->GameViewport->GetWorld():nullptr;
    if(!TestNotNull(TEXT("Packaged world"),World)) return false;
    auto* Scene=World->GetSubsystem<USurveyScene>();
    const auto Original=Scene->Resident;
    int32 Pairs=0;
    double PeakStepCm=0.;
    for(TActorIterator<ASurveyFieldDistrict> It(World);It;++It)
    {
        auto& District=**It;Scene->ShowBody(District.Planet());
        const FTransform Frame=District.GetActorTransform();
        UProceduralMeshComponent* Road=nullptr;
        TInlineComponentArray<UProceduralMeshComponent*> Geometry(&District);
        for(auto* Part:Geometry) if(Part->GetFName()==TEXT("GradedRoadway")) Road=Part;
        if(!TestNotNull(TEXT("A continuous road serves each field office"),Road)) continue;
        auto Measure=[&](double X,double Y,double& Z)
        {
            FHitResult Hit;
            const FVector P(X*100.,Y*100.,0.);
            const bool Found=World->LineTraceSingleByChannel(Hit,Frame.TransformPosition(P+FVector::UpVector*8000.),
                Frame.TransformPosition(P-FVector::UpVector*8000.),ECC_GameTraceChannel1,
                FCollisionQueryParams(SCENE_QUERY_STAT(SurveyGradedRoad),true));
            if(Found && Hit.GetComponent()==Road)
            { Z=Frame.InverseTransformPosition(Hit.ImpactPoint).Z;return true; }
            // Roofed streets also have an overhead hit. Query the paving component itself.
            if(Road->LineTraceComponent(Hit,Frame.TransformPosition(P+FVector::UpVector*8000.),
                Frame.TransformPosition(P-FVector::UpVector*8000.),FCollisionQueryParams(SCENE_QUERY_STAT(SurveyRoadUnderRoof),true)))
            { Z=Frame.InverseTransformPosition(Hit.ImpactPoint).Z;return true; }
            return false;
        };
        for(double X:{20.5,26.5,32.5,38.5,44.5,50.5,53.7,56.0,68.,80.,92.,104.,116.,128.,140.})
        {
            const double Y=X<60.?-.36:12.+.056*(X-65.);
            double ZA=0.,ZB=0.;
            const bool Continuous=Measure(X-.01,Y,ZA) && Measure(X+.01,Y,ZB);
            TestTrue(FString::Printf(TEXT("%d field road has support on both sides of %.1f m"),int(District.Planet()),X),Continuous);
            if(Continuous)
            {
                const double Step=FMath::Abs(ZB-ZA);++Pairs;PeakStepCm=FMath::Max(PeakStepCm,Step);
                TestTrue(TEXT("Two centimetres of travel cannot produce a one centimetre vertical step"),Step<1.);
            }
        }
    }
    Scene->ShowBody(Original);
    TestEqual(TEXT("Every field route was traced"),Pairs,45);
    AddInfo(FString::Printf(TEXT("%d pairs along three routes, maximum vertical change over 2 cm %.5f cm"),Pairs,PeakStepCm));
    return true;
}
#endif
