#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SurveyJournal.h"
#include "RedbankDust.h"
#include "SurveyFieldDistrict.generated.h"

class UAudioComponent;
class UHierarchicalInstancedStaticMeshComponent;
class UProceduralMeshComponent;
class UTextRenderComponent;
class ULocalFogVolumeComponent;

UCLASS()
class ASurveyFieldDistrict : public AActor
{
    GENERATED_BODY()
public:
    ASurveyFieldDistrict();
    static void Install(UWorld* World);
    virtual void OnConstruction(const FTransform& Transform) override;
    virtual void BeginPlay() override;

    ESurveyBody Planet() const { return Body; }
    FVector ServicePoint() const;
    FVector FieldWaypoint() const;
    FVector SignalPoint(const FFieldInvestigation* Book) const;
    FVector PadPoint() const;
    FVector RoadPosition(const FVector& WorldCm) const;
    FVector DustGroundPlane() const;
    void DisplayDust(const SurveyWeather::FRedbankDust& Dust);
    bool ReadExposure(const FHitResult& Hit,FFieldObservation& Result) const;
    static FText Copy(ESurveyBody Body,const TCHAR* Suffix);
    static FText Text(FName Key);

private:
    UPROPERTY() ESurveyBody Body=ESurveyBody::Ferrum;
    UPROPERTY() TArray<TObjectPtr<UHierarchicalInstancedStaticMeshComponent>> Structures;
    UPROPERTY() TArray<TObjectPtr<UTextRenderComponent>> Signs;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> RoadSurface;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> CountryRock;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> ExposureA;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> ExposureB;
    UPROPERTY() TArray<FVector> ContactLineCm;
    UPROPERTY() TObjectPtr<UAudioComponent> Machinery;
    UPROPERTY() TArray<TObjectPtr<ULocalFogVolumeComponent>> RoadPlume;

    double FloorM(double EastM,double NorthM) const;
    FVector LocalPoint(double EastM,double NorthM,double AboveM) const;
    void BuildStreets();
    void BuildRoadSurface();
    void BuildGeology();
};
