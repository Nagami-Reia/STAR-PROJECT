#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "FreightCatalog.h"
#include "FreightInterior.h"
#include "SurveyFreight.generated.h"

UCLASS()
class ASurveyFreight : public AActor
{
    GENERATED_BODY()
public:
    ASurveyFreight();
    void Initialize();
    void Stream(FVector Pilot,FVector Vessel);
    void AdvanceAirlocks(FVector Eye, float Seconds);
    bool UseAirlock(FVector Eye, bool Vent);
    void RestoreAirlock(FVector Eye);
    FString AirlockHint(FVector Eye) const;
    const TArray<FStationRoom>& StationRooms(int Index) const;
    int TerminalAt(FVector Position) const;
    int ByCode(const FString& Code) const;
    int RegionHub(int Region) const;
    const TArray<FFreightSite>& Sites() const { return Catalog; }
    int LoadedTier(int Index) const;
    int LoadedCount() const { return Loaded.Num(); }
private:
    TArray<FFreightSite> Catalog;
    TMap<int,int> Tiers;
    TMap<int,TArray<FStationRoom>> Interiors;
    UPROPERTY() TMap<int,TObjectPtr<AActor>> Loaded;
    TMap<int,TArray<TWeakObjectPtr<class UInstancedStaticMeshComponent>>> LocalCollision;
    UPROPERTY() TMap<FName,TObjectPtr<UStaticMesh>> Meshes;
    UPROPERTY() TMap<FName,TObjectPtr<UMaterialInterface>> Finishes;
    void Build(int Index,int Tier);
    void AddInterior(int Index, AActor& Building, const FTransform& Frame, EStationRoom Kind, const FString& Label);
    FVector PreviousPilot=FVector(DBL_MAX),PreviousVessel=FVector(DBL_MAX);
};
