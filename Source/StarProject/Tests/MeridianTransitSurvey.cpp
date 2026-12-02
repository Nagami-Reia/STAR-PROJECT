#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "../SurveyPort.h"
#include "../SurveyMode.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "GameFramework/HUD.h"
#include "InputKeyEventArgs.h"
#include "UnrealClient.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMeridianTransitSurvey,"StarProject.Settlement.MeridianTransitSurvey",
    EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FMeridianTransitSurvey::RunTest(const FString&)
{
    auto* World=GEngine->GameViewport->GetWorld();
    auto* Port=*TActorIterator<ASurveyPort>(World);
    const auto Basis=Port->GetActorTransform();
    auto WorldAt=[=](FVector P){return Basis.TransformPosition(P*100.);};
    int Express=0,Metro=0,Leaves=0;
    for(auto* C:TInlineComponentArray<UStaticMeshComponent*>(Port)){
        if(!C->GetStaticMesh())continue;
        const FName N=C->GetStaticMesh()->GetFName();
        if(N==TEXT("SM_ExpressCoach"))++Express;
        if(N==TEXT("SM_DistrictCoach"))++Metro;
        if(N==TEXT("SM_SlidingLeaf"))++Leaves;
    }
    TestEqual(TEXT("Express coach"),Express,1);
    TestEqual(TEXT("District coaches"),Metro,5);
    TestEqual(TEXT("Twelve pairs of platform leaves and twelve pairs of train leaves"),Leaves,48);
    for(const FName N:{FName("JadePlatforms"),FName("IrisPlatforms"),FName("BoardingSills")}){
        auto* Batch=CastChecked<UHierarchicalInstancedStaticMeshComponent>(Port->GetDefaultSubobjectByName(N));
        TestEqual(*N.ToString(),Batch->GetInstanceCount(),N==TEXT("BoardingSills")?12:6);
    }
    const auto* Glazing=CastChecked<UProceduralMeshComponent>(Port->GetDefaultSubobjectByName(TEXT("ContinuousGlazing")));
    TestEqual(TEXT("Continuous track glazing uses the observation glass"),GetNameSafe(Glazing->GetMaterial(0)),FString(TEXT("M_CurtainGlass")));
    TArray<FVector> GlassBays,ShieldBays;
    for(auto* Batch:TInlineComponentArray<UHierarchicalInstancedStaticMeshComponent*>(Port)){
        const FName ModelName=GetFNameSafe(Batch->GetStaticMesh());
        if(Batch->GetInstanceCount()==0)continue;
        const bool Shield=ModelName==TEXT("SM_TransitBore");
        if(Shield || ModelName==TEXT("SM_ExpressThroat") || ModelName==TEXT("SM_DistrictThroat")){
            const int Slot=Batch->GetMaterialIndex(TEXT("LineLight"));
            TestTrue(TEXT("Every solid track shield has violet strips"),Slot>=0 && GetNameSafe(Batch->GetMaterial(Slot))==TEXT("M_Iris"));
        }
        if(!Shield && ModelName!=TEXT("SM_TransitViaduct"))continue;
        for(int I=0;I<Batch->GetInstanceCount();++I){
            FTransform Bay;
            Batch->GetInstanceTransform(I,Bay);
            (Shield?ShieldBays:GlassBays).Add(Bay.GetLocation()/100.);
        }
    }
    TArray<FVector> Ends;
    auto CheckCover=[&](const TArray<FVector>& Path){
        Ends.Append({Path[0],Path.Last()});
        auto HasBay=[](const TArray<FVector>& Bays,FVector P){
            return Bays.ContainsByPredicate([&](FVector C){return FVector::DistSquared(C,P)<FMath::Square(7.);});
        };
        TestTrue(TEXT("Both station approaches have solid shields"),
            HasBay(ShieldBays,Path[0]+(Path[1]-Path[0]).GetSafeNormal()*70.) &&
            HasBay(ShieldBays,Path.Last()+(Path.Last(1)-Path.Last()).GetSafeNormal()*70.));
        for(int Part=1;Part<=3;++Part)
            TestTrue(TEXT("Open line uses observation bays"),HasBay(GlassBays,Path[(Path.Num()-1)*Part/4]));
    };
    auto Gate=[=](FVector Track,FVector Side){
        FHitResult Hit;
        Track+=FVector::CrossProduct(Side,FVector::UpVector)*.26;
        return World->LineTraceSingleByChannel(Hit,WorldAt(Track+Side*3.+FVector(0,0,1.43)),
            WorldAt(Track+Side*1.98+FVector(0,0,1.43)),ECC_GameTraceChannel1);
    };
    auto Sill=[&](FVector Track,FVector Side){
        const FVector Edge=Track+Side*2.21;
        FHitResult Hit;
        const bool HitDeck=World->LineTraceSingleByChannel(Hit,WorldAt(Edge+FVector(0,0,.50)),
            WorldAt(Edge-FVector(0,0,.6)),ECC_GameTraceChannel1);
        TestTrue(TEXT("Load-bearing boarding sill meets the 16 cm carriage floor"),HitDeck &&
            FMath::Abs(Basis.InverseTransformPosition(Hit.ImpactPoint).Z/100.-Track.Z-.16)<.025);
    };
    for(int Line=0;Line<5;++Line){
        const FName Net(*FString::Printf(TEXT("Metro%d"),Line));
        int A=INDEX_NONE,B=INDEX_NONE;
        for(int I=0;I<Port->Stops().Num();++I){
            if(Port->Stops()[I].Network!=Net)continue;
            if(A<0)A=I;else B=I;
        }
        if(A<0 || B<0){AddError(TEXT("Missing track endpoint"));return false;}
        if(!Port->MetroAt(A))Swap(A,B);
        auto Path=Port->MetroPath(A,B);
        CheckCover(Path);
        Sill(Path[0],FVector::ForwardVector);
        Sill(Path.Last(),FVector::ForwardVector);
        TestFalse(TEXT("Only the occupied station unlocks"),Gate(Path[0],FVector::ForwardVector));
        TestTrue(TEXT("Empty station is screened"),Gate(Path.Last(),FVector::ForwardVector));
        auto Eye=Port->MetroPassengerEye(A);
        Port->RequestMetro(A);
        Port->AdvanceMetroServices(.6);
        TestTrue(TEXT("Door closure precedes movement"),Port->MetroPassengerEye(A).Equals(Eye,.1));
        Port->AdvanceMetroServices(8.);
        TestTrue(TEXT("Origin screen locks while the train is underway"),Gate(Path[0],FVector::ForwardVector));
        Port->AdvanceMetroServices(180.);
        TestTrue(TEXT("Doors swap sides of the line at arrival"),Port->MetroAt(B) && !Gate(Path.Last(),FVector::ForwardVector));
        Port->RequestMetro(B);
        Port->AdvanceMetroServices(180.);
    }
    const FVector Airport=Port->RailPoint(0),Civic=Port->RailPoint(Port->Spans);
    TArray<FVector> ExpressPath;
    for(int I=0;I<=Port->Spans;++I)ExpressPath.Add(Port->RailPoint(I));
    CheckCover(ExpressPath);
    for(FVector Bay:ShieldBays){
        // The longest throat is 45 m; beyond the next 125 m every route is glazed.
        if(!Ends.ContainsByPredicate([&](FVector P){return FVector::DistSquared(Bay,P)<=FMath::Square(170.01);})){
            AddError(FString::Printf(TEXT("Opaque shield in open line at %s"),*Bay.ToString()));
            break;
        }
    }
    Sill(Airport,FVector::RightVector);
    Sill(Civic,FVector::RightVector);
    TestEqual(TEXT("Airport gate follows the express"),Gate(Airport,FVector::RightVector),Port->CityBound());
    TestEqual(TEXT("Civic gate follows the express"),Gate(Civic,FVector::RightVector),!Port->CityBound());
    FString Dir;
    if(!FParse::Value(FCommandLine::Get(),TEXT("TransitViews="),Dir))return true;
    IFileManager::Get().MakeDirectory(*Dir,true);
    auto* PC=World->GetFirstPlayerController();
    auto* Cam=World->SpawnActor<ACameraActor>();
    auto* Old=PC->GetViewTarget();
    const bool HUD=PC->GetHUD()->bShowHUD;
    PC->GetHUD()->bShowHUD=false;
    Cam->GetCameraComponent()->SetFieldOfView(80.);
    Cam->GetCameraComponent()->bConstrainAspectRatio=false;
    PC->SetViewTarget(Cam);
    auto After=[](float Dt,TFunction<void()> Fn){
        FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FDelayedFunctionLatentCommand>(MoveTemp(Fn),Dt));
    };
    auto Shot=[&](const TCHAR* Name,FVector Eye,FVector Aim){
        const FString File=Dir/(FString(Name)+TEXT(".png"));
        After(.12f,[=]{Cam->SetActorLocationAndRotation(WorldAt(Eye),
            FRotationMatrix::MakeFromXZ(Basis.TransformVectorNoScale(Aim-Eye),Basis.GetUnitAxis(EAxis::Z)).Rotator());});
        After(1.6f,[=]{FScreenshotRequest::RequestScreenshot(File,false,false);});
        After(.35f,[=,this]{TestTrue(*File,IFileManager::Get().FileSize(*File)>5000);});
    };
    Shot(TEXT("01-terminal"),Airport+FVector(-10.8,6.65,1.46),Airport+FVector(3.,2.6,1.70));
    Shot(TEXT("02-boarding"),Airport+FVector(-2.95,5.50,1.39),Airport+FVector(.05,1.12,1.37));
    Shot(TEXT("03-saloon"),Airport+FVector(-1.25,-.38,1.7),Airport+FVector(7.48,.12,1.48));
    Shot(TEXT("04-exterior"),Airport+FVector(-11.35,.72,1.53),Airport+FVector(-4.80,.03,1.28));
    const FVector Mouth=FMath::Lerp(Port->RailPoint(0),Port->RailPoint(1),.52);
    Shot(TEXT("05-guideway"),Mouth+FVector(0,0,1.7),Port->RailPoint(1)+FVector(0,0,1.75));
    const FVector Mid=Port->RailPoint(Port->Spans/2);
    Shot(TEXT("06-glass-guideway"),Mid+FVector(0,0,1.75),Port->RailPoint(Port->Spans/2+1)+FVector(0,16,3.));
    Shot(TEXT("07-civic"),Civic+FVector(11.,6.45,1.42),Civic+FVector(-3.4,2.64,1.68));
    const int West=Port->Stops().IndexOfByPredicate([](const auto& S){return S.Network==TEXT("Metro0") && S.Label==TEXT("Civic Central");});
    const FVector CityTrack=Port->Stops()[West].Local-FVector(4,0,0);
    Shot(TEXT("08-district"),CityTrack+FVector(4.8,-8.35,1.53),CityTrack+FVector(1.35,.15,1.36));
    // Board through the production T interaction and look through the glass after leaving the station shield.
    auto* Pawn=CastChecked<ASurveyPawn>(PC->GetPawn());
    const FVector Original=Pawn->GetActorLocation();
    const bool FromCity=Port->CityBound();
    const float Rate=Port->CustomTimeDilation;
    const FString RideView=Dir/TEXT("09-in-transit.png");
    After(.15f,[=]{
        Pawn->SetActorLocation(Port->StationExit(FromCity));
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::T,IE_Pressed,1.f));
        Port->CustomTimeDilation=5.f;
        Cam->AttachToComponent(CastChecked<USceneComponent>(Port->GetDefaultSubobjectByName(TEXT("ExpressCar"))),
            FAttachmentTransformRules::KeepRelativeTransform);
        Cam->GetRootComponent()->SetRelativeLocationAndRotation(FVector(FromCity?180.:-180.,-32.,173.),
            FRotator(0,FromCity?202.:22.,0));
    });
    After(.20f,[=,this]{
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::T,IE_Released,0.f));
        TestTrue(TEXT("Express passenger boards through T"),Pawn->IsOnExpress());
    });
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FFunctionLatentCommand>([=]{
        const FVector Local=Basis.InverseTransformPosition(Port->PassengerEye())/100.;
        if(Port->IsMoving() && FVector::Dist(Local,FromCity?Civic:Airport)<500.)return false;
        Port->CustomTimeDilation=1.f;
        FScreenshotRequest::RequestScreenshot(RideView,false,false);
        return true;
    }));
    After(.4f,[=,this]{TestTrue(TEXT("Captured moving express"),IFileManager::Get().FileSize(*RideView)>5000 && Pawn->IsOnExpress());
        Port->CustomTimeDilation=50.f;});
    After(2.6f,[=,this]{
        TestTrue(TEXT("Express passenger leaves onto the opposite platform"),!Pawn->IsOnExpress() &&
            Port->CityBound()!=FromCity && FVector::Dist(Pawn->GetActorLocation(),Port->StationExit(!FromCity))<110.);
        Port->CustomTimeDilation=Rate;
        Pawn->SetActorLocation(Original);
    });
    After(.1f,[=]{PC->SetViewTarget(Old);PC->GetHUD()->bShowHUD=HUD;Cam->Destroy();});
    return true;
}
#endif
