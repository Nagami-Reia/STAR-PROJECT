#pragma once
#include "CoreMinimal.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "SurveySystemCoordinates.h"
#include "SurveyRegolith.generated.h"

struct FSurveyGrain
{
    FVector P=FVector::ZeroVector,V=FVector::ZeroVector;
    double RadiusM=.003,Ground=0.,Age=0.,Spin=0.;
    bool Advance(double Gravity,double AirKgM3,FVector Wind,double Dt);
};

UCLASS()
class USurveyRegolith : public UInstancedStaticMeshComponent
{
    GENERATED_BODY()
public:
    USurveyRegolith();
    void Disturb(ESurveyBody Body,FVector ContactCm,FVector Up,double Speed,double Density,FVector Wind,double Gravity);
    virtual void TickComponent(float Dt,ELevelTick Type,FActorComponentTickFunction* Tick) override;
    int32 MovingGrains() const { return Grains.Num(); }
private:
    UPROPERTY() TArray<TObjectPtr<UMaterialInterface>> Finishes;
    TArray<FSurveyGrain> Grains;
    TArray<FTransform> Poses;
    ESurveyBody GroundBody=ESurveyBody::DeepSpace;
    FVector LocalWind=FVector::ZeroVector;
    double Rho=0.,LocalG=0.,MeshDiameterCm=100.;
    FRandomStream Random{8675309};
    void Publish();
};
