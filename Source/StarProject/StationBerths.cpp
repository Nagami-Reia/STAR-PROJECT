#include "SurveyOrbitalStation.h"
#include "MeridianBerth.h"
#include "Components/RectLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"

using namespace MeridianBerth;
using namespace MeridianStation;

void ASurveyOrbitalStation::InstallBerths()
{
    auto Part=[&](FString Name) {
        auto* C=CreateDefaultSubobject<UProceduralMeshComponent>(*Name);
        C->SetupAttachment(Hull);C->SetMobility(EComponentMobility::Movable);
        C->SetCollisionEnabled(ECollisionEnabled::QueryOnly);C->SetCollisionResponseToAllChannels(ECR_Block);
        for(int I=0;I<FirstDetailSection;++I)C->SetMaterial(I,Hull->GetMaterial(I));
        return C;
    };
    AxialShell=Part(TEXT("AxialPassageShell"));
    auto* Composite=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Survey/OrbitalStation/M_AxialComposite"));
    if(Composite)for(int Layer:{0,1})AxialShell->SetMaterial(Layer,Composite);
    AxialGlass=CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("AxialPressureGlass"));
    AxialGlass->SetupAttachment(Hull);
    AxialGlass->SetMobility(EComponentMobility::Movable);
    AxialGlass->SetMaterial(0,Glazing->GetMaterial(0));
    AxialGlass->SetCastShadow(false);
    AxialGlass->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    AxialGlass->SetCollisionResponseToAllChannels(ECR_Block);
    AxialGlass->SetCollisionResponseToChannel(ECC_Visibility,ECR_Ignore);
    for(int I=0;I<(2+PortCount)*2;++I) {
        auto* Leaf=Part(FString::Printf(TEXT("PressureLeaf%d"),I));
        if(I>=4)Leaf->SetMaterial(0,AxialShell->GetMaterial(0));
        PressureLeaves.Add(Leaf);
    }
    auto Sign=[&](FName Name,FVector Metres,double Yaw,float Size,const TCHAR* Caption) {
        auto* C=CreateDefaultSubobject<UTextRenderComponent>(Name);C->SetupAttachment(Hull);
        C->SetRelativeLocation(Metres*100.);C->SetRelativeRotation(FRotator(0,Yaw,0));
        C->SetHorizontalAlignment(EHTA_Center);C->SetVerticalAlignment(EVRTA_TextCenter);
        C->SetWorldSize(Size);C->SetTextRenderColor(FColor(246,218,166));C->SetText(FText::FromString(Caption));
        C->SetTextMaterial(LoadObject<UMaterialInterface>(nullptr,TEXT("/Engine/EngineMaterials/UnlitText")));
        C->SetCastShadow(false);C->SetCullDistance(24000.);return C;
    };
    const double Mid=(InsideGate+OutsideGate)*.5;
    PressureDisplay=Sign(TEXT("AirlockManometer"),{PadCenterX+2.516,Mid,DeckZ+1.63},180,10,TEXT(""));
    Sign(TEXT("SillValveLabels"),{PadCenterX+2.516,Mid,DeckZ+1.19},180,8,TEXT("F   FILL     /     G   VENT"));
    Sign(TEXT("ApronCall"),{PadCenterX+3.02,OutsideGate+.773,DeckZ+1.69},90,6.4,TEXT("AIRLOCK\nF  CALL"));
    Sign(TEXT("TransferCall"),{PadCenterX+2.28,InsideGate-.433,DeckZ+1.69},-90,6.4,TEXT("AIRLOCK\nF  CALL"));
    PressureGauge=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("AirlockGasColumn"));
    PressureGauge->SetupAttachment(Hull);PressureGauge->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube")));
    PressureGauge->SetMaterial(0,Hull->GetMaterial(2));PressureGauge->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    PressureGauge->SetCastShadow(false);
    Sign(TEXT("AxialArrivalEast"),{295.075,120.4,HubFloor+3.28},0,15,TEXT("LIFT 01    /    HABITATS  A + B   >"));
    Sign(TEXT("AxialArrivalWest"),{294.925,120.4,HubFloor+3.28},180,15,TEXT("TENDER   /   AXIAL 02    >"));
    for(int J=0;J<2;++J) {
        auto* L=CreateDefaultSubobject<URectLightComponent>(*FString::Printf(TEXT("AxialConcourse%d"),J));
        L->SetupAttachment(Hull);L->SetRelativeLocation(FVector(289.+12.*J,121.,HubFloor+3.83)*100.);
        L->SetRelativeRotation(FRotator(-90,0,0));L->SetIntensityUnits(ELightUnits::Lumens);
        L->SetIntensity(510.f);L->SetAttenuationRadius(1190.f);L->SetSourceWidth(380.f);L->SetSourceHeight(18.f);
        L->SetLightColor({.81,.92,1.});L->SetCastShadows(false);L->SetSpecularScale(.05f);L->MaxDrawDistance=8000.f;
    }
    for(int I=0;I<PortCount;++I) {
        auto* Bridge=Part(FString::Printf(TEXT("PressureBridge%d"),I));
        for(int Layer:{0,1})Bridge->SetMaterial(Layer,AxialShell->GetMaterial(Layer));
        PortBridges.Add(Bridge);
        auto* Threshold=CreateDefaultSubobject<URectLightComponent>(*FString::Printf(TEXT("BridgeLight%d"),I));
        Threshold->SetupAttachment(Bridge);
        Threshold->SetMobility(EComponentMobility::Movable);
        Threshold->SetRelativeLocation({0,110,208});
        Threshold->SetRelativeRotation(FRotator(-90,0,0));
        Threshold->SetIntensityUnits(ELightUnits::Lumens);
        Threshold->SetIntensity(74.f);Threshold->SetSourceWidth(114.f);Threshold->SetSourceHeight(18.f);
        Threshold->SetLightColor({1.f,.86f,.68f});Threshold->SetAttenuationRadius(340.f);
        Threshold->SetSpecularScale(.045f);Threshold->SetCastShadows(false);
        Threshold->MaxDrawDistance=4200.f;Threshold->MaxDistanceFadeRange=800.f;
        Sign(*FString::Printf(TEXT("CollarMark%d"),I),{PortX(I),CollarY+.018,HubFloor+2.72},90,12,PortName(I));
        Sign(*FString::Printf(TEXT("LobbyMark%d"),I),{PortX(I),125.866,HubFloor+3.60},-90,13,PortName(I));
        Sign(*FString::Printf(TEXT("ReturnMark%d"),I),{PortX(I),116.15,HubFloor+2.12},90,14,TEXT("<   LIFT 01   /   HABITATS"));
        for(int J=0;J<=WindowBays;++J) {
            const double Y=J==0?121.:BayY(J-1);
            auto* L=CreateDefaultSubobject<URectLightComponent>(*FString::Printf(TEXT("HubStrip%d_%d"),I,J));
            L->SetupAttachment(Hull);L->SetRelativeLocation(FVector(PortX(I),Y,HubFloor+(J?2.85:3.96))*100.);
            L->SetRelativeRotation(FRotator(-90,0,0));L->SetIntensityUnits(ELightUnits::Lumens);
            L->SetIntensity(J?248.f:540.f);L->SetSourceWidth(32);L->SetSourceHeight(196);
            L->SetLightColor(J?FLinearColor(.82,.94,1.):FLinearColor(1.,.89,.70));
            L->SetAttenuationRadius(J?920.f:1400.f);L->SetCastShadows(false);L->SetSpecularScale(.06f);
            L->MaxDrawDistance=12500.f;L->MaxDistanceFadeRange=2400.f;
        }
    }
}

void ASurveyOrbitalStation::ConstructBerths()
{
    BuildBerthHall(*AxialShell,*AxialGlass);
    for(int Bank=0;Bank<2+PortCount;++Bank) {
        const double Width=Bank==0?2.65:Bank==1?1.84:.92;
        const double Height=Bank==0?3.40:Bank==1?3.20:2.40;
        for(int S=0;S<2;++S)BuildPressureLeaf(*PressureLeaves[2*Bank+S],Width,Height);
    }
    for(auto& B:PortBridges)BuildBridge(*B);
    AdvanceBerths(0.);
}

int ASurveyOrbitalStation::AirlockZone(FVector Eye) const
{
    const FVector P=GetActorTransform().InverseTransformPosition(Eye)*.01;
    if(FMath::Abs(P.X-PadCenterX)>3.35 || P.Z<DeckZ || P.Z>DeckZ+3.4 || P.Y>OutsideGate+3. || P.Y<InsideGate-3.)
        return INDEX_NONE;
    return P.Y>OutsideGate-.48?0:P.Y<InsideGate+.48?2:1;
}
void ASurveyOrbitalStation::SetAirlockTarget(bool Pressurize)
{
    InsideRequested=Pressurize;LastGaugeReading=INDEX_NONE;
}
void ASurveyOrbitalStation::RestoreAirlock(double Pressure,bool Interior)
{
    InsideRequested=Interior;PressurePa=FMath::Clamp(Pressure,0.,CabinPa);
    LockOpen[0]=PressurePa==0.?1.:0.;
    LockOpen[1]=PressurePa==CabinPa?1.:0.;
    AdvanceBerths(0.);
}
void ASurveyOrbitalStation::RestoreBerth(int Port,bool HatchOpen)
{
    SetBerthedVessel(Port,HatchOpen);
    for(int I=0;I<PortCount;++I){BridgeOut[I]=Port==I?1.:0.;PortOpen[I]=Port==I && HatchOpen?1.:0.;}
    AdvanceBerths(0.);
}
FString ASurveyOrbitalStation::AirlockReadout() const
{
    const TCHAR* StateLabel=AirlockState==0?(InsideRequested?TEXT("TRANSFER OPEN"):TEXT("APRON OPEN")):
        AirlockState==1?TEXT("SEALING"):AirlockState==2?(InsideRequested?TEXT("FILLING"):TEXT("VENTING")):
        AirlockState==3?TEXT("UNLATCHING"):TEXT("CLEAR THRESHOLD");
    const double KPa=LastGaugeReading==INDEX_NONE?PressurePa*.001:LastGaugeReading*.1;
    return FString::Printf(TEXT("AIRLOCK   %.1f kPa   /   %s"),KPa,StateLabel);
}
void ASurveyOrbitalStation::SetBerthedVessel(int Port,bool HatchClear)
{
    BerthedPort=ValidPort(Port)?Port:INDEX_NONE;BerthHatchClear=HatchClear;
}
bool ASurveyOrbitalStation::BridgeWalkable(int Port) const
{
    return ValidPort(Port) && Port==BerthedPort && BridgeOut[Port]>=.999 && PortOpen[Port]>=.999;
}
void ASurveyOrbitalStation::AdvanceBerths(double Dt)
{
    const int Dest=InsideRequested?1:0,Other=1-Dest;
    const auto* PC=GetWorld()?GetWorld()->GetFirstPlayerController():nullptr;
    const APawn* Passenger=PC?PC->GetPawn():nullptr;
    const FVector Eye=Passenger?GetActorTransform().InverseTransformPosition(Passenger->GetActorLocation())*.01:FVector::ZeroVector;
    const bool Occupied=FMath::Abs(Eye.X-PadCenterX)<(Other?2.2:3.) && Eye.Z>DeckZ && Eye.Z<DeckZ+3.5 &&
        FMath::Abs(Eye.Y-(Other?InsideGate:OutsideGate))<.64;
    const double Target=InsideRequested?CabinPa:0.;
    const int OldState=AirlockState;
    if(LockOpen[Other]>0.) {
        AirlockState=Occupied?4:1;
        LockOpen[Other]=FMath::Clamp(LockOpen[Other]+(Occupied?Dt:-Dt),0.,1.);
    } else if(PressurePa!=Target) {
        AirlockState=2;
        // Constant-volume chamber with an effective pumping time constant in seconds.
        PressurePa=Target+(PressurePa-Target)*FMath::Exp(-Dt/(InsideRequested?2.1:1.7));
        if(FMath::Abs(PressurePa-Target)<180.)PressurePa=Target;
    } else {
        LockOpen[Dest]=FMath::Min(1.,LockOpen[Dest]+Dt);AirlockState=LockOpen[Dest]<1.?3:0;
    }
    const int Reading=FMath::RoundToInt(PressurePa/100.);
    // Hold the digits for several frames so temporal AA does not blend consecutive
    // numbers. The bar and door interlocks always use the live chamber pressure.
    GaugeElapsed+=Dt;
    if(LastGaugeReading==INDEX_NONE || OldState!=AirlockState || Dt==0. ||
        (Reading!=LastGaugeReading && (GaugeElapsed>=.15 || PressurePa==Target))) {
        LastGaugeReading=Reading;GaugeElapsed=0.;
        PressureDisplay->SetText(FText::FromString(AirlockReadout().Replace(TEXT("   /   "),TEXT("\n"))));
    }
    if(AirlockState==2 || OldState!=AirlockState || Dt==0.) {
        const double Length=FMath::Max(.018,1.92*PressurePa/CabinPa),Mid=(OutsideGate+InsideGate)*.5;
        PressureGauge->SetRelativeScale3D({.014,Length,.052});
        PressureGauge->SetRelativeLocation(FVector(PadCenterX+2.517,Mid-.96+Length*.5,DeckZ+1.36)*100.);
    }
    for(int I=0;I<PortCount;++I) {
        const bool Docked=BerthedPort==I;
        // Interlock the station shutter with the completed, supported gangway.
        const bool OnSill=FMath::Abs(Eye.X-PortX(I))<1.25 && FMath::Abs(Eye.Y-CollarY)<.72 && Eye.Z>HubFloor && Eye.Z<HubFloor+3.;
        const bool Walk=Docked && (BerthHatchClear || (OnSill && PortOpen[I]>0.)) && BridgeOut[I]>=1.;
        PortOpen[I]=FMath::Clamp(PortOpen[I]+(Walk?Dt:-Dt),0.,1.);
        if(Docked || PortOpen[I]==0.)BridgeOut[I]=FMath::Clamp(BridgeOut[I]+(Docked?Dt:-Dt),0.,1.);
        auto* B=PortBridges[I].Get();
        // The wall end stays seated in its socket throughout extension.
        B->SetRelativeLocation(Sill(I));
        B->SetRelativeScale3D(FVector(1.,FMath::Max(.001,BridgeOut[I]),1.));
        if(B->IsVisible()!=(BridgeOut[I]>.001))B->SetVisibility(BridgeOut[I]>.001,true);
        B->SetCollisionEnabled(BridgeOut[I]>.001?ECollisionEnabled::QueryOnly:ECollisionEnabled::NoCollision);
    }
    for(int B=0;B<2+PortCount;++B) {
        const double Half=B==0?2.65:B==1?1.84:.92;
        const FVector Base=B<2?FVector(PadCenterX,B==0?OutsideGate:InsideGate,DeckZ+.025)*100.:Sill(B-2)-FVector(0,16,0);
        const double Fraction=B<2?LockOpen[B]:PortOpen[B-2];
        for(int S=0;S<2;++S)PressureLeaves[2*B+S]->SetRelativeLocation(
            Base+FVector((S?1.:-1.)*Half*(.5+FMath::SmoothStep(0.,1.,Fraction))*100.,0,0));
    }
}
