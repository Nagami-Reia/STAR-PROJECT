#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/HUD.h"
#include "SurveyJournal.h"
#include "SurveyMode.generated.h"

class UCameraComponent;
class UTextRenderComponent;
enum class EDeckStatus { Offline, Flight, Landing, AlignGear, Landed };
enum class EQuantumPhase { Idle, Calibrating, Ready, Travelling };
class ASurveyOrbitalStation;
class ASurveyPort;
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
    static constexpr int CityBeacon=15, StationBeacon=16;
    static double CruiseLimitMS(double AltitudeM);
    FVector BeaconPosition(int Beacon) const;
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
    void CloseNavigation();
    FString Notice;
    double NoticeUntil=0.;
    bool InCabin() const { return bInCabin; }
    bool IsShipLanded() const { return DeckStatus==EDeckStatus::Landed; }
    bool IsFlying() const { return bFlying; }
    bool IsOnExpress() const { return bRiding; }
    bool StartInteriorTrip(int Index);
    void OpenTransitPanel(int Origin);
    void AdvanceInteriorTrip(float Dt);
    FString TransitHint() const;
    bool UseSurveyDesk();
    double Altitude() const;
    double SurfaceClearance() const;
    FVector ShipPosition() const { return Ship->GetActorLocation(); }
private:
    friend struct FSurveyFlightFixture;
    friend class ASurveyHUD;
    friend class SCockpitProjection;
    friend class SFlightConsole;
    int NextQuantumBeacon() const;
    int DisplayBeacon() const;
    void InstallCockpitProjection();
    friend class FDeveloperMenuActions;
    void Report(const FString& Text);
    FString Profile;
    int64 SaveGeneration=0;
    double NextSave=0.;
    bool bFirstTick=true;
    bool bCheckpointEnabled=true;
    TSharedPtr<class SWidget> NavigationPanel;
    int TravelTarget=INDEX_NONE;

    double TravelTime=0.;

    UPROPERTY() TObjectPtr<UCameraComponent> Camera;
    UPROPERTY() TObjectPtr<AActor> Ship;
    FVector Heading = FVector::YAxisVector;
    double Pitch = 0; // Free look when walking.
    double MouseBank=0.;
    double JumpSpeed = 0;
    UPROPERTY() TObjectPtr<UTextRenderComponent> LandingScreen;
    EDeckStatus DeckStatus=EDeckStatus::Offline;
    void RefreshSkidContact();
    void SetDeckStatus(EDeckStatus Status);
    bool TickQuantum(APlayerController& PC,float Dt);
    void StopQuantum();
    UPROPERTY() TObjectPtr<ASurveyOrbitalStation> OrbitalStation;
    EQuantumPhase DrivePhase=EQuantumPhase::Idle;
    int DriveTarget=INDEX_NONE, LastArrival=INDEX_NONE;
    double DriveTime=0., HoldB=0., DriveStartDistance=0., FlightSpeedMS=0.;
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
    UPROPERTY() TArray<TObjectPtr<class UProceduralMeshComponent>> HatchDoors;
    float AccessPose[2]={-.001f,-.001f};
    bool HatchOpen[2]={false,false};
    bool bLaddersDeployed=false;
    void RequestHatch(int32 Side,bool Open);
    void UpdateLadders(float Dt);
    FVector ShipLevelHeading() const;
    void UpdateViewMount();
    void EnterCabin(FVector LocalEye);
    void TickCabin(APlayerController& PC,float Dt,float Dx);
    void SetLaddersDeployed(bool Deployed);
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
