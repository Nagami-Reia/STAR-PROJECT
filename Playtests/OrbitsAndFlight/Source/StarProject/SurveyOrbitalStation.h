#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SurveyOrbitalFrame.h"
#include "SurveyOrbitalStation.generated.h"

class UInstancedStaticMeshComponent;
class UStaticMeshComponent;
class UTextRenderComponent;
struct FCollisionShape;

UCLASS()
class ASurveyOrbitalStation : public AActor
{
    GENERATED_BODY()
public:
    ASurveyOrbitalStation();
    virtual void BeginPlay() override;
    void OnConstruction(const FTransform& Transform) override;
    static FText Text(FName Key);
    // Moves the facility to the orbit, sets both hatches and drives the boarding sleeve collar.
    // The collar telescopes over the capture/release transition; bSnap or any other state change sets it at once.
    void PositionFor(const FStationVisit& Visit,const FVector& ViewerM,bool bSnap=false);
    void SetFerryReady(bool Ready);
    void DeckSurfaces(TArray<FTransform>& Out) const;
    FVector MoveInside(const FVector& FromM,const FVector& ToM) const;
    // FromM, ToM, LocalAttitude and RelativeMS are berth-relative (FStationVisit::ShipM conventions).
    // Sweeps the launch envelope against station and sleeve collision; pass Ship->Hardware.Gear.
    FVector MoveShip(const FVector& FromM,const FVector& ToM,const FQuat& LocalAttitude,FVector& RelativeMS,double GearExtension=1.) const;
    // True when the launch envelope at this berth-relative pose overlaps station or sleeve collision.
    bool ShipObstructed(const FVector& ShipM,const FQuat& LocalAttitude,double GearExtension=1.) const;
    double SleeveExtension() const { return CollarTravel; }

private:
    UPROPERTY() TArray<TObjectPtr<UInstancedStaticMeshComponent>> Kits;
    UPROPERTY() TArray<TObjectPtr<UTextRenderComponent>> Signs;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> FerryLamp;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> InnerHatch;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> OuterHatch;
    UPROPERTY() TArray<TObjectPtr<UInstancedStaticMeshComponent>> Collar;
    double CollarTravel=0.;
    uint8 LastAccess=0xFF;
    void SetDoor(UStaticMeshComponent& Door,bool bOpen) const;
    FVector SweepLocal(const FVector& FromM,const FVector& ToM,const FQuat& LocalAttitude,
        const FCollisionShape& Shape,const FVector& OffsetM,FVector& Velocity) const;
};
