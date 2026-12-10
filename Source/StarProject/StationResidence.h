#pragma once
#include "Components/ActorComponent.h"
#include "StationLifePlan.h"
#include "StationLifeState.h"
#include "StationResidence.generated.h"

class ASurveyOrbitalStation;
class UInstancedStaticMeshComponent;
class UTextRenderComponent;
class UAudioComponent;
struct FResidenceCluster
{
    int Zone=0;
    FVector Centre=FVector::ZeroVector;
    TArray<int> Props;
    TArray<UInstancedStaticMeshComponent*> Groups;
    bool Active=false;
};
struct FResidenceInstance { UInstancedStaticMeshComponent* Group=nullptr; int Slot=INDEX_NONE,Cluster=INDEX_NONE; };

UCLASS()
class UStationResidence : public UActorComponent
{
    GENERATED_BODY()
public:
    virtual void BeginPlay() override;
    void Advance(double Dt,FVector WorldEye);
    void Restore(const FStationLifeState& Saved);
    const StationLife::FDevice* Focus(int Zone,FVector Eye,FVector Direction) const;
    bool Use(const StationLife::FDevice& Device,FVector LocalEye,FString& Reply);
    bool Eat(FString& Reply);
    FString Prompt(const StationLife::FDevice& Device) const;
    void HandLabel(int Zone,const StationLife::FDevice* Device,FVector Eye,FString Message);
    bool Setting(FName Id) const {return State.Settings.FindRef(Id);}
    StationLife::EShift Shift() const {return StationLife::ShiftAt(State.ClockSeconds);}
    const StationLife::FLayout& Layout() const {return Plan;}
    const FStationLifeState& SavedState() const {return State;}
    void Stand() {const FName Previous=State.Seat;State.Seat=NAME_None;if(!Previous.IsNone())RefreshProps(Previous);}
    bool Ready() const {return OwnerStation!=nullptr;}
    uint32 LightRevision=0;
    float CabinFilterHz() const {return ListenerFilter;}
    int ActiveSoundCount() const;
private:
    UPROPERTY() TObjectPtr<ASurveyOrbitalStation> OwnerStation;
    UPROPERTY() TMap<FName,TObjectPtr<UStaticMesh>> Models;
    UPROPERTY() TArray<TObjectPtr<UInstancedStaticMeshComponent>> Groups;
    UPROPERTY() TArray<TObjectPtr<UTextRenderComponent>> Signs;
    UPROPERTY() TObjectPtr<UTextRenderComponent> Hand;
    UPROPERTY() TObjectPtr<class UStaticMeshComponent> HandPlate;
    UPROPERTY() TArray<TObjectPtr<UAudioComponent>> Sources;
    UPROPERTY() FStationLifeState State;
    StationLife::FLayout Plan;
    TMap<int,FResidenceCluster> Clusters;
    TArray<FResidenceInstance> Instances;
    TMap<FName,TArray<int>> Drives;
    TMap<int,float> Animation;
    TArray<int> SignIndices,SoundAnchors;
    TArray<float> SoundVolumes;
    FVector LastEye=FVector(1.e25);
    int LastZone=INDEX_NONE,LastMinute=INDEX_NONE;
    float ListenerFilter=18000.f;
    StationLife::EShift PreviousShift=StationLife::EShift::Lunch;
    void RefreshProps(FName Control=NAME_None,bool Animate=false);
    FTransform PropPose(int Index,float Alpha) const;
    float Target(int Index) const;
    void SetProp(int Index,float Alpha);
    void ClusterVisible(FResidenceCluster& Cluster,bool Show);
    void RefreshSigns(int Zone,FVector Eye,bool MinuteChanged);
    void InstallAudio();
    void UpdateAudio(int Zone,FVector Eye,double Dt,bool Moved);
    void InstallDirectories();
};
