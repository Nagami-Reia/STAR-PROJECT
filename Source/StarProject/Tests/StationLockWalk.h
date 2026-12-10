#pragma once
#include "../MeridianBerth.h"
#include "../SurveyOrbitalStation.h"

// Operate the same valves as a walking player and stand clear of the moving leaf.
inline bool WaitForStationLock(ASurveyOrbitalStation& Station,FVector Eye,bool Inbound,TFunctionRef<void(FKey)> Press)
{
    const int Zone=Station.AirlockZone(Eye);
    if(Zone==INDEX_NONE)return false;
    const double Y=Station.GetActorTransform().InverseTransformPosition(Eye).Y*.01;
    if(Zone==(Inbound?0:2) && Station.LockDoor(!Inbound)<1.) {
        if(Station.LockInteriorTarget()==Inbound)Press(EKeys::F);
        return true;
    }
    if(Zone==1 && Y<MeridianBerth::OutsideGate-1.1 && Y>MeridianBerth::InsideGate+1.1 && Station.LockDoor(Inbound)<1.) {
        if(Station.LockInteriorTarget()!=Inbound)Press(Inbound?EKeys::F:EKeys::G);
        return true;
    }
    return false;
}
