#pragma once

#include "CoreMinimal.h"

class AActor;
class UProceduralMeshComponent;

namespace SurveyVessel
{
    // Hull coordinates in centimetres. +X is the nose and +Z is the cabin ceiling.
    inline const FVector SeatEye(532., 0., 57.);
    inline const FVector AisleEye(425., 0., 79.);
    inline bool NearExteriorDoor(FVector Eye)
    {
        return FMath::Abs(Eye.X-220.)<130. && FMath::Abs(Eye.Y)>=100.
            && FMath::Abs(Eye.Y)<340. && Eye.Z>-100. && Eye.Z<140.;
    }
    inline FTransform InstrumentMount(int Side)
    {
        const FVector Centre(636.,Side*60.,24.);
        return FTransform((SeatEye-Centre).Rotation(),Centre,FVector(.90));
    }
    inline FTransform BearingScopeMount()
    {
        return FTransform(FRotator(51,180,0),FVector(624,0,15));
    }
    void Build(AActor& Ship, TArray<TObjectPtr<UProceduralMeshComponent>>& LadderStages,TArray<TObjectPtr<UProceduralMeshComponent>>& Doors);
}
