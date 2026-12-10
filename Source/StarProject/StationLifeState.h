#pragma once
#include "CoreMinimal.h"
#include "StationLifeState.generated.h"

UENUM()
enum class EStationTray : uint8 { None, Clean, Served, Used };

USTRUCT()
struct FStationLifeState
{
    GENERATED_BODY()
    UPROPERTY() TMap<FName,bool> Settings;
    UPROPERTY() EStationTray Tray=EStationTray::None;
    UPROPERTY() FName TraySource;
    UPROPERTY() FName Seat;
    UPROPERTY() FName FilterLocation;
    UPROPERTY() FName Shower;
    UPROPERTY() bool HandsClean=false;
    UPROPERTY() bool CleanLinen=false;
    UPROPERTY() double ClockSeconds=12.*3600.;
    UPROPERTY() double WaterUntil=0.;
};
