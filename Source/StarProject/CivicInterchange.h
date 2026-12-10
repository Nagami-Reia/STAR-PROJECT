#pragma once
#include "CoreMinimal.h"

// Port metres. North (+Y) is the view from the express into the concourse.
// The tower drawing exchanges X and Y. Keep lift wells in the port frame.
namespace MeridianCivic
{
    inline constexpr double CoreX=14., CoreY=85., DoorY=CoreY-4.;
    inline constexpr double HalfWell=2.94, WellFront=CoreY-2.12, WellBack=CoreY+2.33;
    inline constexpr int RailFloors=5, WestLines=3;
    inline FName Network(bool East){return East?TEXT("CivicEast"):TEXT("CivicWest");}
    inline bool IsBank(FName Net){return Net==Network(false) || Net==Network(true);}
    inline bool Serves(bool East,int Line){return East==(Line>=WestLines);}
    inline double Shaft(bool East){return East?CoreX:-CoreX;}
}
