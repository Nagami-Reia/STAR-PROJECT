#pragma once

#include "CoreMinimal.h"

class AActor;
class ASurveyPort;
class UHierarchicalInstancedStaticMeshComponent;
class USceneComponent;
class UStaticMeshComponent;

namespace CivilArchitecture
{
    bool Enabled();
    UStaticMeshComponent* Place(AActor& Owner,const TCHAR* Asset,FVector PositionM,FRotator Rotation=FRotator::ZeroRotator);
    void DressPort(ASurveyPort& Port,TArray<TObjectPtr<UHierarchicalInstancedStaticMeshComponent>>& Layers,USceneComponent& Car,
        TFunctionRef<double(double,double)> Ground);
    bool DressServiceStreet(AActor& District,const TCHAR* Model,bool Iron,bool Ice,TFunctionRef<double(double,double)> Ground);
    bool IsServiceEnvelope(FVector CentreM);
    UStaticMeshComponent* StreetProp(AActor& Site,const TCHAR* Name,FVector PositionM,double Yaw,bool Solid=true);
    void BuildPromenade(ASurveyPort& Port,TFunctionRef<double(double,double)> Ground);
    void TaskLight(AActor& Owner,FVector Metres,FVector Aim,float Lumens,float ReachM,float HalfAngle);
}
