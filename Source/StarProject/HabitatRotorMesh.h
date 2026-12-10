#pragma once

#include "ProceduralMeshComponent.h"
#include "HabitatRotorMesh.generated.h"

UCLASS()
class UHabitatRotorMesh : public UProceduralMeshComponent
{
    GENERATED_BODY()
public:
    FVector LocalViewAnchor = FVector::ZeroVector;
    virtual FMatrix GetRenderMatrix() const override;
};
