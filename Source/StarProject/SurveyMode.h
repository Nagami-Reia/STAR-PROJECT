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
    friend class ASurveyHUD;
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
    bool bFlying = false;
    bool bInCabin=false;
    double CabinYaw=0.;
    UPROPERTY() TArray<TObjectPtr<class UProceduralMeshComponent>> LadderStages;
    float LadderExtension=1.f;
    bool bLaddersDeployed=true;
    void UpdateLadders(float Dt);
    FVector ShipLevelHeading() const;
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
