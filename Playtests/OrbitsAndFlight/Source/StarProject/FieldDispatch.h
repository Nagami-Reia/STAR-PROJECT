#pragma once
#include "CoreMinimal.h"
#include "ThermalService.h"
#include "FieldDispatch.generated.h"

USTRUCT()
struct FFieldDispatch
{
    GENERATED_BODY()
    UPROPERTY() double CoreK=125.5;
    UPROPERTY() double BatteryWh=11.;
    UPROPERTY() double CheckpointK=125.5;
    UPROPERTY() double CheckpointWh=11.;
    UPROPERTY() FCoreInspectionPort Window;
    UPROPERTY() FCoreInspectionPort CheckpointWindow;
    UPROPERTY() bool bCooler=false;
    UPROPERTY() double ProbeSeconds=0.;
    UPROPERTY() double PenetrationM=0.;
    UPROPERTY() TArray<double> SoundingsM;
    UPROPERTY() int32 Recommendation=0;

    static constexpr double LimitK=134.5;
    static constexpr double CaseCapacityJK=510.;
    bool Valid() const;
    void Cool(double Seconds);
    void StoreCheckpoint();
    void RestoreCheckpoint(int Leg);
    void Sound(int Site,bool Loading,double Seconds);
    bool HasReading(int Site) const {return SoundingsM.IsValidIndex(Site) && SoundingsM[Site]>=0.;}
    bool FirmShelf(int Answer) const;
};
