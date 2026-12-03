#include "FieldPersonnel.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"

namespace
{
    // The archive counter (StationArt/ArchiveCounter, x 1857-2263 cm, y 1087-1193 cm) stands against the hall's
    // back wall, so the archivist waits in the bay at its east end, on the -185 cm deck, turned toward the
    // visitor service point (2060,1020). Station-local centimetres; the mesh faces local -X.
    const FVector ArchivistFloorCm(2300.,1135.,-185.);
    constexpr float ArchivistYaw=25.f;
}

UStaticMeshComponent* FieldPersonnel::Place(AActor& Owner,const TCHAR* Folder,const TCHAR* Mesh,FVector LocationCm,float Yaw)
{
    const FString Path=FString::Printf(TEXT("/Game/Survey/%s/%s.%s"),Folder,Mesh,Mesh);
    UStaticMesh* Asset=LoadObject<UStaticMesh>(nullptr,*Path);
    if(!Asset || !Owner.GetRootComponent()) return nullptr;
    auto* Staff=NewObject<UStaticMeshComponent>(&Owner,FName(Mesh));
    Staff->SetupAttachment(Owner.GetRootComponent());
    Staff->SetMobility(Owner.GetRootComponent()->Mobility);
    Staff->SetStaticMesh(Asset);
    Staff->SetRelativeLocationAndRotation(LocationCm,FRotator(0.f,Yaw,0.f));
    // Staff are scenery behind counters: no collision, no navigation, but they cast and receive shadow.
    Staff->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Staff->SetCanEverAffectNavigation(false);
    Staff->SetCastShadow(true);
    Staff->bCastDynamicShadow=true;
    Staff->SetCullDistance(9000.f);
    Owner.AddInstanceComponent(Staff);
    Staff->RegisterComponent();
    return Staff;
}

UStaticMeshComponent* FieldPersonnel::PlaceArchivist(AActor& Owner)
{
    return Place(Owner,TEXT("StationArt"),TEXT("OrbitalArchivist"),ArchivistFloorCm,ArchivistYaw);
}
