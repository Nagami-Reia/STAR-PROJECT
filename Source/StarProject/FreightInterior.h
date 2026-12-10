#pragma once

#include "CoreMinimal.h"

class UStaticMeshComponent;
class UInstancedStaticMeshComponent;
class UPointLightComponent;
class UTextRenderComponent;
class UStaticMesh;
class UMaterialInterface;

enum class EStationRoom : uint8 { Workroom, Pod, Control };

// Local metres, X increasing into the building. The origin is the outer sill.
struct FStationRoom
{
    static constexpr double InnerSill = 2.45;
    static constexpr double InsidePa = 75000.;
    FTransform Frame;
    EStationRoom Kind;
    FString Label;
    FVector World(FVector Local) const { return Frame.TransformPosition(Local * 100.); }
    FVector Local(FVector Point) const { return Frame.InverseTransformPosition(Point) * .01; }
    double Depth() const;
    FName Lining() const;
    void Install(AActor& Owner, UStaticMesh* Shell, UStaticMesh* Leaf, UStaticMesh* Cube, UMaterialInterface* Glass);
    void SetNear(bool Near);
    bool Use(FVector Eye, bool Vent);
    void Advance(FVector Eye, double Seconds);
    void RestoreThreshold(FVector Eye);
    FString Hint(FVector Eye) const;
    bool IsNear() const { return bNear; }
    double Opening(int Side) const { return Travel[Side]; }
    double Pressure() const { return PressurePa; }
    double Outside() const { return OutsidePa; }

private:
    int Zone(FVector Eye) const;
    void MovePair(int Door, double Value);
    void UpdateIndicators();
    TArray<TWeakObjectPtr<UStaticMeshComponent>> Solids;
    TWeakObjectPtr<UInstancedStaticMeshComponent> Leaves;
    TWeakObjectPtr<UTextRenderComponent> Indicators[2];
    TWeakObjectPtr<UPointLightComponent> ChamberLight;
    double OutsidePa = 0., PressurePa = 0.;
    double Travel[2] = {};
    int Requested = INDEX_NONE;
    int CalledFrom = INDEX_NONE;
    bool bNear = false;
    int LastReadout = INDEX_NONE;
};
