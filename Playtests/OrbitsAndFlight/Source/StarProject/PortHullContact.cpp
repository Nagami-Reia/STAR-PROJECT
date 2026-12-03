#include "PortFlightOperations.h"
#include "PortCraftPerformance.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

namespace
{
struct FContactPad { FVector Station; double Fraction; };
// Five overlapping contact regions follow the swept nose, fuselage, wings and tail.
// Station and radius are fractions of the calibrated rig length, span and height.
const FContactPad Pads[]={{{.365,0.,.02},.31},{{.03,0.,0.},.40},{{-.08,-.365,.01},.17},
                            {{-.08,.365,.01},.17},{{-.36,0.,.10},.29}};
const FVector DimensionsM[]={{12.,9.13,3.60},{8.6,4.55,2.22},{20.,8.32,5.10}};
}

bool APortFlightOperations::HullContact(int Rig,FVector From,FQuat Previous,FVector& To,FQuat& Proposed,
    FVector& Speed,double Fuel,double& LossKJ) const
{
    LossKJ=0.;
    if(From.Equals(To,.0001) && Previous.Equals(Proposed,.00001))return false;
    const FVector Extent=DimensionsM[FMath::Clamp(Rig,0,2)]*100.;
    const FTransform Surface=GetActorTransform();
    const FVector A=Surface.TransformPosition(From*100.),B=Surface.TransformPosition(To*100.);
    FCollisionQueryParams Q(SCENE_QUERY_STAT(CivilHullContact),false);
    Q.bFindInitialOverlaps=true;
    if(auto* PC=GetWorld()->GetFirstPlayerController())Q.AddIgnoredActor(PC->GetPawn());
    const FVector Mid=(A+B)*.5;
    const double Radius=FVector::Distance(A,B)*.5+Extent.GetMax()*.57;
    const FCollisionShape Enclosing=FCollisionShape::MakeSphere(Radius);
    const ECollisionChannel Channels[]={ECC_GameTraceChannel1,ECC_Camera};
    bool Nearby[2]{};
    for(int C=0;C<2;++C)
        Nearby[C]=GetWorld()->OverlapBlockingTestByChannel(Mid,FQuat::Identity,Channels[C],Enclosing,Q);
    if(!Nearby[0] && !Nearby[1])return false;
    double Earliest=1.;FVector NormalLocal=FVector::ZeroVector;
    for(const auto& Pad:Pads)
    {
        const FVector Offset=Extent*Pad.Station;
        const FVector Start=A+Surface.TransformVectorNoScale(Previous.RotateVector(Offset));
        const FVector End=B+Surface.TransformVectorNoScale(Proposed.RotateVector(Offset));
        const auto Shape=FCollisionShape::MakeSphere(Extent.Z*Pad.Fraction);
        for(int C=0;C<2;++C)
        {
            if(!Nearby[C])continue;
            FHitResult Hit;
            if(!GetWorld()->SweepSingleByChannel(Hit,Start,End,FQuat::Identity,Channels[C],Shape,Q))continue;
            const FVector Normal=Hit.bStartPenetrating?Hit.Normal.GetSafeNormal():Hit.ImpactNormal.GetSafeNormal();
            // Pads already touching a wall can slide along it or fly free. The ground under
            // the wheels has its own contact model; only solid geometry above that datum enters here.
            if(Normal.IsNearlyZero() || (End-Start).Dot(Normal)>=-.015 || Hit.Time>=Earliest)continue;
            const FVector Point=Surface.InverseTransformPosition(Hit.ImpactPoint)*.01;
            if(SurveySystem::IsPlanet(SurfaceBody) && !Hit.bStartPenetrating && Point.Z<GroundZ(Point.X,Point.Y)+.32)continue;
            Earliest=Hit.Time;NormalLocal=Surface.InverseTransformVectorNoScale(Normal).GetSafeNormal();
        }
    }
    if(NormalLocal.IsNearlyZero())return false;
    To=FMath::Lerp(From,To,Earliest)+NormalLocal*.012;
    Proposed=FQuat::Slerp(Previous,Proposed,Earliest).GetNormalized();
    const double NormalSpeed=-Speed.Dot(NormalLocal);
    if(NormalSpeed>0.)
    {
        const double Before=Speed.SizeSquared();
        FVector Tangent=Speed+NormalLocal*NormalSpeed;
        // Rubber and the sacrificial rubbing strips supply a finite Coulomb impulse.
        constexpr double Restitution=.07,Friction=.34;
        const double Deceleration=Friction*(1.+Restitution)*NormalSpeed;
        Tangent*=FMath::Max(0.,1.-Deceleration/FMath::Max(.001,Tangent.Size()));
        Speed=Tangent+NormalLocal*(Restitution*NormalSpeed);
        LossKJ=.0005*FPortCraftPerformance::Get(Rig).MassAt(Fuel)*FMath::Max(0.,Before-Speed.SizeSquared());
    }
    return true;
}
