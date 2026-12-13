#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PortFlightLog.h"
#include "PortFlightOperations.generated.h"

class ASurveyPawn;
class UCameraComponent;
class UProceduralMeshComponent;
class UStaticMeshComponent;
class USceneComponent;
class FHudPen;

UCLASS()
class APortFlightOperations : public AActor
{
    GENERATED_BODY()
public:
    APortFlightOperations();
    void SetApron(const FTransform& Surface,ESurveyBody Body,int32 Completed,const FFieldDispatch* LastSample=nullptr);
    void Open(ASurveyPawn& Pilot);
    void Close(ASurveyPawn& Pilot);
    void Update(ASurveyPawn& Pilot,APlayerController& PC,double Dt);
    void Draw(const FPortFlightLog& Flight,FHudPen& Pen,APlayerController& PC) const;
    bool AtTern(FVector Observer) const;
    double ApronCameraClearance(FVector Shoulder,FVector Eye) const;
    FVector CrewShipPosition() const;
    FQuat CrewShipAttitude() const;
    double RemainingRange() const { return RangeM; }
    bool HullContact(int Rig,FVector From,FQuat Previous,FVector& To,FQuat& Proposed,
        FVector& Speed,double FuelKg,double& LossKJ) const;
    double ChaseClearanceCm(const FVector& AnchorCm,const FVector& EyeCm) const;
    FVector FindChaseEye(const FVector& AnchorCm,const FVector& DesiredCm) const;
    double CameraBoom() const { return CameraBoomCm; }
    double GearTravel() const { return Gear; }
    FString TrafficTrack(const FPortFlightLog& Flight) const;
    ESurveyBody ApronBody() const { return SurfaceBody; }

private:
    friend class FFieldworkCamera;
    struct FPart { UStaticMeshComponent* Mesh=nullptr; FVector Pivot=FVector::ZeroVector; };
    UPROPERTY() TObjectPtr<UCameraComponent> FlightCamera;
    UPROPERTY() TObjectPtr<USceneComponent> PlayerRig;
    UPROPERTY() TArray<TObjectPtr<USceneComponent>> Traffic;
    UPROPERTY() TArray<TObjectPtr<UProceduralMeshComponent>> Gates;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> Wave;
    UPROPERTY() TArray<TObjectPtr<USceneComponent>> Opponents;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> WingStores;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> AirborneStores;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> AirEffects;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> GunCowl;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> ServiceLight;
    UPROPERTY() TObjectPtr<class UAudioComponent> Radio;
    TMap<FName,FPart> MovingParts;
    UPROPERTY(Transient) TObjectPtr<class UCanvasRenderTarget2D> FlightPanel;
    TSharedPtr<FHudPen> PanelPen;
    struct FPanelReading
    {
        double GroundSpeed=0.,Climb=0.,Clearance=0.,FuelPercent=0.,Pitch=0.,Bank=0.;
        bool Powered=false;
    } Reading;
    double NextPanelPaint=0.;
    bool bPanelInView=false;
    void FitFlightPanel(UStaticMeshComponent& Cockpit);
    void ReadFlightPanel(const FPortFlightLog& Flight,double Dt);
    UFUNCTION() void PaintFlightPanel(class UCanvas* Canvas,int32 Width,int32 Height);
    FVector Destinations[3]{};
    FVector PortWind=FVector::ZeroVector;
    FVector PreviousCamera=FVector::ZeroVector;
    double CameraBoomCm=0.;
    FQuat PreviousLook=FQuat::Identity;
    ESurveyBody SurfaceBody=ESurveyBody::DeepSpace;
    int32 CurrentRig=INDEX_NONE,Populated=-1;
    double Gear=1.,Canopy=1.,WaveAge=10.,RangeM=0.,RadioUntil=0.,ChallengeAfter=-1.;
    FString Speaker,Speech;
    bool FirstCamera=true,bHolding=false;
    static class UMaterialInterface* SignalFinish(const TCHAR* Name);

    enum class EAirEffect : uint8 { Smoke, Light, Foil, Streak, Ribbon };
    struct FAirParticle
    {
        EAirEffect Type;
        FVector Start,Travel;
        FLinearColor Colour;
        double Size,Life,Age,Seed;
    };
    struct FDepartingCraft
    {
        int32 Index;
        FVector FromM;
        FRotator Attitude;
        double Age;
    };
    TArray<FDepartingCraft> Departures;
    void AdvanceDepartures(double Dt);
    TArray<FAirParticle> AirParticles;
    FRandomStream EffectsRandom{3157};
    FVector ContactM=FVector::ZeroVector,ThreatStartM=FVector::ZeroVector;
    bool bSight=false,bContactInFrame=false;
    bool bWingView=false;
    double SmokeClock=0.,HitFlash=0.;
    void PrepareAirArt();
    void HideAirArt();
    void UpdateAirBattle(FPortFlightLog& Flight,APlayerController& PC,double Dt);
    void EmitAir(EAirEffect Type,FVector From,FVector Travel,FLinearColor Colour,double Size,double Life);
    void PaintAir(FPortFlightLog& Flight,double Dt);
    void DrawAir(const FPortFlightLog& Flight,FHudPen& Pen,APlayerController& PC) const;
    void AirSound(const TCHAR* Cue,const FPortFlightLog& Flight) const;
    FVector AirContact(const FPortFlightLog& Flight,double Seconds) const;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> FieldEquipment;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Rod;
    TArray<double> RodGroundCm;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Carrier;
    UPROPERTY() TObjectPtr<class UMaterialInstanceDynamic> CarrierWindow;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> HaulSkip;
    void SetWindowDeposit(double FrostFraction,double LiquidFraction) const;
    void FitFieldEquipment();
    void PlaceFieldCargo(const FPortFlightLog* Flight,int32 Completed);
    void PoseFieldInstruments(const FPortFlightLog& Flight);
    FTimerHandle ReturnTimer;
    void FinishReturn(ASurveyPawn& Pilot,bool bDarkCut);
    void InstallRig(int32 Index);
    void Fit(USceneComponent& Parent,int32 Index,bool Articulated=false);
    void Animate(double Dt,const FPortFlightLog* Flight);
    void BeginLeg(FPortFlightLog& Flight,bool MakeCall);
    void Launch(ASurveyPawn& Pilot,APlayerController& PC,bool Retry);
    void Populate(int Count);
    void MoveCrew(FPortFlightLog& Flight,APlayerController& PC,double Dt);
    void MoveTraffic(FPortFlightLog& Flight,double Dt);
    void SetView(const FPortFlightLog& Flight,double Dt);
    void Speak(FName Key);
    double GroundZ(double X,double Y) const;
    FVector LocalM(USceneComponent* Part) const;
    UProceduralMeshComponent* MakeRing(FName Name,const TCHAR* Finish,double Radius,double Width);
};
