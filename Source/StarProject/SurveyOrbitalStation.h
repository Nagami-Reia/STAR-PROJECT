#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SurveyOrbitalStation.generated.h"

class ASurveyPort;

enum class EMeridianDockLeg { ClearRing, Entry, Final, Berth };
struct FMeridianDockCue
{
    EMeridianDockLeg Leg;
    FVector Target;
    double RangeM;
    double CrossTrackM;
    double HeightAboveDeckM;
};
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
    FMeridianDockCue DockCue(const FVector& ShipPosition) const;
    double PeriodSeconds() const { return 2. * UE_DOUBLE_PI / AngularSpeed; }
    virtual void Tick(float DeltaSeconds) override;
    virtual void OnConstruction(const FTransform& Transform) override;

private:
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> Hull;
    FVector Datum = FVector::ZeroVector;
    FVector East = FVector::YAxisVector;
    UPROPERTY() TObjectPtr<class UMaterialInterface> DetailMaterial;
    TArray<float> LastCollapse;
    void UpdateViewDetail();
    double AngularSpeed = 0.;
};
