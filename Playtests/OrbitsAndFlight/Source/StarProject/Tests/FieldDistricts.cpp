#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "../SurveyFieldDistrict.h"
#include "../SurveyTerrain.h"
#include "../SurveyScene.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFieldDistricts,"StarProject.Settlement.ThreeFieldInvestigations",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FFieldDistricts::RunTest(const FString&)
{
    UWorld* World=GEngine->GameViewport?GEngine->GameViewport->GetWorld():nullptr;
    if(!TestNotNull(TEXT("Packaged survey game"),World)) return false;
    auto* Journal=NewObject<USurveyJournal>();
    Journal->Version=USurveyJournal::CurrentVersion;
    Journal->Generation=1;
    auto* Scene=World->GetSubsystem<USurveyScene>();
    const auto OriginalBody=Scene->Resident;
    int32 Count=0;
    for(TActorIterator<ASurveyFieldDistrict> It(World); It; ++It)
    {
        auto& District=**It;
        const ESurveyBody Body=District.Planet();
        Scene->ShowBody(Body);
        const FString Site=ASurveyFieldDistrict::Copy(Body,TEXT("City")).ToString();
        auto Point=[&](double E,double N,double Height)
        {
            const FVector Ground=District.GetActorTransform().TransformPosition(FVector(E,N,0.)*100.);
            const FVector Up=SurveySystem::LocalCm(Body,Ground,World).GetSafeNormal();
            return SurveySystem::WorldCm(Body,Up*(SurveyTerrain::GroundRadius(Up,Body)+100.*Height),World);
        };
        auto Sight=[&](double X,FFieldObservation& Sample)
        {
            const double EndHeight=Body==ESurveyBody::Rime?.12:.72;
            for(double Y=21.; Y<30.; Y+=.5)
            {
                FHitResult Hit;
                if(World->LineTraceSingleByChannel(Hit,Point(X,Y,1.68),Point(X,Y+5.0,EndHeight),ECC_GameTraceChannel1,
                    FCollisionQueryParams(SCENE_QUERY_STAT(SurveyTestExposure),true)) && District.ReadExposure(Hit,Sample)) return true;
            }
            return false;
        };
        for(double X : {18.,32.,46.,56.,59.,63.})
        {
            FHitResult Wall;
            TestFalse(Site+TEXT(" public street and office doors have a clear walking lane"),
                World->LineTraceSingleByChannel(Wall,Point(X,0.,1.34),Point(X+2.1,0.,1.34),ECC_GameTraceChannel1));
        }
        TestTrue(Site+TEXT(" city pad, office and mining district occupy separate places"),
            FVector::Dist(District.PadPoint(),District.ServicePoint())>6000. &&
            FVector::Dist(District.FieldWaypoint(),District.ServicePoint())>8500.);
        FFieldInvestigation File;
        File.Body=Body;
        FFieldObservation A,B;
        if(!TestTrue(Site+TEXT(" visible field face yields an observation"),Sight(Body==ESurveyBody::Cinder?161.:152.,A))) continue;
        if(Body==ESurveyBody::Rime)
        {
            const FVector Contact=A.Site.Resolve(World);
            const FVector North=District.GetActorTransform().GetUnitAxis(EAxis::Y);
            const FVector Up=SurveySystem::LocalCm(Body,Contact,World).GetSafeNormal();
            auto CheckFix=[&](const TCHAR* Name,const FVector& Start,const FVector& End,bool bExpected)
            {
                FHitResult Hit;
                FFieldObservation Measured;
                const bool bHit=World->LineTraceSingleByChannel(Hit,Start,End,ECC_GameTraceChannel1,
                    FCollisionQueryParams(SCENE_QUERY_STAT(SurveyContactAim),true));
                if(TestTrue(FString(Name)+TEXT(" reaches the district mesh"),bHit && Hit.GetActor()==&District))
                    TestEqual(Name,District.ReadExposure(Hit,Measured),bExpected);
            };
            const FVector Ice=Contact+Up*24.;
            const FVector HighIce=Contact+Up*100.;
            CheckFix(TEXT("Ice immediately above the contact can be mapped"),Ice-North*180.,Ice+North*60.,true);
            CheckFix(TEXT("Aiming a metre above the contact does not record it"),HighIce-North*180.,HighIce+North*60.,false);
            const FVector NearBed=Contact-North*18.;
            const FVector FarBed=Contact-North*95.;
            CheckFix(TEXT("Bedrock immediately beside the ice can be mapped"),NearBed+Up*95.,NearBed-Up*45.,true);
            CheckFix(TEXT("The open apron does not generate an ice contact"),FarBed+Up*95.,FarBed-Up*45.,false);
        }
        TestTrue(Site+TEXT(" first sighting survives a prior field visit"),File.Record(A) && !File.bAccepted);
        TestFalse(Site+TEXT(" one point cannot be duplicated"),File.Record(A));
        if(Body!=ESurveyBody::Cinder)
        {
            if(!TestTrue(Site+TEXT(" second world-space face can be sighted"),Sight(173.,B))) continue;
            TestTrue(Site+TEXT(" independent reading completes the evidence"),File.Record(B));
        }
        const EFieldFinding Answer=Body==ESurveyBody::Ferrum?EFieldFinding::ProspectB:
            Body==ESurveyBody::Rime?EFieldFinding::MappedContact:EFieldFinding::SmoothFlowFirst;
        TestTrue(Site+TEXT(" evidence exists before acceptance"),File.EvidenceComplete());
        TestFalse(Site+TEXT(" office commission is needed to file"),File.File(Answer));
        File.bAccepted=true;
        TestFalse(Site+TEXT(" an unsupported conclusion leaves the observations in place"),File.File(EFieldFinding::RidgedFlowFirst));
        if(Body==ESurveyBody::Ferrum)
            TestTrue(Site+TEXT(" east bench has higher measured iron"),A.IronMassPercent==32.4 && B.IronMassPercent==58.7 &&
                !File.File(EFieldFinding::ProspectA));
        if(Body==ESurveyBody::Rime)
            TestTrue(Site+TEXT(" two mapped points span the visible contact"),File.ContactDistanceM()>20. && File.ContactDistanceM()<24.);
        TestTrue(Site+TEXT(" supported finding enters the atlas once"),File.File(Answer) && File.Valid() && !File.File(Answer));
        Journal->Investigations.Add(File);
        ++Count;
    }
    Scene->ShowBody(OriginalBody);
    TestEqual(TEXT("Three new field offices and three different investigations"),Count,3);
    TArray<uint8> Bytes;
    if(TestTrue(TEXT("Serialize the filed evidence"),Journal->Valid() && UGameplayStatics::SaveGameToMemory(Journal,Bytes)))
    {
        auto* Loaded=Cast<USurveyJournal>(UGameplayStatics::LoadGameFromMemory(Bytes));
        TestTrue(TEXT("All actual field positions, readings and findings survive serialization"),
            Loaded && Loaded->Investigations.Num()==3 && Loaded->Valid() && Loaded->Investigations[0].IsFiled());
    }
    return true;
}
#endif
