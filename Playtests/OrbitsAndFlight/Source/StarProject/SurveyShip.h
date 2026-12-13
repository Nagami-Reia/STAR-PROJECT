#pragma once

#include "CoreMinimal.h"
#include "BoardingExtension.h"
#include "GameFramework/Actor.h"
#include "SurveySystemCoordinates.h"
#include "ShipMechanisms.h"
#include "SurveyLaunch.h"
#include "SurveyAirframe.h"
#include "SurveyShip.generated.h"

class UStaticMeshComponent;
namespace SurveyFlight { struct FControls; }
namespace SurveyWeather { struct FReading; }

UCLASS()
class ASurveyShip : public AActor
{
    GENERATED_BODY()

public:
    ASurveyShip();
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    void SetPilotAboard(bool bAboard);
    void SetChaseView(bool bChase);
    double PropellantKg=SurveyLaunch::TankKg;
    FSurveyAirframe Airframe;
    UPROPERTY() TObjectPtr<class USurveyRegolith> Grains;
    void Fly(ESurveyBody Body,FVector& Position,FQuat& Orientation,FVector& VelocityMS,FVector InitialSpin,
        const SurveyFlight::FControls& Controls,const SurveyWeather::FReading& Air,bool Supported,double Dt);
    void StopFlightBody();
    void StopWalking();
    FVector Walk(ESurveyBody Body,FVector Eye,FVector Desired,bool Jump,double Dt,FVector& Velocity,double AirDensity=0.,FVector WindMS=FVector::ZeroVector);
    bool HasWalker() const;
    FVector WalkDeck(FVector Eye,FVector Desired,double Dt,int32 Layout,const TArray<FTransform>& Surfaces,FVector& Velocity,
        double GravityCmS2,FVector DeckAccelerationCmS2=FVector::ZeroVector,bool MagneticBoots=false);
    void EndDeckWalk();
    FCrewStairExtension BoardingExtension;
    void SurveyBoardingFooting();
    int32 DeckLayout=INDEX_NONE;
    bool BootSupported() const { return bBootSupported; }
    double JumpGather() const { return GatherElapsed<0. ? -1. : GatherElapsed/GatherDuration; }
    double JumpTakeoffSpeed() const { return LaunchSpeed; }
    double JumpReturnRemaining() const { return JumpReturnTime; }
    void ResumeJumpReturn(double Seconds) { JumpReturnTime=Seconds; }
    void SetHatch(double Openness);
    FVector HandlePoint(bool bInside) const;
    FVector HatchContact(bool Inside,FVector Shoulder,double Travel) const;
    bool HasLocalDynamics() const;
    FVector AngularVelocity() const;
    double LastImpactMS=0.,LatestContactMS=0.;
    uint32 ImpactCount=0;
    double LastImpactTime=-100.;
    double TakeCollisionSpeed(double& NormalSpeed);
    uint32 ContactCount=0;
    FVector LastContactNormal=FVector::ZeroVector;
    bool GearSupported() const;
    double GroundClearanceM(double OriginHeightCm,FVector RadialUp) const;
    void LaunchProbe(ESurveyBody Body,FVector Eye,FVector Direction);
    void StowProbe();
    bool ProbeInUse() const;
    bool AdvanceProbe(ESurveyBody Body,FVector& FirstContact);
    void SetPilotControls(double Throttle,double StickPitch,double StickRoll,double Pedal,double Dt);
    FVector PilotContact(int32 Limb) const;
    FTransform PilotGripFrame(int32 Side) const;
    FVector PilotPedalNormal(int32 Side) const;
    UPROPERTY() TObjectPtr<class USurveyDeck> Deck;
    UPROPERTY(Transient) FShipMechanisms Hardware;

private:
    friend class FSurfaceFlightTest;
    void InstallCrewHardware();
    UPROPERTY() TObjectPtr<class UCapsuleComponent> WalkerBody;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> CrewHatch;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> CrewHandle;
    UPROPERTY() TArray<TObjectPtr<class UBoxComponent>> DeckSolids;
    FVector LastDeckEye=FVector::ZeroVector;
    TArray<FTransform> InstalledDeckPanels;
    TOptional<FVector> SupportedDeckEye;
    TOptional<FTransform> SurveyedStairFrame;
    UPROPERTY() TObjectPtr<class UStaticMesh> TreadContactMesh;
    bool bBootSupported=false;
    double JumpCooldown=0.;
    double LastMassKg=-1.,NextGroundWash=0.;
    bool bLeftLandingPrints=false;
    bool bProbeOnSoil=false;
    double GatherElapsed=-1., GatherDuration=.25, LaunchSpeed=0., JumpReturnTime=0.;
    FVector GatherCarry=FVector::ZeroVector;
    FVector LastWalkerEye=FVector::ZeroVector;
    void UpdateContactGeometry(ESurveyBody Body,FVector Position,double TravelCm,bool PreparingWalker=false);
    UFUNCTION() void HullContact(UPrimitiveComponent* HitPart,AActor* Other,UPrimitiveComponent* OtherPart,
        FVector Impulse,const FHitResult& Hit);
    UFUNCTION() void ProbeContact(UPrimitiveComponent* HitPart,AActor* Other,UPrimitiveComponent* OtherPart,
        FVector Impulse,const FHitResult& Hit);
    void DisableContacts();
    void ApplyLandingCollision();
    bool bShoesActive=true;
    TArray<FVector> HullContactVertices,ShoeContactVertices;
    mutable FVector ClearanceAxis=FVector::ZeroVector;
    mutable bool bClearanceWithShoes=false;
    mutable double LowestContactCm=0.;
    double HardwareTraceTime=0.;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> ProbeBody;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> ProbeVisual;
    double ProbeStart=0.;
    bool bProbeContact=false,bPulseSent=false;
    FVector ProbeContactWorld=FVector::ZeroVector;
    int32 PhysicsSlot=INDEX_NONE;
    FVector SolverAnchor=FVector::ZeroVector;
    FVector PhysicsOrigin=FVector::ZeroVector;
    FVector ContactCentre=FVector::ZeroVector;
    FVector LocalUp=FVector::XAxisVector;
    FVector IncomingVelocityMS=FVector::ZeroVector;
    FVector IncomingSpin=FVector::ZeroVector;
    double PendingCollisionMS=0.,PendingNormalMS=0.;
    double LastSupportTime=-100.;
    TWeakObjectPtr<UPrimitiveComponent> LastSupportShape;
    FVector LastSupportLocalPoint=FVector::ZeroVector;
    FVector LastSupportWorldPoint=FVector::ZeroVector;
    FVector LastSupportPlaneNormal=FVector::ZeroVector;
    double ContactReach=0.;
    UPROPERTY() TObjectPtr<AActor> ContactFrame;
    UPROPERTY() TObjectPtr<class UProceduralMeshComponent> TerrainContact;
    UPROPERTY() TArray<TObjectPtr<class UFlightContactShape>> SceneryContacts;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Exterior;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Cockpit;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> PilotControls;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> FlightBody;
};
