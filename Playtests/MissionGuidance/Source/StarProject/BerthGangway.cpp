#include "BerthGangway.h"
#include "GameFramework/Actor.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"

namespace
{
enum EPart { Deck, Rail, Glass, Lamp, Count };
struct FGangway
{
    TArray<FTransform> Parts[Count];
    TArray<FTransform> Solid;
    FGangway()
    {
        const FVector Path[]={{87.5,143.,-29.},{87.5,251.,-29.},{230.,251.,-86.},
            {339.,143.,-144.},{445.,0.,-195.},{522.,0.,-195.}};
        auto Box=[&](EPart Part,FQuat Q,FVector Centre,FVector Size,bool bContact)
        {
            FTransform T(Q,Centre,Size*.01);
            Parts[Part].Add(T);
            if(bContact) Solid.Add(T);
        };
        for(int I=1;I<UE_ARRAY_COUNT(Path);++I)
        {
            const FVector Delta=Path[I]-Path[I-1],Mid=(Path[I]+Path[I-1])*.5;
            const FQuat Frame=FRotationMatrix::MakeFromXZ(Delta.GetSafeNormal(),FVector::UpVector).ToQuat();
            const FVector Up=Frame.GetUpVector(),Side=Frame.GetRightVector(),Along=Frame.GetForwardVector();
            const double Run=Delta.Size();
            Box(Deck,Frame,Mid-Up*5.,FVector(Run+13.,144.,10.),true);
            Box(Rail,Frame,Mid+Up*210.,FVector(Run+11.,150.,7.),true);
            for(double Sign:{-1.,1.})
            {
                const FVector Edge=Mid+Side*(Sign*71.);
                Box(Rail,Frame,Edge+Up*25.,FVector(FMath::Max(25.,Run-40.),5.,50.),true);
                Box(Glass,Frame,Edge+Up*123.,FVector(FMath::Max(25.,Run-40.),3.,148.),true);
                Box(Rail,Frame,Edge+Up*91.,FVector(FMath::Max(25.,Run-38.),5.,5.),false);
                Box(Rail,Frame,Edge+Up*117.,FVector(5.,6.,194.),false);
                Box(Lamp,Frame,Edge+Up*202.,FVector(Run*.54,4.,3.),false);
                for(int J=1;J<=4;++J)
                    Box(Rail,Frame,Mid+Along*((J/5.-.5)*Run)-Side*(Sign*49.)+Up*.2,FVector(2.3,30.,.7),false);
            }
            if(I<UE_ARRAY_COUNT(Path)-1)
            {
                Box(Deck,FQuat::Identity,Path[I]-FVector(0.,0.,5.),FVector(121.,121.,9.),true);
                Box(Rail,FQuat::Identity,Path[I]+FVector(0.,0.,210.),FVector(125.,125.,7.),false);
            }
        }
    }
};
const FGangway& Shape() { static const FGangway Bridge; return Bridge; }
}

void BerthGangway::ContactSurfaces(TArray<FTransform>& Out) {Out.Append(Shape().Solid);}

void BerthGangway::Install(AActor& Station)
{
    auto* Cube=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube"));
    const TCHAR* Finish[]={TEXT("M_Asphalt"),TEXT("M_Alloy"),TEXT("M_Glass"),TEXT("M_IceLight")};
    for(int I=0;I<Count;++I)
    {
        const FName Name(*FString::Printf(TEXT("TransferSleeve%d"),I));
        auto* Instances=NewObject<UInstancedStaticMeshComponent>(&Station,Name);
        Station.AddInstanceComponent(Instances);
        Instances->SetupAttachment(Station.GetRootComponent());
        Instances->SetStaticMesh(Cube);
        Instances->SetMaterial(0,LoadObject<UMaterialInterface>(nullptr,*(FString(TEXT("/Game/Survey/Port/"))+Finish[I])));
        Instances->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Instances->SetCanEverAffectNavigation(false);
        Instances->RegisterComponent();
        Instances->AddInstances(Shape().Parts[I],false);
    }
}

