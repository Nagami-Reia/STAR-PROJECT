#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "MeridianCity.h"
#include "StationCity.generated.h"

UCLASS()
class UStationCity : public UActorComponent
{
    GENERATED_BODY()
public:
    virtual void BeginPlay() override;
    void BuildCity();
    void Advance(double Seconds);
    void SetViewAnchor(FVector WorldEye);
    void Call(int Stop);
    void Depart();
    bool OpenAt(int Stop) const {return Phase==MeridianCity::ERailPhase::Open && At==Stop;}
    int Destination() const {return Phase==MeridianCity::ERailPhase::Running || Phase==MeridianCity::ERailPhase::Closing?3-At:At;}
    int At=1;
    double Fraction=0.,Opening=1.;
    MeridianCity::ERailPhase Phase=MeridianCity::ERailPhase::Open;
    FTransform TrainFrame() const;
    bool Ready() const {return Car!=nullptr;}
    void RestoreTrain(FName DestinationId);
    bool OnCallButton(int Region,FVector Eye,FVector Look) const;
    bool AtCabinButton(FVector CarEye,FVector CarLook) const;
    bool InspectAtlas(FVector WorldEye,FVector Look);
    int LiveAtlasBodies() const {return AtlasCount;}
    int LiveSignals() const {return SignalCount;}
    int ChartSelection() const {return SelectedBody;}
    double DistrictFootprint=0.;
    enum class EParcelLamp : uint8 { Street, Loggia, Entrance };
    struct FParcelLamp {FTransform Pose;EParcelLamp Kind;};
    TArray<FParcelLamp> DistrictLamps;
    TMap<FIntVector,TArray<int>> LampCells;
    static FIntVector LampCell(FVector Metres) {return FIntVector(FMath::FloorToInt(Metres.X/52.),
        FMath::FloorToInt(Metres.Y/52.),FMath::FloorToInt(Metres.Z/52.));}
    UPROPERTY() TArray<TObjectPtr<class UHierarchicalInstancedStaticMeshComponent>> Districts;
    UPROPERTY() TObjectPtr<class UProceduralMeshComponent> Car;
    UPROPERTY() TObjectPtr<class ASurveyOrbitalStation> Station;
private:
    double Time=0.,Ride=0.;
    bool ReturnRequested=false;
    UPROPERTY() TArray<TObjectPtr<UProceduralMeshComponent>> Doors;
    UPROPERTY() TArray<TObjectPtr<class UHabitatRotorMesh>> DeckMeshes;
    UPROPERTY() TArray<TObjectPtr<class UTextRenderComponent>> PlatformStatus;
    UPROPERTY() TArray<TObjectPtr<class URectLightComponent>> ShopLights;
    UPROPERTY() TArray<TObjectPtr<class UAudioComponent>> Equipment;
    int PreviousShift=INDEX_NONE;
    void UpdateFacilities();
    UPROPERTY() TObjectPtr<USceneComponent> Chart;
    UPROPERTY() TObjectPtr<class UInstancedStaticMeshComponent> Worlds;
    UPROPERTY() TObjectPtr<class UInstancedStaticMeshComponent> Beacons;
    UPROPERTY() TObjectPtr<class UTextRenderComponent> ChartLegend;
    UPROPERTY() TObjectPtr<class UTextRenderComponent> CabinStatus;
    UPROPERTY() TObjectPtr<class UProceduralMeshComponent> Conics;
    UPROPERTY() TObjectPtr<class UProceduralMeshComponent> Guideway;
    UPROPERTY() TObjectPtr<class UProceduralMeshComponent> Hoist;
    double HoistTime=0.;
    UPROPERTY() TObjectPtr<class ASurveyOrbitSystem> System;
    double ChartDelay=0.;
    int AtlasCount=0,SignalCount=0,SelectedBody=0;
    void InstallAtlas(USceneComponent* Hall);
    void UpdateAtlas();
    void BuildDistricts(USceneComponent* Wheel);
    struct FParcel {UStaticMesh* Mesh;FTransform Pose;};
    TArray<FParcel> Parcels;
    TArray<int> SolidParcels;
    UPROPERTY() TArray<TObjectPtr<class UStaticMeshComponent>> NearBuildings;
    FVector LastPedestrian=FVector(DBL_MAX,0,0);
    void StreamBuildings();
    void PlaceDoors();
    void UpdateBoards();
    UProceduralMeshComponent* Mount(MeridianCity::EModule Module,USceneComponent* Parent,const FTransform& Base);
};
