#pragma once

#include "CoreMinimal.h"
#include "Camera/CameraModifier.h"
#include "SurveyInspection.generated.h"

class UPrimitiveComponent;

struct FSurveyInspectionTarget
{
    TWeakObjectPtr<UPrimitiveComponent> Component;
    FString Name;
    FBoxSphereBounds LocalBounds{ForceInit};
    int32 Instance=INDEX_NONE;
    double DistanceSq=0.;
};

UCLASS()
class USurveyInspection : public UCameraModifier
{
    GENERATED_BODY()
public:
    static void Install(class APlayerController& Controller);
    virtual bool ModifyCamera(float DeltaTime,FMinimalViewInfo& View) override;
private:
    void Start(APlayerController& Controller,FVector Eye);
    void Finish(bool Complete);
    bool FrameFor(const FSurveyInspectionTarget& Target,FTransform& Frame) const;
    TArray<FSurveyInspectionTarget> Targets;
    TUniquePtr<FArchive> Track;
    FString Directory;
    int32 TargetIndex=0,Pass=0,LastSector=INDEX_NONE;
    double Angle=0.;
    bool bActive=false;
};
