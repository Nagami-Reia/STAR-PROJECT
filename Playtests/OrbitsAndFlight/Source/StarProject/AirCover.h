#pragma once
#include "CoreMinimal.h"
#include "AirCover.generated.h"

UENUM()
enum class EAirStore : uint8 { Cannon, ActiveRadar, Infrared, Chaff, Flare };
UENUM()
enum class EAirWarning : uint8 { Clear, Radar, Infrared };

USTRUCT()
struct FAirStores
{
    GENERATED_BODY()
    static constexpr int32 FullRounds=150, FullRadar=3, FullInfrared=3, FullChaff=6, FullFlares=6;
    UPROPERTY() int32 Rounds=FullRounds;
    UPROPERTY() int32 Radar=FullRadar;
    UPROPERTY() int32 Infrared=FullInfrared;
    UPROPERTY() int32 Chaff=FullChaff;
    UPROPERTY() int32 Flares=FullFlares;
    bool Valid() const;
};

// Shots are authored screen-game cues. A shot carries its release verdict with it through a save.
USTRUCT()
struct FAirShot
{
    GENERATED_BODY()
    UPROPERTY() EAirStore Store=EAirStore::ActiveRadar;
    UPROPERTY() FVector FromM=FVector::ZeroVector;
    UPROPERTY() FVector EndM=FVector::ZeroVector;
    UPROPERTY() double Age=0.;
    UPROPERTY() bool OnMark=false;
    double Duration() const {return Store==EAirStore::ActiveRadar?1.65:1.05;}
    FVector Position(double Time) const;
};

USTRUCT()
struct FAirCover
{
    GENERATED_BODY()
    UPROPERTY() FAirStores Stores;
    UPROPERTY() FAirStores ReserveAtCheckpoint;
    UPROPERTY() EAirStore Selected=EAirStore::ActiveRadar;
    UPROPERTY() EAirWarning Warning=EAirWarning::Clear;
    UPROPERTY() TArray<FAirShot> Shots;
    UPROPERTY() int32 Condition=12;
    UPROPERTY() int32 Defeated=0;
    UPROPERTY() int32 Deflections=0;
    UPROPERTY() int32 CheckpointDeflections=0;
    UPROPERTY() int32 IncomingCount=0;
    UPROPERTY() bool Sighted=false;
    UPROPERTY() bool InFrame=false;
    UPROPERTY() double Track=0.;
    UPROPERTY() double Heat=0.;
    UPROPERTY() double GunWait=0.;
    UPROPERTY() double RailWait=0.;
    UPROPERTY() double DispenserWait=0.;
    UPROPERTY() double WarningLeft=0.;
    UPROPERTY() double NextWarning=4.;
    UPROPERTY() double BreakAway=0.;
    bool Valid() const;
    void BeginPass(int32 Leg,bool Retry);
    bool Gun(bool OnMark);
    bool Launch(bool OnMark,FVector FromM,FVector EndM);
    bool Dispense(EAirStore Type);
    bool Ready(bool InFrame,bool InSight) const;
    void Tick(double Dt,int32 Leg,int32 Difficulty,bool Airborne,bool InFrame,double& Hull);
    static FVector Course(double T,int32 Leg);
};
