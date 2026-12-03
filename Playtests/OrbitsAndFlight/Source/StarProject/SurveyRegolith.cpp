#include "SurveyRegolith.h"
#include "SurveyScene.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"

bool FSurveyGrain::Advance(double Gravity,double AirKgM3,FVector Wind,double Dt)
{
    // Quadratic sphere drag, m=4 pi r^3 rho_s/3. Split free fall around the exact drag-only step.
    constexpr double Cd=.65,RockKgM3=2550.;
    const double K=3.*Cd*AirKgM3/(8.*RockKgM3*RadiusM);
    const FVector G(0.,0.,-Gravity);
    Age+=Dt;
    for(double Remaining=Dt;Remaining>UE_DOUBLE_SMALL_NUMBER;)
    {
        const double Step=FMath::Min(Remaining,1./90.);Remaining-=Step;
        const FVector Initial=V,Mid=V+G*(.5*Step);
        const FVector Relative=Mid-Wind;
        V=Wind+Relative/(1.+K*Relative.Size()*Step)+G*(.5*Step);
        P+=(Initial+V)*(.5*Step);
        if(P.Z<=Ground+RadiusM && V.Z<0.)
        {
            P.Z=Ground+RadiusM;
            V=FVector(V.X*.50,V.Y*.50,-V.Z*.20);
            if(V.Z<.22) return false;
        }
    }
    return Age<6.;
}

USurveyRegolith::USurveyRegolith()
{
    SetMobility(EComponentMobility::Movable);
    SetAbsolute(true,true,true);
    SetCollisionEnabled(ECollisionEnabled::NoCollision);
    SetCanEverAffectNavigation(false);
    SetCastShadow(false);
    SetCullDistances(2500,6000);
    PrimaryComponentTick.bCanEverTick=true;
    PrimaryComponentTick.bStartWithTickEnabled=false;
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Asset(TEXT("/Game/Survey/Geology/Chip"));
    SetStaticMesh(Asset.Object);
    if(Asset.Object) MeshDiameterCm=FMath::Max(1.,Asset.Object->GetBoundingBox().GetSize().GetMax());
    for(const TCHAR* Name:{TEXT("MI_Chip"),TEXT("MI_BeddedLedge"),TEXT("MI_BlueIce"),TEXT("MI_Clinker")})
        Finishes.Add(LoadObject<UMaterialInterface>(nullptr,*(FString(TEXT("/Game/Survey/Geology/Scans/"))+Name)));
}

void USurveyRegolith::Disturb(ESurveyBody Body,FVector ContactCm,FVector Up,double Speed,double Density,FVector Wind,double Gravity)
{
    if(!SurveySystem::IsLandable(Body) || !GetStaticMesh() || Speed<.5 || Gravity<=0.) return;
    if(Grains.IsEmpty() || Body!=GroundBody || FVector::DistSquared(GetComponentLocation(),ContactCm)>FMath::Square(2800.))
    {
        Grains.Reset();GroundBody=Body;
        SetWorldLocationAndRotation(ContactCm,FRotationMatrix::MakeFromZ(Up).ToQuat());
        SetMaterial(0,Finishes[int(Body)]);
    }
    const FTransform Frame=GetComponentTransform();
    const FVector Base=Frame.InverseTransformPosition(ContactCm)*.01;
    Rho=FMath::Max(0.,Density);LocalG=Gravity;
    LocalWind=Frame.InverseTransformVectorNoScale(Wind);
    const int32 Add=FMath::Min(72-Grains.Num(),FMath::Clamp(FMath::RoundToInt(4.+Speed*3.),4,20));
    for(int I=0;I<Add;++I)
    {
        auto& Grain=Grains.AddDefaulted_GetRef();
        const double Angle=Random.FRandRange(0.f,2.f*PI);
        const FVector Direction(FMath::Cos(Angle),FMath::Sin(Angle),0.);
        Grain.RadiusM=Random.FRandRange(.0018f,.0075f);
        Grain.P=Base+Direction*Random.FRandRange(.01f,.11f)+FVector::UpVector*(Grain.RadiusM+.004);
        Grain.Ground=Base.Z;
        Grain.V=Direction*(Speed*Random.FRandRange(.35f,1.05f))+FVector::UpVector*(Speed*Random.FRandRange(.25f,.91f));
        Grain.Spin=Random.FRandRange(-8.f,8.f);
    }
    Publish();SetComponentTickEnabled(true);
}

void USurveyRegolith::TickComponent(float Dt,ELevelTick Type,FActorComponentTickFunction* Tick)
{
    Super::TickComponent(Dt,Type,Tick);
    if(GetWorld()->GetSubsystem<USurveyScene>()->Resident!=GroundBody) Grains.Reset();
    else Grains.RemoveAllSwap([&](FSurveyGrain& G){return !G.Advance(LocalG,Rho,LocalWind,Dt);},EAllowShrinking::No);
    Publish();
    if(Grains.IsEmpty())SetComponentTickEnabled(false);
}

void USurveyRegolith::Publish()
{
    Poses.Reset(Grains.Num());
    for(const auto& G:Grains)
    {
        const double Angle=G.Spin*G.Age;
        const FQuat Spin(FVector(.41,.76,.51).GetSafeNormal(),Angle);
        Poses.Emplace(Spin,G.P*100.,FVector(G.RadiusM*200./MeshDiameterCm));
    }
    if(GetInstanceCount()!=Poses.Num())
    {
        ClearInstances();
        if(!Poses.IsEmpty())AddInstances(Poses,false,false,false);
    }
    else if(!Poses.IsEmpty())BatchUpdateInstancesTransforms(0,Poses,false,true,true);
}
