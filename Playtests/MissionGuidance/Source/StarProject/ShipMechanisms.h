#pragma once
#include "CoreMinimal.h"
#include "BoardingExtension.h"
#include "ShipMechanisms.generated.h"

class ASurveyShip;
class UStaticMeshComponent;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UPointLightComponent;

USTRUCT()
struct FShipMechanisms
{
    GENERATED_BODY()

    void Install(ASurveyShip& Ship);
    void ShowExterior(bool Visible);
    void SetOpticalSky(const FVector& Up,const FVector& Forward,float Daylight);
    void Board(bool Aboard);
    bool PilotAboard() const { return bBoarded; }
    void SurfaceFlight() { bSurface=true; }
    void ToggleGear(bool WeightOnGear);
    void Transit(double Main,double Lift);
    void SetPower(double Main,double Lift,double AirDensityKgM3=-1.);
    void SetBoardingExtension(const FCrewStairExtension& Layout);
    void Restore(double Leg,double Step,bool Down,bool InSpace);
    void Advance(double Dt);
    double Gear=1.,Stair=1.,Exhaust=0.,LiftExhaust=0.;
    bool bGearDown=true;

private:
    void Pose();
    void InstallBoardingExtension(ASurveyShip& Ship);
    void PoseBoardingExtension();
    void AdvanceStair(double Dt,bool Open);
    UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Shell;
    UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Legs[4];
    UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Shoes[4];
    UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Pads[4];
    UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Doors[4];
    UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> StairHead;
    UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> StairFoot;
    UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> UpperRail;
    UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> LowerRail;
    UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> StairDoor;
    UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> ExtensionTreads;
    UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> ExtensionSlides;
    UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> ExtensionRails;
    UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> ExtensionPosts;
    UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> ExtensionShoes;
    FCrewStairExtension ExtensionLayout;
    double LastExtensionPhase=-1.;
    static constexpr double MainStairPhase=.68;
    UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Jets[6];
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Glow[2];
    UPROPERTY(Transient) TObjectPtr<UPointLightComponent> JetLights[2];
    UPROPERTY(Transient) TObjectPtr<UPointLightComponent> LiftLight;
    bool bBoarded=false,bSurface=true;
    FVector4 LastWindowSky=FVector4(0.,0.,0.,-1.);
    FVector LastWindowForward=FVector::ZeroVector;
    double TargetMain=0.,TargetLift=0.,AmbientAir=1.;
};
