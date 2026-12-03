#pragma once

#include "Components/PrimitiveComponent.h"
#include "PhysicsEngine/BodySetup.h"
#include "FlightContactShape.generated.h"

// A collision-only instance of a surveyed structure in the ship's nearby Chaos frame.
// Share the cooked convex or triangle geometry, including the original instance scale.
UCLASS()
class UFlightContactShape : public UPrimitiveComponent
{
    GENERATED_BODY()
public:
    UPROPERTY() TObjectPtr<UBodySetup> Geometry;
    virtual UBodySetup* GetBodySetup() override { return Geometry; }
};
