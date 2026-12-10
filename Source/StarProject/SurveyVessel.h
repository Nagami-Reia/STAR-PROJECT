#pragma once

#include "CoreMinimal.h"

class AActor;
class UProceduralMeshComponent;
class UStaticMeshComponent;

namespace SurveyVessel
{
    // Hull coordinates in centimetres. +X is the nose and +Z is the cabin ceiling.
    inline const FVector SeatEye(532., 0., 57.);
    inline const FVector AisleEye(425., 0., 79.);
    // Exterior suit and cabin movement share this plane inside the open vestibule.
    inline constexpr double AirlockSillY=-142.;
    inline constexpr double MaxEyeZ=125.; // Head clearance below the overhead liner.
    inline double AisleWidth(double X) { return X<332.?70.:86.; }
    inline bool AtPortal(double X) { return FMath::Abs(X-220.)<36.; }
    inline bool InHatchBore(FVector Eye)
    {
        // The outer collar ends at Y=-162. Keep shoulder clearance while the capsule passes its lip.
        return FMath::Abs(Eye.X-220.)<65. && Eye.Y>=-200. && Eye.Y< -91. &&
            Eye.Z>0. && Eye.Z<MaxEyeZ+1.;
    }
    inline bool ContainsEye(FVector Eye)
    {
        const double Width=AisleWidth(Eye.X);
        return Eye.X>=129.99 && Eye.X<=460.01 && Eye.Y<=Width+.01 &&
            Eye.Y>=(AtPortal(Eye.X)?AirlockSillY:-Width)-.01 &&
            Eye.Z>=AisleEye.Z-1. && Eye.Z<=MaxEyeZ+.01;
    }
    inline bool NearExteriorDoor(FVector Eye)
    {
        return FMath::Abs(Eye.X-220.)<130. && Eye.Y<=-100.
            && Eye.Y>-425. && Eye.Z>-100. && Eye.Z<140.;
    }
    inline FTransform InstrumentMount(int Side)
    {
        const FVector Centre(628.,Side*58.,19.);
        return FTransform((SeatEye-Centre).Rotation(),Centre,FVector(.90));
    }
    inline FTransform BearingScopeMount()
    {
        return FTransform(FRotator(39,180,0),FVector(648,16,9));
    }
    inline FTransform LandingMount()
    {
        return FTransform(FRotator(26,180,0),FVector(650,-12,10));
    }
    FTransform WingPose(int Index,double Deployment);
    void SetLandingGearPose(const TArray<TObjectPtr<UProceduralMeshComponent>>& Skids,
        const TArray<TObjectPtr<UProceduralMeshComponent>>& ForwardBraces,double Stow);
    void Build(AActor& Ship,TArray<TObjectPtr<UProceduralMeshComponent>>& LadderStages,
        TObjectPtr<UProceduralMeshComponent>& Door,TObjectPtr<UProceduralMeshComponent>& Armour,
        TArray<TObjectPtr<UStaticMeshComponent>>& Wings,TArray<TObjectPtr<UProceduralMeshComponent>>& Skids,
        TArray<TObjectPtr<UProceduralMeshComponent>>& ForwardBraces);
}
