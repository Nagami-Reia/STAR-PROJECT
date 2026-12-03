#pragma once
#include "CoreMinimal.h"
class UObject;

namespace CrewFoley
{
    enum ECue { Soil, Paving, Deck, Latch, Seal, Harness };
    void Play(UObject* Context,ECue Cue,double Level=1.,double Pitch=1.);
}

