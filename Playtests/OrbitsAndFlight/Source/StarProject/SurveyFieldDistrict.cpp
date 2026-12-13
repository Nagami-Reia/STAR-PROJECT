#include "SurveyFieldDistrict.h"
#include "FieldDebris.h"
#include "SurveyArt.h"
#include "CivilArchitecture.h"
#include "FieldShift.h"
#include "DistrictSound.h"
#include "SurveyAtmosphereModel.h"
#include "SurveyTerrain.h"
#include "SurveyMode.h"
#include "Components/AudioComponent.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/LocalFogVolumeComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
enum ELayer { Paving, Masonry, Alloy, Roof, Copper, Glazing, Pipe, RoundTank, Amber, ColdLamp, Count };
const TCHAR* DistrictLayerNames[]={TEXT("PavedSurface"),TEXT("Masonry"),TEXT("SteelFrame"),TEXT("RoofPanels"),TEXT("MetalCladding"),
    TEXT("Windows"),TEXT("Pipe"),TEXT("RoundShell"),TEXT("WarmMarkers"),TEXT("CoolMarkers")};
const TCHAR* Finishes[]={TEXT("Plaza"),TEXT("Concrete"),TEXT("Alloy"),TEXT("Shell"),TEXT("Bronze"),
    TEXT("Glass"),TEXT("Alloy"),TEXT("Shell"),TEXT("AmberLight"),TEXT("IceLight")};
constexpr int32 FirstRouteSign=5;
static_assert(UE_ARRAY_COUNT(DistrictLayerNames)==Count && UE_ARRAY_COUNT(Finishes)==Count);
}

ASurveyFieldDistrict::ASurveyFieldDistrict()
{
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("SurveyDistrict")));
    RootComponent->SetMobility(EComponentMobility::Static);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Block(TEXT("/Engine/BasicShapes/Cube"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder"));
    for(int32 I=0; I<Count; ++I)
    {
        auto* Layer=CreateDefaultSubobject<UHierarchicalInstancedStaticMeshComponent>(DistrictLayerNames[I]);
        Layer->SetupAttachment(RootComponent);
        Layer->SetStaticMesh(I==Pipe || I==RoundTank ? Cylinder.Object : Block.Object);
        const FString Path=FString::Printf(TEXT("/Game/Survey/Port/M_%s"),Finishes[I]);
        ConstructorHelpers::FObjectFinder<UMaterialInterface> Material(*Path);
        Layer->SetMaterial(0,Material.Object);
        Layer->SetMobility(EComponentMobility::Static);
        Layer->SetCollisionProfileName(TEXT("BlockAll"));
        Layer->SetCollisionResponseToChannel(ECC_GameTraceChannel1,ECR_Block);
        if(I==Amber || I==ColdLamp) Layer->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Layer->SetCullDistances(145000,190000);
        Layer->SetCanEverAffectNavigation(false);
        Structures.Add(Layer);
    }
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Rock(TEXT("/Game/Survey/M_PlanetaryRegolith"));
    auto GeologicalMesh=[this](const TCHAR* Name)
    {
        auto* Mesh=CreateDefaultSubobject<UProceduralMeshComponent>(Name);
        Mesh->SetupAttachment(RootComponent);
        Mesh->SetMaterial(0,Rock.Object);
        Mesh->SetCollisionProfileName(TEXT("BlockAll"));
        Mesh->SetCollisionResponseToChannel(ECC_GameTraceChannel1,ECR_Block);
        Mesh->SetCanEverAffectNavigation(false);
        Mesh->SetCullDistance(110000.f);
        return Mesh;
    };
    RoadSurface=GeologicalMesh(TEXT("GradedRoadway"));
    RoadSurface->bUseComplexAsSimpleCollision=true;
    CountryRock=GeologicalMesh(TEXT("MineExposure"));
    ExposureA=GeologicalMesh(TEXT("FirstSampleFace"));
    ExposureB=GeologicalMesh(TEXT("SecondSampleFace"));
    for(const TCHAR* Name : {TEXT("CityName"),TEXT("HallFascia"),TEXT("FieldEntrance"),TEXT("WestBench"),TEXT("EastBench"),
        TEXT("GalleryEntrance"),TEXT("MineRoadEntrance"),TEXT("GalleryAtFork")})
    {
        auto* Sign=CreateDefaultSubobject<UTextRenderComponent>(Name);
        Sign->SetupAttachment(RootComponent);
        Sign->SetHorizontalAlignment(EHTA_Center);
        Sign->SetVerticalAlignment(EVRTA_TextCenter);
        Sign->SetTextRenderColor(FColor(227,238,232));
        Sign->SetCullDistance(20000.f);
        Sign->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Signs.Add(Sign);
    }
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> BacklitLettering(TEXT("/Engine/EngineMaterials/UnlitText"));
    for(int32 I=FirstRouteSign; I<Signs.Num(); ++I)
    {
        Signs[I]->SetTextMaterial(BacklitLettering.Object);
        Signs[I]->SetTextRenderColor(FColor(255,197,82));
    }
    for(const TCHAR* Name : {TEXT("CounterLamp"),TEXT("FieldLamp")})
    {
        auto* Lamp=CreateDefaultSubobject<UPointLightComponent>(Name);
        Lamp->SetupAttachment(RootComponent);
        Lamp->SetMobility(EComponentMobility::Movable);
        Lamp->SetIntensityUnits(ELightUnits::Lumens);
        Lamp->SetSourceRadius(24.f);
        Lamp->SetSoftSourceRadius(32.f);
        Lamp->SetSpecularScale(.46f);
        Lamp->SetIntensity(480.f);
        Lamp->SetAttenuationRadius(1180.f);
        Lamp->SetCastShadows(false);
        Lamp->SetMaxDrawDistance(16000.f);
        Lamp->MaxDistanceFadeRange=2500.f;
    }
    Machinery=CreateDefaultSubobject<UAudioComponent>(TEXT("WorkingMachinery"));
    Machinery->SetupAttachment(RootComponent);
    Machinery->bAutoActivate=false;
}

void ASurveyFieldDistrict::Install(UWorld* World)
{
    TSet<ESurveyBody> Existing;
    for(TActorIterator<ASurveyFieldDistrict> It(World); It; ++It) Existing.Add(It->Planet());
    for(auto Planet : {ESurveyBody::Ferrum,ESurveyBody::Rime,ESurveyBody::Cinder})
    {
        if(Existing.Contains(Planet)) continue;
        const FVector Up=SurveySystem::DefaultLandingDirection(Planet);
        const FVector East=FVector::CrossProduct(FVector::ZAxisVector,Up).GetSafeNormal();
        const FVector Origin=SurveySystem::WorldCm(Planet,Up*SurveyTerrain::GroundRadius(Up,Planet),World);
        const FTransform Frame(FRotationMatrix::MakeFromZX(Up,East).ToQuat(),Origin);
        auto* District=World->SpawnActorDeferred<ASurveyFieldDistrict>(StaticClass(),Frame,nullptr,nullptr,
            ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
        if(District) { District->Body=Planet; District->FinishSpawning(Frame); }
    }
}

FText ASurveyFieldDistrict::Text(FName Key)
{
    return FText::FromStringTable(TEXT("FieldInvestigations"),Key.ToString());
}

FText ASurveyFieldDistrict::Copy(ESurveyBody Body,const TCHAR* Suffix)
{
    return Text(*FString::Printf(TEXT("%s.%s"),SurveyAtmosphere::GetPlanet(uint8(Body)).Name,Suffix));
}

double ASurveyFieldDistrict::FloorM(double East,double North) const
{
    const FVector World=GetActorTransform().TransformPosition(FVector(East,North,0.)*100.);
    const FVector Dir=SurveySystem::LocalCm(Body,World,GetWorld()).GetSafeNormal();
    const FVector Surface=SurveySystem::WorldCm(Body,Dir*SurveyTerrain::GroundRadius(Dir,Body),GetWorld());
    return .01*GetActorTransform().InverseTransformPosition(Surface).Z;
}

FVector ASurveyFieldDistrict::LocalPoint(double E,double N,double Above) const
{
    return FVector(E,N,FloorM(E,N)+Above)*100.;
}

FVector ASurveyFieldDistrict::ServicePoint() const
{
    return GetActorTransform().TransformPosition(LocalPoint(64.,0.,1.8));
}
FVector ASurveyFieldDistrict::FieldWaypoint() const
{
    return GetActorTransform().TransformPosition(LocalPoint(161.,14.,0.));
}
FVector ASurveyFieldDistrict::PadPoint() const
{
    return GetActorTransform().TransformPosition(LocalPoint(0.,0.,.12));
}

FVector ASurveyFieldDistrict::RoadPosition(const FVector& WorldCm) const
{
    FVector P=.01*GetActorTransform().InverseTransformPosition(WorldCm);
    if (FMath::Abs(P.X)<250. && FMath::Abs(P.Y)<150.) P.Z-=FloorM(P.X,P.Y);
    return P;
}

FVector ASurveyFieldDistrict::DustGroundPlane() const
{
    return FVector(FloorM(105.,14.),(FloorM(134.,14.)-FloorM(76.,14.))/58.,
        (FloorM(105.,40.)-FloorM(105.,-8.))/48.);
}

void ASurveyFieldDistrict::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    BuildStreets();
    BuildRoadSurface();
    BuildGeology();
    auto PutSign=[this](int32 I,double E,double N,double H,double Yaw,float Size,const TCHAR* Key)
    {
        UTextRenderComponent* Sign=Signs[I].Get();
        Sign->SetRelativeLocationAndRotation(LocalPoint(E,N,H),FRotator(0.,Yaw,0.));
        Sign->SetWorldSize(Size);
        Sign->SetText(Copy(Body,Key));
    };
    PutSign(0,23.79,8.,3.20,180.,85.f,TEXT("City"));
    PutSign(1,57.34,0.,4.12,180.,43.f,TEXT("Hall"));
    PutSign(2,143.80,22.,3.20,180.,51.f,TEXT("Field"));
    for(int32 I=3; I<5; ++I)
    {
        Signs[I]->SetVisibility(Body==ESurveyBody::Ferrum);
        if(Body==ESurveyBody::Ferrum) PutSign(I,I==3?145.3:180.,24.39,2.0,-90.,26.f,I==3?TEXT("CutA"):TEXT("CutB"));
    }
    for(int32 I=FirstRouteSign; I<Signs.Num(); ++I)
    {
        const bool Gallery=I==FirstRouteSign;
        Signs[I]->SetVisibility(Body==ESurveyBody::Ferrum);
        if (Body!=ESurveyBody::Ferrum) continue;
        Signs[I]->SetRelativeLocationAndRotation(LocalPoint(75.77,Gallery?2.:13.2,Gallery?3.57:I==6?3.42:2.65),FRotator(0.,180.,0.));
        Signs[I]->SetWorldSize(Gallery?32.f:34.f);
        Signs[I]->SetText(ASurveyPawn::WeatherText(I==6?TEXT("Weather.RoadSign"):TEXT("Weather.GallerySign")));
    }
    TInlineComponentArray<UPointLightComponent*> Lamps(this);
    for(UPointLightComponent* L : Lamps)
    {
        const bool Office=L->GetFName()==TEXT("CounterLamp");
        // A broad, slightly offset work lamp gives the clerk and samples the same key.
        L->SetRelativeLocation(Office?LocalPoint(64.4,-1.05,3.45):LocalPoint(163.,22.,4.5));
        L->SetLightColor(Office?FLinearColor(1.f,.66f,.36f):
            (Body==ESurveyBody::Rime?FLinearColor(.87f,.94f,1.f):FLinearColor(1.f,.70f,.44f)));
        L->SetIntensity(Office?375.f:525.f);
        L->SetAttenuationRadius(Office?845.f:1250.f);
    }
    Machinery->SetRelativeLocation(LocalPoint(48.,18.,4.));
}

void ASurveyFieldDistrict::BeginPlay()
{
    Super::BeginPlay();
    const bool Iron=Body==ESurveyBody::Ferrum,Ice=Body==ESurveyBody::Rime;
    const FString Prefix=Iron?TEXT("Ferrum_"):Ice?TEXT("Rime_"):TEXT("Cinder_");
    auto Face=[&](UProceduralMeshComponent& Query,const TCHAR* Name)
    {
        if(SurveyArt::Attach(*this,TEXT("FieldArt"),*(Prefix+Name)))
        {
            Query.SetVisibility(false);
            Query.SetCastShadow(false);
        }
    };
    Face(*CountryRock,TEXT("MineExposure"));
    Face(*ExposureA,TEXT("FirstSampleFace"));
    if(Iron) Face(*ExposureB,TEXT("SecondSampleFace"));
    const double Hall=FloorM(65.,0.);
    // Broad, shielded lights under the two cross members. The station is also
    // lit in eclipse, without putting an outdoor skylight inside the building.
    auto ReturnLight=[this](FVector At,FLinearColor Colour,float Lumens,float Reach)
    {
        auto* Lamp=NewObject<UPointLightComponent>(this);
        Lamp->SetupAttachment(RootComponent);
        Lamp->SetMobility(EComponentMobility::Movable);
        Lamp->SetRelativeLocation(At);
        Lamp->SetIntensityUnits(ELightUnits::Lumens);
        Lamp->SetIntensity(Lumens);
        Lamp->SetLightColor(Colour);
        Lamp->SetSourceRadius(53.f);
        Lamp->SetSoftSourceRadius(77.f);
        Lamp->SetSpecularScale(.25f);
        Lamp->SetCastShadows(false);
        Lamp->SetAttenuationRadius(Reach);
        Lamp->SetMaxDrawDistance(6300.f);
        Lamp->MaxDistanceFadeRange=1900.f;
        AddInstanceComponent(Lamp);
        Lamp->RegisterComponent();
    };
    const FLinearColor HallHue=Ice?FLinearColor(.67f,.88f,1.f):Iron?FLinearColor(1.f,.78f,.55f):FLinearColor(1.f,.84f,.64f);
    ReturnLight(FVector(60.79,-2.64,Hall+3.89)*100.,HallHue,Iron?282.f:Ice?475.f:682.f,785.f);
    ReturnLight(FVector(66.06,2.64,Hall+3.89)*100.,HallHue,Iron?216.f:Ice?428.f:510.f,715.f);
    if(Ice)
    {
        for(const double X:{152.,173.})
            ReturnLight(LocalPoint(X,22.8,3.16),FLinearColor(.96f,.95f,1.f),366.f,970.f);
    }
    auto Structure=[&](const TCHAR* Name,double X,double Y,double Z,double HeightScale=1.)
    {
        auto* Part=SurveyArt::Attach(*this,TEXT("SettlementArt"),Name,FVector(X,Y,Z)*100.,FVector(1.,1.,HeightScale));
        if(Part)
        {
            // The original volumes carry visitor loads. The camera also sees the actual roofs and trusses.
            Part->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
            Part->SetCollisionResponseToAllChannels(ECR_Ignore);
            Part->SetCollisionResponseToChannel(ECC_Camera,ECR_Block);
        }
        return Part;
    };
    Structure(TEXT("FieldHallThreshold"),57.60,0.,Hall);
    Structure(TEXT("FieldHallShell"),65.,0.,Hall);
    SurveyArt::Attach(*this,TEXT("SettlementArt"),Iron?TEXT("RedbankEaves"):Ice?TEXT("ColdstepEaves"):TEXT("AshgateEaves"),
        FVector(65.,0.,Hall)*100.);
    SurveyArt::Attach(*this,TEXT("SettlementArt"),TEXT("FieldHallBays"),FVector(65.,0.,Hall)*100.);
    Structure(TEXT("FieldDesk"),66.60,0.,Hall);
    // Keep the visitor's writing space and both sample scales clear.
    const FVector Worktop=FVector(66.60,0.,Hall+1.167)*100.;
    SurveyArt::Attach(*this,TEXT("Workshop"),TEXT("BenchVice"),Worktop+FVector(38.,-192.,0.),FVector::OneVector,90.f);
    SurveyArt::Attach(*this,TEXT("Workshop"),Ice?TEXT("Spanner"):TEXT("Hammer"),Worktop+FVector(32.,84.,0.),FVector::OneVector,Ice?-21.f:27.f);
    // The posed clerk has a 55 cm lateral offset and soles 10 cm below the pivot.
    auto* Clerk=Structure(TEXT("SurveyDeskClerk"),67.63,.51,Hall+.25);
    if(Clerk)
    {
        const int32 Band=Clerk->GetMaterialIndex(TEXT("Staff_Web"));
        if(Band!=INDEX_NONE)
        {
            auto* Binding=Clerk->CreateDynamicMaterialInstance(Band);
            if(Binding)Binding->SetVectorParameterValue(TEXT("Pigment"),Ice?FLinearColor(.07f,.18f,.22f):
                Iron?FLinearColor(.24f,.08f,.032f):FLinearColor(.30f,.205f,.085f));
        }
    }
    const double TransitEast=Iron?147.:Ice?161.:168.;
    SurveyArt::PlaceFieldEquipment(*this,TEXT("FieldTransit"),LocalPoint(TransitEast,18.4,0.),73.f);
    SurveyArt::PlaceFieldEquipment(*this,TEXT("CoreTrolley"),LocalPoint(Ice?62.:57.,-5.8,.18),Iron?-25.f:12.f);
    if(Iron)
    {
        SurveyArt::PlaceSiteDetail(*this,TEXT("OreTransfer"),LocalPoint(154.,40.,0.),-7.f);
        Structure(TEXT("RedbankHeadframe"),49.,22.,FloorM(49.,22.));
        for(int I=0;I<10;++I)
        {
            const double X=78.9+5.8*I;
            Structure(TEXT("GalleryBay"),X,2.,FloorM(X,2.));
        }
    }
    else if(Ice)
    {
        SurveyArt::PlaceSiteDetail(*this,TEXT("GlacierScarp"),LocalPoint(163.,47.,0.));
        SurveyArt::PlaceSiteDetail(*this,TEXT("ThermalMain"),LocalPoint(44.,-10.4,0.));
        SurveyArt::PlaceSiteDetail(*this,TEXT("ThermalMain"),LocalPoint(159.,36.,0.));
        Structure(TEXT("ColdstepCoreArchive"),70.8,0.,Hall);
        for(int I=0;I<6;++I)
        {
            const double X=26.+7.*I;
            Structure(TEXT("ColdstepShelterBay"),X,0.,FloorM(X,0.),1.+.07*I);
        }
        for(int I=0;I<3;++I)
        {
            const double X=44.+8.6*I,Y=26.+4.*I;
            Structure(TEXT("ColdstepColdTrap"),X,Y,FloorM(X,Y),1.+.27*I);
        }
    }
    else
    {
        SurveyArt::PlaceSiteDetail(*this,TEXT("YoungFlowLip"),LocalPoint(163.,44.,0.));
        SurveyArt::PlaceSiteDetail(*this,TEXT("StackService"),LocalPoint(62.,18.,0.),18.f);
        Structure(TEXT("AshgateSampleLab"),70.8,0.,Hall);
        for(int I=0;I<2;++I)
        {
            const double X=44.+11.*I,Y=23.+4.*I;
            Structure(TEXT("AshgateStack"),X,Y,FloorM(X,Y),(29.-6.*I)/29.);
        }
        Structure(TEXT("AshgateWorkshop"),67.,24.,FloorM(67.,24.));
    }
    FieldDebris::Install(*this,Body,[this](double X,double Y){return FloorM(X,Y);});
    const bool DressedBoards=FieldShift::Dress(*this,Body,[this](double X,double Y){return FloorM(X,Y);});
    const bool ServiceStreet=CivilArchitecture::DressServiceStreet(*this,
        Iron?TEXT("RedbankMill"):Ice?TEXT("ColdstepHabitat"):TEXT("AshgateKiln"),Iron,Ice,
        [this](double X,double Y){return FloorM(X,Y);});
    for(int I=0;I<Count;++I)
    {
        if(I==Paving || I==Amber || I==ColdLamp) continue;
        SurveyArt::ReplaceDressedInstances(*Structures[I],[=](const FTransform& T){
            const FVector P=T.GetLocation()*.01;
            const bool HallShell=P.X>57.7 && P.X<72.5 && FMath::Abs(P.Y)<8.05 &&
                !(FMath::Abs(P.X-66.70)<.03 && FMath::Abs(P.Y+.85)<.03);
            const bool Hoist=Iron && FMath::Abs(P.X-49.)<7.5 && FMath::Abs(P.Y-22.)<4.6;
            const bool Shelter=Ice && P.X>=25.9 && P.X<=61.1 && FMath::Abs(P.Y)<5.0 && P.Z>4.;
            const bool Tanks=Ice && FMath::Abs(P.X-52.6)<9. && P.Y>=25.9 && P.Y<=34.1;
            const bool Kilns=!Ice && !Iron && ((FMath::Abs(P.X-44.)<.02 && FMath::Abs(P.Y-23.)<.02) ||
                (FMath::Abs(P.X-55.)<.02 && FMath::Abs(P.Y-27.)<.02));
            const bool GalleryRoof=Iron && I==Roof && P.X>=78.8 && P.X<132. && FMath::Abs(P.Y-2.)<.02;
            const bool SolidOldBoard=DressedBoards && ((FMath::Abs(P.X-24.)<.01 && FMath::Abs(P.Y-8.)<.01) ||
                (FMath::Abs(P.X-144.)<.01 && FMath::Abs(P.Y-22.)<.01));
            return SolidOldBoard || HallShell || Hoist || Shelter || Tanks || Kilns || GalleryRoof ||
                (ServiceStreet && CivilArchitecture::IsServiceEnvelope(P));
        });
    }
    SurveySound::StartDistrictSource(*Machinery,Body);
    if (Body==ESurveyBody::Ferrum)
    {
        for (int Row=0;Row<5;++Row)
            for (int X=0;X<8;++X)
            {
                auto* Fog=NewObject<ULocalFogVolumeComponent>(this);
                Fog->SetupAttachment(RootComponent);
                Fog->SetRelativeLocation(LocalPoint(80.5+7.*X,6.+7.*Row,1.75));
                Fog->SetRelativeScale3D(FVector(1.28)); // 6.4 m radius
                // UE multiplies the two coverage lobes. Saturate the height lobe
                // across this shallow volume so its horizontal extent is set by the radial kernel.
                Fog->RadialFogExtinction=0.; Fog->HeightFogExtinction=16.;
                Fog->HeightFogFalloff=1.f; Fog->HeightFogOffset=1.f;
                Fog->SetVisibility(false);
                Fog->FogAlbedo=FLinearColor(.69,.45,.28);
                Fog->FogEmissive=FLinearColor(.019,.011,.006);
                Fog->FogPhaseG=.38;
                Fog->RegisterComponent();
                RoadPlume.Add(Fog);
            }
    }
}

void ASurveyFieldDistrict::DisplayDust(const SurveyWeather::FRedbankDust& Dust)
{
    const double Seconds=GetWorld()->GetTimeSeconds();
    for(int I=0;I<RoadPlume.Num();++I)
    {
        const double E=80.5+7.*(I%8),N=6.+7.*(I/8);
        // The UE radial kernel integrates to 3*pi*r²/8 on the horizontal lattice.
        constexpr double KernelWeight=49./(.375*UE_DOUBLE_PI*6.4*6.4);
        // Advect the fine wisps towards the gallery, using the simulated strip
        // for both ends of the vertical profile. The sheltered edge catches less.
        const double Gust=FMath::Sin(.38*E+.62*N+1.36*Seconds);
        const double Foot=Dust.Extinction(E,N+.38*Gust,.65);
        const double Shoulder=Dust.Extinction(E,N,2.15);
        const double Coverage=FMath::Lerp(.62,1.,FMath::SmoothStep(4.,11.,N));
        const float Extinction=KernelWeight*Coverage*FMath::Lerp(Shoulder,Foot,.22+.12*Gust);
        RoadPlume[I]->SetVisibility(Extinction>.0001f);
        RoadPlume[I]->SetRadialFogExtinction(Extinction);
    }
}

void ASurveyFieldDistrict::BuildStreets()
{
    TArray<FTransform> Parts[Count];
    auto Box=[&](ELayer Layer,double X,double Y,double Base,double Width,double Depth,double Height)
    {
        Parts[Layer].Emplace(FQuat::Identity,FVector(X,Y,Base+.5*Height)*100.,FVector(Width,Depth,Height));
    };
    auto At=[&](ELayer Layer,double X,double Y,double Up,double Width,double Depth,double Height)
    {
        Box(Layer,X,Y,FloorM(X,Y)+Up,Width,Depth,Height);
    };
    auto Brace=[&](FVector A,FVector B,double W)
    {
        Parts[Alloy].Emplace((B-A).Rotation(),(A+B)*50.,FVector((B-A).Size(),W,W));
    };
    const bool Iron=Body==ESurveyBody::Ferrum,Ice=Body==ESurveyBody::Rime;
    const ELayer Trim=Iron?Copper:Ice?Alloy:Masonry;
    const ELayer Light=Ice?ColdLamp:Amber;
    At(Paving,0.,0.,-.32,29.,26.,.44);
    for(double Y : {-11.,11.})
    {
        At(Light,0.,Y,.13,21.,.13,.015);
        for(double X : {-12.,12.}) At(Alloy,X,Y,-.25,.45,.45,.62);
    }
    At(Trim,24.,8.,-.40,.38,10.,4.25);
    At(Light,23.78,8.,3.79,.03,9.6,.06);
    for(double Y : {-8.,8.})
        for(double X : {35.,48.})
        {
            At(Masonry,X,Y,-.12,3.0,.56,.52);
            At(Trim,X,Y,.40,3.24,.65,.09);
        }

    const double Hall=FloorM(65.,0.);
    Box(Masonry,65.,0.,Hall-.32,15.,16.,.46);
    Box(Roof,65.,0.,Hall+4.62,16.6,17.3,.35);
    Box(Trim,57.60,0.,Hall+3.57,.48,16.2,1.12);
    Box(Light,57.345,0.,Hall+3.63,.035,15.4,.045);
    for(double Y : {-7.8,7.8})
    {
        Box(Alloy,58.,Y,Hall+.14,.35,.35,4.48);
        Box(Alloy,72.,Y,Hall+.14,.35,.35,4.48);
        Box(Masonry,69.7,Y,Hall+.14,4.7,.34,2.3);
        Box(Glazing,69.7,Y,Hall+2.44,4.7,.21,1.94);
    }
    Box(Masonry,72.2,0.,Hall+.14,.34,16.,3.);
    Box(Glazing,72.2,0.,Hall+3.14,.18,16.,1.47);
    Box(Masonry,66.6,0.,Hall+.14,1.18,4.2,.88);
    Box(Trim,66.6,0.,Hall+1.02,1.38,4.4,.13);
    if(Ice) Box(Alloy,70.76,0.,Hall+.12,1.10,11.42,3.53);
    else if(!Iron)
    {
        for(double Y : {-3.85,3.85}) Box(Masonry,70.8,Y,Hall+.14,1.68,2.78,2.05);
        Box(Alloy,70.72,0.,Hall+.12,1.28,4.79,1.02);
    }
    Box(Glazing,66.7,-.85,Hall+1.15,.18,.82,.31);
    Box(Light,66.58,-.85,Hall+1.25,.04,.56,.12);
    for(int32 I=0; I<4; ++I)
    {
        const double X=61.2+2.7*I;
        Box(Trim,X,-7.25,Hall+.17,.24,.88,3.92);
        Box(Light,X,-7.25,Hall+4.10,.23,.9,.075);
    }
    // An open side of the hall faces the way out to the field road.
    for(int32 I=0; I<15; ++I)
    {
        const double X=65.+6.*I,Y=12.+.056*(X-65.);
        if(I%3==0)
        {
            At(Trim,X,Y+2.2,-.32,.19,.19,1.25);
            At(Light,X,Y+2.2,.93,.20,.20,.13);
        }
    }
    At(Trim,144.,22.,-.25,.32,6.,4.08);
    At(Alloy,163.,22.,-.25,.16,.16,5.1);
    At(Light,163.,22.,4.72,1.,.20,.12);

    // Each industrial skyline gives the geologist a landmark beside the survey office.
    if(Iron)
    {
        // A windscreen faces the loading plant. Both ends open onto the ore road.
        for(int I=0;I<10;++I)
        {
            const double X=78.9+5.8*I;
            At(Alloy,X,4.05,-.16,5.85,.20,3.48);
            At(Roof,X,2.,3.18,5.87,4.49,.19);
            At(Alloy,X-2.71,-.02,-.15,.21,.22,3.38);
            if(I%2==0) At(Amber,X,3.92,2.67,2.8,.032,.055);
        }
        At(Alloy,76.,2.,3.12,.37,6.0,.93);
        At(Alloy,76.,13.,2.20,.37,8.4,1.70);
        At(Alloy,76.,8.92,-.15,.23,.23,3.62);
        const double Fork=FloorM(76.,13.);
        auto Arm=[&](double Y1,double Z1,double Y2,double Z2)
        {
            const FVector A(75.78,Y1,Fork+Z1),B(75.78,Y2,Fork+Z2);
            Parts[Amber].Emplace((B-A).Rotation(),(A+B)*50.,FVector((B-A).Size(),.063,.063));
        };
        Arm(9.70,2.65,10.36,2.65); Arm(9.70,2.65,9.96,2.45); Arm(9.70,2.65,9.96,2.85);
        Arm(10.04,3.17,10.04,3.70); Arm(10.04,3.70,9.83,3.47); Arm(10.04,3.70,10.25,3.47);
        const double Z=FloorM(49.,22.);
        for(double SX : {-1.,1.})
            for(double SY : {-1.,1.})
            {
                const FVector Foot(49.+7.*SX,22.+4.*SY,Z-.65);
                const FVector Crown(49.+2.8*SX,22.+2.65*SY,Z+32.);
                Brace(Foot,Crown,.93);
                Brace(Foot,FVector(49.-4.9*SX,22.+3.3*SY,Z+16.),.42);
            }
        Box(Copper,49.,22.,Z+31.6,10.2,7.5,3.6);
        Box(Alloy,49.,22.,Z+35.2,12.3,8.8,.48);
        const double Far=FloorM(115.,42.);
        Brace(FVector(49.,24.,Z+20.),FVector(115.,42.,Far+6.),1.85);
        for(int32 I=0; I<3; ++I) At(Pipe,91.+9.*I,37.,-.65,6.9,6.9,11.+I);
        for(double X : {145.3,180.}) At(Masonry,X,24.6,-.20,3.9,.32,2.65);
    }
    else if(Ice)
    {
        for(int32 I=0; I<6; ++I)
        {
            const double X=26.+7.*I,Z=FloorM(X,0.);
            Brace(FVector(X,-7.,Z-.50),FVector(X,-2.5,Z+10.+I*.7),.72);
            Brace(FVector(X,6.,Z-.50),FVector(X,-2.5,Z+10.+I*.7),.58);
            Box(ColdLamp,X,-2.5,Z+10.+I*.7,.68,2.4,.16);
        }
        for(int32 I=0; I<3; ++I)
        {
            const double X=44.+8.6*I,Y=26.+I*4.;
            At(RoundTank,X,Y,-1.1,9.,9.,14.+I*4.);
            At(Alloy,X,Y,12.9+I*4.,10.,10.,.50);
            At(ColdLamp,X,Y,13.40+I*4.,7.4,7.4,.18);
        }
    }
    else
    {
        for(int32 I=0; I<2; ++I)
        {
            const double X=44.+11.*I,Y=23.+4.*I,Z=FloorM(X,Y),Height=29.-6.*I;
            Box(Masonry,X,Y,Z-.75,7.1,7.1,5.25);
            Box(Pipe,X,Y,Z+4.5,5.4,5.4,Height-4.5);
            Box(Copper,X,Y,Z+Height-.9,6.,6.,1.05);
            Box(Amber,X,Y,Z+Height+.15,4.9,4.9,.12);
        }
        for(int32 I=0; I<3; ++I)
            At(Masonry,90.+8.*I,34.+6.*I,-.55,12.4,10.8,4.+2.3*I);
    }
    // Service streets frame the public route and leave the field exposure open.
    for(int32 Row=0; Row<3; ++Row)
        for(int32 Bay=0; Bay<7; ++Bay)
        {
            const double X=-57.+Bay*26.,Y=Row==0?-37.:Row==1?-66.:71.;
            const double Z=FloorM(X,Y),W=10.+2.*((Bay+2*Row)%4),D=10.+3.*((2*Bay+Row)%3);
            const double H=(Iron?9.:Ice?5.:7.)+((Bay+3*Row)%5)*(Ice?.75:1.25);
            Box(Masonry,X,Y,Z-.55,W,D,H);
            Box(Glazing,X,Y+(Row==2?-1.:1.)*D*.5,Z+H*.57,W*.73,.14,H*.24);
            Box(Iron?Copper:Roof,X,Y,Z+H-.55,W+1.1,D+1.0,.56);
            if(Ice) Box(Roof,X,Y,Z+H+.01,W*.64,D+.30,1.8);
            else if(!Iron) Box(Masonry,X+1.6,Y,Z+H+.01,W*.65,D*.70,2.5);
            else Box(Pipe,X+W*.30,Y,Z+H+.01,1.1,1.1,2.3);
        }
    for(int32 I=0; I<Count; ++I)
    {
        Structures[I]->ClearInstances();
        if(!Parts[I].IsEmpty()) Structures[I]->AddInstances(Parts[I],false,false,false);
    }
}
