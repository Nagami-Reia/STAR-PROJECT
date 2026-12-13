#include "ServiceMediumComponent.h"
#include "SurveyArt.h"
#include "SurveyMode.h"
#include "SurveyScene.h"
#include "SurveySuit.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInterface.h"

namespace
{
struct FSurface
{
    TArray<FVector> P,N;
    TArray<FVector2D> UV;
    TArray<FProcMeshTangent> Tangent;
    TArray<int32> Triangles;

    void Vertex(FVector Position,FVector Normal,FVector2D Tex,FVector Along)
    {
        P.Add(Position*100.);N.Add(Normal);UV.Add(Tex);Tangent.Emplace(Along,false);
    }
    void Quad(int A,int B,int C,int D)
    {
        Triangles.Append({A,C,B,A,D,C});
    }
    void Face(FVector A,FVector B,FVector C,FVector D)
    {
        const FVector T=(B-A).GetSafeNormal(),Norm=FVector::CrossProduct(T,C-A).GetSafeNormal();
        const int I=P.Num();
        Vertex(A,Norm,{0.,0.},T);Vertex(B,Norm,{1.,0.},T);Vertex(C,Norm,{1.,1.},T);Vertex(D,Norm,{0.,1.},T);
        Quad(I,I+1,I+2,I+3);
    }
    void Apply(UProceduralMeshComponent& Mesh,int Section) const
    {
        const TArray<FLinearColor> Colors;
        if(Mesh.GetProcMeshSection(Section)) Mesh.UpdateMeshSection_LinearColor(Section,P,N,UV,Colors,Tangent);
        else Mesh.CreateMeshSection_LinearColor(Section,P,Triangles,N,UV,Colors,Tangent,false);
    }
};

void Finish(UProceduralMeshComponent& Mesh,int Section,const TCHAR* Path)
{
    if(auto* Mat=LoadObject<UMaterialInterface>(nullptr,Path)) Mesh.SetMaterial(Section,Mat);
}

void Sheet(const FServiceWeave& Rig,FSurface& Main,FSurface& Patch)
{
    for(int Side:{1,-1})
    {
        const int Start=Main.P.Num();
        for(int Y=0;Y<Rig.Height;++Y)for(int X=0;X<Rig.Width;++X)
        {
            const FVector Mid=Rig.Points[Rig.Index(X,Y)].P;
            const FVector DX=Rig.Points[Rig.Index(FMath::Min(Rig.Width-1,X+1),Y)].P-Rig.Points[Rig.Index(FMath::Max(0,X-1),Y)].P;
            const FVector DY=Rig.Points[Rig.Index(X,FMath::Min(Rig.Height-1,Y+1))].P-Rig.Points[Rig.Index(X,FMath::Max(0,Y-1))].P;
            const FVector N=FVector::CrossProduct(DX,DY).GetSafeNormal()*Side;
            Main.Vertex(Mid+N*.0007,N,{2.*X/(Rig.Width-1),1.*Y/(Rig.Height-1)},DX.GetSafeNormal());
            if(X && Y)
            {
                const int I=Start+Rig.Index(X,Y),W=Rig.Width;
                if(Side>0)Main.Quad(I-W-1,I-W,I,I-1);else Main.Quad(I-1,I,I-W,I-W-1);
            }
        }
    }
    // Replacement canvas patch is stitched to the four moving cells at the right-hand edge.
    for(int Y=1;Y<3;++Y)for(int X=6;X<9;++X)
    {
        auto Corner=[&](int U,int V){const int K=Rig.Index(U,V);return Main.P[K]*.01+Main.N[K]*.0025;};
        Patch.Face(Corner(X,Y),Corner(X+1,Y),Corner(X+1,Y+1),Corner(X,Y+1));
    }
}

void Hose(const FServiceWeave& Rig,FSurface& Main)
{
    constexpr int Sides=10;
    for(int I=0;I<Rig.Width;++I)
    {
        const auto Tangent=(Rig.Points[FMath::Min(I+1,Rig.Width-1)].P-Rig.Points[FMath::Max(0,I-1)].P).GetSafeNormal();
        FVector U=FVector::CrossProduct(Tangent,FVector::UpVector).GetSafeNormal();
        if(U.IsNearlyZero()) U=FVector::RightVector;
        const FVector V=FVector::CrossProduct(Tangent,U);
        for(int K=0;K<=Sides;++K)
        {
            const double A=2.*UE_DOUBLE_PI*K/Sides;
            const FVector N=U*FMath::Cos(A)+V*FMath::Sin(A);
            Main.Vertex(Rig.Points[I].P+N*.0125,N,{.18*I,double(K)/Sides},Tangent);
            if(I && K)
            {
                const int J=I*(Sides+1)+K;
                Main.Quad(J-Sides-2,J-Sides-1,J,J-1);
            }
        }
    }
}

void SightGlass(const FLiquidSightGlass& Liquid,FSurface& Main)
{
    constexpr int Segments=24;
    constexpr double Length=FLiquidSightGlass::LengthM,Front=-.024,Back=-.010,Base=.003;
    for(int I=0;I<Segments;++I)
    {
        const double U=Length*I/Segments,V=Length*(I+1)/Segments,X=U-Length*.5,Y=V-Length*.5;
        auto Level=[&](double Along){
            const double ToEdge=FMath::Min(Along,Length-Along);
            return FMath::Min(.105,Liquid.Level(Along)+.0022*FMath::Exp(-ToEdge/.007));
        };
        const double H=Level(U),K=Level(V);
        const double InnerH=I==0?H:H-.0012,InnerK=I==Segments-1?K:K-.0012;
        Main.Face({X,Front,Base},{Y,Front,Base},{Y,Front,K},{X,Front,H});
        Main.Face({X,Front,H},{Y,Front,K},{Y,Front+.003,InnerK},{X,Front+.003,InnerH});
        Main.Face({X,Front+.003,InnerH},{Y,Front+.003,InnerK},{Y,Back,K},{X,Back,H});
        Main.Face({X,Back,H},{Y,Back,K},{Y,Back,Base},{X,Back,Base});
        Main.Face({X,Back,Base},{Y,Back,Base},{Y,Front,Base},{X,Front,Base});
        if(I==0)Main.Face({X,Back,Base},{X,Front,Base},{X,Front,H},{X,Back,H});
        if(I==Segments-1)Main.Face({Y,Front,Base},{Y,Back,Base},{Y,Back,K},{Y,Front,K});
    }
}
}

UServiceMediumComponent::UServiceMediumComponent(const FObjectInitializer& Init) : Super(Init)
{
    PrimaryComponentTick.bCanEverTick=true;
    PrimaryComponentTick.TickGroup=TG_PostPhysics;
    PrimaryComponentTick.TickInterval=.04f;
    SetCollisionEnabled(ECollisionEnabled::NoCollision);
    SetCanEverAffectNavigation(false);
}

UServiceMediumComponent* UServiceMediumComponent::Install(USceneComponent& Base,ESurveyBody OnBody)
{
    auto* Actor=Base.GetOwner();
    auto* Medium=NewObject<UServiceMediumComponent>(Actor);
    Medium->SetupAttachment(&Base);Medium->SetMobility(EComponentMobility::Movable);
    Medium->SetCullDistance(12500.);Medium->Body=OnBody;
    Actor->AddInstanceComponent(Medium);Medium->RegisterComponent();
    return Medium;
}
UServiceMediumComponent* UServiceMediumComponent::AddCable(USceneComponent* Base,ESurveyBody Body,FVector A,FVector B,double SagM)
{
    if(!Base)return nullptr;
    auto* Medium=Install(*Base,Body);Medium->Rig.Cable(A,B,SagM);
    Finish(*Medium,0,Body==ESurveyBody::Rime?TEXT("/Game/Survey/Architecture/Fittings/MI_CivilStainless"):TEXT("/Game/Survey/CrewCabin/Finishes/MI_M_Shoe_Rubber.MI_M_Shoe_Rubber"));
    Medium->Refresh();return Medium;
}
UServiceMediumComponent* UServiceMediumComponent::AddFoil(USceneComponent* Base,ESurveyBody Body)
{
    if(!Base)return nullptr;
    auto* Medium=Install(*Base,Body);Medium->Rig.Foil();
    Finish(*Medium,0,TEXT("/Game/Survey/CrewCabin/Finishes/MI_M_Airlock_Insulation"));
    Finish(*Medium,1,TEXT("/Game/Survey/Crew/MI_Fabric_OxideCanvas"));
    Medium->Refresh();return Medium;
}
UServiceMediumComponent* UServiceMediumComponent::AddGlass(USceneComponent* Base,ESurveyBody Body,FVector HousingCm,double Yaw)
{
    if(!Base)return nullptr;
    auto* Housing=SurveyArt::Attach(*Base->GetOwner(),TEXT("Architecture/RailGauge"),TEXT("CarriageOilGlass"));
    if(!Housing)return nullptr;
    Housing->SetMobility(EComponentMobility::Movable);
    Housing->AttachToComponent(Base,FAttachmentTransformRules::SnapToTargetNotIncludingScale);
    Housing->SetRelativeLocationAndRotation(HousingCm,FRotator(0.,Yaw,0.));Housing->SetCullDistance(9000.);
    auto* Medium=Install(*Housing,Body);Medium->bGlass=true;
    Finish(*Medium,0,TEXT("/Game/Survey/Architecture/RailGauge/M_SuspensionOil"));
    Medium->SetTranslucentSortPriority(-1);
    Medium->Refresh();return Medium;
}

void UServiceMediumComponent::Refresh()
{
    FSurface Main,Patch;
    if(bGlass)SightGlass(Liquid,Main);
    else if(Rig.Type==EServiceWeave::Cable)Hose(Rig,Main);
    else Sheet(Rig,Main,Patch);
    Main.Apply(*this,0);
    if(!Patch.P.IsEmpty())Patch.Apply(*this,1);
}

void UServiceMediumComponent::TickComponent(float Dt,ELevelTick Type,FActorComponentTickFunction* Tick)
{
    Super::TickComponent(Dt,Type,Tick);
    const auto* PC=GetWorld()->GetFirstPlayerController();
    const auto* Scene=GetWorld()->GetSubsystem<USurveyScene>();
    if(!PC || !PC->PlayerCameraManager || !Scene || Dt<=0.f)return;
    const FVector Here=GetComponentLocation();
    const double Distance=FVector::Dist(Here,PC->PlayerCameraManager->GetCameraLocation());
    if(Scene->Resident!=Body || GetOwner()->IsHidden() || !GetAttachParent()->IsVisible() || Distance>12000.)
    {
        MotionSamples=0;SetComponentTickInterval(.44f);return;
    }
    const auto* Pilot=Cast<ASurveyPawn>(PC->GetPawn());
    if(!Pilot)return;
    const auto Air=Pilot->WeatherAt(Body,Here);
    const FTransform Frame=GetComponentTransform();
    SetComponentTickInterval(Distance<2000.?.025f:Distance<5000.?.055f:.14f);
    if(bGlass)
    {
        const FVector CurrentM=Here*.01;
        const FVector Radial=SurveySystem::LocalCm(Body,Here,GetWorld()).GetSafeNormal();
        FVector FrameAcceleration=FVector::ZeroVector;
        const bool Continuous=MotionSamples>0 && Dt<.32f && FVector::Dist(CurrentM,PreviousM)<(110.*Dt+1.);
        if(Continuous)
        {
            const FVector Velocity=(CurrentM-PreviousM)/Dt;
            if(MotionSamples>1)FrameAcceleration=(Velocity-PreviousVelocity)/(.5*(Dt+PreviousDt));
            PreviousVelocity=Velocity;
        }
        else MotionSamples=0;
        MotionSamples=FMath::Min(2,MotionSamples+1);PreviousM=CurrentM;PreviousDt=Dt;
        const FVector Effective=-Radial*Air.GravityMS2-FrameAcceleration.GetClampedToMaxSize(24.);
        const double OldAmplitude=Liquid.Amplitude;
        Liquid.Advance(Dt,-Effective.Dot(Frame.GetRotation().GetUpVector()),-Effective.Dot(Frame.GetRotation().GetForwardVector()));
        if(FMath::Abs(Liquid.Amplitude-OldAmplitude)>1.e-6)Refresh();
        return;
    }
    TOptional<FVector> Contact;
    if(!Pilot->IsFlying() && FVector::DistSquared(Pilot->GetActorLocation(),Here)<FMath::Square(320.))
        if(auto* Suit=Pilot->FindComponentByClass<USurveySuit>())Contact=Frame.InverseTransformPosition(Suit->GloveSurface(1))*.01;
    Rig.Advance(Dt,Air.GravityMS2,Air.DensityKgM3,Frame.InverseTransformVectorNoScale(Air.Wind),Contact);
    Refresh();
}
