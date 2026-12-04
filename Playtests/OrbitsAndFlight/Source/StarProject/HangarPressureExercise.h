#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "HangarPressureExercise.generated.h"

class UStaticMesh;
class UStaticMeshComponent;

UCLASS(NotBlueprintable)
class AHangarPressureExercise : public AActor
{
    GENERATED_BODY()

public:
    AHangarPressureExercise();
    bool Start(bool bInAir);
    virtual void Tick(float DeltaSeconds) override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
    struct FTarget
    {
        TWeakObjectPtr<UStaticMeshComponent> Mesh;
        FString Label;
        FVector PreviousPoint;
        FVector PreviousCentre;
        bool bReached = false;
    };

    AActor* SpawnBox(UStaticMesh* Cube, const FVector& Offset, const FVector& Scale, double MassKg);
    bool AddCrate(UStaticMesh* Cube, const TCHAR* Label, const FVector& Offset, double MassKg);
    FVector SamplePoint(const UStaticMeshComponent& Mesh) const;

    UPROPERTY(Transient)
    TArray<TObjectPtr<AActor>> Props;

    TArray<FTarget> Targets;
    double ElapsedS = 0.;
    bool bAtmosphere = true;
};
