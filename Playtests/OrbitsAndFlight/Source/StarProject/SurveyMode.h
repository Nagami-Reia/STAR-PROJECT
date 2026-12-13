#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/HUD.h"
#include "SurveyJournal.h"
#include "SurveyWeather.h"
#include "RedbankDust.h"
#include "SurveyGuidance.h"
#include "SurveyEphemeris.h"
#include "SurveyMode.generated.h"

class UCameraComponent;
class ASurveyPort;
class ASurveyShip;
class ASurveySettlement;
class ASurveyFieldDistrict;
class ASurveyOrbitalStation;
class ASurveyStar;
class USpotLightComponent;
class UAudioComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;

UCLASS()
class ASurveyPawn : public APawn
{
    GENERATED_BODY()
public:
    ASurveyPawn();
    virtual void BeginPlay() override;
    virtual void Tick(float Dt) override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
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
    bool ContinueCheckpoint();
    bool SaveAndQuit();
    void OpenNavigation();
    void CloseNavigation();
    FString Notice;
    double NoticeUntil=0.;
    bool IsFlying() const { return bFlying; }
    bool IsOnExpress() const { return bRiding; }
    bool IsLocatingShip() const;
    bool CanRenameSelection(const FString& Name) const;
    void LocateShip() { bLocateShip=!bFlying; }
    bool UseSurveyDesk();
    bool InteractWithSurveySite();
    const FQuarryCommission& GetQuarryCommission() const { return QuarryCommission; }
    void OpenQuarryReport();
    const FFieldInvestigation* Investigation(ESurveyBody Body) const;
    bool HasFieldAtlas() const;
    void OpenFieldAtlas(bool bAllowEmpty=false);
    void OpenFieldReport(ESurveyBody Body,bool bFromAtlas=false);
    static FText ExpeditionText(FName Key);
    static FText FlightText(FName Key);
    static FText PlanetText(FName Key);
    static FText WeatherText(FName Key);
    SurveyWeather::FReading WeatherAt(ESurveyBody Body,const FVector& WorldCm) const;
    ESurveyBody ReferenceBody() const { return BodyFrame; }
    const FSurveySystemFlight& GetSystemFlight() const { return SystemFlight; }
    void SelectSystemCourse(ESurveyBody Target,int32 MarkIndex=INDEX_NONE);
    void SelectStationCourse();
    bool ArchiveUnlocked() const { return FiledCount()==4; }
    void RecoverToShip();
    bool IsStationCourse() const { return Station.bCourse; }
    void SelectLocalDestination(int Index);
    bool PlotSelectedMark();
    bool CanPlotSelectedMark() const;
    ESurveyBody CoordinateBody() const;
    FText CourseLabel() const;
    FString ActiveNavigationLabel() const;
    FVector LandingPointM() const;
    FVector CoursePointM() const;
    double Altitude() const;
    double SurfaceClearance() const;
    double HullClearanceM() const;
    void DisturbGround(FVector ContactCm,FVector Up,double Speed,FVector SoleCenter,FVector Facing);
    FVector ShipPosition() const;
    static FText LogText(FName Key);
private:
    friend class ASurveyHUD;
    friend class APortFlightOperations;
    UPROPERTY() TObjectPtr<class APortFlightOperations> FlightOps;
    FPortFlightLog PortDuty;
    FStationPowerWatch PowerWatch;
    UPROPERTY() TObjectPtr<class ACameraActor> ArrayCamera;
    UPROPERTY() TObjectPtr<UAudioComponent> WatchRadio;
    FString WatchSpeaker,WatchWords;
    double WatchVoiceEnd=0.,WatchSolar=1.,WatchFlux=755.;
    bool UpdatePowerWatch(APlayerController& PC,double Dt);
    void SpeakWatch(FName Key);
    void ObserveArray(APlayerController& PC);
    void CloseWatch(APlayerController& PC);
    bool bDutyView=false;
    bool UpdatePortDuty(APlayerController& PC,double Dt);
    friend class FSurveyFilm;
    TSharedPtr<class FSurveyFilm> Film;
    friend class FCrewTraversalTest;
    friend class FCrewTestDrive;
    friend class FMeridianPort;
    UPROPERTY() TObjectPtr<class USurveySuit> Suit;
    FSurveyCrewLog Crew;
    double GloveReach=0.;
    double ActionReachUntil=0.;
    FVector ReachPoint=FVector::ZeroVector;
    TOptional<FVector> StationTouchM;
    bool bUseSuitPanel=false;
    bool bGloveOnDoor=false;
    double TrainStep=-1.;
    FVector TrainStepFrom=FVector::ZeroVector;
    void ReachForControl(TOptional<FVector> Surface);
    FVector LastGloveContact=FVector::ZeroVector;
    double HatchApproach=0.;
    bool bOperatingHatch=false;
    FVector2D DeckVelocity=FVector2D::ZeroVector;
    void TickBerthedCrew(APlayerController& PC,double Dt,bool bInput);
    bool RideExpress(APlayerController& PC,double Dt);
    bool CrewInput(APlayerController& PC,double Dt);
    void AdvanceCrewHatch(bool Pressed,bool WithinReach,double Dt);
    bool CanLeavePilotSeat() const;
    void ApplyCrewPosition(FVector Feet,FVector Aim,double EyeHeight,double Dt);
    void SetPilotControl(bool Aboard);
    void UpdateCrewView(double Dt,bool bOnGround);
    FString CrewHint() const;
    friend class FSettlementVisit;
    friend class FMissionGuidance;
    friend class FPlayabilityRecovery;
    friend class FBerthWalk;
    friend class FPlayabilityFlight;
    friend class FModelRouteReview;
    friend class FFieldworkCamera;
    friend class FMeridianJourney;
    friend class FCivilArchitectureReview;
    friend class FSurveyFlightHandoff;
    bool IsWithinBoardingRange(const FVector& WorldPosition) const;
    void Report(const FString& Text);
    FString Profile;
    int64 SaveGeneration=0;
    double NextSave=0.;
    bool bFirstTick=true;
    bool bCheckpointEnabled=true;
    bool bSurveyStarted=false;
    bool bUseLaunchMenu=true;
    bool bFrontDeskOpen=false;
    float MasterLevel=1.f;
    float VoiceLevel=1.f;
    void OpenFrontDesk(const FText& Failure=FText::GetEmpty());
    void StartOrResumeSurvey();
    bool RestoreCheckpoint(USurveyJournal* Saved);
    void SetSurveyAudio(float Master, float Voice);
    TSharedPtr<class SWidget> NavigationPanel;
    UPROPERTY() TObjectPtr<UCameraComponent> Camera;
    UPROPERTY() TObjectPtr<USpotLightComponent> SurveyLamp;
    UPROPERTY() TObjectPtr<USpotLightComponent> LandingBeam;
    UPROPERTY() TObjectPtr<ASurveyStar> SourceStar;
    uint8 LampMode=0;
    void UpdateSurveyLamp();
    FVector2D LookDelta(APlayerController& InputController,double Seconds);
    UPROPERTY() TObjectPtr<ASurveyShip> Ship;
    FVector Heading = FVector::YAxisVector;
    double Pitch = 0;
    double JumpSpeed = 0;
    FVector DesiredFootVelocity=FVector::ZeroVector;
    bool bFlying = false;
    bool bOrbitMap=false;
    bool bRiding = false;
    bool bLocateShip=false;
    ESurveyBody BodyFrame = ESurveyBody::Meridian;
    FSurveySystemFlight SystemFlight;
    FSurveyPilotLog PilotLog;
    double EngineLoad=0.;
    double ViewFov=92.;
    double ChaseArmCm=2500.;
    FVector2D FreeLook=FVector2D::ZeroVector;
    bool bLookingAround=false;
    double ControlPitch=0.,ControlRoll=0.,ControlPedal=0.;
    TArray<FVector> PanelPresses;
    FVector PanelContact=FVector::ZeroVector;
    double PanelPressAge=0.,PanelReach=0.;
    bool bLocalChase=false;
    bool bCameraAtEyes=false;
    void BeginHatchView();
    FTransform HatchViewStart=FTransform::Identity;
    double HatchViewAge=1.,HatchViewFov=90.;
    bool bGroundWarning=false;
    bool bGearContact=false;
    double LastSinkMS=0.,LastSideMS=0.;
    void TickLocalFlight(APlayerController& PC,double Dt,FVector Position,FVector2D Look);
    void ResetLocalView();
    void UpdatePilotView(double Dt);
    void OpenDispatch();
    void TrackAssignment(int32 Index);
    void AdvanceFiledAssignment();
    FString AssignmentStep(int32 Index) const; FString TrackedSiteLabel() const;
    FVector AssignmentTarget(int32 Index) const;
    FVector SurfaceGuideTarget() const;
    int32 FiledCount() const;
    bool CanStartCircuit() const;
    FVector CircuitTarget() const;
    void UpdateCircuit(FVector Before,FVector After,bool Touchdown);
    bool TargetSample(FSurveyFix& Point,EFieldExposure& Exposure) const;
    void TickSampler(APlayerController& PC,double Dt);
    void PulseScanner();
    void RefreshFieldMarkers();
    UPROPERTY() TObjectPtr<class UInstancedStaticMeshComponent> FieldStakes;
    UPROPERTY() TObjectPtr<class UInstancedStaticMeshComponent> FieldTags;
    FVector ScanPoint=FVector::ZeroVector;
    double ScanUntil=0.,AcquireTime=0.;
    FSurveyFix AcquirePoint;
    EFieldExposure AcquireExposure=EFieldExposure::CutA;
    FStationVisit Station;
    SurveyWeather::FGlobe WeatherGlobes[SurveyWeather::GlobeCount];
    SurveyWeather::FRedbankDust MineDust;
    double WeatherElapsed=0.,ClimateRemainder=0.,NextWeatherDisplay=0.;
    bool bReadVisibility=false,bAtlasSubmitted=false,bArchivistSpeaking=false;
    UPROPERTY() TObjectPtr<UAudioComponent> ArchivistVoice;
    UPROPERTY() TArray<TObjectPtr<UAudioComponent>> EnvironmentAudio;
    void StartEnvironmentAudio();
    void MixEnvironmentAudio(double Dt);
    UPROPERTY() TObjectPtr<UMaterialInterface> MineDustMaterial;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> DustView;
    void UpdateDustView();
    void RestoreWeather(const FWeatherLog& Log);
    void StoreWeather(FWeatherLog& Log) const;
    void TickWeather(double Dt,bool UpdateDisplay=true);
    void AdvanceSurveyClock(double Seconds);
    void ServiceParkedLaunch(double Seconds);
    SurveyWeather::FReading WeatherHere() const;
    double VisibilityM() const;
    FString RoadAdvisory() const;
    bool CanSubmitAtlas() const;
    void SubmitAtlas();
    void OpenAtlasReceipt(bool bSpeak);
    void LeaveAtlasReceipt();
    UPROPERTY() TObjectPtr<ASurveyOrbitalStation> StationActor;
    void BeginStationApproach();
    void ApplyStationPose();
    void TickStation(APlayerController& PC,double Dt,bool bInput);
    FString StationAction() const;
    void ApplyReference(ESurveyBody Frame);
    void HandleDriveKeys(APlayerController& PC);
    void TickTransfer(APlayerController& PC, double Dt, bool bPilotInput);
    void ApplyTransferPose();
    void CaptureInertialState();
    void ProjectInertialState();
    SurveyEphemeris::FState CourseState(double Epoch, bool Approach) const;
    UPROPERTY() TObjectPtr<ASurveyPort> Port;
    UPROPERTY() TObjectPtr<ASurveySettlement> Exchange;
    UPROPERTY() TObjectPtr<ASurveySettlement> Quarry;
    UPROPERTY() TArray<TObjectPtr<ASurveyFieldDistrict>> FieldDistricts;
    TArray<FFieldInvestigation> Investigations;
    ASurveyFieldDistrict* CurrentDistrict() const;
    FVector CityApproachHeading(const FVector& Position) const;
    FFieldInvestigation& FieldBook(ESurveyBody Body);
    bool FieldInteraction();
    FString FieldAction() const;
    bool SightField(ASurveyFieldDistrict& District,FFieldObservation& Sample) const;
    bool FileInvestigation(ESurveyBody Body,EFieldFinding Choice);
    void ShowFieldPanel(TSharedRef<class SWidget> Panel);
    ASurveySettlement* NearbyDesk() const;
    FQuarryCommission QuarryCommission;
    bool SightedExposure(FHitResult& Hit) const;
    bool TraceFieldSurface(double ReachCm,FHitResult& Hit) const;
    FName DeskAction(bool bAtQuarry) const;
    FVector RouteToShip() const;
    int32 SurveyProgress() const;
    FGuideStep CurrentGuide() const;
    FGuidePrompts CurrentPrompts(const FGuideStep& Step) const;
    void GuideThroughHull(FGuideStep& Step,bool bEntering) const;
    void GuideAtStation(FGuideStep& Step) const;
    void FlightPrompts(const FGuideStep& Step,FGuidePrompts& Out) const;
    FString PlaceName() const;
    FString LocalSolarTime() const;
    bool FileQuarryReport(int32 Choice);
    void RecordExpeditionStep(FName NoticeKey);
};

UCLASS()
class ASurveyHUD : public AHUD
{
    GENERATED_BODY()
public:
    virtual void DrawHUD() override;
private:
    TSharedPtr<class FMissionDisplay> Mission;
    void DrawFlightData(const ASurveyPawn& Pilot);
    void DrawOrbitMap(const ASurveyPawn& Pilot,class FHudPen& Pen);
    void DrawPowerWatch(const ASurveyPawn& Pilot,class FHudPen& Pen);
    TArray<FVector> PreviewOrbitM;
    double PreviewEpoch=-1.e6;
    int32 PreviewCourse=-2, PreviewMark=-2;
    bool bPreviewStation=false;
    void DrawWaypoint(const ASurveyPawn& Pilot,const FGuideStep& Step);
    void DrawFlightMarks(const ASurveyPawn& Pilot,const FGuideStep& Step);
    void DrawSampler(const ASurveyPawn& Pilot);
    void DrawDocking(const ASurveyPawn& Pilot);
    FVector2f OnScreen(const ASurveyPawn& Pilot,const FVector& World,bool& bAhead);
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
