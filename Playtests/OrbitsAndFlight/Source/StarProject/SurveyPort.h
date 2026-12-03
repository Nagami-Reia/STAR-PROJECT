#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MeridianLayout.h"
#include "SurveyPort.generated.h"

class UHierarchicalInstancedStaticMeshComponent;
class UStaticMeshComponent;

UCLASS()
class ASurveyPort : public AActor
{
    GENERATED_BODY()
public:
    ASurveyPort();
    virtual void OnConstruction(const FTransform& Transform) override;
    virtual void BeginPlay() override;
    void AdvanceService(double Seconds);

    static constexpr double AirportStation=MeridianLayout::AirportStationM, CityStation=MeridianLayout::CityStationM;
    static constexpr int Spans=200;
    static constexpr double TripSeconds=360.;
    static double LineFraction(double TimeFraction);
    static double RestoreLegacyTime(double Fraction);
    FVector PassengerAccelerationCmS2(double LocalGravity) const;
    FVector PadPosition(int Index) const;
    static FVector RailPoint(int Index);
    FVector StationExit(bool City) const;
    FVector PlatformTarget(bool City) const;
    bool AtCarDoor(const FVector& Eye) const;
    FVector PassengerEye() const;
    FTransform CarFrame() const { return Car->GetComponentTransform(); }
    int NearbyStation(const FVector& WorldPosition) const;
    bool RequestTrip(int Station);
    void ArriveAtPlatform();
    double TripProgress() const { return Progress; }
    void RestoreService(bool CityBound,double Fraction);
    bool IsMoving() const { return Progress<1.; }
    bool CityBound() const { return bCityBound; }
private:
    void PositionCar();
    void BuildDistricts();
    UPROPERTY() TArray<TObjectPtr<UHierarchicalInstancedStaticMeshComponent>> DistrictGeometry;

    UPROPERTY() TObjectPtr<USceneComponent> Car;
    UPROPERTY() TObjectPtr<class UAudioComponent> Traction;
    bool bCityBound=false;
    double Progress=1.;
};
