#pragma once
#include "CoreMinimal.h"
#include "ThermalService.generated.h"

USTRUCT()
struct FCoreInspectionPort
{
    GENERATED_BODY()

    UPROPERTY() double PaneK=268.;
    UPROPERTY() double IceKg=0.;
    UPROPERTY() double LiquidKg=0.;

    static constexpr double WaterKg=.000015,GasVolumeM3=.0018,GlassAreaM2=.0044;
    static constexpr double GlassCapacityJK=11.5,ColdBridgeWK=.115,BayBridgeWK=.045,LatentJkg=2.834e6;
    static double IcePressurePa(double TemperatureK);
    double Step(double ColdK,double BayK,double Seconds);
    double Fraction() const { return FMath::Clamp(IceKg/WaterKg,0.,1.); }
    bool Valid() const;
};

USTRUCT()
struct FStationHeatRejection
{
    GENERATED_BODY()

    UPROPERTY() TArray<double> PanelK;
    UPROPERTY() double RemainderS=0.;

    static constexpr int32 Panels=8;
    static constexpr double AreaM2=13.5*5.5,CapacityPerArea=7600.,Emissivity=.82,Absorptivity=.16;
    static double StepPanel(double InitialK,double HeatWm2,double Seconds);
    static double RadiantWm2(double TemperatureK);
    static double LoopWm2(int Panel);
    void Advance(double StartEpoch,double StartPhase,double Seconds,bool OvenOn);
    bool Valid() const;
};
