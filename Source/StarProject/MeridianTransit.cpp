#include "MeridianTransit.h"
#include "SurveyPort.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"

namespace
{
UStaticMesh* Model(const TCHAR* Name)
{
    return LoadObject<UStaticMesh>(nullptr,*FString::Printf(TEXT("/Game/Survey/Port/Transit/SM_%s"),Name));
}
void Finish(UMeshComponent& Mesh,const TCHAR* Slot,const TCHAR* Name)
{
    const int Index=Mesh.GetMaterialIndex(Slot);
    if(Index!=INDEX_NONE)Mesh.SetMaterial(Index,LoadObject<UMaterialInterface>(nullptr,
        *FString::Printf(TEXT("/Game/Survey/Port/Transit/M_%s"),Name)));
}
void Lamp(USceneComponent* Parent,FVector P,FLinearColor Color,double Flux,double Reach)
{
    auto* Light=NewObject<UPointLightComponent>(Parent->GetOwner());
    Light->SetupAttachment(Parent);
    Light->SetMobility(EComponentMobility::Movable);
    Light->SetRelativeLocation(P);
    Light->SetIntensityUnits(ELightUnits::Lumens);
    Light->SetIntensity(Flux);
    Light->SetAttenuationRadius(Reach);
    Light->SetSourceRadius(18.f);
    Light->SetLightColor(Color);
    Light->SetCastShadows(false);
    Light->SetSpecularScale(.17f);
    Light->MaxDrawDistance=6500.f;
    Light->MaxDistanceFadeRange=1500.f;
    Light->RegisterComponent();
}
UTextRenderComponent* Legend(USceneComponent* Parent,const FString& Text,FVector P,double Yaw,float Height,FColor Color)
{
    auto* Face=NewObject<UTextRenderComponent>(Parent->GetOwner());
    Face->SetupAttachment(Parent);
    Face->SetMobility(Parent->Mobility);
    Face->SetRelativeLocationAndRotation(P,FRotator(0,Yaw,0));
    Face->SetHorizontalAlignment(EHTA_Center);
    Face->SetVerticalAlignment(EVRTA_TextCenter);
    Face->SetTextMaterial(LoadObject<UMaterialInterface>(nullptr,TEXT("/Engine/EngineMaterials/UnlitText")));
    Face->SetTextRenderColor(Color);
    Face->SetWorldSize(Height);
    Face->SetText(FText::FromString(Text));
    Face->SetCullDistance(11000);
    Face->RegisterComponent();
    return Face;
}
}

FTransform ASurveyPort::PlatformFrame(int Stop) const
{
    if(Stop<0)
        return FTransform((RailPoint(Stop==CivicPlatform?Spans:0)-FVector(0,0,.30))*100.);
    // The five district platforms all stand east of the track, on both journeys.
    return FTransform(FRotator(0,-90,0),(InteriorStops[Stop].Local-FVector(4,0,0))*100.);
}

void ASurveyPort::BuildTransitArchitecture()
{
    constexpr auto& Kit=MeridianTransit::Layers;
    enum {Jade,Iris,Sill,JadePortal,IrisPortal,Running,Observation,JadeExpress,IrisExpress,JadeDistrict,IrisDistrict,Rails,Buffers};
    TArray<FTransform> Parts[UE_ARRAY_COUNT(Kit)];
    auto Platform=[&](int Stop,bool Violet){
        const FTransform Frame=PlatformFrame(Stop);
        Parts[Violet?Iris:Jade].Add(Frame);
        FTransform Ramp=Frame;
        Ramp.SetScale3D(FVector(1.,1.,(Stop<0?.46:.16)/.42));
        Parts[Sill].Add(Ramp);
    };
    // The original continuous collision envelope supplies the floor and exterior glass.
    // Start at the ends of the platform liner. The station throat flares
    // from its 3.54 m radius to the existing surveyed tube outside the hall.
    auto Guideway=[&](const TArray<FVector>& Path,double Start,double End,double Radius){
        double Length=0.;
        for(int I=1;I<Path.Num();++I)Length+=FVector::Distance(Path[I-1],Path[I]);
        auto PlaceRail=[&](FVector A,FVector B){
            const FVector D=B-A;
            const int N=FMath::CeilToInt(D.Length()/12.);
            for(int J=0;J<N;++J)
                Parts[Rails].Emplace(D.Rotation(),(A+D*((J+.5)/N))*100.,FVector(D.Length()/(12.*N),1,1));
        };
        for(bool Last:{false,true}){
            const int I=Last?Path.Num()-1:0;
            const FVector Inward=(Path[I+(Last?-1:1)]-Path[I]).GetSafeNormal();
            const double Lead=Last?End:Start;
            const int Layer=Radius>5.?(Last?IrisExpress:JadeExpress):(Last?IrisDistrict:JadeDistrict);
            Parts[Layer].Emplace(Inward.Rotation(),(Path[I]+Inward*((Lead+12.)*.5))*100.,FVector((Lead-12.)/12.,1,1));
            const FVector Buffer=Path[I]-Inward*11.;
            Parts[Buffers].Emplace((-Inward).Rotation(),Buffer*100.,FVector::OneVector);
            PlaceRail(Buffer,Path[I]);
        }
        double Chain=0.;
        for(int I=1;I<Path.Num();++I){
            const FVector D=Path[I]-Path[I-1];
            const double Span=D.Length();
            if(Span<UE_SMALL_NUMBER)continue;
            PlaceRail(Path[I-1],Path[I]);
            const double A=FMath::Max(Start,Chain),B=FMath::Min(Length-End,Chain+Span);
            const int Bays=FMath::CeilToInt((B-A)/12.);
            for(int J=0;J<Bays;++J){
                const double BayLength=(B-A)/Bays;
                const double Mid=A+(J+.5)*BayLength;
                const int Layer=Mid-Start<125.?JadePortal:Length-End-Mid<125.?IrisPortal:
                    FMath::Fmod(Mid,980.)<240.?Observation:Running;
                const FVector P=Path[I-1]+D*((Mid-Chain)/Span);
                Parts[Layer].Emplace(D.Rotation(),P*100.,FVector(BayLength/12.,Radius/5.,Radius/5.));
            }
            Chain+=Span;
        }
    };
    Platform(AirportPlatform,false);
    Platform(CivicPlatform,true);
    TArray<FVector> Express;
    for(int I=0;I<=Spans;++I)Express.Add(RailPoint(I));
    Guideway(Express,24.,24.,6.1);
    TMap<FName,int> Origins;
    for(int I=0;I<InteriorStops.Num();++I){
        const FName Net=InteriorStops[I].Network;
        if(!Net.ToString().StartsWith(TEXT("Metro")))continue;
        if(const int* A=Origins.Find(Net)){
            Platform(I,true);
            Guideway(MetroPath(*A,I),39.,Net==TEXT("Metro0")?45.:36.,5.);
        }else{
            Platform(I,false);
            Origins.Add(Net,I);
        }
    }
    for(int I=0;I<UE_ARRAY_COUNT(Kit);++I){
        auto* Mesh=CastChecked<UHierarchicalInstancedStaticMeshComponent>(GetDefaultSubobjectByName(Kit[I].Name));
        if(Kit[I].Walkable)Mesh->SetCollisionResponseToChannel(ECC_GameTraceChannel1,ECR_Block);
        Mesh->SetStaticMesh(Model(Kit[I].Asset));
        if(I==Iris || I==IrisPortal || I==IrisExpress || I==IrisDistrict)Finish(*Mesh,TEXT("LineLight"),TEXT("Iris"));
        if(I==Running){
            Finish(*Mesh,TEXT("Porcelain"),TEXT("Graphite"));
            Finish(*Mesh,TEXT("LineLight"),TEXT("Titanium"));
        }
        Mesh->ClearInstances();
        Mesh->AddInstances(Parts[I],false,false,false);
    }
}

ASurveyPort::FDoorPair ASurveyPort::FitDoors(USceneComponent* Parent,double Y,double Z,bool Blocking)
{
    FDoorPair Pair;
    for(int I=0;I<2;++I){
        auto* Leaf=NewObject<UStaticMeshComponent>(this);
        Leaf->SetupAttachment(Parent);
        Leaf->SetMobility(EComponentMobility::Movable);
        Leaf->SetStaticMesh(Model(TEXT("SlidingLeaf")));
        Leaf->SetCollisionProfileName(Blocking?TEXT("BlockAllDynamic"):TEXT("NoCollision"));
        if(Blocking)Leaf->SetCollisionResponseToChannel(ECC_GameTraceChannel1,ECR_Block);
        Leaf->SetGenerateOverlapEvents(false);
        Leaf->SetCanEverAffectNavigation(false);
        Leaf->SetRelativeLocation({(I?1.:-1.)*52.4,Y,Z});
        Leaf->RegisterComponent();
        Pair.Leaves[I]=Leaf;
    }
    return Pair;
}
void ASurveyPort::FDoorPair::Open(double Fraction) const
{
    for(int I=0;I<2;++I){
        FVector P=Leaves[I]->GetRelativeLocation();
        const double X=(I?1.:-1.)*(52.4+108.*Fraction);
        if(!FMath::IsNearlyEqual(P.X,X,.005)){
            P.X=X;
            Leaves[I]->SetRelativeLocation(P);
        }
    }
}
void ASurveyPort::InstallPlatform(int Stop,bool Iris,const FString& Name,const FString& Code)
{
    auto* Dock=NewObject<USceneComponent>(this);
    Dock->SetupAttachment(GetRootComponent());
    Dock->SetMobility(EComponentMobility::Static);
    Dock->SetRelativeTransform(PlatformFrame(Stop));
    Dock->RegisterComponent();
    PlatformDoors.Add(Stop,FitDoors(Dock,216.,Stop<0?30.:0.,true));
    const FColor Accent=Iris?FColor(204,190,255):FColor(145,251,220);
    for(int Hand:{-1,1}){
        for(int Facing:{-1,1}){
            const double X=Hand*500.+Facing*13.8,Yaw=Facing>0?0.:180.;
            Legend(Dock,Code,{X,610,303.},Yaw,15.f,FColor::White);
            auto* Status=Legend(Dock,TEXT(""),{X,610,281.},Yaw,10.f,Accent);
            PlatformBoards.Add({Stop,Status});
        }
        Lamp(Dock,{Hand*515.,335.,236.},Iris?FLinearColor(.48f,.29f,1.f):FLinearColor(.13f,1.f,.77f),320.,620.);
        Lamp(Dock,{Hand*535.,716.,289.},FLinearColor(.83f,.91f,1.f),170.,540.);
        Legend(Dock,Code.Left(2)+TEXT("   /   NETWORK"),{Hand*735.,943.,212.},-90.,13.f,Accent);
        const bool Clinic=Stop>=0 && InteriorStops[Stop].Network==TEXT("Metro0") && Iris;
        Legend(Dock,Clinic?TEXT("<  CLINIC  +   VIA TRACK END"):Name,
            {Hand*735.,943.,165.},-90.,FMath::Min(13.,330./FMath::Max(Name.Len(),1)),FColor::White);
    }
    Legend(Dock,Name,{0,241.,307.},90.,FMath::Min(18.,350./FMath::Max(Name.Len(),1)),FColor::White);
}
ASurveyPort::FCoachDoors ASurveyPort::FitCoach(USceneComponent* Root,bool Express,const FString& Code)
{
    auto* Body=NewObject<UStaticMeshComponent>(this);
    Body->SetupAttachment(Root);
    Body->SetMobility(EComponentMobility::Movable);
    Body->SetStaticMesh(Model(Express?TEXT("ExpressCoach"):TEXT("DistrictCoach")));
    Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Body->SetCanEverAffectNavigation(false);
    Body->RegisterComponent();
    for(int S:{-1,1}){
        Lamp(Root,{S*(Express?420.:235.),0,229.},FLinearColor(.52f,.81f,1.f),145.,460.);
        Legend(Root,Code,{0,S*193.,252.},S*90.,12.f,FColor::White);
        Legend(Root,Code.Left(2)+TEXT("   /   MERIDIAN"),{S*(Express?826.:486.),0,45.},S>0?0.:180.,8.f,FColor(166,217,226));
    }
    Lamp(Root,{0,0,248.},FLinearColor(1.f,.83f,.63f),115.,360.);
    return {FitDoors(Root,-191.,0.,false),FitDoors(Root,191.,0.,false)};
}
void ASurveyPort::SetTransitDoors(const FCoachDoors& Coach,int From,int To,double Side,double Elapsed,double Duration)
{
    const double Depart=1.-FMath::SmoothStep(0.,DoorSeconds,Elapsed);
    const double Arrive=FMath::SmoothStep(Duration-DoorSeconds,Duration,Elapsed);
    PlatformDoors.FindChecked(From).Open(Depart);
    PlatformDoors.FindChecked(To).Open(Arrive);
    const double Open=FMath::Max(Depart,Arrive);
    Coach.Left.Open(Side<0.?Open:0.);
    Coach.Right.Open(Side>0.?Open:0.);
}
