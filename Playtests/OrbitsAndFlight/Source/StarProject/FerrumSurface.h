#pragma once

#include "CoreMinimal.h"

class UProceduralMeshComponent;
class UMaterialInterface;
class UCameraComponent;

namespace FerrumSurface
{
    double FoldedBasinM(double EastM,double NorthM);
    FLinearColor Albedo(const FVector& Direction);
    void SetDaylightExposure(UCameraComponent& Camera, double SunElevation, double AltitudeM);
    void BuildLandingReference(UProceduralMeshComponent& Mesh, UMaterialInterface* Regolith);
}
