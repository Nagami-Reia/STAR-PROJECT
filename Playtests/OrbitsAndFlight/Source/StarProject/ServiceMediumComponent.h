#pragma once

#include "CoreMinimal.h"
#include "ProceduralMeshComponent.h"
#include "ServiceMedia.h"
#include "SurveySystemCoordinates.h"
#include "ServiceMediumComponent.generated.h"

UCLASS()
class UServiceMediumComponent : public UProceduralMeshComponent
{
    GENERATED_BODY()
public:
    UServiceMediumComponent(const FObjectInitializer& Init);
    static UServiceMediumComponent* AddCable(USceneComponent* Base,ESurveyBody Body,FVector A,FVector B,double SagM);
    static UServiceMediumComponent* AddFoil(USceneComponent* Base,ESurveyBody Body);
    static UServiceMediumComponent* AddGlass(USceneComponent* Base,ESurveyBody Body,FVector HousingCm,double Yaw=0.);
    virtual void TickComponent(float Dt,ELevelTick Type,FActorComponentTickFunction* Tick) override;
    double OilLevel(double Fraction) const {return Liquid.Level(Fraction*FLiquidSightGlass::LengthM);}
    bool IsGlass() const {return bGlass;}
private:
    static UServiceMediumComponent* Install(USceneComponent& Base,ESurveyBody OnBody);
    void Refresh();
    ESurveyBody Body=ESurveyBody::Meridian;
    FServiceWeave Rig;
    FLiquidSightGlass Liquid;
    FVector PreviousM=FVector::ZeroVector,PreviousVelocity=FVector::ZeroVector;
    double PreviousDt=0.;
    int MotionSamples=0;
    bool bGlass=false;
};
