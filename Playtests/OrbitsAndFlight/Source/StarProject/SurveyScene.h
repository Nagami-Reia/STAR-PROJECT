#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "SurveyEphemeris.h"
#include "SurveyScene.generated.h"

// Only the resident surface is simulated by Chaos. Navigation and travel use heliocentric SI states.
UCLASS()
class USurveyScene : public UWorldSubsystem
{
    GENERATED_BODY()
public:
    ESurveyBody Resident = ESurveyBody::Meridian;
    double Seconds = 0.;
    FVector SpaceOriginM = FVector::ZeroVector;

    void ShowBody(ESurveyBody Body);
    void CentreSpace(const FVector& SystemM);
    FVector ProjectM(const FVector& SystemM) const;
    FVector UnprojectM(const FVector& SceneM) const;
    FQuat Axes() const;
    static double Time(const UWorld* World);
};
