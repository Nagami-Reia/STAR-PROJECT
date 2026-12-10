#include "StationResidence.h"
#include "SurveyOrbitalStation.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"

using namespace StationLife;

namespace
{
// Keep instance origins near their furniture. Packing a transform about the
// spindle would amplify angular quantization by the entire gravity-disc radius.
int ClusterAt(int Zone,FVector P,FVector& Centre)
{
    if(!Zone) {Centre=FVector(410,47,90)*100.;return 0;}
    const double Middle=Zone==1?0.:180.;
    const double Deg=FMath::FindDeltaAngleDegrees(Middle,FMath::RadiansToDegrees(FMath::Atan2(P.Z,P.Y)));
    const int Bay=FMath::Clamp(FMath::RoundToInt(Deg/3.),-21,21);
    const int Lane=FMath::Clamp(FMath::RoundToInt(P.X/4000.),-2,2);
    Centre=MeridianHabitat::DeckFrame(Lane*40.,Middle+3.*Bay).GetLocation();
    return Zone*1000+(Bay+21)*5+Lane+2;
}
UTextRenderComponent* MakeText(ASurveyOrbitalStation* Owner,USceneComponent* Parent)
{
    auto* Text=NewObject<UTextRenderComponent>(Owner);
    Text->SetupAttachment(Parent);Text->SetMobility(EComponentMobility::Movable);
    Text->SetHorizontalAlignment(EHTA_Center);Text->SetVerticalAlignment(EVRTA_TextCenter);
    Text->SetTextMaterial(LoadObject<UMaterialInterface>(nullptr,TEXT("/Engine/EngineMaterials/UnlitText")));
    Text->SetCastShadow(false);Text->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Text->SetCanEverAffectNavigation(false);Text->SetVisibility(false);Text->RegisterComponent();
    return Text;
}
template<typename F> void Nearby(const TMap<FIntVector,TArray<int>>& Grid,FVector Eye,int Radius,F Visit)
{
    const FIntVector Cell=FLayout::Cell(Eye);
    for(int X=-Radius;X<=Radius;++X) for(int Y=-Radius;Y<=Radius;++Y) for(int Z=-Radius;Z<=Radius;++Z)
        if(const auto* Ids=Grid.Find(Cell+FIntVector(X,Y,Z))) for(int Id:*Ids) Visit(Id);
}
}

void UStationResidence::BeginPlay()
{
    Super::BeginPlay();OwnerStation=CastChecked<ASurveyOrbitalStation>(GetOwner());
    Plan.Build();Instances.SetNum(Plan.Props.Num());
    for(int I=0;I<Plan.Props.Num();++I) {
        const auto& P=Plan.Props[I];
        if(!Models.Contains(P.Mesh)) {
            const bool City=P.Mesh==TEXT("PlantBed") || P.Mesh==TEXT("BasaltSamples");
            const FString Path=FString(City?TEXT("/Game/Survey/OrbitalStation/City/SM_"):TEXT("/Game/Survey/OrbitalStation/Residence/SM_"))+P.Mesh.ToString();
            Models.Add(P.Mesh,LoadObject<UStaticMesh>(nullptr,*Path));
        }
        FVector Centre;const int Key=ClusterAt(P.Zone,P.Closed.GetLocation(),Centre);
        auto& C=Clusters.FindOrAdd(Key);C.Zone=P.Zone;C.Centre=Centre;C.Props.Add(I);
        Instances[I].Cluster=Key;
        if(!P.Control.IsNone()) Drives.FindOrAdd(P.Control).Add(I);
    }
    Hand=MakeText(OwnerStation,OwnerStation->GetRootComponent());
    Hand->SetTextRenderColor(FColor(255,221,148));Hand->SetWorldSize(5.7f);
    HandPlate=NewObject<UStaticMeshComponent>(OwnerStation);
    HandPlate->SetupAttachment(Hand);HandPlate->SetMobility(EComponentMobility::Movable);
    HandPlate->SetStaticMesh(Models.FindRef(TEXT("SignBoard")));HandPlate->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    HandPlate->SetCanEverAffectNavigation(false);HandPlate->SetCastShadow(false);HandPlate->SetRelativeLocation({-1.8,0,0});
    HandPlate->SetVisibility(false);HandPlate->RegisterComponent();
    InstallDirectories();InstallAudio();
}

void UStationResidence::ClusterVisible(FResidenceCluster& C,bool Show)
{
    if(C.Active==Show)return;
    C.Active=Show;
    if(!Show) {
        for(auto* Group:C.Groups) {Groups.RemoveSingleSwap(Group);Group->DestroyComponent();}
        C.Groups.Reset();
        for(int I:C.Props) {Instances[I].Group=nullptr;Animation.Remove(I);}
        return;
    }
    TMap<TTuple<FName,bool,float>,UInstancedStaticMeshComponent*> Batch;
    for(int I:C.Props) {
        const auto& P=Plan.Props[I];
        UStaticMesh* Mesh=Models.FindRef(P.Mesh);if(!Mesh)continue;
        auto*& Group=Batch.FindOrAdd(MakeTuple(P.Mesh,P.Solid,P.Range));
        if(!Group) {
            Group=NewObject<UInstancedStaticMeshComponent>(OwnerStation);
            Group->SetMobility(EComponentMobility::Movable);Group->SetupAttachment(OwnerStation->ResidenceParent(C.Zone));
            Group->SetRelativeLocation(C.Centre);Group->SetStaticMesh(Mesh);
            Group->SetCanEverAffectNavigation(false);
            Group->SetCollisionEnabled(P.Solid?ECollisionEnabled::QueryOnly:ECollisionEnabled::NoCollision);
            Group->SetCollisionResponseToAllChannels(ECR_Block);
            Group->SetCullDistances((P.Range-15.f)*100.f,P.Range*100.f);
            Group->SetCastShadow(P.Solid);
            Groups.Add(Group);C.Groups.Add(Group);
        }
        auto& Entry=Instances[I];Entry.Group=Group;Entry.Slot=Group->AddInstance(PropPose(I,Target(I)));
    }
    for(auto* Group:C.Groups)Group->RegisterComponent();
}

float UStationResidence::Target(int I) const
{
    const auto& P=Plan.Props[I];
    switch(P.Motion) {
    case EMotion::Toggle:return Setting(P.Control);
    case EMotion::Enabled:return Setting(P.Control);
    case EMotion::Reading:return !Setting(P.Control);
    case EMotion::Water:return State.Shower==P.Control;
    case EMotion::Service:return Serving(Shift());
    case EMotion::CarriedTray:return State.Seat==P.Control && (State.Tray==EStationTray::Served || State.Tray==EStationTray::Used);
    default:return 0;
    }
}
FTransform UStationResidence::PropPose(int I,float Alpha) const
{
    const auto& P=Plan.Props[I];
    FTransform T=P.Closed;
    if(P.Motion==EMotion::Toggle)T.Blend(P.Closed,P.Open,FMath::SmoothStep(0.f,1.f,Alpha));
    else if(P.Motion!=EMotion::None && Alpha<.5f)T.SetScale3D(FVector(.0001));
    T.AddToTranslation(-Clusters.FindChecked(Instances[I].Cluster).Centre);
    return T;
}
void UStationResidence::SetProp(int I,float Alpha)
{
    auto& E=Instances[I];if(E.Group)E.Group->UpdateInstanceTransform(E.Slot,PropPose(I,Alpha),false,true,true);
}
void UStationResidence::RefreshProps(FName Control,bool Animate)
{
    auto Refresh=[&](int I) {
        if(!Instances[I].Group)return;
        const float To=Target(I);
        if(Animate && Plan.Props[I].Motion==EMotion::Toggle)Animation.FindOrAdd(I,1.f-To);
        else {Animation.Remove(I);SetProp(I,To);}
    };
    if(!Control.IsNone()) {if(auto* List=Drives.Find(Control))for(int I:*List)Refresh(I);}
    else for(auto& Pair:Clusters)if(Pair.Value.Active)for(int I:Pair.Value.Props)
        if(Plan.Props[I].Motion!=EMotion::None)Refresh(I);
}
void UStationResidence::Advance(double Dt,FVector WorldEye)
{
    State.ClockSeconds+=Dt*16.;
    if(!State.Shower.IsNone() && State.ClockSeconds>=State.WaterUntil) {
        FName Outlet=State.Shower;State.Shower=NAME_None;RefreshProps(Outlet);
    }
    const auto Period=Shift();
    if(Period!=PreviousShift) {PreviousShift=Period;++LightRevision;RefreshProps();}
    const FVector DockEye=OwnerStation->GetActorTransform().InverseTransformPosition(WorldEye);
    const FVector WheelEye=OwnerStation->WheelFrame().InverseTransformPosition(WorldEye);
    int Zone=INDEX_NONE;
    if(FVector::DistSquared(DockEye,FVector(410,47,90)*100.)<FMath::Square(24500.))Zone=0;
    else if(FMath::Abs(WheelEye.X)<29000. &&
        FMath::Abs(FVector2D(WheelEye.Y,WheelEye.Z).Size()-MeridianHabitat::FloorRadius*100.)<24500.)
        Zone=WheelEye.Y>=0?1:2;
    const FVector Eye=Zone==0?DockEye:WheelEye;
    const bool Moved=Zone!=LastZone || (Zone!=INDEX_NONE && FVector::DistSquared(Eye,LastEye)>FMath::Square(200.));
    const int Minute=FMath::FloorToInt(FMath::Fmod(State.ClockSeconds,86400.)/60.);
    if(Moved) {
        for(auto& Pair:Clusters) {
            auto& C=Pair.Value;
            ClusterVisible(C,C.Zone==Zone && FVector::DistSquared(C.Centre,Eye)<FMath::Square(C.Active?21500.:19500.));
        }
        LastEye=Eye;LastZone=Zone;
    }
    if(Moved || Minute!=LastMinute) {RefreshSigns(Zone,Eye,Minute!=LastMinute);LastMinute=Minute;}
    for(auto It=Animation.CreateIterator();It;++It) {
        float& A=It.Value();const float To=Target(It.Key());
        A=FMath::FInterpConstantTo(A,To,Dt,2.1f);SetProp(It.Key(),A);
        if(A==To)It.RemoveCurrent();
    }
    UpdateAudio(Zone,Eye,Dt,Moved);
    if(Zone==INDEX_NONE && Hand->IsVisible())Hand->SetVisibility(false,true);
}

void UStationResidence::RefreshSigns(int Zone,FVector Eye,bool MinuteChanged)
{
    TArray<int> Needed;
    if(Zone!=INDEX_NONE)Nearby(Plan.SignCells,Eye,3,[&](int I){
        const auto& S=Plan.Signs[I];
        if(S.Zone==Zone && FVector::DistSquared(S.Pose.GetLocation(),Eye)<FMath::Square(7200.))Needed.Add(I);
    });
    Needed.Sort([&](int A,int B){return FVector::DistSquared(Plan.Signs[A].Pose.GetLocation(),Eye)<
                                        FVector::DistSquared(Plan.Signs[B].Pose.GetLocation(),Eye);});
    if(Needed.Num()>80)Needed.SetNum(80);
    for(int I=0;I<Signs.Num();++I) if(SignIndices[I]!=INDEX_NONE && !Needed.Contains(SignIndices[I])) {
        Signs[I]->SetVisibility(false);SignIndices[I]=INDEX_NONE;
    }
    for(int I:Needed) {
        const auto& S=Plan.Signs[I];int Slot=SignIndices.Find(I);
        if(Slot!=INDEX_NONE && (!S.Clock || !MinuteChanged))continue;
        if(Slot==INDEX_NONE) {
            Slot=SignIndices.Find(INDEX_NONE);
            if(Slot==INDEX_NONE) {Slot=Signs.Add(MakeText(OwnerStation,OwnerStation->ResidenceParent(Zone)));SignIndices.Add(I);}
            SignIndices[Slot]=I;
        }
        auto* T=Signs[Slot].Get();
        T->AttachToComponent(OwnerStation->ResidenceParent(Zone),FAttachmentTransformRules::KeepRelativeTransform);
        T->SetRelativeTransform(S.Pose);T->SetWorldSize(S.Size);T->SetTextRenderColor(S.Ink);
        FString Caption=S.Text;
        if(S.Clock) {const int M=int(State.ClockSeconds/60.)%1440;Caption+=FString::Printf(TEXT("\n%02d:%02d   %s"),M/60,M%60,ShiftName(Shift()));}
        T->SetText(FText::FromString(Caption));T->SetVisibility(true);
    }
}

void UStationResidence::InstallDirectories()
{
    auto Map=[this](int Zone,FTransform Pose,const TCHAR* End) {
        auto* Panel=NewObject<UProceduralMeshComponent>(OwnerStation);
        Panel->SetupAttachment(OwnerStation->ResidenceParent(Zone));Panel->SetRelativeTransform(Pose);
        Panel->SetCollisionEnabled(ECollisionEnabled::NoCollision);Panel->SetCastShadow(false);
        Panel->SetCanEverAffectNavigation(false);Panel->SetCullDistance(9000.);
        const TArray<FVector> V={{0,-116,58},{0,116,58},{0,116,-58},{0,-116,-58}};
        const TArray<FVector2D> UV={{1,0},{0,0},{0,1},{1,1}};
        Panel->CreateMeshSection_LinearColor(0,V,{0,2,1,0,3,2},TArray<FVector>(),UV,TArray<FLinearColor>(),TArray<FProcMeshTangent>(),false);
        Panel->SetMaterial(0,LoadObject<UMaterialInterface>(nullptr,*(FString(TEXT("/Game/Survey/OrbitalStation/Residence/M_Directory"))+End)));
        Panel->RegisterComponent();
    };
    Map(0,FTransform(FVector(402.72,53.76,92.17)*100.),TEXT("A"));
    Map(0,FTransform(FVector(402.72,48.78,92.17)*100.),TEXT("B"));
    for(int Z:{1,2}) Map(Z,FTransform(FRotator(0,180,0),FVector(3.1,-2.9,2.12)*100.)*MeridianHabitat::Landing(Z),Z==1?TEXT("A"):TEXT("B"));
}

const FDevice* UStationResidence::Focus(int Zone,FVector Eye,FVector Dir) const
{
    if(!OwnerStation || Zone<0 || Zone>2)return nullptr;
    const auto Frame=OwnerStation->ResidenceParent(Zone)->GetComponentTransform();
    const FDevice* Best=nullptr;double Score=DBL_MAX;
    Nearby(Plan.DeviceCells,Eye,1,[&](int I){
        const auto& D=Plan.Devices[I];if(D.Zone!=Zone)return;
        const FVector Ray=D.Touch-Eye;const double Distance=Ray.Size(),Depth=Ray.Dot(Dir);
        if(Depth<4. || Distance>245. || Depth<Distance*.85)return;
        const double Miss=(Ray-Depth*Dir).Size();
        if(Miss>FMath::Min(54.,15.+Depth*.16))return;
        const double Rank=Miss+.09*Distance;if(Rank>=Score)return;
        if(!D.Parent.IsNone() && !Setting(D.Parent) && FVector::DistSquared(Eye,D.Approach)>FMath::Square(112.))return;
        FHitResult Hit;
        if(GetWorld()->LineTraceSingleByChannel(Hit,Frame.TransformPosition(Eye),Frame.TransformPosition(D.Touch),
             ECC_Visibility) && Hit.Distance+22.f<Distance)return;
        Best=&D;Score=Rank;
    });
    return Best;
}
void UStationResidence::HandLabel(int Zone,const FDevice* D,FVector Eye,FString Message)
{
    if(!Hand)return;
    if(!D || Zone!=D->Zone){if(Hand->IsVisible())Hand->SetVisibility(false,true);return;}
    const FVector Up=Zone?-FVector(0,Eye.Y,Eye.Z).GetSafeNormal():FVector::ZAxisVector;
    const FVector At=State.Seat==D->Id?D->Seated+D->Facing*67.+(Up^D->Facing)*26.-Up*32.:
        D->Touch+(Eye-D->Touch).GetSafeNormal()*19.+Up*16.;
    const FTransform T(FRotationMatrix::MakeFromXZ((Eye-At).GetSafeNormal(),Up).ToQuat(),At);
    Hand->AttachToComponent(OwnerStation->ResidenceParent(Zone),FAttachmentTransformRules::KeepRelativeTransform);
    Hand->SetRelativeTransform(T);
    if(Message.IsEmpty())Message=Prompt(*D);
    const FText Caption=FText::FromString(Message);
    if(!Hand->Text.EqualTo(Caption)) {
        Hand->SetText(Caption);HandPlate->SetRelativeScale3D({.28,.057*(.62*Message.Len()+2.),.105});
    }
    Hand->SetVisibility(true,true);
}
