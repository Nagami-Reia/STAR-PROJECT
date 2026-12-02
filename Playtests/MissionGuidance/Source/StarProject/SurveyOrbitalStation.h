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
    void PositionFor(const FStationVisit& Visit,const FVector& ViewerM);
    void DeckSurfaces(TArray<FTransform>& Out) const;
    FVector MoveInside(const FVector& FromM,const FVector& ToM) const;
    FVector MoveShip(const FVector& FromM,const FVector& ToM,const FQuat& LocalAttitude,FVector& RelativeMS) const;

private:
    UPROPERTY() TArray<TObjectPtr<UInstancedStaticMeshComponent>> Kits;
    UPROPERTY() TArray<TObjectPtr<UTextRenderComponent>> Signs;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> InnerHatch;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> OuterHatch;
    void SetDoor(UStaticMeshComponent& Door,bool bOpen) const;
    FVector SweepLocal(const FVector& FromM,const FVector& ToM,const FQuat& LocalAttitude,
        const FCollisionShape& Shape,const FVector& OffsetM,FVector& Velocity) const;
};
