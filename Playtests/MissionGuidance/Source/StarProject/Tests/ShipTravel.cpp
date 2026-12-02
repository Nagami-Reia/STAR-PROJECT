#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "../SurveyShip.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "Misc/FileHelper.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShipTravel,"StarProject.Flight.UndercarriageTravel",
    EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FShipTravel::RunTest(const FString&)
{
    auto* World=GEngine->GameViewport?GEngine->GameViewport->GetWorld():nullptr;
    if(!TestNotNull(TEXT("Native flight world"),World))return false;
    TActorIterator<ASurveyShip> It(World);
    if(!It)return false;
    auto* Ship=*It;
    auto& Rig=Ship->Hardware;
    const double Gear=Rig.Gear,Stair=Rig.Stair;
    const bool Down=Rig.bGearDown;
    TArray<UStaticMeshComponent*> Parts;
    for(const TCHAR* Name:{TEXT("NosePort"),TEXT("NoseStarboard"),TEXT("AftPort"),TEXT("AftStarboard")})
        for(const TCHAR* Part:{TEXT("Leg"),TEXT("Shoe"),TEXT("Pad")})
            Parts.Add(Cast<UStaticMeshComponent>(Ship->GetDefaultSubobjectByName(FName(*(FString(Name)+Part)))));
    for(const TCHAR* Name:{TEXT("UpperStair"),TEXT("LowerStair"),TEXT("UpperStairRail"),TEXT("LowerStairRail")})
        Parts.Add(Cast<UStaticMeshComponent>(Ship->GetDefaultSubobjectByName(Name)));
    for(auto* Part:Parts)if(!TestTrue(TEXT("Moving mesh is installed"),Part && Part->GetStaticMesh()))return false;
    const FTransform Hull=Ship->GetActorTransform();
    FString Csv=TEXT("sample,component,x,y,z,qx,qy,qz,qw\n");
    for(int I=0;I<=200;++I)
    {
        const double Extension=1.-I/200.;
        Rig.Restore(Extension,Extension,true,false);
        for(auto* Part:Parts)
        {
            const FTransform Local=Part->GetComponentTransform().GetRelativeTransform(Hull);
            const FVector V=Local.GetLocation();const FQuat Q=Local.GetRotation();
            Csv+=FString::Printf(TEXT("%d,%s,%.6f,%.6f,%.6f,%.9f,%.9f,%.9f,%.9f\n"),I,*Part->GetStaticMesh()->GetName(),
                V.X,V.Y,V.Z,Q.X,Q.Y,Q.Z,Q.W);
        }
    }
    Rig.Restore(Gear,Stair,Down,false);
    const FString Path=FPaths::ProjectSavedDir()/TEXT("ShipTravel.csv");
    TestTrue(TEXT("Recorded 201 poses of all four legs, feet and boarding stair"),FFileHelper::SaveStringToFile(Csv,*Path));
    return true;
}
#endif
