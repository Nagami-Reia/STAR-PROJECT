#pragma once
#include "CoreMinimal.h"

struct FPortCraftPerformance
{
    double MassKg,ThrustN,DragAreaM2,ApronMS,CorridorMS;
    double TankKg,SpecificImpulseS,WingAreaM2,TrimLiftCoefficient;
    double MassAt(double FuelKg) const { return MassKg-TankKg+FMath::Clamp(FuelKg,0.,TankKg); }
    // Trimmed wings and finite all-axis service jets share the same mechanics for the work ship and its traffic.
    void Advance(FVector& PositionM,FVector& VelocityMS,FVector RequestedMS,FVector WindMS,
        double Gravity,double Density,double Dt,double& FuelKg) const;
    static const FPortCraftPerformance& Get(int Rig);
};
