#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SurveyGravity.h"
#include "SurveyOrbitalStation.generated.h"

class ASurveyPort;

enum class EMeridianDockLeg { ClearRing, Entry, Final, Berth };
struct FMeridianDockCue
{
    EMeridianDockLeg Leg;
    FVector Target;
    double RangeM;
    double CrossTrackM;
    double HeightAboveDeckM;
};
class UProceduralMeshComponent;
enum class EStationLiftPhase { Closed, Opening, Open, Closing, Travelling };

UCLASS()
class ASurveyOrbitalStation : public AActor
{
    GENERATED_BODY()
public:
    ASurveyOrbitalStation();
    static constexpr int DatumDestination = 13, StationDestination = 14;
    static constexpr double DatumClearanceCm = 22000000.;
    void InitializeOrbit(const ASurveyPort& Port);
    FTransform FrameAtPhase(double Radians) const;
    FMeridianDockCue DockCue(const FVector& ShipPosition) const;
    double PeriodSeconds() const { return 2. * UE_DOUBLE_PI / AngularSpeed; }
    UProceduralMeshComponent* RotorMesh() const { return Rotor; }
    UProceduralMeshComponent* WindowMesh() const { return Glazing; }
    UPROPERTY(VisibleAnywhere) TObjectPtr<class UStationResidence> Residence;
    UPROPERTY(VisibleAnywhere) TObjectPtr<class UStationCity> City;
    USceneComponent* ResidenceParent(int Zone) const;
    USceneComponent* LiftParent() const;
    FTransform WheelFrame() const;
    FTransform CarFrame() const;
    FTransform LandingFrame(int Stop) const;
    int NearestFixedLanding(FVector Eye) const;
    int AirlockZone(FVector Eye) const;
    void SetAirlockTarget(bool Pressurize);
    void RestoreAirlock(double Pressure,bool Interior);
    void RestoreBerth(int Port,bool HatchOpen);
    double LockPressure() const {return PressurePa;}
    bool LockInteriorTarget() const {return InsideRequested;}
    double LockDoor(bool Inside) const {return LockOpen[Inside?1:0];}
    FString AirlockReadout() const;
    void SetBerthedVessel(int Port,bool HatchClear);
    bool BridgeWalkable(int Port) const;
    bool CollarStowed(int Port) const {return Port>=0 && Port<2 && BridgeOut[Port]==0. && PortOpen[Port]==0.;}
    FSurveyGravity GravityAt(FVector WorldEye) const;
    FVector WheelVelocityAt(FVector WorldEye) const;
    double SpinRadians() const { return WheelAngle; }
    int LiftStop() const { return CurrentStop; }
    int LiftDestination() const { return TargetStop; }
    EStationLiftPhase LiftPhase() const { return Phase; }
    bool OpenAt(int Stop) const { return Phase==EStationLiftPhase::Open && CurrentStop==Stop; }
    bool RequestLift(int Stop);
    void RestoreLanding(int Stop);
    virtual void Tick(float DeltaSeconds) override;
    virtual void OnConstruction(const FTransform& Transform) override;

private:
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> Hull;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> Rotor;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> Glazing;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> LiftCar;
    UPROPERTY() TArray<TObjectPtr<UProceduralMeshComponent>> LiftLeaves;
    UPROPERTY() TArray<TObjectPtr<UProceduralMeshComponent>> PressureLeaves;
    UPROPERTY() TArray<TObjectPtr<UProceduralMeshComponent>> PortBridges;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> AxialShell;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> AxialGlass;
    UPROPERTY() TObjectPtr<class UTextRenderComponent> PressureDisplay;
    UPROPERTY() TObjectPtr<class UStaticMeshComponent> PressureGauge;
    int BerthedPort=INDEX_NONE,LastGaugeReading=INDEX_NONE;
    int AirlockState=0;
    double PressurePa=0.,GaugeElapsed=0.,LockOpen[2]={1.,0.},PortOpen[2]={},BridgeOut[2]={};
    bool InsideRequested=false,BerthHatchClear=false;
    void InstallBerths();
    void ConstructBerths();
    void AdvanceBerths(double Dt);
    UPROPERTY() TArray<TObjectPtr<class URectLightComponent>> PromenadeLights;
    TArray<int> ActiveFixtures;
    FVector LastLightEye = FVector::ZeroVector;
    uint32 AppliedLightRevision=0;
    FVector Datum = FVector::ZeroVector;
    FVector East = FVector::YAxisVector;
    UPROPERTY() TObjectPtr<class UMaterialInterface> DetailMaterial;
    TArray<float> HullCollapse,RotorCollapse;
    void UpdateViewDetail(double Delta);
    void AdvanceLift(double Dt);
    void PlaceLift();
    void InstallHabitatSystems();
    void UpdatePromenadeLights(FVector WorldEye);
    double WheelAngle=0.,DoorOpen=0.,TravelFraction=0.;
    int CurrentStop=0,TargetStop=0;
    EStationLiftPhase Phase=EStationLiftPhase::Closed;
    double AngularSpeed = 0.;
};
