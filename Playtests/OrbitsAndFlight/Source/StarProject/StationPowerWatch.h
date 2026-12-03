#pragma once
#include "CoreMinimal.h"
#include "StationPowerWatch.generated.h"

UENUM()
enum class EWatchPhase:uint8 { Off,Dispatch,Waiting,OnWatch,Safe,Missed };

USTRUCT()
struct FStationPowerWatch
{
    GENERATED_BODY()
    UPROPERTY() EWatchPhase Phase=EWatchPhase::Off;
    UPROPERTY() double Ingress=0.;
    UPROPERTY() double Peak=0.;
    UPROPERTY() double Egress=0.;
    UPROPERTY() double PrimaryWh=118.;
    UPROPERTY() double ReserveWh=125.;
    UPROPERTY() double TenderWh=0.;
    UPROPERTY() double BrownoutSeconds=0.;
    UPROPERTY() double SolarWh=0.;
    UPROPERTY() double ConsumedWh=0.;
    UPROPERTY() double WasteWh=0.;
    UPROPERTY() double ChargeLossWh=0.;
    UPROPERTY() bool bOven=true;
    UPROPERTY() bool bTie=false;
    UPROPERTY() bool bUmbra=false;
    UPROPERTY() bool bComplete=false;
    UPROPERTY() bool bCatalogue=false;
    UPROPERTY() bool bPaused=false;
    UPROPERTY() bool bArrayView=true;
    bool Open() const { return Phase!=EWatchPhase::Off; }
    bool Valid() const;
    bool SelectWindow(double Now,double PhaseOffset);
    void Start();
    void Step(double Dt,double SolarFraction,double Epoch,bool ConnectTender,double IrradianceWM2=755.5555555556);
    static constexpr double PrimaryCapacityWh=194.,ReserveCapacityWh=125.,GoalWh=52.;
    static constexpr double EssentialW=174.,OvenW=338.,ArrayW=850.,LinkW=224.,LinkEfficiency=.87;
};
