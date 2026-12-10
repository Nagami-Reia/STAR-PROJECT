#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SurveyPort.generated.h"

class UHierarchicalInstancedStaticMeshComponent;
class UStaticMeshComponent;
class UTextRenderComponent;
class USpotLightComponent;
class UProceduralMeshComponent;

USTRUCT()
struct FCivicLamp
{
    GENERATED_BODY()
    UPROPERTY() FVector Local=FVector::ZeroVector; // optical centre, metres in the port frame
    UPROPERTY() float Floor=0.f;
    UPROPERTY() bool Home=false;
    UPROPERTY() bool Warm=false;
};

USTRUCT()
struct FCivicSign
{
    GENERATED_BODY()
    UPROPERTY() FVector Local=FVector::ZeroVector;
    UPROPERTY() FString Caption;
    UPROPERTY() FColor Colour=FColor::White;
    UPROPERTY() float Yaw=0.f;
    UPROPERTY() float Size=0.f;
    UPROPERTY() int32 Platform=INDEX_NONE;
};

USTRUCT()
struct FInteriorStop
{
    GENERATED_BODY()
    UPROPERTY() FString Label;
    UPROPERTY() FName Network;
    UPROPERTY() FVector Local=FVector::ZeroVector; // floor, metres in the port frame
    UPROPERTY() float LandingYaw=0.f; // outward normal of a physical lift entrance
};
UCLASS()
class ASurveyPort : public AActor
{
    GENERATED_BODY()
public:
    ASurveyPort();
    virtual void OnConstruction(const FTransform& Transform) override;
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;

    static constexpr double AirportStation=42., CityStation=15000.;
    static constexpr double HubRoof=820.,SpireHeight=64.,PodiumRise=90.;
    static constexpr int Spans=200;
    static constexpr int HangarCount=12;
    FVector LegacyPadPosition(int Index) const;
    FVector PadPosition(int Index) const;
    static FVector RailPoint(int Index);
    FVector StationExit(bool City) const;
    const TArray<FInteriorStop>& Stops() const{return InteriorStops;}
    int NearbyInteriorStop(FVector World) const;
    int ClosestTerminal(FVector World,double& Metres) const;
    FVector StopEye(int Index) const;
    TArray<FVector> PromenadeRoute() const;
    FVector TradeHallLocal() const;
    FTransform ExchangeFrame() const;
    int CivicStreetStop() const {
        return InteriorStops.IndexOfByPredicate([](const FInteriorStop& Stop){
            return Stop.Network == TEXT("HubLift") && Stop.Label == TEXT("Civic street entrance");
        });
    }
    TArray<FVector> MetroPath(int From,int To) const;
    int RequestMetro(int Stop);
    static const TCHAR* LineTitle(int Index);
    static FString StopTitle(const FInteriorStop& Stop);
    FString MetroBoard(int Stop,bool Passenger=false,bool StatusOnly=false) const;
    bool MetroAt(int Stop) const;
    bool MetroMoving(int Stop) const;
    FVector MetroPassengerEye(int Stop) const;
    FTransform CoachFrame(int Stop=INDEX_NONE) const;
    double BoardingSide(int Stop) const;
    void AdvanceMetroServices(double Dt);
    double NetHousingArea() const{return HousingArea;}
    FVector PassengerEye() const;
    int NearbyStation(const FVector& WorldPosition) const;
    bool RequestTrip(int Station);
    bool IsMoving() const { return Progress<1.; }
    bool CityBound() const { return bCityBound; }
private:
    friend class FCivicInteriorFinishes;
    friend class ASurveyPawn;
    friend class FAirportTransferTest;
    friend class FCivicInterchangeTest;
    friend class FIndoorCity;
    friend class FDeveloperMenuActions;
    enum class ETransferPhase { Open, Closing, Travel, Opening };
    struct FTransferLift {
        TArray<int> Stops;
        int Here=INDEX_NONE,Target=INDEX_NONE;
        ETransferPhase Phase=ETransferPhase::Open;
        double Door=1.,Elapsed=0.,Duration=0.;
        double TransferZ=0.,HallY=0.;
        bool Vertical=false;
        UProceduralMeshComponent* Cabin=nullptr;
        TArray<UProceduralMeshComponent*> Leaves;
        UTextRenderComponent* Display=nullptr;
    };
    FTransferLift TransferLifts[4]; // airport W/E, then Civic Central W/E
    void BuildAirport(TMap<FName,TArray<FTransform>>& Batches);
    void BuildCivicInterchange(TMap<FName,TArray<FTransform>>& Batches,double Main,double Pitch,double Street);
    UPROPERTY() TArray<FCivicSign> CivicSigns;
    void InstallTransferLifts();
    void AdvanceTransferLifts(double Dt);
    bool RequestTransferLift(int Stop);
    FTransform LiftLanding(int Stop) const;
    void PlaceTransferLift(FTransferLift& Lift);
    double TransferHeight() const;
    struct FDoorPair {
        UStaticMeshComponent* Leaves[2]{};
        void Open(double Fraction) const;
    };
    struct FCoachDoors { FDoorPair Left,Right; };
    static constexpr int AirportPlatform=-2, CivicPlatform=-3;
    static constexpr double DoorSeconds=1.15;
    FTransform PlatformFrame(int Stop) const;
    void BuildTransitArchitecture();
    void InstallPlatform(int Stop,bool Iris,const FString& Name,const FString& Code);
    FCoachDoors FitCoach(USceneComponent* Root,bool Express,const FString& Code);
    FDoorPair FitDoors(USceneComponent* Parent,double Y,double Z,bool Blocking);
    void SetTransitDoors(const FCoachDoors& Coach,int From,int To,double Side,double Elapsed,double Duration);
    TMap<int,FDoorPair> PlatformDoors;
    FCoachDoors ExpressDoors;
    struct FMetroService {
        int Origin=INDEX_NONE,Destination=INDEX_NONE;
        double Elapsed=0.,Duration=0.,Length=0.;
        TArray<FVector> Path;
        USceneComponent* Vehicle=nullptr;
        FCoachDoors Doors;
        bool Reversed=false;
        double PlatformSide=1.;
    };
    TMap<FName,FMetroService> Services;
    void CreateMetroServices();
    void PositionMetro(FMetroService& Line,double Distance);
    void PositionCar();
    UFUNCTION(BlueprintCallable,CallInEditor,Category="Meridian")
    void BuildDistricts();
    void BuildInteriors();
    void IndexCivicLights();
    void RefreshCivicLights();
    UPROPERTY() TArray<FCivicLamp> CivicLamps;
    UPROPERTY() double CivicEnvelopeArea=0.; // developed square metres
    UPROPERTY() double CivicPanelArea=0.;
    UPROPERTY(Transient) TArray<TObjectPtr<USpotLightComponent>> CivicLightPool;
    TMap<FIntVector,TArray<int32>> CivicLightCells;
    TArray<int32> ActiveCivicLamps;
    static bool InteriorParcel(double East,double North);
    static double MetroRoofLimit(double East,double North);
    void LabelInteriorStops();
    void RefreshPlatformBoards();
    struct FBoardFace {int Stop;UTextRenderComponent* Text;bool StatusOnly=false;};
    TArray<FBoardFace> PlatformBoards;
    double BoardClock=0.;
    UPROPERTY() TArray<FInteriorStop> InteriorStops;
    UPROPERTY() double HousingArea=0.;
    UPROPERTY() TObjectPtr<class UProceduralMeshComponent> Glazing;
    UPROPERTY() TObjectPtr<class UProceduralMeshComponent> GlazedFloor;

    UPROPERTY() TArray<TObjectPtr<UHierarchicalInstancedStaticMeshComponent>> DistrictGeometry;

    UPROPERTY() TObjectPtr<USceneComponent> Car;
    bool bCityBound=false;
    double Progress=1.;
};
