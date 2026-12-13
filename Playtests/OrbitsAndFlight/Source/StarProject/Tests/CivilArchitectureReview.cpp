#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "../CivilArchitecture.h"
#include "../SurveyFieldDistrict.h"
#include "../SurveyMode.h"
#include "../SurveyOrbitalStation.h"
#include "../SurveyPort.h"
#include "../SurveySettlement.h"
#include "../SurveyTerrain.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "PhysicsEngine/BodySetup.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "UnrealClient.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCivilArchitectureReview,"StarProject.Art.CivilArchitecture",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FCivilArchitectureReview::RunTest(const FString&)
{
    FString Dir;
    if(!FParse::Value(FCommandLine::Get(),TEXT("ArchitectureReviewDir="),Dir)) return true;
    auto* View=GEngine->GameViewport.Get();
    auto* World=View?View->GetWorld():nullptr;
    auto* PC=World?World->GetFirstPlayerController():nullptr;
    auto* P=PC?Cast<ASurveyPawn>(PC->GetPawn()):nullptr;
    if(!TestNotNull(TEXT("Playable map"),P)) return false;
    Dir=FPaths::ConvertRelativePathToFull(Dir);IFileManager::Get().MakeDirectory(*Dir,true);
    TMap<FName,int32> Count;
    auto Inventory=[&](const AActor& Actor)
    {
        TInlineComponentArray<UStaticMeshComponent*> Parts;Actor.GetComponents(Parts);
        for(auto* Part:Parts)
        {
            if(!Part->ComponentHasTag(TEXT("CivilArchitecture")) || !Part->GetStaticMesh()) continue;
            auto* Hism=Cast<UHierarchicalInstancedStaticMeshComponent>(Part);
            const int32 Instances=Hism?Hism->GetInstanceCount():1;
            Count.FindOrAdd(Part->GetStaticMesh()->GetFName())+=Instances;
            TestTrue(TEXT("Authored native geometry is visible"),Part->IsVisible() && Instances>0);
            const auto* Body=Part->GetStaticMesh()->GetBodySetup();
            const bool HasHull=Body && Body->AggGeom.ConvexElems.Num()>0;
            TestEqual(*FString::Printf(TEXT("%s has the authored collision configuration"),*Part->GetStaticMesh()->GetName()),
                Part->BodyInstance.GetCollisionEnabled(false)!=ECollisionEnabled::NoCollision,HasHull);
            TestEqual(TEXT("Nearby authored hulls participate in world collision"),
                Part->GetCollisionEnabled()!=ECollisionEnabled::NoCollision,HasHull && Actor.GetActorEnableCollision());
        }
    };
    Inventory(*P->Port);Inventory(*P->Quarry);Inventory(*P->Exchange);Inventory(*P->StationActor);
    FString Foundations=TEXT("mesh,instance,min_ground_embed_cm\n");
    for(ASurveyFieldDistrict* District:P->FieldDistricts)
    {
        Inventory(*District);
        TInlineComponentArray<UHierarchicalInstancedStaticMeshComponent*> Batches;District->GetComponents(Batches);
        for(auto* Batch:Batches)
        {
            if(!Batch->ComponentHasTag(TEXT("CivilArchitecture")) || !Batch->GetStaticMesh()) continue;
            const FName Name=Batch->GetStaticMesh()->GetFName();
            const bool Ice=Name==TEXT("ColdstepReservoir");
            if(!Ice && Name!=TEXT("RedbankCompressor")) continue;
            for(int I=0;I<Batch->GetInstanceCount();++I)
            {
                FTransform Frame;Batch->GetInstanceTransform(I,Frame,true);
                double MinEmbed=TNumericLimits<double>::Max();
                auto CheckPad=[&](FVector Bottom,FVector2D HalfWidth)
                {
                    for(double X:{-1.,1.}) for(double Y:{-1.,1.})
                    {
                        const FVector WorldCm=Frame.TransformPosition((Bottom+FVector(X*HalfWidth.X,Y*HalfWidth.Y,0.))*100.);
                        const FVector Local=SurveySystem::LocalCm(District->Planet(),WorldCm,World);
                        const double Embed=SurveyTerrain::GroundRadius(Local.GetSafeNormal(),District->Planet())-Local.Size();
                        MinEmbed=FMath::Min(MinEmbed,Embed);
                    }
                };
                if(Ice){CheckPad({3.52,-7.27,-1.10},{1.01,.93});CheckPad({-1.70,-9.26,-1.07},{.96,.14});}
                else{CheckPad({3.46,-7.36,-1.12},{.96,.58});CheckPad({-3.30,-7.20,-1.12},{1.63,.88});}
                TestTrue(*FString::Printf(TEXT("%s foundation %d penetrates the actual grade on all corners"),*Name.ToString(),I),MinEmbed>=-.5);
                Foundations+=FString::Printf(TEXT("%s,%d,%.2f\n"),*Name.ToString(),I,MinEmbed);
            }
        }
    }
    FFileHelper::SaveStringToFile(Foundations,*(Dir/TEXT("service-foundations.csv")));
    if(CivilArchitecture::Enabled())
    {
        TestEqual(TEXT("All architecture mesh families are actually mounted in the map"),Count.Num(),26);
        for(FName Name:{FName(TEXT("SkyGateCrown")),FName(TEXT("TerracedCrown")),FName(TEXT("DiagonalCrown"))})
            TestTrue(*Name.ToString(),Count.FindRef(Name)>100);
        TestTrue(TEXT("Paved civic promenade along the express"),Count.FindRef(FName(TEXT("MeridianAvenueBay")))>500);
        for(FName Name:{FName(TEXT("RedbankMill")),FName(TEXT("ColdstepHabitat")),FName(TEXT("AshgateKiln"))})
            TestEqual(*Name.ToString(),Count.FindRef(Name),14);
        for(FName Name:{FName(TEXT("RedbankCompressor")),FName(TEXT("ColdstepReservoir")),FName(TEXT("AshgateScrubber"))})
            TestEqual(*Name.ToString(),Count.FindRef(Name),7);
        TestEqual(TEXT("Six open airport hangars"),Count.FindRef(FName(TEXT("MaintenanceHangar"))),6);
        TestEqual(TEXT("Forty attached satellite pier sections"),Count.FindRef(FName(TEXT("SatellitePier"))),40);
        TestTrue(TEXT("Actual occupied parcels"),Count.FindRef(FName(TEXT("CityPodium")))>3000);
    }
    FString Receipt=TEXT("model,visible_native_instances\n");
    Count.KeySort(FNameLexicalLess());
    for(const auto& Pair:Count) Receipt+=FString::Printf(TEXT("%s,%d\n"),*Pair.Key.ToString(),Pair.Value);
    FFileHelper::SaveStringToFile(Receipt,*(Dir/TEXT("architecture-instances.csv")));
    auto* Camera=World->SpawnActor<ACameraActor>();
    auto* Lens=Camera->GetCameraComponent();
    Lens->SetConstraintAspectRatio(false);
    auto* HUD=PC->GetHUD();
    const bool HadHUD=HUD && HUD->bShowHUD;
    if(HUD) HUD->bShowHUD=false;
    const bool Checkpoints=P->bCheckpointEnabled,Hidden=P->IsHidden();P->bCheckpointEnabled=false;
    P->SetActorHiddenInGame(true);
    const FTransform Start=P->GetActorTransform();
    struct FViewTimes
    {
        FString Scene;
        TArray<TPair<FString,double>> Frames;
        double Last=0.;
        FDelegateHandle Handle;
    };
    auto Times=MakeShared<FViewTimes>();
    Times->Handle=FCoreDelegates::OnEndFrame.AddLambda([Times]{
        const double Now=FPlatformTime::Seconds();
        if(!Times->Scene.IsEmpty() && Times->Last>0.) Times->Frames.Emplace(Times->Scene,(Now-Times->Last)*1000.);
        Times->Last=Now;
    });
    auto After=[](float Time,TFunction<void()> Func){
        FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FDelayedFunctionLatentCommand>(MoveTemp(Func),Time));
    };
    const bool PortraitsOnly=FParse::Param(FCommandLine::Get(),TEXT("ArchitecturePortraitsOnly"));
    auto Shot=[=](FString Name,ESurveyBody Body,AActor* Site,FVector Eye,FVector Focus,double Fov,bool Grounded=true,bool OnTrain=false)
    {
        if(PortraitsOnly && Name!=TEXT("17-exchange-clerk") && Name!=TEXT("18-archive-archivist")) return;
        auto Install=[=]{
            const bool Orbit=(Site==P->StationActor.Get());
            if(Orbit)
            {
                P->ApplyReference(ESurveyBody::Meridian);
                P->Station.Access=EStationAccess::Interior;P->Station.PhaseRad=0.;
                P->Station.WalkerM=FVector(20.6,4.,-.2);
                P->Station.RelativeMS=FVector::ZeroVector;P->ApplyStationPose();
                P->StationActor->PositionFor(P->Station,P->GetActorLocation()*.01);
            }
            else
            {
                P->Station.Access=EStationAccess::Away;P->ApplyReference(Body);P->bFlying=false;
            }
            const FTransform Frame=OnTrain?P->Port->CarFrame():Site->GetActorTransform();
            auto Offset=[&](FVector A){
                if(Grounded)
                {
                    const FVector Seed=Frame.TransformPosition(FVector(A.X,A.Y,0.)*100.);
                    const FVector Up=SurveySystem::LocalCm(Body,Seed,World).GetSafeNormal();
                    const FVector Surface=SurveySystem::WorldCm(Body,Up*SurveyTerrain::GroundRadius(Up,Body),World);
                    A.Z+=Frame.InverseTransformPosition(Surface).Z*.01;
                }
                return Frame.TransformPosition(A*100.);
            };
            const FVector At=Offset(Eye),Target=Offset(Focus);
            if(!Orbit) P->SetActorLocation(At);
            P->SystemFlight.PositionM=P->GetActorLocation()*.01;
            const FQuat Aim=FRotationMatrix::MakeFromXZ(Target-At,Frame.GetUnitAxis(EAxis::Z)).ToQuat();
            Camera->AttachToActor(Site,FAttachmentTransformRules::KeepWorldTransform);
            Camera->SetActorLocationAndRotation(At,Aim);
            Lens->SetFieldOfView(Fov);
            Lens->PostProcessSettings=P->Camera->PostProcessSettings;
            PC->SetViewTarget(Camera);
        };
        After(.04f,Install);
        After(1.2f,[=]{Install();Times->Scene=Name;});
        After(1.6f,[=]{
            Times->Scene.Reset();
            FScreenshotRequest::RequestScreenshot(Dir/(Name+TEXT(".png")),false,false);
        });
        After(.22f,[]{});
    };
    auto* Port=P->Port.Get();
    const double City=ASurveyPort::CityStation;
    Shot(TEXT("01-terminal"),ESurveyBody::Meridian,Port,{-24.,21.,6.},{44.,64.,8.},63.);
    Shot(TEXT("02-hangars"),ESurveyBody::Meridian,Port,{-212.,245.,14.},{-106.,352.,15.},53.);
    Shot(TEXT("03-skyline"),ESurveyBody::Meridian,Port,{City-640.,-16.,106.},{City+50.,174.,113.},59.);
    Shot(TEXT("04-express"),ESurveyBody::Meridian,Port,{ASurveyPort::AirportStation+23.,-9.,4.6},{ASurveyPort::AirportStation,1.2,2.4},54.);
    Shot(TEXT("05-exchange"),ESurveyBody::Meridian,P->Exchange,{5.78,-4.96,1.95},{5.62,3.25,1.18},53.,false);
    Shot(TEXT("06-quarry"),ESurveyBody::Meridian,P->Quarry,{-3.6,23.4,5.20},{11.1,9.,3.8},52.);
    for(ASurveyFieldDistrict* District:P->FieldDistricts)
    {
        const auto Body=District->Planet();
        const FString Name=Body==ESurveyBody::Ferrum?TEXT("07-redbank"):Body==ESurveyBody::Rime?TEXT("08-coldstep"):TEXT("09-ashgate");
        Shot(Name,Body,District,{-42.5,-11.8,3.35},{-23.5,-40.8,4.4},58.);
    }
    Shot(TEXT("10-station"),ESurveyBody::Meridian,P->StationActor,{-4.,-36.,12.2},{23.5,-6.2,-1.0},48.,false);
    Shot(TEXT("11-archive"),ESurveyBody::Meridian,P->StationActor,{20.45,6.52,-.23},{19.22,11.8,-.92},56.,false);
    Shot(TEXT("12-train-interior"),ESurveyBody::Meridian,Port,{-.50,-.28,3.06},{5.26,.80,2.85},66.,false,true);
    if(PortraitsOnly || FParse::Param(FCommandLine::Get(),TEXT("ArchitectureDetailViews")))
    {
        Shot(TEXT("13-hangar-workshop"),ESurveyBody::Meridian,Port,{-139.,330.,2.2},{-143.,369.,5.8},69.);
        Shot(TEXT("14-avenue-pedestrian"),ESurveyBody::Meridian,Port,{City-446.,37.,1.8},{City-380.,57.,6.},68.);
        for(ASurveyFieldDistrict* District:P->FieldDistricts)
            if(District->Planet()==ESurveyBody::Ferrum || District->Planet()==ESurveyBody::Rime)
                Shot(District->Planet()==ESurveyBody::Rime?TEXT("16-coldstep-airlock"):TEXT("15-redbank-service"),
                     District->Planet(),District,{-36.8,-18.6,1.9},{-30.1,-29.4,2.3},59.);
        Shot(TEXT("17-exchange-clerk"),ESurveyBody::Meridian,P->Exchange,{2.01,-.05,1.67},{1.38,2.72,1.60},43.,false);
        Shot(TEXT("18-archive-archivist"),ESurveyBody::Meridian,P->StationActor,{20.45,9.98,-.12},{23.0,11.35,-.30},44.,false);
    }
    After(.15f,[=]{
        FCoreDelegates::OnEndFrame.Remove(Times->Handle);
        FString Data=TEXT("scene,frame_ms\n");
        for(const auto& Frame:Times->Frames) Data+=FString::Printf(TEXT("%s,%.4f\n"),*Frame.Key,Frame.Value);
        FFileHelper::SaveStringToFile(Data,*(Dir/TEXT("frame-ms.csv")));
        P->Station=FStationVisit{};P->bFlying=false;P->ApplyReference(ESurveyBody::Meridian);
        P->SetActorTransform(Start);P->bCheckpointEnabled=Checkpoints;P->SetActorHiddenInGame(Hidden);PC->SetViewTarget(P);Camera->Destroy();
        if(HUD) HUD->bShowHUD=HadHUD;
    });
    return true;
}
#endif
