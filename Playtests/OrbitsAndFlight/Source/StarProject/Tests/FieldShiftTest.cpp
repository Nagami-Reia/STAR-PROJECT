#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "../CivilShiftCrew.h"
#include "../FerrumSurface.h"
#include "../FieldLandforms.h"
#include "../SurveyFieldDistrict.h"
#include "../SurveyTerrain.h"
#include "../SurveyScene.h"
#include "Components/StaticMeshComponent.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "PhysicsEngine/BodySetup.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "StaticMeshResources.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFieldShiftReview,"StarProject.Art.FieldShiftWorkshops",
    EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FFieldShiftReview::RunTest(const FString&)
{
    auto* World=GEngine->GameViewport?GEngine->GameViewport->GetWorld():nullptr;
    if(!TestNotNull(TEXT("Packaged settlements"),World))return false;
    TSet<FName> Visits;
    int Boards=0,Jobs=0,Sections=0;
    for(TActorIterator<ASurveyFieldDistrict> It(World);It;++It)
    {
        int Here=0,LocalBoards=0;
        TInlineComponentArray<UStaticMeshComponent*> Parts;It->GetComponents(Parts);
        for(auto* P:Parts)
            if(P->ComponentHasTag(TEXT("FieldShift")) && P->GetStaticMesh())
            {
                const UStaticMesh* Mesh=P->GetStaticMesh();const FName Name=Mesh->GetFName();
                if(Name==TEXT("DistrictBoard")){++Boards;++LocalBoards;}
                else{++Here;Visits.Add(Name);}
                TestTrue(TEXT("Furniture has authored near, middle and far meshes"),Mesh->GetNumLODs()==3);
                TestTrue(TEXT("The object has a solid physical shell"),P->GetCollisionResponseToChannel(ECC_GameTraceChannel1)==ECR_Block);
            }
        TInlineComponentArray<UCivilShiftCrew*> Staff;It->GetComponents(Staff);Jobs+=Staff.Num();
        TestTrue(TEXT("Every district has three different field sites and two signed entries"),Here==3 && LocalBoards==2);
    }
    TestTrue(TEXT("All nine material stories are world-specific"),Visits.Num()==9 && Boards==6 && Jobs>=6);
    for(auto Name:{TEXT("MeridianAvenueBay"),TEXT("RedbankMill"),TEXT("AshgateScrubber"),TEXT("RedbankCompressor"),
                   TEXT("ArchivePressureNode"),TEXT("ArchiveReturnRack"),TEXT("ExchangeOpticalBench"),TEXT("QuarryBatchSilo")})
    {
        const FString Path=FString::Printf(TEXT("/Game/Survey/Architecture/%s.%s"),Name,Name);
        auto* Mesh=LoadObject<UStaticMesh>(nullptr,*Path);
        if(!TestNotNull(Name,Mesh) || !Mesh->GetRenderData())continue;
        for(const auto& Lod:Mesh->GetRenderData()->LODResources)for(const auto& Section:Lod.Sections)
        {
            const auto& Surface=Mesh->GetStaticMaterials()[Section.MaterialIndex];
            TestTrue(TEXT("Fittings, instruments and worktops use their actual contact finish"),
                Surface.MaterialInterface && Surface.MaterialSlotName!=TEXT("Deck"));
            ++Sections;
        }
    }
    const double Radius=SurveySystem::RadiusM(ESurveyBody::Ferrum);
    auto Level=[&](double E,double N){
        const FVector Direction=FVector(-1.,-E/Radius,N/Radius).GetSafeNormal();
        return .01*SurveyTerrain::GroundRadius(Direction,ESurveyBody::Ferrum)-Radius;
    };
    const double Pad=Level(0.,0.),North=Level(0.,2100.)-Pad,East=Level(3200.,300.)-Pad;
    TestTrue(TEXT("The ore ridges and the tabletop are resolved in the flyable terrain"),North>205. && East>112.);
    TestTrue(TEXT("Workings and the landing apron keep their surveyed grade"),FerrumSurface::FoldedBasinM(170.,35.)==0.);
    AddInfo(FString::Printf(TEXT("%d original field stories, %d workers, %d active LOD sections; Redbank crest %.1f m, table %.1f m above apron"),
        Visits.Num(),Jobs,Sections,North,East));
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FApproachTerrainReview,"StarProject.Survey.FlyableRiftAndFlows",
    EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FApproachTerrainReview::RunTest(const FString&)
{
    auto Height=[](ESurveyBody Body,double E,double N) {
        const double R=SurveySystem::RadiusM(Body);
        const FVector Ray=Body==ESurveyBody::Rime?FVector(1.,E/R,N/R):FVector(-E/R,1.,N/R);
        return SurveyTerrain::GroundRadius(Ray.GetSafeNormal(),Body)*.01-R;
    };
    const double AcrossRift=Height(ESurveyBody::Rime,0.,1270.)-Height(ESurveyBody::Rime,0.,1740.);
    const double AcrossLava=Height(ESurveyBody::Cinder,-1060.,1930.)-Height(ESurveyBody::Cinder,-1060.,3030.);
    TestTrue(TEXT("The collision and flight surface resolve the glacial bank and valley floor"),AcrossRift>150.);
    TestTrue(TEXT("The volcanic flow toe rises above the adjacent plain"),AcrossLava>68.);
    for(auto Body:{ESurveyBody::Rime,ESurveyBody::Cinder}) {
        TestEqual(TEXT("The original investigation forecourt keeps its survey elevation"),FieldLandforms::Relief(Body,250.,95.),0.);
        TestEqual(TEXT("Local geologic history meets the global sphere continuously"),FieldLandforms::Relief(Body,10601.,-810.),0.);
        const double West=Height(Body,2559.99,1390.),East=Height(Body,2560.01,1390.);
        TestTrue(TEXT("A 20 millimetre crossing stays on the same terrain surface"),FMath::Abs(East-West)<.060);
    }
    AddInfo(FString::Printf(TEXT("Packaged Rime rift relief %.2f m, Cinder flow toe %.2f m"),AcrossRift,AcrossLava));
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFieldDebrisReview,"StarProject.Terrain.MappedFieldDeposits",
    EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FFieldDebrisReview::RunTest(const FString&)
{
    auto* World=GEngine->GameViewport?GEngine->GameViewport->GetWorld():nullptr;
    if(!World)return false;
    auto* Scene=World->GetSubsystem<USurveyScene>();const auto Previous=Scene->Resident;
    TSet<FName> Families;
    int Total=0;
    for(TActorIterator<ASurveyFieldDistrict> It(World);It;++It)
    {
        Scene->ShowBody(It->Planet());
        int Here=0,RockBeds=0;double Worst=0.;
        TInlineComponentArray<UHierarchicalInstancedStaticMeshComponent*> Layers;It->GetComponents(Layers);
        for(auto* L:Layers)
        {
            if(!L->ComponentHasTag(TEXT("FieldDebris")))continue;
            UStaticMesh* Rock=L->GetStaticMesh();
            if(!TestNotNull(TEXT("The cooked specimen exists"),Rock))continue;
            Families.Add(Rock->GetFName());Here+=L->GetInstanceCount();
            TestTrue(TEXT("All geological specimens retain three LODs and their own convex support"),
                Rock->GetNumLODs()==3 && Rock->GetBodySetup() && Rock->GetBodySetup()->AggGeom.ConvexElems.Num()>0);
            if(L->GetCollisionEnabled()==ECollisionEnabled::NoCollision)continue;
            ++RockBeds;
            for(int K=0;K<L->GetInstanceCount();K+=23)
            {
                FTransform T;L->GetInstanceTransform(K,T,false);
                FVector XY=T.GetTranslation();XY.Z=0.;
                const auto Body=It->Planet();
                const auto& Frame=It->GetActorTransform();
                const FVector N=SurveySystem::LocalCm(Body,Frame.TransformPosition(XY),World).GetSafeNormal();
                const FVector Surface=SurveySystem::WorldCm(Body,N*SurveyTerrain::GroundRadius(N,Body),World);
                const double Gap=(T.GetTranslation().Z-Frame.InverseTransformPosition(Surface).Z)*.01;
                Worst=FMath::Max(Worst,Gap);
            }
        }
        TestTrue(TEXT("Three solid graded deposits and their ground-level fines reach each district"),Here>3800 && RockBeds==3);
        TestTrue(TEXT("The sampled boulder contact origins run into the local terrain"),Worst<.012);
        AddInfo(FString::Printf(TEXT("Body %d: %d installed clasts, %d solid beds, maximum positive contact gap %.4f m"),
            int(It->Planet()),Here,RockBeds,Worst));
        Total+=Here;
    }
    Scene->ShowBody(Previous);
    TestTrue(TEXT("Nine distinct field forms are present"),Families.Num()==9 && Total>11500);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRegionalFormAccuracy,"StarProject.Terrain.ApproachFormSampling",
    EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FRegionalFormAccuracy::RunTest(const FString&)
{
    for(const auto Body:{ESurveyBody::Rime,ESurveyBody::Cinder,ESurveyBody::Ferrum})
    {
        const double R=SurveySystem::RadiusM(Body);
        TArray<double> Error;
        for(int Row=0;Row<17;++Row)for(int Col=0;Col<17;++Col)
        {
            const double East=-1360.+Col*169.33+Row*.81,North=1030.+Row*81.4+Col*.79;
            const FVector N=(Body==ESurveyBody::Rime?FVector(R,East,North):
                Body==ESurveyBody::Cinder?FVector(-East,R,North):FVector(-R,-East,North)).GetSafeNormal();
            Error.Add(FMath::Abs(SurveyTerrain::BaseGroundRadius(N,Body)-SurveyTerrain::FormationRadius(N,Body))*.01);
        }
        Error.Sort();
        const double P95=Error[FMath::FloorToInt(.95*(Error.Num()-1))];
        AddInfo(FString::Printf(TEXT("Body %d: %d independent field positions; p95 %.3f m, max %.3f m from the designed formation"),
            int(Body),Error.Num(),P95,Error.Last()));
        TestTrue(TEXT("The approach mesh retains its field-scale formation within three metres at p95"),P95<3.);
    }
    return true;
}
#endif
