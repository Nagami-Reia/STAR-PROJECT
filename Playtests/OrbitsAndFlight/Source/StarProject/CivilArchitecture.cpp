#include "CivilArchitecture.h"
#include "SurveyArt.h"
#include "SurveyPort.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SpotLightComponent.h"
#include "Engine/StaticMesh.h"
#include "PhysicsEngine/BodySetup.h"

namespace
{
struct FMeshInstances
{
    TObjectPtr<UStaticMesh> Mesh;
    TArray<FTransform> Locations;
};

void UseAuthoredHull(UStaticMeshComponent& Part)
{
    const UBodySetup* Body=Part.GetStaticMesh()->GetBodySetup();
    if(Body && Body->AggGeom.ConvexElems.Num()>0)
    {
        Part.SetCollisionProfileName(TEXT("BlockAll"));
        Part.SetCollisionResponseToChannel(ECC_GameTraceChannel1,ECR_Block);
    }
}

class FArchitectureBatch
{
public:
    bool Load(std::initializer_list<FName> Names)
    {
        for(FName Name:Names)
        {
            const FString Label=Name.ToString();
            const FString Path=FString::Printf(TEXT("/Game/Survey/Architecture/%s.%s"),*Label,*Label);
            FMeshInstances& Entry=Entries.Add(Name);
            Entry.Mesh=LoadObject<UStaticMesh>(nullptr,*Path);
            if(!Entry.Mesh) return false;
        }
        return true;
    }

    void Add(FName Name,FVector Metres,FVector Scale=FVector::OneVector,FQuat Rotation=FQuat::Identity)
    {
        Entries.FindChecked(Name).Locations.Emplace(Rotation,Metres*100.,Scale);
    }

    void Install(AActor& Owner,int32 CullCm=0)
    {
        for(auto& Pair:Entries)
        {
            if(Pair.Value.Locations.IsEmpty()) continue;
            auto* Part=NewObject<UHierarchicalInstancedStaticMeshComponent>(&Owner);
            Part->SetupAttachment(Owner.GetRootComponent());
            Part->SetMobility(Owner.GetRootComponent()->Mobility);
            Part->SetStaticMesh(Pair.Value.Mesh);
            Part->ComponentTags.Add(TEXT("CivilArchitecture"));
            Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Part->SetCanEverAffectNavigation(false);
            UseAuthoredHull(*Part);
            if(CullCm) Part->SetCullDistances(CullCm*3/4,CullCm);
            Part->AddInstances(Pair.Value.Locations,false,false,false);
            Owner.AddInstanceComponent(Part);
            Part->RegisterComponent();
        }
    }

private:
    TMap<FName,FMeshInstances> Entries;
};

const FName Gallery(TEXT("MeridianGallery")),FinTower(TEXT("MeridianFinTower")),Rotunda(TEXT("MeridianRotunda"));
const FName Podium(TEXT("CityPodium")),Crown(TEXT("CityCrown")),Commons(TEXT("MeridianConservatory")),Beacon(TEXT("CivicBeacon"));
const FName Terminal(TEXT("TerminalHall")),Satellite(TEXT("SatellitePier")),Hangar(TEXT("MaintenanceHangar")),Rail(TEXT("RailGuideway"));
const FName Gate(TEXT("SkyGateCrown")),Terrace(TEXT("TerracedCrown")),Diagonal(TEXT("DiagonalCrown")),Avenue(TEXT("MeridianAvenueBay"));

bool InCity(const FVector& P)
{
    return FMath::Abs(P.X-ASurveyPort::CityStation)<5100. && FMath::Abs(P.Y)<4700.;
}

void AddBuilding(FArchitectureBatch& Batch,FVector Base,double W,double D,double Height,bool Round)
{
    const int32 Floors=FMath::Clamp(FMath::RoundToInt(Height/15.2),1,20);
    const double ModuleHeight=Height/Floors;
    const double Sx=W/36.,Sy=D/44.;
    const uint32 Parcel=HashCombineFast(GetTypeHash(FMath::RoundToInt(Base.X*.37)),GetTypeHash(FMath::RoundToInt(Base.Y*.39)));
    const FName Facade=Round?Rotunda:(Parcel&1)?Gallery:FinTower;
    const int32 Upper=(Floors>=3 && Parcel%6u!=0u)?FMath::Clamp(FMath::RoundToInt(Floors*.34),1,Floors-1):0;
    Batch.Add(Podium,Base,FVector(Sx,Sy,1.));
    for(int32 I=0;I<Floors-Upper;++I)
    {
        const double Fraction=(I+.5)/Floors;
        const double Setback=Round?1.:(Fraction>.81?.80:Fraction>.66?.92:1.);
        Batch.Add(Facade,Base+FVector(0.,0.,6.+I*ModuleHeight),FVector(Sx*Setback,Sy*Setback,ModuleHeight/15.2));
    }
    if(Upper)
    {
        const uint32 Block=HashCombineFast(GetTypeHash(FMath::FloorToInt(Base.X/535.)),
                                           GetTypeHash(FMath::FloorToInt(Base.Y/490.)));
        const uint32 Skyline=(Parcel%5u==0u?Parcel:Block)%3u;
        const FName Shape=Skyline==0u?Gate:Skyline==1u?Terrace:Diagonal;
        const bool Turn=((Block^(Parcel%7u==0u?8u:0u))&8u)!=0u;
        const FVector Scale(Turn?D/36.:Sx,Turn?W/44.:Sy,(Upper*ModuleHeight+2.6)/28.);
        Batch.Add(Shape,Base+FVector(0.,0.,6.+(Floors-Upper)*ModuleHeight),Scale,FRotator(0.,Turn?90.:0.,0.).Quaternion());
    }
    else
    {
        const double Top=Round?1.:((Floors-.5)/Floors>.81?.80:(Floors-.5)/Floors>.66?.92:1.);
        const double PlantHeight=Parcel%4u==0u?.45:Parcel%4u==1u?.78:1.;
        Batch.Add(Crown,Base+FVector(0.,0.,6.+Height),FVector(Sx*Top,Sy*Top,PlantHeight));
    }
}
}

bool CivilArchitecture::Enabled()
{
#if WITH_DEV_AUTOMATION_TESTS
    return !FParse::Param(FCommandLine::Get(),TEXT("OriginalArchitecture"));
#else
    return true;
#endif
}

UStaticMeshComponent* CivilArchitecture::Place(AActor& Owner,const TCHAR* Asset,FVector PositionM,FRotator Rotation)
{
    if(!Enabled()) return nullptr;
    auto* Part=SurveyArt::Attach(Owner,TEXT("Architecture"),Asset,PositionM*100.);
    if(Part)
    {
        Part->SetRelativeRotation(Rotation);
        Part->ComponentTags.Add(TEXT("CivilArchitecture"));
        UseAuthoredHull(*Part);
    }
    return Part;
}

void CivilArchitecture::TaskLight(AActor& Owner,FVector Metres,FVector Aim,float Lumens,float ReachM,float HalfAngle)
{
    if(!Enabled()) return;
    auto* Light=NewObject<USpotLightComponent>(&Owner);
    Light->SetupAttachment(Owner.GetRootComponent());Light->SetMobility(EComponentMobility::Movable);
    Light->SetRelativeLocationAndRotation(Metres*100.,Aim.Rotation());
    Light->IntensityUnits=ELightUnits::Lumens;Light->SetIntensity(Lumens);
    Light->SetLightColor(FLinearColor(1.f,.91f,.79f));Light->SetInnerConeAngle(HalfAngle*.64f);
    Light->SetOuterConeAngle(HalfAngle);Light->SetAttenuationRadius(ReachM*100.f);
    Light->SetSourceRadius(ReachM*1.9f);Light->SetCastShadows(false);
    Light->SetMaxDrawDistance(ReachM*1350.f);
    Owner.AddInstanceComponent(Light);Light->RegisterComponent();
}

void CivilArchitecture::DressPort(ASurveyPort& Port,TArray<TObjectPtr<UHierarchicalInstancedStaticMeshComponent>>& Layers,
    USceneComponent& Car,TFunctionRef<double(double,double)> Ground)
{
    if(!Enabled()) return;
    FArchitectureBatch Batch;
    if(!Batch.Load({Gallery,FinTower,Rotunda,Podium,Crown,Commons,Beacon,Terminal,Satellite,Hangar,Rail,Gate,Terrace,Diagonal,Avenue})) return;
    for(auto Layer:Layers)
    {
        const FName Name=Layer->GetFName();
        const bool Glass=Name==TEXT("Glass"),Drum=Name==TEXT("Drum"),Shell=Name==TEXT("Shell"),Dome=Name==TEXT("Dome"),
            Concrete=Name==TEXT("Concrete"),Alloy=Name==TEXT("Alloy"),Mast=Name==TEXT("Mast"),Edge=Name==TEXT("IceLight"),Lamp=Name==TEXT("AmberLight");
        if(!(Glass || Drum || Shell || Dome || Concrete || Alloy || Mast || Edge || Lamp)) continue;
        SurveyArt::ReplaceDressedInstances(*Layer,[&](const FTransform& T)
        {
            const FVector P=T.GetLocation()*.01,S=T.GetScale3D();
            const FVector Base=P-FVector(0.,0.,S.Z*.5);
            const double N=FMath::Abs(P.Y);
            // Leave the tower's original query shapes in the source layer.
            if((Drum || Mast || Shell) && FMath::Abs(P.X+65.)<.01 && FMath::Abs(P.Y-78.)<.01)
                return true;
            if(InCity(P))
            {
                if(Glass)
                {
                    // Source order is always lower body then upper setback at X+1. Recognize lower
                    // by the adjacent registration, independently of facade dimensions.
                    return true;
                }
                if(Drum)
                {
                    if(FMath::IsNearlyEqual(S.X,142.)) Batch.Add(Commons,Base+FVector(0,0,1.));
                    else if(FMath::Abs(P.X-ASurveyPort::CityStation)<.01 && FMath::Abs(P.Y-78.)<.01)
                    {
                        if(FMath::IsNearlyEqual(S.X,81.)) Batch.Add(Beacon,Base);
                    }
                    else AddBuilding(Batch,Base-FVector(0,0,4.),S.X,S.Y,S.Z/.73,true);
                    return true;
                }
                if(Shell) return !(FMath::IsNearlyEqual(S.X,20.) && FMath::IsNearlyEqual(S.Y,38.));
                if(Dome) return true;
                if(Concrete && (FMath::IsNearlyEqual(S.Z,6.) || FMath::IsNearlyEqual(S.Z,7.)) && S.X>31 && S.Y>38) return true;
                if(Mast && FMath::Abs(P.X-ASurveyPort::CityStation)<.1 && FMath::Abs(P.Y-78.)<.1) return true;
                if(Alloy && FMath::IsNearlyEqual(S.X,2.4,.002) && FMath::IsNearlyEqual(S.Y,3.2,.002)) return true;
            }
            if((Glass || Shell) && FMath::Abs(P.X-42.)<.01 && FMath::Abs(N-62.)<.01)
            {
                if(Glass) Batch.Add(Terminal,Base);
                return true;
            }
            if((Glass || Shell) && FMath::Abs(N-202.)<.01 && (FMath::Abs(P.X+145.)<.01 || FMath::Abs(P.X+462.)<.01))
            {
                if(Glass) for(int I=0;I<10;++I)
                    Batch.Add(Satellite,Base+FVector(-112.5+I*25.,0.,0.),FVector::OneVector,FRotator(0,90.,0).Quaternion());
                return true;
            }
            if(Concrete && FMath::IsNearlyEqual(N,384.) && FMath::IsNearlyEqual(S.X,130.))
            {
                const double Sign=FMath::Sign(P.Y);
                const FVector Origin(P.X,Sign*350.,Base.Z+2.);
                Batch.Add(Hangar,Origin,FVector::OneVector,FRotator(0,Sign>0.?0.:180.,0).Quaternion());
                for(double X:{-43.,-15.,15.,43.})
                    TaskLight(Port,Origin+FVector(Sign*X,Sign*(-12.),26.6),FVector(0.,Sign*.27,-1.),11800.f,49.f,56.f);
                SurveyArt::PlaceFieldEquipment(Port,TEXT("FieldTransit"),(Origin+FVector(Sign*(-26.),Sign*(-14.),.14))*100.,Sign*16.f);
                SurveyArt::PlaceFieldEquipment(Port,TEXT("CoreTrolley"),(Origin+FVector(Sign*(-20.),Sign*(-15.),.14))*100.,Sign*(-48.f));
                return true;
            }
            if(Shell && FMath::IsNearlyEqual(N,350.) && FMath::IsNearlyEqual(S.X,135.)) return true;
            if(Alloy && FMath::IsNearlyEqual(N,350.) && FMath::IsNearlyEqual(S.Y,70.)) return true;
            if(Lamp && FMath::IsNearlyEqual(N,315.) && FMath::IsNearlyEqual(S.X,119.)) return true;
            if(Alloy && FMath::IsNearlyEqual(S.Y,5.6,.002) && FMath::IsNearlyEqual(S.Z,2.3,.002)) return true;
            return Edge && FMath::IsNearlyEqual(S.Y,.19,.002) && FMath::IsNearlyEqual(S.Z,.14,.002);
        });
        if(Glass)
        {
            for(int32 I=0;I+1<Layer->GetInstanceCount();++I)
            {
                FTransform Lower,Upper;Layer->GetInstanceTransform(I,Lower);Layer->GetInstanceTransform(I+1,Upper);
                const FVector P=Lower.GetLocation()*.01,Q=Upper.GetLocation()*.01,Size=Lower.GetScale3D();
                if(InCity(P) && FMath::Abs(Q.X-P.X-1.)<.02 && FMath::Abs(P.Y-Q.Y)<.02)
                {
                    AddBuilding(Batch,P-FVector(0.,0.,Size.Z*.5+5.),Size.X,Size.Y,Size.Z/.72,false);
                    ++I;
                }
            }
        }
    }
    for(int32 I=0;I<ASurveyPort::Spans;++I)
    {
        const FVector A=ASurveyPort::RailPoint(I),B=ASurveyPort::RailPoint(I+1);
        const FVector Along=B-A;
        const int32 Sections=FMath::Max(1,FMath::RoundToInt(Along.Size()/25.));
        const FQuat Slope=FRotationMatrix::MakeFromXZ(Along,FVector::UpVector).ToQuat();
        for(int32 J=0;J<Sections;++J)
            Batch.Add(Rail,FMath::Lerp(A,B,(J+.5)/Sections),FVector(Along.Size()/(Sections*25.),1.,1.),Slope);
    }
    // The timetable stops the carriage centre on the station datum. Continue the
    // same guideway past it so that both bogies stay on rail at each terminus.
    for(const int32 End:{0,ASurveyPort::Spans})
    {
        const FVector Stop=ASurveyPort::RailPoint(End);
        const FVector Inward=ASurveyPort::RailPoint(End==0?1:End-1)-Stop;
        const FVector Outward=-Inward.GetSafeNormal();
        Batch.Add(Rail,Stop+Outward*12.5,FVector::OneVector,
            FRotationMatrix::MakeFromXZ(End==0?-Outward:Outward,FVector::UpVector).ToQuat());
    }
    // Sidewalks and utility lanes follow local grade. The central exchange, its
    // accessible interchange and the right of way for the express remain open.
    for(int I=-135;I<=135;++I)
    {
        if(FMath::Abs(I)<=3) continue;
        const double X=ASurveyPort::CityStation+I*32.;
        for(double Side:{-1.,1.})
        {
            const double Y=Side*46.;
            const FVector East(1.,0.,(Ground(X+8.,Y)-Ground(X-8.,Y))/16.);
            const FVector North(0.,1.,(Ground(X,Y+6.)-Ground(X,Y-6.))/12.);
            const FQuat Grade=FRotationMatrix::MakeFromXY(East*Side,North*Side).ToQuat();
            Batch.Add(Avenue,FVector(X,Y,Ground(X,Y)+.035),FVector::OneVector,Grade);
        }
    }
    Batch.Install(Port);
    if(auto* Interior=Place(Port,TEXT("CarriageFittings"),FVector::ZeroVector))
    {
        Interior->SetMobility(EComponentMobility::Movable);
        Interior->AttachToComponent(&Car,FAttachmentTransformRules::KeepRelativeTransform);
    }
}

bool CivilArchitecture::DressServiceStreet(AActor& District,const TCHAR* Model,bool Iron,bool Ice,TFunctionRef<double(double,double)> Ground)
{
    if(!Enabled()) return false;
    const FName Name(Model);
    const FName Utility(Iron?TEXT("RedbankCompressor"):Ice?TEXT("ColdstepReservoir"):TEXT("AshgateScrubber"));
    FArchitectureBatch Batch;
    if(!Batch.Load({Name,Utility})) return false;
    for(int Row=0;Row<3;++Row)
        for(int Bay=0;Bay<7;++Bay)
        {
            const double X=-57.+26.*Bay,Y=Row==0?-37.:Row==1?-66.:71.;
            const double W=10.+2.*((Bay+2*Row)%4),D=10.+3.*((2*Bay+Row)%3);
            const double H=(Iron?9.:Ice?5.:7.)+((Bay+3*Row)%5)*(Ice?.75:1.25);
            const bool CornerPlant=(Bay+2*Row)%3==1;
            const double Eave=CornerPlant?(Iron?9.76:Ice?6.68:9.82):(Iron?9.62:Ice?6.03:8.63);
            const double Z=Ground(X,Y),Sign=Row==2?1.:-1.;
            Batch.Add(CornerPlant?Utility:Name,FVector(X,Y,Z),FVector(W/12.,D/13.,H/Eave),
                FRotator(0.,Row==2?0.:180.,0.).Quaternion());
            if(CornerPlant && (Iron || Ice))
            {
                auto AddFixture=[&](double LampX,double LampY,double LampZ,float Lumens,float Range)
                {
                    TaskLight(District,FVector(X+Sign*LampX*W/12.,Y+Sign*LampY*D/13.,Z+LampZ*H/Eave),
                        FVector(0.,-Sign*.34,-1.),Lumens,Range,67.f);
                };
                if(Ice) AddFixture(-1.70,-8.18,3.39,225.f,6.f);
                else for(double LampX:{-3.20,0.,3.20}) AddFixture(LampX,-6.88,3.72,245.f,8.f);
            }
        }
    Batch.Install(District,190000);
    return true;
}

bool CivilArchitecture::IsServiceEnvelope(FVector P)
{
    if(P.X< -64. || P.X>107.) return false;
    for(double Y:{-37.,-66.,71.})
        if(FMath::Abs(Y-P.Y)<8.01) return true;
    return false;
}
