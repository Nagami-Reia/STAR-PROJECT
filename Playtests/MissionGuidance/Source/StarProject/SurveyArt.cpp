#include "SurveyArt.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"

UStaticMeshComponent* SurveyArt::Attach(AActor& Owner,const TCHAR* Folder,const TCHAR* Mesh,
    FVector LocationCm,FVector Scale,float Yaw)
{
    const FString Path=FString::Printf(TEXT("/Game/Survey/%s/%s.%s"),Folder,Mesh,Mesh);
    UStaticMesh* Asset=LoadObject<UStaticMesh>(nullptr,*Path);
    if(!Asset) return nullptr;
    auto* Part=NewObject<UStaticMeshComponent>(&Owner);
    Part->SetupAttachment(Owner.GetRootComponent());
    Part->SetMobility(Owner.GetRootComponent()->Mobility);
    Part->SetStaticMesh(Asset);
    Part->SetRelativeLocationAndRotation(LocationCm,FRotator(0.f,Yaw,0.f));
    Part->SetRelativeScale3D(Scale);
    Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Part->SetCanEverAffectNavigation(false);
    Owner.AddInstanceComponent(Part);
    Part->RegisterComponent();
    return Part;
}

UStaticMeshComponent* SurveyArt::PlaceSiteDetail(AActor& Owner,const TCHAR* Mesh,FVector LocationCm,float Yaw,bool Solid)
{
    auto* Part=Attach(Owner,TEXT("WorldKits"),Mesh,LocationCm,FVector::OneVector,Yaw);
    if(!Part) return nullptr;
    if(Solid)
    {
        Part->SetCollisionProfileName(TEXT("BlockAll"));
        Part->SetCollisionResponseToChannel(ECC_GameTraceChannel1,ECR_Block);
    }
    return Part;
}

void SurveyArt::PlaceFieldEquipment(AActor& Owner,const TCHAR* Mesh,FVector LocationCm,float Yaw)
{
    if(auto* Part=Attach(Owner,TEXT("SettlementArt"),Mesh,LocationCm,FVector::OneVector,Yaw))
    {
        Part->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
        Part->SetCollisionResponseToAllChannels(ECR_Ignore);
        Part->SetCollisionResponseToChannel(ECC_GameTraceChannel1,ECR_Block);
        Part->SetCullDistance(16000.f);
    }
}

void SurveyArt::ReplaceDressedInstances(UHierarchicalInstancedStaticMeshComponent& Source,
    TFunctionRef<bool(const FTransform&)> Dressed)
{
    TArray<FTransform> Visible;
    const int32 Count=Source.GetInstanceCount();
    for(int32 I=0;I<Count;++I)
    {
        FTransform T;
        Source.GetInstanceTransform(I,T);
        if(!Dressed(T)) Visible.Add(T);
    }
    if(Visible.Num()==Count) return;
    // The original layer continues to answer all gameplay queries at the tested surfaces.
    auto* Owner=Source.GetOwner();
    if(!Visible.IsEmpty())
    {
        auto* Rest=NewObject<UHierarchicalInstancedStaticMeshComponent>(Owner);
        Rest->SetupAttachment(Source.GetAttachParent());
        Rest->SetRelativeTransform(Source.GetRelativeTransform());
        Rest->SetMobility(Source.Mobility);
        Rest->SetStaticMesh(Source.GetStaticMesh());
        for(int32 I=0;I<Source.GetNumMaterials();++I) Rest->SetMaterial(I,Source.GetMaterial(I));
        Rest->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Rest->SetCanEverAffectNavigation(false);
        Rest->SetCullDistances(Source.InstanceStartCullDistance,Source.InstanceEndCullDistance);
        Rest->AddInstances(Visible,false);
        Owner->AddInstanceComponent(Rest);
        Rest->RegisterComponent();
    }
    Source.SetVisibility(false);
    Source.SetCastShadow(false);
}
