#pragma once
#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "StationLifeState.h"
#include "Logistics/ContractSaveData.h"
#include "SurveyJournal.generated.h"

USTRUCT()
struct FSurveyFix
{
    GENERATED_BODY()
    UPROPERTY() FVector Direction=FVector::XAxisVector;
    UPROPERTY() double Height=0.; // cm above the current terrain mesh
    FVector Resolve() const;
    static FSurveyFix At(const FVector& Position);
    bool Valid() const;
};
USTRUCT()
struct FSurveyMark
{
    GENERATED_BODY()
    UPROPERTY() FString Name;
    UPROPERTY() FSurveyFix Fix;
    UPROPERTY() FString Source;
};
UCLASS()
class USurveyJournal : public USaveGame
{
    GENERATED_BODY()
public:
    UPROPERTY() int32 Version=1;
    UPROPERTY() int32 FreightLayout=0;
    UPROPERTY() int32 AirportLayout=0;
    UPROPERTY() int32 CivicLayout=0;
    UPROPERTY() FString Planet=TEXT("Survey-01");
    UPROPERTY() int64 Generation=0;
    UPROPERTY() double CommsOrbitSeconds=0.;
    UPROPERTY() double SystemSeconds=-1.;
    UPROPERTY() FString AtlasDestination;
    UPROPERTY() FSurveyFix Pilot;
    UPROPERTY() FSurveyFix Vessel;
    UPROPERTY() FVector Forward=FVector::YAxisVector;
    UPROPERTY() FVector ShipForward=FVector::YAxisVector;
    UPROPERTY() double Pitch=0.;
    UPROPERTY() double MouseBank=0.;
    UPROPERTY() FRotator VesselTilt=FRotator::ZeroRotator;
    UPROPERTY() bool Flying=false;
    UPROPERTY() bool InCabin=false;
    UPROPERTY() bool ExteriorSuit=false;
    UPROPERTY() FVector HullVelocity=FVector::ZeroVector;
    UPROPERTY() FVector SuitDrift=FVector::ZeroVector;
    UPROPERTY() FVector PersonalUp=FVector::ZeroVector; // Absent in older checkpoints.
    UPROPERTY() double InteriorVerticalSpeed=0.;
    UPROPERTY() double RollRate=0.;
    UPROPERTY() bool PortHatchOpen=false;
    UPROPERTY() bool StarboardHatchOpen=false;
    UPROPERTY() float HatchTravel=-1.f;
    UPROPERTY() bool WingsExtended=false;
    UPROPERTY() float WingDeployment=0.f;
    UPROPERTY() FVector CabinEye=FVector::ZeroVector;
    UPROPERTY() double CabinYaw=0.;
    UPROPERTY() int32 WheelRegion=INDEX_NONE;
    UPROPERTY() int32 StationLanding=0;
    UPROPERTY() int32 AxialPort=INDEX_NONE;
    UPROPERTY() bool AirlockToInterior=false;
    UPROPERTY() double AirlockPressurePa=0.;
    UPROPERTY() FName CrosslineStop;
    UPROPERTY() FStationLifeState Residence;
    UPROPERTY() FVector WheelEye=FVector::ZeroVector;
    UPROPERTY() FVector WheelHeading=FVector::XAxisVector;
    UPROPERTY() bool PilotLanded=true;
    UPROPERTY() bool VesselLanded=true;
    UPROPERTY() TArray<FSurveyMark> Marks;
    UPROPERTY() int32 Destination=0;
    UPROPERTY() FLogisticsSaveData Logistics; // Phase I migration source.
    UPROPERTY() FFreightEconomySave FreightEconomy;
    bool Valid() const;
};
