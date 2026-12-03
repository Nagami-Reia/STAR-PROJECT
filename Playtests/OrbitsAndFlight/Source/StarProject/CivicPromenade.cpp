#include "CivilArchitecture.h"
#include "CivilShiftCrew.h"
#include "SurveyArt.h"
#include "SurveyPort.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"

namespace
{
enum EFinish { Pavers, Road, Gutter, Edge, Ballast, FinishCount };
struct FStrip
{
    TArray<FVector> V,N;
    TArray<int32> I;
    TArray<FVector2D> UV;
    void Add(FVector P0,FVector P1,FVector P2,FVector P3)
    {
        const int Base=V.Num();
        const FVector Normal=FVector::CrossProduct(P1-P0,P3-P0).GetSafeNormal();
        for(const FVector P:{P0,P1,P2,P3})
        {
            V.Add(P*100.);N.Add(Normal);UV.Add(FVector2D(P.X,P.Y)*.72);
        }
        I.Append({Base,Base+2,Base+1,Base,Base+3,Base+2});
    }
};
struct FKerb {double North,Above;EFinish ToNext;};
// Two public footways, a drainage fall on both sides and a separate mineral bed under the railway.
const FKerb Profile[]={{-101.,.015,Pavers},{-88.4,.065,Gutter},{-88.0,.035,Road},{-73.1,.035,Edge},
    {-72.94,.036,Road},{-61.5,.035,Gutter},{-60.9,.022,Pavers},{-60.3,.085,Pavers},{-31.,.065,Edge},
    {-30.75,.068,Pavers},{-10.,.045,Gutter},{-9.5,.019,Ballast},{-3.3,.042,Ballast},{3.3,.042,Ballast},
    {9.5,.019,Gutter},{10.,.045,Pavers},{27.8,.070,Edge},{28.04,.071,Pavers},{59.9,.085,Pavers},
    {60.5,.022,Gutter},{61.1,.036,Road},{72.8,.036,Edge},{72.96,.036,Road},{88.,.036,Gutter},
    {88.4,.066,Pavers},{101.,.015,Pavers}};
}

UStaticMeshComponent* CivilArchitecture::StreetProp(AActor& Site,const TCHAR* Name,FVector PositionM,double Yaw,bool Solid)
{
    auto* Part=SurveyArt::Attach(Site,TEXT("Architecture/ServiceCourt"),Name,PositionM*100.,FVector::OneVector,Yaw);
    if(Part)
    {
        Part->ComponentTags.Add(TEXT("StreetFurnishing"));
        Part->SetCullDistance(65000.f);
        if(Solid)
        {
            Part->SetCollisionProfileName(TEXT("BlockAll"));
            Part->SetCollisionResponseToChannel(ECC_GameTraceChannel1,ECR_Block);
        }
    }
    return Part;
}

void CivilArchitecture::BuildPromenade(ASurveyPort& Port,TFunctionRef<double(double,double)> Ground)
{
    const TCHAR* Finishes[]={TEXT("/Game/Survey/Architecture/Finishes/M_CivicPaving"),
        TEXT("/Game/Survey/Port/M_Asphalt"),TEXT("/Game/Survey/Architecture/Finishes/MI_Grate"),
        TEXT("/Game/Survey/Port/M_Paint"),TEXT("/Game/Survey/Architecture/Finishes/MI_Carbon")};
    UMaterialInterface* Material[FinishCount]{};
    for(int I=0;I<FinishCount;++I) Material[I]=LoadObject<UMaterialInterface>(nullptr,Finishes[I]);
    for(int Chunk=-8;Chunk<8;++Chunk)
    {
        const double Anchor=ASurveyPort::CityStation+Chunk*560.;
        auto* Mesh=NewObject<UProceduralMeshComponent>(&Port,*FString::Printf(TEXT("CivicPromenade%02d"),Chunk+8));
        Mesh->SetupAttachment(Port.GetRootComponent());Mesh->SetMobility(EComponentMobility::Static);
        Mesh->SetRelativeLocation(FVector(Anchor*100.,0.,0.));Mesh->SetCanEverAffectNavigation(false);
        Mesh->SetCollisionProfileName(TEXT("BlockAll"));Mesh->SetCollisionResponseToChannel(ECC_GameTraceChannel1,ECR_Block);
        Mesh->bUseComplexAsSimpleCollision=true;Mesh->SetCullDistance(285000.f);
        Mesh->ComponentTags.Add(TEXT("CivicPromenade"));Port.AddInstanceComponent(Mesh);Mesh->RegisterComponent();
        FStrip Section[FinishCount];
        auto Row=[&](double X,TArray<FVector>& Out)
        {
            Out.Reset();
            for(const auto& Line:Profile)
            {
                const double Y=Line.North;
                const double Level=Ground(Anchor+X,Y)+Line.Above;
                Out.Add(FVector(X,Y,Level));
            }
        };
        TArray<FVector> Previous,Current;Row(0.,Previous);
        for(int Step=1;Step<=70;++Step)
        {
            Row(8.*Step,Current);
            for(int J=0;J<UE_ARRAY_COUNT(Profile)-1;++J)
                Section[Profile[J].ToNext].Add(Previous[J],Current[J],Current[J+1],Previous[J+1]);
            Swap(Previous,Current);
        }
        for(int J=0;J<FinishCount;++J)
        {
            auto& S=Section[J];
            Mesh->CreateMeshSection(J,S.V,S.I,S.N,S.UV,{},{},true);Mesh->SetMaterial(J,Material[J]);
        }
    }
    auto Point=[&](double X,double Y){return FVector(X,Y,Ground(X,Y)+.075);};
    const double Centre=ASurveyPort::CityStation;
    auto Counter=[&](const TCHAR* Name,double East,double North,double Yaw,bool Staffed)
    {
        const FVector At=Point(East,North);
        auto* Kiosk=SurveyArt::Attach(Port,TEXT("Architecture/ServiceMarket"),Name,At*100.,FVector::OneVector,Yaw);
        if(!Kiosk)return;
        Kiosk->ComponentTags.Add(TEXT("StreetFurnishing"));
        Kiosk->ComponentTags.Add(TEXT("PublicCounter"));
        Kiosk->SetCullDistance(28000.f);
        Kiosk->SetCollisionProfileName(TEXT("BlockAll"));
        Kiosk->SetCollisionResponseToChannel(ECC_GameTraceChannel1,ECR_Block);
        auto* Tube=NewObject<UPointLightComponent>(&Port);
        Tube->SetupAttachment(Kiosk);Tube->SetMobility(EComponentMobility::Movable);
        Tube->SetRelativeLocation(FVector(0.,-37.,181.));Tube->SetLightColor(FLinearColor(1.,.83,.61));
        Tube->IntensityUnits=ELightUnits::Lumens;Tube->SetIntensity(470.f);
        Tube->SourceRadius=2.;Tube->SourceLength=97.;Tube->SetAttenuationRadius(325.f);
        Tube->SetCastShadows(false);Tube->MaxDrawDistance=4800.f;
        Port.AddInstanceComponent(Tube);Tube->RegisterComponent();
        if(Staffed)
        {
            const FVector Offset=FRotator(0.,Yaw,0.).RotateVector(FVector(-.54,-1.16,0.));
            UCivilShiftCrew::Install(Port,ESurveyBody::Meridian,Point(East+Offset.X,North+Offset.Y),Yaw+90.,ECivilWork::Counter,East*.01);
        }
    };
    Counter(TEXT("LockService"),Centre+53.7,22.4,-8.,true);
    Counter(TEXT("FreightWeighDesk"),Centre+78.4,25.7,14.,true);
    Counter(TEXT("FreightWeighDesk"),Centre-46.8,-48.,171.,false);
    Counter(TEXT("LockService"),32.9,-19.7,-125.,true);
    auto Frontage=[&](const TCHAR* Name,double East,double North,double Yaw)
    {
        auto* Building=SurveyArt::Attach(Port,TEXT("Architecture/PromenadeFrontage"),Name,
            Point(East,North)*100.,FVector::OneVector,Yaw);
        if(!Building)return;
        Building->SetCollisionProfileName(TEXT("BlockAll"));
        Building->SetCollisionResponseToChannel(ECC_GameTraceChannel1,ECR_Block);
        Building->ComponentTags.Add(TEXT("OccupiedFrontage"));
        Building->SetCullDistance(145000.f);
        if(FCString::Strcmp(Name,TEXT("PostalSortingOffice"))==0)
        {
            const auto Facing=FRotator(0.,Yaw,0.);
            const FVector Offset=Facing.RotateVector(FVector(4.55,-4.25,0.));
            UCivilShiftCrew::Install(Port,ESurveyBody::Meridian,Point(East+Offset.X,North+Offset.Y),
                Yaw+90.,ECivilWork::Post,East*.011);
        }
    };
    Frontage(TEXT("PostalSortingOffice"),Centre+53.8,42.5,-3.);
    Frontage(TEXT("FreightArcade"),Centre+70.2,42.0,-1.);
    Frontage(TEXT("PumpServiceYard"),Centre+86.1,41.2,6.);
    Frontage(TEXT("PumpServiceYard"),Centre-61.3,-53.5,176.);
    Frontage(TEXT("FreightArcade"),Centre-80.1,-56.0,-178.);
    Frontage(TEXT("PostalSortingOffice"),64.1,-17.9,175.);
    Frontage(TEXT("PumpServiceYard"),80.8,-17.4,173.);
    Frontage(TEXT("FreightArcade"),45.1,-16.4,179.);
    StreetProp(Port,TEXT("WaitingShelter"),Point(Centre+58.,29.),-9.);
    StreetProp(Port,TEXT("WaitingShelter"),Point(Centre-83.,-45.),167.);
    StreetProp(Port,TEXT("ServiceCut"),Point(Centre+74.,32.6),-11.);
    StreetProp(Port,TEXT("ThreeLamps"),Point(Centre-39.,19.),12.);
    UCivilShiftCrew::Install(Port,ESurveyBody::Meridian,Point(Centre+65.,22.2),-3.,ECivilWork::Barrow,1.6);
    UCivilShiftCrew::Install(Port,ESurveyBody::Meridian,Point(Centre+73.6,32.2),66.,ECivilWork::Repair,4.7);
    UCivilShiftCrew::Install(Port,ESurveyBody::Meridian,Point(Centre-39.20,18.53),64.,ECivilWork::Lamps,2.4);
    // The airport's outbound service apron is the first working frontage seen on foot.
    StreetProp(Port,TEXT("WaitingShelter"),Point(26.,-15.),12.);
    StreetProp(Port,TEXT("ServiceCut"),Point(24.9,-17.9),16.);
    UCivilShiftCrew::Install(Port,ESurveyBody::Meridian,Point(24.,-12.0),13.,ECivilWork::Barrow,6.1);
}
