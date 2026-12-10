#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "../SurveyPort.h"
#include "../CivicInterchange.h"
#include "../SurveySettlement.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/SpotLightComponent.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "GameFramework/HUD.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"
#include "UnrealClient.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCivicInteriorFinishes,"StarProject.Settlement.CivicInteriorFinishes",
    EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FCivicInteriorFinishes::RunTest(const FString&)
{
    auto* World=GEngine->GameViewport->GetWorld();
    auto* Port=*TActorIterator<ASurveyPort>(World);
    auto* PC=World->GetFirstPlayerController();
    const FTransform Frame=Port->GetActorTransform();
    auto WorldAt=[=](FVector P){return Frame.TransformPosition(P*100.);};
    auto* Old=PC->GetViewTarget();
    auto* Cam=World->SpawnActor<ACameraActor>();
    Cam->GetCameraComponent()->SetFieldOfView(78.f);
    Cam->GetCameraComponent()->bConstrainAspectRatio=false;
    PC->SetViewTarget(Cam);
    const bool Hud=PC->GetHUD()->bShowHUD;
    PC->GetHUD()->bShowHUD=false;
    auto Restore=[=]{
        PC->SetViewTarget(Old);PC->GetHUD()->bShowHUD=Hud;Cam->Destroy();
    };
    auto At=[=](FVector Eye,FVector Aim){
        Cam->SetActorLocationAndRotation(WorldAt(Eye),FRotationMatrix::MakeFromXZ(
            Frame.TransformVectorNoScale(Aim-Eye),Frame.GetUnitAxis(EAxis::Z)).Rotator());
        PC->PlayerCameraManager->UpdateCamera(.016f);
        Port->RefreshCivicLights();
    };
    const double Share=Port->CivicPanelArea/Port->CivicEnvelopeArea;
    TestTrue(TEXT("A moderate fraction of the civic envelope is opaque"),Share>.25 && Share<.45);
    TestEqual(TEXT("Transit glass retains its own section"),GetNameSafe(Port->Glazing->GetMaterial(0)),FString("M_CurtainGlass"));
    TestEqual(TEXT("Ceramic cladding"),GetNameSafe(Port->Glazing->GetMaterial(2)),FString("M_Porcelain"));
    TestEqual(TEXT("Graphite reveals"),GetNameSafe(Port->Glazing->GetMaterial(3)),FString("M_Graphite"));
    auto Count=[=](FName Name){
        auto* Batch=CastChecked<UHierarchicalInstancedStaticMeshComponent>(Port->GetDefaultSubobjectByName(Name));
        return Batch->GetStaticMesh()?Batch->GetInstanceCount():0;
    };
    TestEqual(TEXT("Every light has a visible manufactured fixture"),Count("CivicSeatBays")+Count("CivicCassettes"),Port->CivicLamps.Num());
    for(FName Name:{FName("CivicSeatBays"),FName("CivicCassettes"),FName("CivicGalleryRibs")}){
        auto* Batch=CastChecked<UHierarchicalInstancedStaticMeshComponent>(Port->GetDefaultSubobjectByName(Name));
        TestTrue(TEXT("Fitted interior assemblies are present"),Batch->GetInstanceCount()>0);
        for(int I=0;I<Batch->GetInstanceCount();++I){
            FTransform T;
            if(!Batch->GetInstanceTransform(I,T) || T.GetUnitAxis(EAxis::Z).Z<.999){
                AddError(FString::Printf(TEXT("Incorrect local up on %s instance %d"),*Name.ToString(),I));break;
            }
        }
    }
    TestEqual(TEXT("Bounded number of working spotlights"),Port->CivicLightPool.Num(),10);
    auto Lit=[&](const FString& Label,FVector Floor,bool Home){
        const FVector Eye=Floor+FVector(0,0,1.72);
        At(Eye,Eye+FVector(1,0,0));
        int Active=0;
        for(int Slot=0;Slot<Port->CivicLightPool.Num();++Slot){
            const auto* Light=Port->CivicLightPool[Slot].Get();
            if(!Light->IsVisible())continue;
            const int Index=Port->ActiveCivicLamps[Slot];
            if(!Port->CivicLamps.IsValidIndex(Index))continue;
            const auto& Source=Port->CivicLamps[Index];
            if(Home && (!Source.Home || FMath::Abs(Floor.Z-Source.Floor)>.05)){
                AddError(TEXT("Light selected across residential slabs at ")+Label);break;
            }
            if(Light->Intensity>0.f && Light->GetComponentLocation().Equals(WorldAt(Source.Local),.8) &&
                FVector::Dist2D(Source.Local,Eye)*100.<Light->AttenuationRadius)++Active;
        }
        if(Active==0)AddError(TEXT("No local lamp reaches the occupied area at ")+Label);
    };
    auto Stop=[&](const TCHAR* Name){
        for(const auto& S:Port->Stops())if(S.Label==Name)return S.Local;
        AddError(FString(TEXT("Missing stop "))+Name);return FVector::ZeroVector;
    };
    int Homes=0,Customs=0,CityLandings=0;
    for(const auto& S:Port->Stops()){
        if(S.Label.StartsWith(TEXT("Residence "))){
            Lit(S.Label,S.Local,true);
            Lit(S.Label+TEXT(" apartment"),S.Local+FVector(13.,47.,0),true);
            ++Homes;
        }else if(MeridianCivic::IsBank(S.Network)){
            Lit(S.Label,S.Local,false);
            ++CityLandings;
        }else if(S.Network==TEXT("HubLift") || (S.Network.ToString().StartsWith(TEXT("Metro")) && S.Label.Contains(TEXT("customs")))){
            Lit(S.Label,S.Local,false);
            if(S.Network!=TEXT("HubLift"))++Customs;
        }
    }
    TestEqual(TEXT("Both 72-floor residences served"),Homes,144);
    TestEqual(TEXT("Four district customs halls served"),Customs,4);
    TestEqual(TEXT("Both city banks, two common levels and five rail floors lit"),CityLandings,9);
    auto Window=[&](FVector Level,double Z,const TCHAR* Name){
        FCollisionQueryParams Query(SCENE_QUERY_STAT(CivicWindow),true);
        Query.bReturnFaceIndex=true;
        FHitResult Hit;
        const FVector Panel=Level+FVector(17.3,85.,Z);
        const bool Found=Port->Glazing->LineTraceComponent(Hit,WorldAt(Panel-FVector(0,.9,0)),WorldAt(Panel+FVector(0,.9,0)),Query);
        int Section=INDEX_NONE;
        TestEqual(TEXT("Built facade at eye, sill or header"),Found?GetNameSafe(Port->Glazing->GetMaterialFromCollisionFaceIndex(Hit.FaceIndex,Section)):FString("No hit"),FString(Name));
    };
    const FVector Home=Stop(TEXT("Residence A / floor 40"));
    for(FVector Level:{Home,Stop(TEXT("Residence B / floor 72"))}){
        Window(Level,.4,TEXT("M_Porcelain"));Window(Level,1.72,TEXT("M_CurtainGlass"));Window(Level,4.6,TEXT("M_Graphite"));
    }
    const FVector Hall=Port->TradeHallLocal(),Hub=Hall-FVector(0,580.,0);
    const FVector Shops=Stop(TEXT("Life services / shopping gallery"));
    const FVector West=Shops-FVector(270,0,0),Clinic=West-FVector(210,0,0);
    // The medical cross lies above the spring line. Any glazing hit on this ray
    // must be transparent, including the roof where the ray leaves the skywalk.
    {
        const FVector Origin=WorldAt(West+FVector(-31.,0.,1.72));
        const FVector End=WorldAt(West+FVector(-154.26,0.,10.2));
        const FVector Dir=(End-Origin).GetSafeNormal();
        FVector Start=Origin;
        int Screens=0;
        while(FVector::DotProduct(End-Start,Dir)>0. && Screens<12){
            FCollisionQueryParams Query(SCENE_QUERY_STAT(ClinicRoof),true);
            Query.bReturnFaceIndex=true;
            FHitResult Hit;
            if(!Port->Glazing->LineTraceComponent(Hit,Start,End,Query))break;
            int Section=INDEX_NONE;
            const auto* Material=Port->Glazing->GetMaterialFromCollisionFaceIndex(Hit.FaceIndex,Section);
            if(!Material || (Material->GetFName()!="M_CurtainGlass" && Material->GetFName()!="M_ArcadeGlass")){
                AddError(FString::Printf(TEXT("Opaque civic panel covers medical cross: %s"),*GetNameSafe(Material)));break;
            }
            ++Screens;Start=Hit.ImpactPoint+Dir*2.;
        }
        TestTrue(TEXT("Medical sign sightline crosses a roof window"),Screens>0 && Screens<12);
    }
    const FVector Exhibit=Hall+FVector(-405.,-105.,0),Assembly=Hall+FVector(-405.,105.,0);
    Lit(TEXT("Life services"),Shops+FVector(-16.,14.,0),false);
    Lit(TEXT("Medical"),Clinic+FVector(-9.,8.,0),false);
    Lit(TEXT("West station"),West+FVector(15.,18.,0),false);
    Lit(TEXT("Market hall"),Hall+FVector(8.,-46.,0),false);
    Lit(TEXT("Exhibition"),Exhibit+FVector(-2.,6.,0),false);
    Lit(TEXT("Assembly"),Assembly+FVector(34.,8.,0),false);
    Lit(TEXT("Trade skywalk"),Hall-FVector(0,240.,0),false);
    int ExchangeLamps=0;
    for(TActorIterator<ASurveySettlement> It(World);It;++It){
        if(FVector::Dist(It->GetActorLocation(),Port->ExchangeFrame().GetLocation())>100.)continue;
        TInlineComponentArray<UInstancedStaticMeshComponent*> Parts(*It);
        for(auto* Part:Parts)if(Part->GetFName()=="ExchangeTaskCassettes" && Part->GetStaticMesh())ExchangeLamps=Part->GetInstanceCount();
    }
    TestEqual(TEXT("Exchange workbench, intake and archive fittings"),ExchangeLamps,3);
    AddInfo(FString::Printf(TEXT("Civic envelope %.0f m2, opaque insets %.0f m2 (%.2f%%), %d light fittings, %d residential floors, %d customs halls"),
        Port->CivicEnvelopeArea,Port->CivicPanelArea,Share*100.,Port->CivicLamps.Num(),Homes,Customs));
    FString Dir;
    if(!FParse::Value(FCommandLine::Get(),TEXT("InteriorViews="),Dir)){Restore();return true;}
    IFileManager::Get().MakeDirectory(*Dir,true);
    auto After=[](float Delay,TFunction<void()> Fn){
        FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FDelayedFunctionLatentCommand>(MoveTemp(Fn),Delay));
    };
    auto Shot=[&](const TCHAR* Name,FVector Eye,FVector Aim){
        After(.15f,[=]{At(Eye,Aim);});
        const FString File=Dir/(FString(Name)+TEXT(".png"));
        After(1.2f,[=]{FScreenshotRequest::RequestScreenshot(File,false,false);});
        After(.35f,[=,this]{TestTrue(*File,IFileManager::Get().FileSize(*File)>5000);});
    };
    Shot(TEXT("01-skywalk"),Hall+FVector(-1.4,-249,1.72),Hall+FVector(.8,-220.,2.65));
    Shot(TEXT("02-market"),Hall+FVector(-1.,-193.,1.72),Hall+FVector(10.,-144.,5.));
    Shot(TEXT("03-residential-gallery"),Home+FVector(-6.,-1.3,1.72),Home+FVector(14.,2.,2.32));
    Shot(TEXT("04-apartment"),Home+FVector(19.,29.,1.72),Home+FVector(8.,49.,2.1));
    Shot(TEXT("05-medical"),Clinic+FVector(49.,-1.6,1.72),Clinic+FVector(17.,1.,2.2));
    Shot(TEXT("06-shopping"),Shops+FVector(-66.,1.4,1.72),Shops+FVector(-31.,-1.,2.45));
    Shot(TEXT("07-exhibition"),Exhibit+FVector(8.,1.8,1.72),Exhibit+FVector(-7.,-14.,3.45));
    Shot(TEXT("08-assembly"),Assembly+FVector(51.,2.,1.72),Assembly+FVector(33.,10.,2.25));
    Shot(TEXT("09-customs"),Stop(TEXT("East city customs"))+FVector(11.,-29.,1.72),Stop(TEXT("East city customs"))+FVector(13.,-7.,2.5));
    Shot(TEXT("10-civic-hub"),Hub+FVector(17.,-26.,1.72),Hub+FVector(23.,-15.,2.15));
    const FVector Desk=Hall+FVector(22.,-38.,0);
    Shot(TEXT("11-geological-exchange"),Desk+FVector(3.7,-6.4,1.72),Desk+FVector(.3,2.1,2.32));
    Shot(TEXT("12-residential-window"),Home+FVector(19.,81.,1.72),Home+FVector(14.,95.,2.4));
    After(.1f,Restore);
    return true;
}
#endif
