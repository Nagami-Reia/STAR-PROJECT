#pragma once

#include "CoreMinimal.h"

// What the player is being asked to do now, resolved from saved progress and position.
struct FGuideStep
{
    FString Objective;          // one instruction, announced when it changes
    FString Place;              // name carried by the waypoint
    TOptional<FVector> Target;  // world centimetres
    double Rise=0.;             // marker height above the target, centimetres
    int32 Progress=0;           // rises whenever a step of the survey is completed
    bool bGate=false;           // fly through this point
};

// "F  Open hatch": the keys, two spaces, then the action. Keys are joined by + or /.
using FGuidePrompts=TArray<FString,TInlineAllocator<3>>;
