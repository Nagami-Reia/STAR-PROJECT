#pragma once
#include "CoreMinimal.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "SurveySystemCoordinates.h"
#include "SurveyRegolith.generated.h"

struct FSurveyGrain
{
    FVector P=FVector::ZeroVector,V=FVector::ZeroVector;
    FVector Shape=FVector::OneVector;
    double RadiusM=.003,Ground=0.,Age=0.,Spin=0.;
    bool Advance(double Gravity,double AirKgM3,FVector Wind,double Dt);
};

class UProceduralMeshComponent;

struct FSurveyImprint
{
    FVector Center,Forward,Side;
    double MadeAt=0.,Duration=0.;
    bool bPad=false;
};

UCLASS()
class USurveyRegolith : public UInstancedStaticMeshComponent
{
    GENERATED_BODY()
public:
    USurveyRegolith();
    void Disturb(ESurveyBody Body,FVector ContactCm,FVector Up,double Speed,double Density,FVector Wind,double Gravity);
    void LeavePrint(ESurveyBody Body,FVector ContactCm,FVector Facing,FVector Up,double WindMS,bool Pad=false);
    virtual void TickComponent(float Dt,ELevelTick Type,FActorComponentTickFunction* Tick) override;
    int32 MovingGrains() const { return Grains.Num(); }
    int32 PrintCount() const { return Imprints.Num(); }
private:
    UPROPERTY() TArray<TObjectPtr<UMaterialInterface>> Finishes;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> Tracks;
    UPROPERTY() TObjectPtr<UMaterialInterface> PrintFinish;
    TArray<FSurveyImprint> Imprints;
    ESurveyBody PrintBody=ESurveyBody::DeepSpace;
    void RebuildTracks();
    TArray<FSurveyGrain> Grains;
    TArray<FTransform> Poses;
    ESurveyBody GroundBody=ESurveyBody::DeepSpace;
    FVector LocalWind=FVector::ZeroVector;
    double Rho=0.,LocalG=0.,MeshDiameterCm=100.;
    FRandomStream Random{8675309};
    void Publish();
};
