#pragma once
#include "CoreMinimal.h"
class AActor;

namespace BerthGangway
{
    void Install(AActor& Station);
    void ContactSurfaces(TArray<FTransform>& Out);
}

