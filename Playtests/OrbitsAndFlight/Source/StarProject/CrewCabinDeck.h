#pragma once
#include "CoreMinimal.h"

// The deck runs in a ship-local Chaos scene. These slabs also locate the supporting surface
// for the visible suit when the hull rotates or moves relative to the world collision scene.
namespace CrewCabinDeck
{
    struct FSlab { FVector Centre, Size; };
    inline const FSlab Slabs[]={
        {{179.,32.,-35.},{534.,175.,12.}},
        {{87.5,124.,-34.},{89.,28.,10.}},
        {{121.5,163.9,-34.},{165.,61.8,10.}}
    };

    inline bool Contact(const FTransform& Hull,FVector Probe,FVector& Point)
    {
        const FVector Local=Hull.InverseTransformPosition(Probe);
        for(const FSlab& Slab:Slabs)
        {
            const FVector Offset=(Local-Slab.Centre).GetAbs();
            if(Offset.X<=Slab.Size.X*.5 && Offset.Y<=Slab.Size.Y*.5)
            {
                Point=Hull.TransformPosition(FVector(Local.X,Local.Y,Slab.Centre.Z+Slab.Size.Z*.5));
                return true;
            }
        }
        return false;
    }
}
