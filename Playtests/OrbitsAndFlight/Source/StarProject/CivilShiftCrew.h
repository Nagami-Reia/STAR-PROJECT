#pragma once
#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "SurveySystemCoordinates.h"
#include "CivilShiftCrew.generated.h"

enum class ECivilWork : uint8 { Barrow, Repair, Lamps, Transit, Counter, Post };

UCLASS()
class UCivilShiftCrew : public USceneComponent
{
    GENERATED_BODY()
public:
    static void Install(AActor& Site,ESurveyBody Body,FVector LocalFloorM,double Yaw,ECivilWork Work,double Offset=0.);
    virtual void TickComponent(float Dt,ELevelTick Type,FActorComponentTickFunction* Tick) override;
private:
    UPROPERTY() TObjectPtr<class USurveySuit> Worker;
    UPROPERTY() TObjectPtr<class UStaticMeshComponent> Barrow;
    UPROPERTY() TObjectPtr<class UStaticMeshComponent> Tray;
    UPROPERTY() TObjectPtr<class UStaticMeshComponent> Wheels[2];
    ESurveyBody Body=ESurveyBody::Meridian;
    ECivilWork Task=ECivilWork::Repair;
    double Phase=0.,WheelAngle=0.,Elapsed=0.;
    bool bWorking=false;
    void SetWorking(bool Visible);
};
