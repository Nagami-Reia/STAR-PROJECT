#pragma once

#include "CoreMinimal.h"

class AActor;
class UStaticMeshComponent;
class UHierarchicalInstancedStaticMeshComponent;

namespace SurveyArt
{
    UStaticMeshComponent* Attach(AActor& Owner,const TCHAR* Folder,const TCHAR* Mesh,
        FVector LocationCm=FVector::ZeroVector,FVector Scale=FVector::OneVector,float Yaw=0.f);
    void PlaceFieldEquipment(AActor& Owner,const TCHAR* Mesh,FVector LocationCm,float Yaw);
    UStaticMeshComponent* PlaceSiteDetail(AActor& Owner,const TCHAR* Mesh,FVector LocationCm,float Yaw=0.f,bool Solid=true);
    void ReplaceDressedInstances(UHierarchicalInstancedStaticMeshComponent& Source,
        TFunctionRef<bool(const FTransform&)> Dressed);
}
