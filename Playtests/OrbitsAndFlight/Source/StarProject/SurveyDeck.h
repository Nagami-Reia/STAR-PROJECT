#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "SurveySystemCoordinates.h"
#include "SurveyDeck.generated.h"

class UCanvas;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class UCanvasRenderTarget2D;

struct FDeckReading
{
    double Speed=0.,Climb=0.,Clearance=0.,Heading=0.,Bank=0.,Pitch=0.;
    double Bearing=0.,RangeKm=0.,Main=0.,Lift=0.,Gear=1.,Stair=1.;
    double AirKPa=0.,AirK=0.,Gravity=0.,CabinKPa=101.325;
    ESurveyBody Body=ESurveyBody::Meridian;
    FVector Radial=FVector::UpVector;
    bool Surface=true,HasTarget=false;
};

UCLASS()
class USurveyDeck : public UActorComponent
{
    GENERATED_BODY()
public:
    void Install(UStaticMeshComponent* Cabin);
    void Read(const FDeckReading& Reading,double Dt);
    void Use(FVector LocalForward);
    TOptional<FVector> ButtonContact(FVector LocalForward) const;
    static FVector PilotEyeCm() {return FVector(405.,0.,164.);}
    static FVector AimFromEye(FVector Origin,FVector Direction);
    int32 SelectedCourse() const {return Course;}
    double MapRangeKm() const {return Ranges[RangeIndex];}
    int32 PaintCount=0;
private:
    UFUNCTION() void Draw(UCanvas* Canvas,int32 Width,int32 Height);
    void UpdateMap();
    void CycleRange(int Direction);
    void SetLight();
    static constexpr double Ranges[]={.5,1.,2.,5.,10.};
    FDeckReading Data;
    FName LeftPage=TEXT("NAV"),RightPage=TEXT("TERR");
    FString Entry;
    int32 RangeIndex=2,Course=0,Light=1;
    static constexpr int32 Grid=25;
    double Heights[Grid*Grid]={},Trace[48]={};
    double NextPaint=0.,NextMap=0.,NextSample=0.,GridRange=0.;
    FVector GridOrigin=FVector::ZeroVector;
    ESurveyBody GridBody=ESurveyBody::DeepSpace;
    bool bMapValid=false;
    UPROPERTY() TObjectPtr<UCanvasRenderTarget2D> Atlas;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> Displays;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> Combiner;
};

