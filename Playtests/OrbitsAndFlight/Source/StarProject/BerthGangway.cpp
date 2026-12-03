#include "BerthGangway.h"
#include "SurveyOrbitalFrame.h"
#include "GameFramework/Actor.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"

namespace
{
using namespace BerthGangway;
enum EPart { Deck, Panel, Glass, Lamp, Trim, Count };
const TCHAR* Finish[Count]={TEXT("M_Asphalt"),TEXT("M_Alloy"),TEXT("M_Glass"),TEXT("M_IceLight"),TEXT("M_Alloy")};
// Deck, wall panels, glazing and roof block the launch and the shoulder camera. Lamps and trim are dressing.
const bool Solid[Count]={true,true,true,false,false};
constexpr double SillHeight=95.,HeadHeight=180.;

struct FSection { double X0,X1,Z0,Z1,Inner,Wall,Clear,Roof,Extend; bool bCollar; };
// The collar nests outside the fixed tube: wider, taller and 5 mm lower so it slides over the first bay.
const FSection Sections[]={
    {CollarHullX,CollarSeatX,HatchFloorZ-.5,HatchFloorZ-.5,97.,5.,224.5,6.,0.,true},
    {CollarSeatX,RampTopX,HatchFloorZ,HatchFloorZ,HalfWidth,6.,ClearHeight,8.,0.,false},
    // Carry the ramp's walls, roof and floor past the concave foot so the joint stays closed.
    {RampTopX,RampFootX,HatchFloorZ,LockFloorZ,HalfWidth,6.,ClearHeight,8.,45.,false},
    {RampFootX,SleeveEndX,LockFloorZ,LockFloorZ,HalfWidth,6.,ClearHeight,8.,0.,false}};

// Earlier bent walkway (v10 saves), from outside the hatch to the lock.
const FVector LegacyPath[]={{87.5,143.,-29.},{87.5,251.,-29.},{230.,251.,-86.},{339.,143.,-144.},{445.,0.,-195.},{522.,0.,-195.}};
const FVector Route[]={{CollarHullX+35.,0.,HatchFloorZ},{RampTopX,0.,HatchFloorZ},{RampFootX,0.,LockFloorZ},{515.,0.,LockFloorZ}};

struct FShape
{
    TArray<FTransform> Fixed[Count],Collar[Count],Walk;
    FTransform Leaf;
    FShape()
    {
        double LastRib=-1.e9;
        for(const FSection& S:Sections)
        {
            const FVector A(S.X0,0.,S.Z0),B(S.X1,0.,S.Z1),Delta=B-A;
            const FQuat Q=FRotationMatrix::MakeFromXZ(Delta.GetSafeNormal(),FVector::UpVector).ToQuat();
            const FVector Up=Q.GetUpVector(),Side=Q.GetRightVector(),Along=Q.GetForwardVector();
            const double Run=Delta.Size()+S.Extend;
            const FVector Mid=(A+B)*.5+Along*(S.Extend*.5);
            const double Outer=S.Inner+S.Wall,Centre=S.Inner+S.Wall*.5,Top=S.Clear+S.Roof;
            TArray<FTransform>* Set=S.bCollar?Collar:Fixed;
            auto Visual=[&](EPart Part,const FVector& At,const FVector& Size){Set[Part].Emplace(Q,At,Size*.01);};
            auto Both=[&](EPart Part,const FVector& At,const FVector& Size){Visual(Part,At,Size);Walk.Emplace(Q,At,Size*.01);};
            if(S.bCollar) Visual(Deck,Mid-Up*1.5,FVector(Run,2.*Outer,3.));
            else Both(Deck,Mid-Up*5.,FVector(Run,2.*Outer,10.));
            Both(Panel,Mid+Up*(S.Clear+S.Roof*.5),FVector(Run,2.*Outer,S.Roof));
            for(const double Sign:{-1.,1.})
            {
                const FVector Wall=Mid+Side*(Sign*Centre);
                Walk.Emplace(Q,Wall+Up*(S.Clear*.5),FVector(Run,S.Wall,S.Clear)*.01);
                Visual(Panel,Wall+Up*(SillHeight*.5),FVector(Run,S.Wall,SillHeight));
                Visual(Glass,Wall+Up*((SillHeight+HeadHeight)*.5),FVector(Run,S.Wall*.4,HeadHeight-SillHeight));
                Visual(Panel,Wall+Up*((HeadHeight+S.Clear)*.5),FVector(Run,S.Wall,S.Clear-HeadHeight));
                Visual(Trim,Mid+Side*(Sign*(S.Inner-2.))+Up*(SillHeight+2.),FVector(Run,4.,5.));
                Visual(Trim,Mid+Side*(Sign*(S.Inner-1.))+Up*6.,FVector(Run,2.,12.));
                Visual(Lamp,Mid+Side*(Sign*(S.Inner-5.))+Up*(S.Clear-2.),FVector(Run*.94,6.,3.));
            }
            for(int J=-2;J<=2;++J) Visual(Trim,Mid+Side*(J*30.)+Up*.3,FVector(Run-8.,2.,.6));
            if(S.bCollar)
            {
                // Seal frame at the hull and guide frame at the inner end of the telescoping collar.
                for(const double At:{.03,.97})
                {
                    const FVector Ring=A+Delta*At;
                    for(const double Sign:{-1.,1.}) Visual(Panel,Ring+Side*(Sign*(Outer+4.))+Up*(Top*.5-6.),FVector(10.,8.,Top+12.));
                    Visual(Panel,Ring+Up*(Top+4.),FVector(10.,2.*(Outer+8.),8.));
                    Visual(Panel,Ring-Up*9.,FVector(10.,2.*(Outer+8.),8.));
                }
                continue;
            }
            // External frames every 1.2 m, clear of the bay that the retracted collar covers.
            const int Bays=FMath::Max(1,FMath::RoundToInt(Delta.Size()/120.));
            for(int J=0;J<=Bays;++J)
            {
                const FVector Ring=A+Delta*(double(J)/Bays);
                if(Ring.X<CollarSeatX+CollarStroke+6. || Ring.X-LastRib<30.) continue;
                LastRib=Ring.X;
                for(const double Sign:{-1.,1.}) Visual(Trim,Ring+Side*(Sign*(Outer+3.))+Up*(Top*.5-5.),FVector(8.,6.,Top+10.));
                Visual(Trim,Ring+Up*(Top+3.),FVector(8.,2.*(Outer+6.),6.));
                Visual(Trim,Ring-Up*13.,FVector(8.,2.*(Outer+6.),6.));
            }
        }
        // Continuous boot support from the hull vestibule across the collar to the head of the ramp.
        Walk.Emplace(FQuat::Identity,FVector((CollarHullX-28.+RampTopX)*.5,0.,HatchFloorZ-5.),
            FVector(RampTopX-(CollarHullX-28.),206.,10.)*.01);
        // The hull door opens 105 degrees outward about its aft hinge at hull (41, 125, -29).
        const FQuat Swing(FVector::ZAxisVector,FMath::DegreesToRadians(105.));
        const FTransform Door(Swing,FVector(41.,125.,-29.)+Swing.RotateVector(FVector(46.,3.,98.)),FVector(.92,.06,1.96));
        Leaf=Door;
    }
};
const FShape& Shape() { static const FShape Sleeve; return Sleeve; }

FVector Along(const FVector* Points,int Num,double Fraction)
{
    double Total=0.;
    for(int I=1;I<Num;++I) Total+=FVector::Dist(Points[I-1],Points[I]);
    double Left=FMath::Clamp(Fraction,0.,1.)*Total;
    for(int I=1;I<Num;++I)
    {
        const double Length=FVector::Dist(Points[I-1],Points[I]);
        if(Left<=Length || I==Num-1) return FMath::Lerp(Points[I-1],Points[I],FMath::Clamp(Left/FMath::Max(Length,1.),0.,1.));
        Left-=Length;
    }
    return Points[Num-1];
}

double NearestFraction(const FVector* Points,int Num,const FVector& P,double& Distance)
{
    double Total=0.,Best=TNumericLimits<double>::Max(),BestAt=0.;
    for(int I=1;I<Num;++I)
    {
        const FVector A=Points[I-1],D=Points[I]-A;
        const double Length=D.Size();
        const double T=FMath::Clamp((P-A).Dot(D)/FMath::Max(Length*Length,1.),0.,1.);
        const double Gap=FVector::Dist(P,A+D*T);
        if(Gap<Best) {Best=Gap;BestAt=Total+T*Length;}
        Total+=Length;
    }
    Distance=Best;
    return BestAt/FMath::Max(Total,1.);
}

double HalfAt(double X)
{
    // Clear half-width for the capsule centre: wall face less the 29 cm suit radius.
    return X<CollarHullX?44.:X<CollarSeatX?68.:HalfWidth-29.;
}
}

FTransform BerthGangway::BerthCm()
{
    const FTransform& Berth=SurveyOrbit::BerthM();
    return FTransform(Berth.GetRotation(),Berth.GetTranslation()*100.);
}

FVector BerthGangway::ShipToStation(const FVector& HullCm) {return BerthCm().TransformPosition(HullCm);}
FVector BerthGangway::StationToShip(const FVector& StationCm) {return BerthCm().InverseTransformPosition(StationCm);}
FVector BerthGangway::ShipVectorToStation(const FVector& Hull) {return SurveyOrbit::BerthM().TransformVectorNoScale(Hull);}
FVector BerthGangway::StationVectorToShip(const FVector& Station) {return SurveyOrbit::BerthM().InverseTransformVectorNoScale(Station);}

FTransform BerthGangway::ShipToStation(const FTransform& HullBox)
{
    const FTransform Berth=BerthCm();
    return FTransform(Berth.GetRotation()*HullBox.GetRotation(),Berth.TransformPosition(HullBox.GetTranslation()),HullBox.GetScale3D());
}

void BerthGangway::ContactSurfaces(TArray<FTransform>& Out,bool bHatchOpen)
{
    Out.Append(Shape().Walk);
    if(bHatchOpen) Out.Add(ShipToStation(Shape().Leaf));
}

double BerthGangway::FloorZ(double X)
{
    return FMath::GetMappedRangeValueClamped(FVector2D(RampTopX,RampFootX),FVector2D(HatchFloorZ,LockFloorZ),X);
}

bool BerthGangway::OnRoute(const FVector& Feet)
{
    if(Feet.X>=SleeveEndX)
        return Feet.X<=928. && FMath::Abs(Feet.Y)<=181. && FMath::Abs(Feet.Z-LockFloorZ)<=35.;
    return Feet.X>=CollarHullX-30. && FMath::Abs(Feet.Y)<=HalfAt(Feet.X)+6. && FMath::Abs(Feet.Z-FloorZ(Feet.X))<=35.;
}

FVector BerthGangway::RestoreLegacyFeet(const FVector& OldFeet)
{
    double Gap;
    const double Fraction=NearestFraction(LegacyPath,UE_ARRAY_COUNT(LegacyPath),OldFeet,Gap);
    FVector Feet=Along(Route,UE_ARRAY_COUNT(Route),Fraction);
    Feet.Z=FloorZ(Feet.X);
    return Feet;
}

FVector BerthGangway::Settle(const FVector& Feet)
{
    if(OnRoute(Feet)) return Feet;
    double Gap;
    NearestFraction(LegacyPath,UE_ARRAY_COUNT(LegacyPath),Feet,Gap);
    if(Gap<90.) return RestoreLegacyFeet(Feet);
    FVector Clamped(FMath::Clamp(Feet.X,CollarHullX-25.,900.),Feet.Y,0.);
    const double Half=Clamped.X>=SleeveEndX?181.:HalfAt(Clamped.X);
    Clamped.Y=FMath::Clamp(Clamped.Y,-Half,Half);
    Clamped.Z=Clamped.X>=SleeveEndX?LockFloorZ:FloorZ(Clamped.X);
    return Clamped;
}

FVector BerthGangway::HatchPocket()
{
    return FVector(-630.,-55.,HatchFloorZ);
}

bool BerthGangway::InHatchSwing(const FVector& Feet)
{
    // Door hinge at the station face of the hull, 92 cm leaf plus the suit radius.
    const FVector Hinge=ShipToStation(FVector(41.,125.,-29.));
    return Feet.X>Hinge.X-8. && FVector::DistSquared2D(Feet,Hinge)<FMath::Square(92.+29.+8.);
}

void BerthGangway::Install(AActor& Station,TArray<TObjectPtr<UInstancedStaticMeshComponent>>& OutCollar)
{
    auto* Cube=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube"));
    OutCollar.Reset();
    for(int Set=0;Set<2;++Set)
        for(int I=0;I<Count;++I)
        {
            const FName Name(*FString::Printf(TEXT("Transfer%s%d"),Set?TEXT("Collar"):TEXT("Sleeve"),I));
            auto* Instances=NewObject<UInstancedStaticMeshComponent>(&Station,Name);
            Station.AddInstanceComponent(Instances);
            Instances->SetupAttachment(Station.GetRootComponent());
            Instances->SetMobility(EComponentMobility::Movable);
            Instances->SetStaticMesh(Cube);
            Instances->SetMaterial(0,LoadObject<UMaterialInterface>(nullptr,*(FString(TEXT("/Game/Survey/Port/"))+Finish[I])));
            Instances->SetCanEverAffectNavigation(false);
            Instances->SetCollisionProfileName(TEXT("BlockAllDynamic"));
            Instances->SetCollisionResponseToChannel(ECC_GameTraceChannel1,ECR_Block);
            Instances->SetCollisionEnabled(Solid[I] && !Set?ECollisionEnabled::QueryOnly:ECollisionEnabled::NoCollision);
            Instances->RegisterComponent();
            Instances->AddInstances(Set?Shape().Collar[I]:Shape().Fixed[I],false);
            if(Set) OutCollar.Add(Instances);
        }
    // Three cool work lights along the sleeve roof.
    for(const double X:{-640.,-60.,330.})
    {
        auto* Light=NewObject<UPointLightComponent>(&Station);
        Station.AddInstanceComponent(Light);
        Light->SetupAttachment(Station.GetRootComponent());
        Light->SetMobility(EComponentMobility::Movable);
        Light->SetRelativeLocation(FVector(X,0.,FloorZ(X)+196.));
        Light->SetIntensityUnits(ELightUnits::Lumens);
        Light->SetIntensity(30.f);
        Light->SetLightColor(FLinearColor(.83f,.93f,1.f));
        Light->SetAttenuationRadius(560.f);
        Light->SetCastShadows(false);
        Light->RegisterComponent();
    }
}

void BerthGangway::SetCollar(const TArray<TObjectPtr<UInstancedStaticMeshComponent>>& Collar,double Extension,bool bSolid)
{
    const FVector Offset((1.-FMath::Clamp(Extension,0.,1.))*CollarStroke,0.,0.);
    for(int I=0;I<Collar.Num();++I)
        if(UInstancedStaticMeshComponent* Part=Collar[I].Get())
        {
            Part->SetRelativeLocation(Offset);
            const ECollisionEnabled::Type Want=bSolid && Solid[I%Count]?ECollisionEnabled::QueryOnly:ECollisionEnabled::NoCollision;
            if(Part->GetCollisionEnabled()!=Want) Part->SetCollisionEnabled(Want);
        }
}
