#pragma once

#include "CoreMinimal.h"

// Surveyed in hull-local centimetres. Numbering runs outwards from the free end
// of the fixed boarding flight to a supported place on the terrain or apron.
struct FCrewStairExtension
{
    static constexpr int32 MaxRisers=16;
    int32 Risers=0;
    FVector Top=FVector(87.5,449.,-220.);
    FVector Bottom=Top;
    FVector Up=FVector::UpVector;
    FVector Outward=FVector::RightVector;
    FVector Across=FVector::ForwardVector;

    FVector Tread(int32 FromTop) const
    {
        return Risers?FMath::Lerp(Top,Bottom,double(FMath::Clamp(FromTop,0,Risers))/Risers):Top;
    }
    FVector Rail(int32 FromTop) const { return Tread(FromTop)-Across*49.+Up*86.; }
};
