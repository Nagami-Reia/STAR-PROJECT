#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/HUD.h"
#include "SurveyJournal.h"
#include "Logistics/ContractRuntime.h"
#include "QuantumSight.h"
#include "SurveyFlightDynamics.h"
#include "SurveyGravity.h"
#include "SurveyMode.generated.h"

class UCameraComponent;
class STextBlock;
enum class EDeckStatus { Offline, Flight, Landing, AlignGear, Landed };
enum class EQuantumPhase { Idle, Calibrating, Ready, Aligning, Travelling };
struct FQuantumBeacon
{
    int Id;
    FString Label, Source;
    FVector Position;
    int Orbit=INDEX_NONE;
};
class ASurveyOrbitalStation;
class AMeridianCommsArray;
class ASurveyOrbitSystem;
namespace SurveyAtmosphere { struct FSample; }
class ASurveyPort;
class ASurveyRover;
class ASurveySettlement;

UCLASS()
class ASurveyPawn : public APawn
{
    GENERATED_BODY()
public:
    ASurveyPawn();
    virtual void BeginPlay() override;
    virtual void Tick(float Dt) override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    static constexpr int CityBeacon=15, StationBeacon=16, CommsBeacon=17;
    static bool IsOrbitalBeacon(int Id) { return Id==StationBeacon || Id==CommsBeacon; }
    static double CruiseLimitMS(double AltitudeM);
    FVector BeaconPosition(int Beacon) const;
    bool BeaconVisible(int Id) const;
    bool MeridianSignals() const;
    bool OrbitalSignal(int Id) const;
    void NavigationSignals(TArray<int>& Ids) const;
    int VisibleDestination() const;
    void CarryOrbitFrame(double Before,double Now);
    FVector PlanetCenterAt(FVector Point) const;
    double GroundClearanceAt(FVector Point) const;
    SurveyAtmosphere::FSample ExteriorSample(FVector Point) const;
    FSurveyGravity GravityAt(FVector Eye) const;
    static constexpr double QuantumMinRangeKm=25.;
    EQuantumPhase QuantumPhase() const { return DrivePhase; }
    static constexpr double CalibrationSeconds=6.;
    double CalibrationFraction() const { return CalibrationTime/CalibrationSeconds; }
    int Destination=0; // pad 01, city, remaining pads, then journal entries
    TArray<FSurveyMark> Marks;
    FVector TargetPosition() const;
    FString TargetLabel(int Index) const;
    bool PadGuidance(int& Pad,double& Lateral) const;
    double VerticalSpeed=0.;
    bool Scan();
    bool MarkPosition(FString Name,const FVector& Position,const FString& Source);
    bool EnterCoordinates(const FString& Name,const FString& Lat,const FString& Lon);
    bool RenameSelected(const FString& Name);
    bool WriteCheckpoint();
    bool ContinueCheckpoint(bool Previous=false);
    void OpenDeveloperMenu();
    void ResetDeveloperPosition();
    void TeleportDeveloper(FVector Eye,FVector Facing=FVector::ZeroVector);
    void CancelTransit();
    bool SaveAndQuit();
    void OpenNavigation();
    UPROPERTY() TObjectPtr<class ASurveyFreight> Freight;
    int FreightContext=INDEX_NONE;
    bool SelectFreight(int Site);
    bool UseFreightTerminal();
    const FContractRuntime& Contracts() const { return Delivery; }
    bool SaveSuggestedFreightPlan(FString& Message);
    bool MoveFreightPlanStop(int32 From, int32 To, int32 ExpectedRevision, FString& Message);
    bool PrioritizeFreightJob(const FString& Id, int32 Priority, FString& Message);
    bool ConductFreightAcceptance(const FFreightAcceptanceRequest& Request, FString& Message);
    bool ConductDeliveryHandover(EFreightAction Action, const FString& Id, const TArray<FString>& CargoIds, FString& Message);
    bool TrackDelivery(const FString& Id, FString& Message);
    bool BuyFreightUpgrade(const FString& Id, FString& Message);
    void CloseNavigation();
    FString Notice;
    double NoticeUntil=0.;
    bool InCabin() const { return bInCabin; }
    bool IsShipLanded() const { return DeckStatus==EDeckStatus::Landed; }
    bool IsFlying() const { return bFlying; }
    bool IsOnExpress() const { return bRiding; }
    bool IsDrivingRover() const { return bDrivingRover; }
    bool StartInteriorTrip(int Index);
    void OpenTransitPanel(int Origin);
    void AdvanceInteriorTrip(float Dt);
    FString TransitHint() const;
    bool SelectStationStop(int Stop);
    int StationRegion() const { return WheelRegion; } // -1 fixed world, 0 car, 1/2 residential sectors
    bool UseSurveyDesk();
    double Altitude() const;
    double SurfaceClearance() const;
    FVector ShipPosition() const { return Ship->GetActorLocation(); }
private:
    friend struct FSurveyFlightFixture;
    friend class FPersonalGravityTest;
    friend class FHabitatStabilityTest;
    friend class FHabitatNearViewTest;
    friend class FStationCitySave;
    friend class FStationBerthingTest;
    friend class FStationCityRestart;
    friend class ASurveyHUD;
    friend class SCockpitProjection;
    friend class SFlightConsole;
    friend class FQuantumNetworkTest;
    friend class FQuantumRoutesTest;
    friend class FAtlasSystemFlightTest;
    UPROPERTY() TObjectPtr<ASurveyOrbitSystem> OrbitSystem;
    UPROPERTY() TMap<int,TObjectPtr<AMeridianCommsArray>> ArrayActors;
    TArray<FQuantumBeacon> QuantumBeacons;
    TMap<FString,int> BeaconIdsBySource;
    void BuildQuantumBeacons();
    SurveyFlight::FQuantumArc PlanQuantumRoute(FVector Start,FVector Target,double LaunchLead=0.,double ArrivalLead=0.) const;
    const FQuantumBeacon* FindQuantumBeacon(int Id) const;
    int PlottedBeacon() const;
    FVector FutureBeacon(int Id,double Lead) const;
    int PickQuantumBeacon(int Cycle);
    void QuantumMarkers(TArray<QuantumSight::FMarker>& Markers) const;
    bool BeaconInRange(const FVector& Target) const;
    void PlotQuantumArrival();
    int AimedBeacon=INDEX_NONE, CycledBeacon=INDEX_NONE;
    int CycleChoiceCount=0;
    FVector CycleHeading=FVector::ZeroVector;
    int NextQuantumBeacon() const;
    int DisplayBeacon() const;
    void InstallCockpitProjection();
    friend class FDeveloperMenuActions;
    friend class FAirportTransferTest;
    friend class FCivicInterchangeTest;
    friend class FCoachWalkTest;
    friend class FIndoorCity;
    void Report(const FString& Text);
    FString Profile;
    int64 SaveGeneration=0;
    double NextSave=0.;
    bool bFirstTick=true;
    bool bCheckpointEnabled=true;
    TSharedPtr<class SWidget> NavigationPanel;
    FContractRuntime Delivery;
    int32 DeliveryTerminalAtPilot() const;
    int TravelTarget=INDEX_NONE;
    // Passenger coordinates in the moving deck, in centimetres.
    FVector DeckEye=FVector::ZeroVector,DeckHeading=FVector::ForwardVector;
    int LiftBank=INDEX_NONE;
    bool bWalkOn=false;
    void BoardDeck(const FTransform& Frame,FVector Local);
    bool TryWalkAboard();
    bool TickTransitDeck(APlayerController& PC,float Dt);
    bool UseTransferLift(int Stop);
    void OpenLiftDirectory();
    FString TransferHint(int Stop) const;
    FVector TransitSavePosition() const;

    double TravelTime=0.;

    UPROPERTY() TObjectPtr<UCameraComponent> Camera;
    UPROPERTY() TObjectPtr<AActor> Ship;
    UPROPERTY() TObjectPtr<ASurveyRover> Rover;
    bool bDrivingRover = false;
    double RoverYaw = 0., RoverPitch = 0., RoverExitSide = 1.;
    void TickRover(APlayerController& PC, float Dt);
    FVector Heading = FVector::YAxisVector;
    double Pitch = 0; // Free look when walking.
    double MouseBank=0.;
    double JumpSpeed = 0;
    TSharedPtr<STextBlock> LandingLabel;
    EDeckStatus DeckStatus=EDeckStatus::Offline;
    void RefreshSkidContact(bool RestoreParked=false);
    void SetDeckStatus(EDeckStatus Status);
    bool TickQuantum(bool Held,bool HeldLaunch,int Cycle,float Dt);
    bool QuantumHasControl() const { return DrivePhase==EQuantumPhase::Aligning || DrivePhase==EQuantumPhase::Travelling; }
    void PlanQuantumDeparture(const FVector& Target,double FrameRemainder);
    void StopQuantum();
    UPROPERTY() TObjectPtr<ASurveyOrbitalStation> OrbitalStation;
    int ClampedPort=INDEX_NONE,AutoPort=INDEX_NONE;
    double DockKeyTime=0.,ReleaseTravel=0.;
    bool bDockKeyPending=false,bDockKeyConsumed=false,bOnFinal=false,bReleasing=false;
    int ApproachPort() const;
    bool TickDockPilot(APlayerController& PC,double Dt);
    void CheckManualCapture(const FTransform& PreviousHull,FVector PreviousVelocity);
    void LatchPort(int Port);
    void ClearBerth();
    void PositionDockPilot(const FTransform& Pose,FVector Velocity=FVector::ZeroVector);
    int WheelRegion=INDEX_NONE;
    FVector WheelEye=FVector::ZeroVector,WheelHeading=FVector::XAxisVector,PublishedStationEye=FVector::ZeroVector;
    bool bShaftView=false;
    bool bBootPlanted=false;
    void BoardStationFrame(int Region);
    void PublishStationEye();
    bool TickStationWalk(APlayerController& PC,float Dt);
    bool TickCrossline(APlayerController& PC,float Dt);
    bool UseResidence(APlayerController& PC,int Zone,FVector Eye,FVector Look);
    FName HandControl;
    FString HandNotice;
    double HandNoticeUntil=0.;
    void OpenStationDirectory();
    FString StationHint() const;
    void SetShaftView(bool Sealed);
    UPROPERTY() TObjectPtr<AMeridianCommsArray> CommsArray;
    EQuantumPhase DrivePhase=EQuantumPhase::Idle;
    int DriveTarget=INDEX_NONE, LastArrival=INDEX_NONE;
    SurveyFlight::FQuantumArc DriveRoute;
    SurveyFlight::FQuantumAlignment DriveAlignment;
    FVector DriveAimPoint=FVector::ZeroVector;
    int DriveLocalPlanet=INDEX_NONE;
    FVector DriveLocalOrigin=FVector::ZeroVector;
    double DriveTime=0., HoldB=0., FlightSpeedMS=0.;
    FVector HullVelocity=FVector::ZeroVector;
    FVector PersonVelocity=FVector::ZeroVector; // cm/s in the exterior world or the occupied deck's local frame.
    double RollRate=0.;
    double CoastVessel(double Dt);
    FSurveyGravity GravityAt(FVector Eye,const FTransform& Hull) const;
    void MovePerson(const FVector& Input,bool Jump,double Dt,const FTransform& PreviousHull);
    FVector2D MouseCue=FVector2D::ZeroVector;
    double CalibrationTime=0., HoldLaunch=0.;
    bool bLaunchArmed=false;
    static constexpr double QuantumFloorKm=10.;
    bool QuantumAltitudeClear() const;
    bool BeaconAligned() const;
    bool bHoldConsumed=false;
    bool bFlying = false;
    bool bInCabin=false;
    double CabinYaw=0.;
    UPROPERTY() TArray<TObjectPtr<class UProceduralMeshComponent>> LadderStages;
    UPROPERTY() TObjectPtr<class UProceduralMeshComponent> HatchDoor;
    UPROPERTY() TObjectPtr<class UProceduralMeshComponent> HatchArmour;
    UPROPERTY() TArray<TObjectPtr<class UStaticMeshComponent>> Wings;
    UPROPERTY() TArray<TObjectPtr<class UProceduralMeshComponent>> LandingSkids;
    UPROPERTY() TArray<TObjectPtr<class UProceduralMeshComponent>> ForwardSkidBraces;
    double GearStow=-1.;
    void PositionLandingGear(double Clearance);
    bool bHatchOpen=false, bWingsExtended=false;
    float AccessPose=0.f, WingDeployment=0.f;
    static constexpr float ShellTravel=.4f, FullTravel=1.f+ShellTravel;
    void UpdateVesselMechanisms(float Dt);
    FVector ShipLevelHeading() const;
    void UpdateViewMount();
    void EnterCabin(FVector LocalEye);
    void BoardCabin(FVector LocalEye,const FTransform& PreviousHull,double Dt);
    void TickCabin(APlayerController& PC,float Dt,float Dx,const FTransform& PreviousHull);
    bool bRiding = false;
    UPROPERTY() TObjectPtr<ASurveyPort> Port;
    UPROPERTY() TObjectPtr<ASurveySettlement> Exchange;
    UPROPERTY() TObjectPtr<ASurveySettlement> Quarry;
    ASurveySettlement* NearbyDesk() const;
};

UCLASS()
class ASurveyHUD : public AHUD
{
    GENERATED_BODY()
public:
    virtual void DrawHUD() override;
    void DrawCockpit(const ASurveyPawn& Pilot);
    void DrawAtmosphereInstruments(const ASurveyPawn& Pilot);
    void DrawBerthing(const ASurveyPawn& Pilot);
private:
    void DrawReadoutFrame(float X,float Y,float Width,float Height);
    void DrawReadoutText(const FString& Value,FLinearColor Ink,float X,float Y);
};

UCLASS()
class ASurveyMode : public AGameModeBase
{
    GENERATED_BODY()
public:
    ASurveyMode();
    virtual AActor* ChoosePlayerStart_Implementation(AController* Player) override;
    virtual void StartPlay() override;
};
