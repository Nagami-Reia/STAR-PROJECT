#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "../SurveyShip.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoardingExtensionTest,"StarProject.Crew.TelescopingStairHardware",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FBoardingExtensionTest::RunTest(const FString&)
{
    UWorld* World=GEngine->GameViewport->GetWorld();
    auto* Ship=World->SpawnActor<ASurveyShip>();
    auto Part=[Ship](const TCHAR* Name){return Cast<UInstancedStaticMeshComponent>(Ship->GetDefaultSubobjectByName(Name));};
    auto* Treads=Part(TEXT("CrewExtensionTread"));
    auto* Rail=Part(TEXT("CrewExtensionRail"));
    auto* Shoes=Part(TEXT("CrewExtensionShoe"));
    if(!TestTrue(TEXT("Authored tread, rail and foot modules cooked with the ship"),
        Treads && Rail && Shoes && Treads->GetStaticMesh() && Rail->GetStaticMesh() && Shoes->GetStaticMesh()))
    {Ship->Destroy();return false;}
    FCrewStairExtension Fitted;
    Fitted.Risers=12;
    Fitted.Up=FQuat(FVector::XAxisVector,FMath::DegreesToRadians(24.658)).GetUpVector();
    Fitted.Outward=Fitted.Up.Cross(Fitted.Across);
    Fitted.Bottom=Fitted.Top+Fitted.Outward*(12.*27.5)-Fitted.Up*276.7;
    Ship->Hardware.Restore(1.,0.,true,false);
    Ship->Hardware.SetBoardingExtension(Fitted);
    for(int I=0;I<40;++I) Ship->Hardware.Advance(1./60.);
    TestEqual(TEXT("The extension stays in its cassette while the original flight unfolds"),Treads->GetInstanceCount(),0);
    for(int I=0;I<150;++I) Ship->Hardware.Advance(1./60.);
    TestEqual(TEXT("One rendered landing or tread at every manufactured step"),Treads->GetInstanceCount(),Fitted.Risers);
    double MaxTreadError=0.;
    for(int I=0;I<Fitted.Risers;++I)
    {
        double Error=MAX_dbl;
        for(int J=0;J<Treads->GetInstanceCount();++J)
        {
            FTransform Transform;
            Treads->GetInstanceTransform(J,Transform);
            Error=FMath::Min(Error,FVector::Dist(Transform.GetLocation(),Fitted.Tread(I)));
            TestTrue(TEXT("Rendered tread normals point along local gravity-up"),Transform.GetUnitAxis(EAxis::Z).Dot(Fitted.Up)>.99999);
        }
        MaxTreadError=FMath::Max(MaxTreadError,Error);
    }
    TestTrue(TEXT("Actual render origins coincide with boot contact planes"),MaxTreadError<.01);
    FTransform RailRun;
    Rail->GetInstanceTransform(1,RailRun);
    const FVector HandrailEnd=RailRun.TransformPosition(FVector(0.,0.,100.));
    const double HandError=FVector::Dist(HandrailEnd,Fitted.Rail(Fitted.Risers));
    TestTrue(TEXT("The continuous handrail ends on the same line the glove follows"),HandError<.01);
    TestEqual(TEXT("Both lower stringers terminate in a ground shoe"),Shoes->GetInstanceCount(),2);
    for(int I=0;I<Shoes->GetInstanceCount();++I)
    {
        FTransform Shoe;
        Shoes->GetInstanceTransform(I,Shoe);
        TestTrue(TEXT("Both rubber soles meet the ground transfer plane"),FMath::Abs((Shoe.GetLocation()-Fitted.Bottom).Dot(Fitted.Up))<.01);
    }
    AddInfo(FString::Printf(TEXT("%d surfaces, boot error %.4f cm, handrail error %.4f cm"),Fitted.Risers,MaxTreadError,HandError));
    Ship->Hardware.Board(true);
    Ship->Hardware.SetBoardingExtension(FCrewStairExtension());
    Ship->Hardware.Advance(.15);
    TestTrue(TEXT("A boarding pilot retracts the lower stair progressively"),Treads->GetInstanceCount()>0 && Ship->Hardware.Stair<1.);
    for(int I=0;I<200;++I) Ship->Hardware.Advance(1./60.);
    TestTrue(TEXT("The takeoff interlock only clears after the external flight and shoes are stowed"),
        Ship->Hardware.Stair==0. && Treads->GetInstanceCount()==0 && Shoes->GetInstanceCount()==0);
    Ship->Destroy();
    return true;
}
#endif
