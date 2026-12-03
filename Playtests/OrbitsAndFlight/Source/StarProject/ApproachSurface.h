#pragma once
#include "CoreMinimal.h"
#include "SurveySystemCoordinates.h"

class UMaterialInterface;
class UProceduralMeshComponent;

// Both grids use a fine collision surface and a less dense orbital section.
TArray<int32> OrbitSurfaceIndices(TConstArrayView<FVector> Vertices,int Width,int Height,
    int Step,const FVector& Origin,double FloorRadiusCm);

void BuildApproachSurface(UProceduralMeshComponent& Tile,ESurveyBody Body,int Face,int X0,int Y0,
    int Count,const FVector& Origin,double FloorRadiusCm,UMaterialInterface* Material);
