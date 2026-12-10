#pragma once
#include "MeridianHabitat.h"

namespace StationLife
{
enum class EUse { Long, Short, Tea, Galley, Dining, Lounge, Fitness, Plant, Clinic, Stores };
enum class EAction { Locker, Drawer, Fold, Charge, Curtain, Reading, Rest, Door, Shower, Toilet, Hands,
    Laundry, Linen, Drink, Cold, Tray, Serve, Dine, Return, Clean, Sit, Exercise, Exam, Parcel, Stock, Filter, Recycle,
    Mineral, ToolBench };
enum class EShift { Breakfast, Lunch, Supper, Clearing, Cleaning, Standby, Quiet };
enum class EMotion { None, Toggle, Reading, Water, CarriedTray, Service, Enabled };
struct FBay
{
    int Stop, Index, Side;
    FTransform Frame() const;
    FString Address() const;
    EUse Use() const;
    bool Bunks() const;
    bool Dining() const;
    bool HasWC() const;
    int WindowSeats() const;
    FName Key(const TCHAR* Fitting,int Number=0) const;
};
const TCHAR* RoleName(EUse Use);
EShift ShiftAt(double Seconds);
const TCHAR* ShiftName(EShift Shift);
bool Serving(EShift Shift);
struct FDevice
{
    FName Id;
    int Zone;
    EAction Action;
    FVector Touch,Approach,Seated,Facing; // cm and unit direction in the fixed station or rotating wheel
    FName Parent;
};
struct FProp
{
    FName Mesh,Control;
    int Zone;
    FTransform Closed,Open;
    EMotion Motion;
    bool Solid;
    float Range;
};
struct FSign
{
    int Zone;
    FTransform Pose;
    FString Text;
    float Size;
    FColor Ink;
    bool Clock;
};
struct FLayout
{
    TArray<FDevice> Devices;
    TArray<FProp> Props;
    TArray<FSign> Signs;
    TMap<FName,int> DeviceIndex;
    TMap<FIntVector,TArray<int>> DeviceCells,SignCells;
    void Build();
    const FDevice* Find(FName Id) const;
    static FIntVector Cell(FVector Cm);
};
}
