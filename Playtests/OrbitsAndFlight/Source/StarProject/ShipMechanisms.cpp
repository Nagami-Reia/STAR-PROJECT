#include "ShipMechanisms.h"
#include "CrewStairs.h"
#include "SurveyShip.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
constexpr double AftPivotY=108.,NosePivotY=88.;
const FVector UpperHinge(87.5,121.8,-29.8), MidHinge(87.5,292.,-107.5);
const TCHAR* LegNames[]={TEXT("AftPortLeg"),TEXT("AftStarboardLeg"),TEXT("NosePortLeg"),TEXT("NoseStarboardLeg")};
FVector Pivot(int I){return FVector(I<2?-461.:103.,(I%2?1.:-1.)*(I<2?AftPivotY:NosePivotY),-44.);}
double Phase(double Value,double Start,double End){return FMath::SmoothStep(Start,End,Value);}
}

void FShipMechanisms::Install(ASurveyShip& Ship)
{
    auto Mesh=[&](const TCHAR* Component,const TCHAR* Asset,USceneComponent* Parent)
    {
        auto* Part=Ship.CreateDefaultSubobject<UStaticMeshComponent>(Component);
        Part->SetupAttachment(Parent);
        const FString Name(Asset);
        const FString Path=Name==TEXT("FlightFuselage")?TEXT("/Game/Survey/CrewCabin/CrewFuselage"):
            Name==TEXT("StairHead")?TEXT("/Game/Survey/CrewCabin/CrewStairHead"):
            Name==TEXT("StairFoot")?TEXT("/Game/Survey/CrewCabin/CrewStairFoot"):
            Name.StartsWith(TEXT("Crew"))?FString(TEXT("/Game/Survey/CrewCabin/"))+Name:
            FString(TEXT("/Game/Survey/Ship/Mechanisms/"))+Name;
        Part->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,*Path));
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->SetCanEverAffectNavigation(false);
        return Part;
    };
    Shell=Mesh(TEXT("ArticulatedFuselage"),TEXT("FlightFuselage"),Ship.GetRootComponent());
    // The pressure shell is modelled as formed sheets. Both faces obstruct direct sunlight.
    Shell->bCastShadowAsTwoSided=true;
    Mesh(TEXT("PressureCollar"),TEXT("PressureCollar"),Shell);
    for(int I=0;I<4;++I)
    {
        Legs[I]=Mesh(LegNames[I],LegNames[I],Shell);
        const FString Shoe=FString(LegNames[I]).LeftChop(3)+TEXT("Shoe");
        Shoes[I]=Mesh(*Shoe,*Shoe,Legs[I]);
        const FString Pad=FString(LegNames[I]).LeftChop(3)+TEXT("Pad");
        Pads[I]=Mesh(*Pad,*Pad,Shoes[I]);
        Doors[I]=Mesh(*FString::Printf(TEXT("GearBay%d"),I),TEXT("GearWellDoor"),Shell);
    }
    StairHead=Mesh(TEXT("UpperStair"),TEXT("StairHead"),Shell);
    StairFoot=Mesh(TEXT("LowerStair"),TEXT("StairFoot"),StairHead);
    StairFoot->SetRelativeLocation(MidHinge-UpperHinge);
    UpperRail=Mesh(TEXT("UpperStairRail"),TEXT("CrewUpperRail"),StairHead);
    LowerRail=Mesh(TEXT("LowerStairRail"),TEXT("CrewLowerRail"),StairFoot);
    auto RailPivot=[](double Y){return CrewStairs::RailCentre(Y)-FVector(0.,0.,88.);};
    UpperRail->SetRelativeLocation(RailPivot(237.)-UpperHinge);
    LowerRail->SetRelativeLocation(RailPivot(292.)-MidHinge);
    StairDoor=Mesh(TEXT("StairCassetteDoor"),TEXT("StairBayDoor"),Shell);
    StairDoor->SetRelativeLocation(FVector(87.5,39.,-50.));
    auto* Cassette=Mesh(TEXT("TelescopingStairCassette"),TEXT("CrewExtensionCassette"),StairFoot);
    Cassette->SetRelativeLocationAndRotation(FVector(0.,76.,-73.),FQuat(FVector::XAxisVector,FMath::DegreesToRadians(-34.9)));
    InstallBoardingExtension(Ship);
    for(int I=0;I<6;++I)
    {
        Jets[I]=Mesh(*FString::Printf(TEXT("Exhaust%d"),I),TEXT("ExhaustStream"),Shell);
        const bool Aft=I<2;
        Jets[I]->SetRelativeLocationAndRotation(Aft?FVector(-720.,I?78.:-78.,67.):
            FVector(I<4?-310.:255.,I%2?77.:-77.,I<4?-108.:-74.),Aft?FRotator(0,180,0):FRotator(-90,0,0));
        Jets[I]->SetCastShadow(false);
        Jets[I]->SetBoundsScale(1.70f);
        Jets[I]->SetReceivesDecals(false);
        Jets[I]->SetVisibility(false);
    }
    for(int I=0;I<2;++I)
    {
        auto* Spill=Ship.CreateDefaultSubobject<USpotLightComponent>(I?TEXT("StarboardPlumeLight"):TEXT("PortPlumeLight"));
        Spill->SetupAttachment(Shell);
        Spill->SetRelativeLocationAndRotation(FVector(-721.,I?78.:-78.,67.),FRotator(0.,180.,0.));
        Spill->SetIntensityUnits(ELightUnits::Lumens);
        Spill->SetLightColor(FLinearColor(.35f,.65f,1.f));
        Spill->SetIntensity(0.f);
        Spill->SetSourceRadius(17.f);
        Spill->SetAttenuationRadius(760.f);
        Spill->SetInnerConeAngle(29.f);
        Spill->SetOuterConeAngle(67.f);
        Spill->SetCastShadows(false);
        JetLights[I]=Spill;
    }
    LiftLight=Ship.CreateDefaultSubobject<UPointLightComponent>(TEXT("LiftExhaustSpill"));
    LiftLight->SetupAttachment(Shell);
    LiftLight->SetRelativeLocation(FVector(-15.,0.,-106.));
    LiftLight->SetIntensityUnits(ELightUnits::Lumens);
    LiftLight->SetLightColor(FLinearColor(.55f,.88f,1.f));
    LiftLight->SetAttenuationRadius(390.f);
    LiftLight->SetSourceRadius(33.f);
    LiftLight->SetIntensity(0.f);
    LiftLight->SetCastShadows(false);
    Pose();
}

void FShipMechanisms::ShowExterior(bool Visible){Shell->SetHiddenInGame(!Visible,true);}
void FShipMechanisms::SetOpticalSky(const FVector& Up,const FVector& Forward,float Daylight)
{
    const FVector4 Sky(Up,Daylight);
    if (!LastWindowSky.Equals(Sky,.003))
    {
        LastWindowSky=Sky;
        Shell->SetCustomPrimitiveDataVector4(0,Sky);
    }
    if (!LastWindowForward.Equals(Forward,.003))
    {
        LastWindowForward=Forward;
        Shell->SetCustomPrimitiveDataVector3(4,Forward);
    }
}
void FShipMechanisms::Board(bool Aboard)
{
    bBoarded=Aboard;
    if(!Aboard) SetPower(0.,0.);
}
void FShipMechanisms::ToggleGear(bool WeightOnGear)
{
    if(!bGearDown || !WeightOnGear) bGearDown=!bGearDown;
}
void FShipMechanisms::Transit(double Main,double Lift)
{
    bSurface=false;
    SetPower(Main,Lift,0.);
}
void FShipMechanisms::SetPower(double Main,double Lift,double AmbientPa)
{
    if(AmbientPa>=0.) AmbientAir=FMath::Clamp(FMath::Sqrt(AmbientPa/101325.),0.,1.);
    TargetMain=FMath::Clamp(Main,0.,1.);
    TargetLift=FMath::Clamp(Lift,0.,1.);
}
void FShipMechanisms::Restore(double Leg,double Step,bool Down,bool InSpace)
{
    Gear=FMath::Clamp(Leg,0.,1.);
    Stair=FMath::Clamp(Step,0.,1.);
    bSurface=!InSpace;
    bGearDown=Down;
    if(InSpace) Stair=0.;
    Pose();
}
void FShipMechanisms::Pose()
{
    const double Fold=1.-Gear, Swing=Phase(Fold,.12,.84);
    const double BayAngle=71.*(1.-Phase(Fold,.76,1.))+17.*FMath::Sin(UE_PI*Swing);
    for(int I=0;I<4;++I)
    {
        const double Side=I%2?1.:-1.;
        const double End=I<2?-1.:1., Carriage=Phase(Fold,.48,.95);
        const FVector Axle(End*(I<2?152.:150.),Side*(I<2?55.:63.),-155.);
        const FVector Strut=Axle.GetSafeNormal();
        const FQuat Unsplay=FQuat::Slerp(FQuat::Identity,FQuat::FindBetweenNormals(Strut,-FVector::ZAxisVector),
            Phase(Fold,.055,.52));
        const FQuat SwingAlongKeel(FVector::YAxisVector,FMath::DegreesToRadians(End*91.*Swing));
        const FQuat FoldRotation=SwingAlongKeel*Unsplay;
        const FVector Rail=FVector(End*32.,-Side*12.,0.)*Carriage-FVector::UpVector*(20.*Phase(Fold,.26,.56));
        Legs[I]->SetRelativeLocationAndRotation(Pivot(I)+Rail,FoldRotation);
        Shoes[I]->SetRelativeLocation(-Strut*(76.*Phase(Fold,0.,.28)));
        Pads[I]->SetRelativeLocationAndRotation(Axle,FoldRotation.Inverse());
        Legs[I]->SetVisibility(Gear>.004,true);
        const double BayX=I<2?-388.:39.;
        Doors[I]->SetRelativeLocationAndRotation(FVector(BayX,Side*(I<2?91.:73.),I<2?-98.:-93.),
            FQuat(FVector::XAxisVector,FMath::DegreesToRadians(-Side*BayAngle)));
        Doors[I]->SetRelativeScale3D(FVector(1.,Side,1.));
    }
    const double MainDeployed=ExtensionLayout.Risers?FMath::Min(Stair/MainStairPhase,1.):Stair;
    const double Stow=1.-MainDeployed;
    const FQuat RailFold(FVector(0.,1.,-165./236.).GetSafeNormal(),FMath::DegreesToRadians(97.*Phase(Stow,0.,.21)));
    UpperRail->SetRelativeRotation(RailFold);
    LowerRail->SetRelativeRotation(RailFold);
    StairFoot->SetRelativeRotation(FQuat(FVector::XAxisVector,FMath::DegreesToRadians(189.*Phase(Stow,.02,.46))));
    const double Out=Phase(Stow,0.,.19)*(1.-Phase(Stow,.71,.96));
    const double Rise=Phase(Stow,.48,.67)*(1.-Phase(Stow,.67,.84));
    const FVector Slide(0.,40.*Out-18.*Phase(Stow,.80,.99),58.*Rise-23.*Phase(Stow,.76,.95));
    StairHead->SetRelativeLocationAndRotation(UpperHinge+Slide,
        FQuat(FVector::XAxisVector,FMath::DegreesToRadians(-152.*Phase(Stow,.45,.86))));
    StairHead->SetVisibility(Stair>.004,true);
    StairDoor->SetRelativeRotation(FQuat(FVector::XAxisVector,FMath::DegreesToRadians(-73.*(1.-Phase(Stow,.83,1.)))));
    PoseBoardingExtension();
}
void FShipMechanisms::Advance(double Dt)
{
    const double OldGear=Gear, OldStair=Stair;
    Gear=FMath::FInterpConstantTo(Gear,bGearDown?1.:0.,Dt,1./1.75);
    AdvanceStair(Dt,!bBoarded && bSurface && Gear>.97);
    if(Gear!=OldGear || Stair!=OldStair) Pose();
    Exhaust=FMath::FInterpConstantTo(Exhaust,TargetMain,Dt,TargetMain>Exhaust?4.5:3.3);
    LiftExhaust=FMath::FInterpConstantTo(LiftExhaust,TargetLift,Dt,5.);
    for(int Bank=0;Bank<2;++Bank)
    {
        const double P=Bank?LiftExhaust:Exhaust;
        for(int I=Bank?2:0;I<(Bank?6:2);++I)
        {
            auto* Jet=Jets[I].Get();
            Jet->SetVisibility(P>.012);
            if(P<=.012) continue;
            if(!Glow[Bank])
            {
                Glow[Bank]=Jet->CreateDynamicMaterialInstance(0);
                if(Glow[Bank])
                    for(int J=I+1;J<(Bank?6:2);++J) Jets[J]->SetMaterial(0,Glow[Bank]);
            }
            // The mesh is a metre long at unit scale. Its root fits the 0.50 m nozzle radius.
            const double R=(Bank?.22:.63)*(.66+.34*FMath::Sqrt(P));
            const double Length=Bank?.24+2.45*P:.51+12.2*P;
            Jet->SetRelativeScale3D(FVector(Length,R,R));
        }
        if(Glow[Bank])
        {
            Glow[Bank]->SetScalarParameterValue(TEXT("Power"),P);
            Glow[Bank]->SetScalarParameterValue(TEXT("AmbientAir"),AmbientAir);
        }
    }
    for(auto& Light:JetLights) Light->SetIntensity(1400.*Exhaust*Exhaust);
    LiftLight->SetIntensity(2400.*LiftExhaust*LiftExhaust);
}
