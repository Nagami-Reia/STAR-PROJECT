#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SurveyOrbitalStation.generated.h"

class ASurveyPort;
class UProceduralMeshComponent;

UCLASS()
class ASurveyOrbitalStation : public AActor
{
    GENERATED_BODY()
public:
    ASurveyOrbitalStation();
    static constexpr int DatumDestination = 13, StationDestination = 14;
    static constexpr double DatumClearanceCm = 22000000.;
    void InitializeOrbit(const ASurveyPort& Port);
    FTransform FrameAtPhase(double Radians) const;
    double PeriodSeconds() const { return 2. * UE_DOUBLE_PI / AngularSpeed; }
    virtual void Tick(float DeltaSeconds) override;
    virtual void OnConstruction(const FTransform& Transform) override;

private:
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> Hull;
    FVector Datum = FVector::ZeroVector;
    FVector East = FVector::YAxisVector;
    double Phase = 0.;
    double AngularSpeed = 0.;
};
