#include "FreightInterior.h"
#include "SurveyAtmosphereModel.h"
#include "SurveyTerrain.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInterface.h"

namespace
{
FTransform LeafPose(int Door, double Side, double Open)
{
    return FTransform(FQuat::Identity, FVector(Door*FStationRoom::InnerSill, Side*(.375+.761*Open), 0.)*100.);
}

template<class T>
T* RoomPart(AActor& Owner, USceneComponent* Parent, const FTransform& Local)
{
    auto* Part = NewObject<T>(&Owner);
    Part->SetMobility(EComponentMobility::Movable);
    Part->SetupAttachment(Parent);
    Part->SetRelativeTransform(Local);
    return Part;
}
}

double FStationRoom::Depth() const
{
    return Kind == EStationRoom::Workroom ? 10.31 : Kind == EStationRoom::Pod ? 6.47 : 11.75;
}

FName FStationRoom::Lining() const
{
    switch(Kind)
    {
    case EStationRoom::Workroom: return TEXT("Workroom");
    case EStationRoom::Pod: return TEXT("PodRoom");
    default: return TEXT("ControlRoom");
    }
}

void FStationRoom::Install(AActor& Owner, UStaticMesh* Shell, UStaticMesh* Leaf, UStaticMesh* Cube, UMaterialInterface* Glass)
{
    const FVector Origin = Frame.GetLocation();
    OutsidePa = SurveyAtmosphere::Sample(SurveyAtmosphere::GetPlanet(0),
        (Origin.Size()-SurveyTerrain::MeanRadius)*.01, FMath::Asin(Origin.GetSafeNormal().Z)).PressurePa;
    PressurePa = OutsidePa;
    auto* Root = RoomPart<USceneComponent>(Owner, Owner.GetRootComponent(), Frame.GetRelativeTransform(Owner.GetActorTransform()));
    Root->RegisterComponent();
    auto Solid = [&](UStaticMeshComponent* Part, UStaticMesh* Mesh)
    {
        Part->SetStaticMesh(Mesh);
        Part->SetCollisionProfileName(TEXT("BlockAll"));
        Part->SetCollisionResponseToChannel(ECC_GameTraceChannel1, ECR_Block);
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->SetCanEverAffectNavigation(false);
        Solids.Add(Part);
    };
    auto* Liner = RoomPart<UStaticMeshComponent>(Owner,Root,FTransform::Identity);
    Solid(Liner,Shell);
    Liner->RegisterComponent();
    auto* Pair = RoomPart<UInstancedStaticMeshComponent>(Owner,Root,FTransform::Identity);
    Solid(Pair,Leaf);
    for(int Door=0;Door<2;++Door)
        for(double Side : {-1.,1.}) Pair->AddInstance(LeafPose(Door,Side,0.));
    Pair->RegisterComponent();
    Leaves = Pair;
    // Panes transmit the camera and optical survey trace, but stop a suit or hull.
    auto Pane = [&](FVector At, FVector Size)
    {
        auto* Window = RoomPart<UStaticMeshComponent>(Owner,Root,FTransform(FQuat::Identity,At*100.,Size));
        Solid(Window,Cube);
        Window->SetMaterial(0,Glass);
        Window->SetCastShadow(false);
        Window->SetCollisionResponseToChannel(ECC_Visibility,ECR_Ignore);
        Window->ComponentTags.Add(TEXT("FreightWindow"));
        Window->RegisterComponent();
    };
    for(double Side : {-1.,1.})
    {
        if(Kind == EStationRoom::Workroom)
            for(double X : {5.75,7.89}) Pane({X,Side*2.91,1.66},{1.25,.032,1.145});
        else if(Kind == EStationRoom::Pod)
            Pane({4.285,Side*1.63,1.435},{1.49,.032,1.13});
        else
            Pane({0.,Side*2.31,1.79},{.035,1.27,1.57});
    }

    auto* FontMaterial = LoadObject<UMaterialInterface>(nullptr,TEXT("/Engine/EngineMaterials/UnlitText"));
    auto Sign = [&](FVector At, double Yaw, float Size, const FString& Text)
    {
        auto* T = RoomPart<UTextRenderComponent>(Owner,Root,FTransform(FRotator(0,Yaw,0),At*100.));
        T->SetTextMaterial(FontMaterial);
        T->SetText(FText::FromString(Text));
        T->SetTextRenderColor(FColor(244,225,173));
        T->SetHorizontalAlignment(EHTA_Center);
        T->SetVerticalAlignment(EVRTA_TextCenter);
        T->SetWorldSize(Size);
        T->SetCullDistance(6200.f);
        T->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        T->RegisterComponent();
        return T;
    };
    const bool Compact = Kind == EStationRoom::Pod;
    const double Height = Compact ? 2.255 : Kind == EStationRoom::Control ? 3.47 : 2.67;
    Sign({Depth()-.158,0.,Compact?1.983:2.14},180.,Compact?10.f:16.f,Label);
    if(!Compact)
    {
        FString Station,Role;
        Label.Split(TEXT("  /  "),&Station,&Role);
        Sign({-.232,0.,2.345},180.,10.8f,Station);
        Sign({InnerSill+.233,0.,2.345},0.,11.f,TEXT("AIRLOCK"));
        Sign({InnerSill-.233,0.,2.345},180.,11.f,Role);
        Sign({.233,0.,2.345},0.,11.f,TEXT("EXTERIOR"));
    }
    for(int Door=0; Door<2; ++Door)
    {
        const double X = Door*InnerSill;
        Indicators[Door] = Sign({X-.254,1.09,1.344},180.,5.1f,TEXT(""));
        Sign({X+.253,-1.09,1.344},0.,5.6f,Door ? TEXT("LOCK") : TEXT("EXIT"));
    }
    auto Light = [&](FVector At, float Output, float Radius, FLinearColor Color)
    {
        auto* L = RoomPart<UPointLightComponent>(Owner,Root,FTransform(At*100.));
        L->SetIntensityUnits(ELightUnits::Lumens);
        L->SetLightColor(Color);
        L->SetIntensity(Output);
        L->SetAttenuationRadius(Radius);
        L->SetCastShadows(false);
        L->SetSourceRadius(28.f);
        L->SetSpecularScale(.18f);
        L->MaxDrawDistance=5500.f;
        L->RegisterComponent();
        return L;
    };
    ChamberLight = Light({1.21,0.,Height-.34},93.f,235.f,{.58f,.84f,1.f});
    Light({Depth()-1.95,0.,Height-.39},Compact?104.f:350.f,495.f,{1.f,.86f,.65f});
    if(!Compact) Light({4.03,0.,Height-.43},235.f,420.f,{.69f,.84f,1.f});
    UpdateIndicators();
}

void FStationRoom::SetNear(bool Near)
{
    if(bNear == Near) return;
    bNear = Near;
    if(!Near)
    {
        Requested=INDEX_NONE;
        MovePair(0,0.);
        MovePair(1,0.);
        PressurePa=OutsidePa;
        UpdateIndicators();
    }
    for(const auto& Entry : Solids)
        if(auto* Part = Entry.Get()) Part->SetCollisionEnabled(Near ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
}

int FStationRoom::Zone(FVector Eye) const
{
    if(!bNear) return INDEX_NONE;
    const FVector P=Local(Eye);
    if(P.Z<.54 || P.Z>2.65 || FMath::Abs(P.Y)>1.50 || P.X < -2.6 || P.X > InnerSill+2.4)
        return INDEX_NONE;
    return P.X < .34 ? 0 : P.X > InnerSill-.34 ? 2 : 1;
}

bool FStationRoom::Use(FVector Eye, bool Vent)
{
    const int At = Zone(Eye);
    if(At==INDEX_NONE || (Vent && At!=1)) return false;
    CalledFrom=At;
    Requested = At==0 || Vent ? 0 : 1;
    return true;
}

void FStationRoom::MovePair(int Door, double Value)
{
    if(Travel[Door]==Value) return;
    Travel[Door]=Value;
    if(auto* Panels=Leaves.Get())
        for(int Side=0; Side<2; ++Side)
            Panels->UpdateInstanceTransform(2*Door+Side,LeafPose(Door,Side ? 1. : -1.,Value),false,Side==1,true);
}

void FStationRoom::UpdateIndicators()
{
    const int Readout = Travel[0]>=1. ? 0 : Travel[1]>=1. ? 1 : Requested==INDEX_NONE ? 2 : 3;
    if(LastReadout==Readout) return;
    LastReadout=Readout;
    for(int Door=0;Door<2;++Door)
    {
        if(auto* T=Indicators[Door].Get())
        {
            T->SetText(FText::FromString(Readout==Door ? TEXT("OPEN") : Readout==3 ? TEXT("WAIT") : TEXT("CALL")));
            T->SetTextRenderColor(Readout==Door ? FColor(127,255,182) : FColor(255,211,108));
        }
    }
    if(auto* L=ChamberLight.Get())
        L->SetLightColor(Readout==3 ? FLinearColor(1.f,.46f,.13f) : FLinearColor(.56f,.85f,1.f));
}

void FStationRoom::Advance(FVector Eye, double Seconds)
{
    if(!bNear || (Requested==INDEX_NONE && Travel[0]==0. && Travel[1]==0.)) return;
    const FVector P=Local(Eye);
    const bool EnteredLock=(CalledFrom==0 && P.X>.70) || (CalledFrom==2 && P.X<InnerSill-.70);
    const bool LeftLock=CalledFrom==1 && ((Requested==0 && P.X<-.70) || (Requested==1 && P.X>InnerSill+.70));
    if(EnteredLock || LeftLock) Requested=INDEX_NONE;
    if(P.X < -3.1 || P.X > InnerSill+2.8 || FMath::Abs(P.Y)>1.92 || P.Z<.3 || P.Z>3.1)
        Requested=INDEX_NONE;
    // Close the first door fully before equalising. Hold for a suit straddling the sill.
    for(int Door=0; Door<2; ++Door)
    {
        if(Door==Requested || Travel[Door]==0.) continue;
        if(FMath::Abs(P.X-Door*InnerSill)<.60 && FMath::Abs(P.Y)<1.23 && P.Z>.25 && P.Z<3.15)
        {
            MovePair(Door,1.);
            UpdateIndicators();
            return;
        }
        MovePair(Door,FMath::Max(0.,Travel[Door]-Seconds*1.8));
        UpdateIndicators();
        return;
    }
    if(Requested!=INDEX_NONE)
    {
        const double Target = Requested==0 ? OutsidePa : InsidePa;
        if(PressurePa!=Target)
            PressurePa=FMath::FInterpConstantTo(PressurePa,Target,Seconds,45000.);
        else
            MovePair(Requested,FMath::Min(1.,Travel[Requested]+Seconds*1.8));
    }
    UpdateIndicators();
}

void FStationRoom::RestoreThreshold(FVector Eye)
{
    if(Zone(Eye)==INDEX_NONE) return;
    const FVector P=Local(Eye);
    if(FMath::Abs(P.Y)>.77) return;
    for(int Door=0; Door<2; ++Door)
    {
        if(FMath::Abs(P.X-Door*InnerSill)>.47) continue;
        // A checkpoint can be taken halfway through either open doorway.
        MovePair(1-Door,0.);
        Requested=Door;
        CalledFrom=Door*2;
        PressurePa=Door ? InsidePa : OutsidePa;
        MovePair(Door,1.);
        UpdateIndicators();
    }
}

FString FStationRoom::Hint(FVector Eye) const
{
    const int At=Zone(Eye);
    if(At==INDEX_NONE) return {};
    FString Action;
    if(Requested!=INDEX_NONE && Travel[Requested]<1.)
    {
        const int Other=1-Requested;
        if(Travel[Other]>0.) Action=FMath::Abs(Local(Eye).X-Other*InnerSill)<.60 ?
            TEXT("Step clear of the sill") : TEXT("Sealing airlock");
        else Action=PressurePa!=(Requested ? InsidePa : OutsidePa) ? TEXT("Equalizing") : TEXT("Opening");
    }
    else if(At==1) Action=TEXT("F  Pressurize to room     G  Vent to yard");
    else if(Travel[At/2]>=1.) Action=TEXT("Walk into airlock");
    else Action=TEXT("F  Call airlock");
    return FString::Printf(TEXT("%s   |   LOCK %.1f kPa   |   %s"),*Label,PressurePa*.001,*Action);
}
