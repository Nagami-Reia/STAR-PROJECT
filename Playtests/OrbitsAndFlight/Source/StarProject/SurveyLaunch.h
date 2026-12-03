#pragma once
#include "CoreMinimal.h"

namespace SurveyLaunch
{
    constexpr double DryKg=1750.,TankKg=1450.,FullKg=DryKg+TankKg;
    constexpr double ExhaustMS=9.80665*350.;
    constexpr double SpanM=13.2;

    inline double Mass(double PropellantKg) { return DryKg+FMath::Clamp(PropellantKg,0.,TankKg); }

    // A tank centred 0.68 m aft of the dry balance point moves the balance forward as it drains.
    inline double BalanceCm(double PropellantKg)
    {
        return -68.*FMath::Clamp(PropellantKg,0.,TankKg)/Mass(PropellantKg);
    }

    inline double GroundDragFactor(double HeightM)
    {
        const double H=FMath::Max(0.,HeightM)/SpanM;
        if(H<.1) return FMath::Lerp(.35,.524,H/.1);
        if(H<.25) return FMath::Lerp(.524,.765,(H-.1)/.15);
        if(H<1.) return FMath::Lerp(.765,.986,(H-.25)/.75);
        return FMath::Lerp(.986,1.,FMath::Clamp(H-1.,0.,1.));
    }

    // Equal and opposite jets form a couple. The total jet force for an axis is |torque|/arm.
    inline double AttitudeForceN(FVector TorqueInHullNm)
    {
        return FMath::Abs(TorqueInHullNm.X)/3.2+(FMath::Abs(TorqueInHullNm.Y)+FMath::Abs(TorqueInHullNm.Z))/5.8;
    }

    inline double FreeFlightAttitudeForceN(FQuat Hull,FVector AlphaWorld,double VehicleKg)
    {
        // Ellipsoidal mass approximation, semiaxes 7.2, 6.6 and 1.65 m. Chaos supplies the contact hull tensor on the surface.
        const FVector MomentsPerKg(9.2565,10.9125,19.08);
        return AttitudeForceN(Hull.UnrotateVector(AlphaWorld)*MomentsPerKg*VehicleKg);
    }

    inline double SpendImpulse(double& RemainingKg,double ImpulseNs)
    {
        if(ImpulseNs<=0.) return 1.;
        const double Demand=ImpulseNs/ExhaustMS;
        const double Used=FMath::Min(RemainingKg,Demand);
        RemainingKg-=Used;
        return Used/Demand;
    }
}
