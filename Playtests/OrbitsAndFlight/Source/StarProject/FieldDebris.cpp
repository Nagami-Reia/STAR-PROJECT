#include "FieldDebris.h"
#include "FieldLandforms.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"

namespace
{
struct FBed
{
    const TCHAR* Name;
    TArray<FTransform> Large,Small;
};

void InstallBed(AActor& District,const FBed& Bed,bool Large)
{
    const auto& Instances=Large?Bed.Large:Bed.Small;
    if(Instances.IsEmpty())return;
    const FString Path=FString::Printf(TEXT("/Game/Survey/Geology/FieldDebris/%s.%s"),Bed.Name,Bed.Name);
    auto* Mesh=LoadObject<UStaticMesh>(nullptr,*Path);
    if(!Mesh)return;
    auto* Group=NewObject<UHierarchicalInstancedStaticMeshComponent>(&District);
    Group->SetupAttachment(District.GetRootComponent());Group->SetMobility(District.GetRootComponent()->Mobility);
    Group->SetStaticMesh(Mesh);Group->SetCanEverAffectNavigation(false);
    Group->ComponentTags.Add(TEXT("FieldDebris"));
    Group->SetCollisionProfileName(Large?TEXT("BlockAll"):TEXT("NoCollision"));
    if(Large)Group->SetCollisionResponseToChannel(ECC_GameTraceChannel1,ECR_Block);
    Group->SetCullDistances(Large?280000:21000,Large?390000:36000);
    Group->AddInstances(Instances,false,false,false);
    District.AddInstanceComponent(Group);Group->RegisterComponent();
}
}

void FieldDebris::Install(AActor& District,ESurveyBody Body,TFunctionRef<double(double,double)> HeightM)
{
    const bool Ice=Body==ESurveyBody::Rime,Iron=Body==ESurveyBody::Ferrum;
    FBed Beds[]={{Iron?TEXT("BandedOreLens"):Ice?TEXT("PressureRaft"):TEXT("RopeFold")},
                 {Iron?TEXT("FerricBreak"):Ice?TEXT("FractureFin"):TEXT("ClinkerBomb")},
                 {Iron?TEXT("ShaleFlag"):Ice?TEXT("MoraineErratic"):TEXT("FlowCrustPlate")}};
    FRandomStream Random(8169+int(Body)*2587);
    auto Scatter=[&](int Kind,FVector2D P,double Scale,double Strike,FVector Normal,double Stretch)
    {
        if(P.X>-27. && P.X<210. && P.Y>-29. && P.Y<43.)return; // Working court and surveyed outcrops.
        if(Scale>=.46)
        {
            const double Step=FMath::Max(1.,Scale);
            const double Dx=(HeightM(P.X+Step,P.Y)-HeightM(P.X-Step,P.Y))/(2.*Step);
            const double Dy=(HeightM(P.X,P.Y+Step)-HeightM(P.X,P.Y-Step))/(2.*Step);
            Normal=FVector(-Dx,-Dy,1.).GetSafeNormal();
        }
        const FVector At(P.X,P.Y,HeightM(P.X,P.Y)-FMath::Min(.16,.034*Scale));
        const FVector Along(FMath::Cos(Strike),FMath::Sin(Strike),0.);
        const auto Rotation=FRotationMatrix::MakeFromZX(Normal,Along).ToQuat();
        const FVector Size(Scale*Stretch,Scale*Random.FRandRange(.78f,1.17f),Scale*Random.FRandRange(.77f,1.22f));
        (Scale>=.46?Beds[Kind].Large:Beds[Kind].Small).Emplace(Rotation,At*100.,Size);
    };
    auto Fan=[&](FVector2D Centre,double Strike,double Scale,int Pieces)
    {
        const FVector2D Axis(FMath::Cos(Strike),FMath::Sin(Strike)),Side(-Axis.Y,Axis.X);
        // Detached blocks accumulate downslope. Use the true terrain under every stone, and the
        // local bedding plane over the footprint of this fan for fall direction and orientation.
        const double Dx=(HeightM(Centre.X+3.,Centre.Y)-HeightM(Centre.X-3.,Centre.Y))/6.;
        const double Dy=(HeightM(Centre.X,Centre.Y+3.)-HeightM(Centre.X,Centre.Y-3.))/6.;
        const FVector Normal=FVector(-Dx,-Dy,1.).GetSafeNormal();
        const FVector2D Fall=FVector2D(-Dx,-Dy).GetSafeNormal();
        Scatter(0,Centre,Scale,Strike,Normal,Random.FRandRange(.87f,1.35f));
        for(int I=0;I<Pieces;++I)
        {
            const double Spread=Scale*(1.+.54*I);
            const double X=Random.FRandRange(-2.5f,2.5f)*Spread,Y=Random.FRandRange(-1.3f,1.9f)*Spread;
            const FVector2D P=Centre+Axis*X+Side*Y+Fall*(.9*Spread);
            const double S=Scale*Random.FRandRange(.31f,.84f)/(1.+.21*I);
            Scatter(I%3?1:2,P,S,Strike+Random.FRandRange(-1.18f,1.18f),Normal,Random.FRandRange(.8f,1.26f));
        }
    };
    // Linear trains of glacial rafts, flow toes and iron bedding all follow their parent formation.
    for(int Strand=0;Strand<4;++Strand)
    {
        for(int I=0;I<84;++I)
        {
            const double T=(I+Random.FRandRange(.1f,.9f))/84.;
            const FVector2D P=FieldLandforms::DepositLine(Body,Strand,T);
            const FVector2D D=FieldLandforms::DepositLine(Body,Strand,T+.0005)-P;
            const FVector2D Cross=FVector2D(-D.Y,D.X).GetSafeNormal();
            Fan(P+Cross*Random.FRandRange(-18.f,18.f),FMath::Atan2(D.Y,D.X)+Random.FRandRange(-.22f,.22f),
                Random.FRandRange(.72f,3.5f),8+I%7);
        }
    }
    // Near the port, undisturbed deposits run up to the graded works. Small pieces underfoot
    // mark the extended survey traverse, with clear access to every working instrument.
    for(int I=0;I<86;++I)
    {
        const double Theta=Random.FRandRange(-PI,PI);
        const double R=Random.FRandRange(58.f,315.f);
        Fan(FVector2D(76.+1.27*R*FMath::Cos(Theta),R*.74*FMath::Sin(Theta)),
            Theta+.5,Random.FRandRange(.26f,1.22f),10);
    }
    const FVector2D Field=Ice?FVector2D(395.,2045.):Iron?FVector2D(489.,-83.):FVector2D(-540.,1263.);
    for(int I=0;I<60;++I)
    {
        const FVector2D Line=Field*(.12+.87*I/60.);
        const FVector2D Cross=FVector2D(-Field.Y,Field.X).GetSafeNormal();
        const double Offset=Random.FRandRange(17.f,139.f)*(I%2?1.:-1.);
        Fan(Line+Cross*Offset,Ice?.26:Iron?-.33:.68,Random.FRandRange(.39f,1.73f),8);
    }
    // Loose chips stay on the exposed footwall, below the sampling edge.
    // Use an independent stream so changes to the distant field do not move this deposit.
    FRandomStream Chips(5193+int(Body)*41);
    for(int Cluster=0;Cluster<24;++Cluster)
    {
        const double Centre=Iron?((Cluster%2?152.:173.)+Chips.FRandRange(-4.6f,4.6f)):
            148.6+30.8*(Cluster+Chips.FRand())/24.;
        const double Spread=Chips.FRandRange(.24f,1.2f);
        for(int I=0;I<6;++I)
        {
            const double X=Centre+Spread*Chips.FRandRange(-.9f,.9f);
            const double Along=FMath::Clamp(X-148.,0.,32.);
            const double Edge=Iron?26.+.32*FMath::Sin(X*.91):
                Ice?27.2+1.35*FMath::Sin(.31*Along)+.37*FMath::Sin(.83*Along):
                    27.9+1.55*FMath::Cos(.23*Along)+.65*FMath::Sin(.58*Along);
            const double Offset=.37+Spread*(.23*I+Chips.FRandRange(0.f,.5f));
            const double Y=Edge-Offset;
            const double S=Chips.FRandRange(.038f,.098f)/(1.+.24*I);
            const double H=Iron?0.:.24-.16*Offset/(Edge-17.);
            const FVector At(X,Y,HeightM(X,Y)+H-.063*S);
            const FRotator R(Chips.FRandRange(-9.f,9.f),Chips.FRandRange(-68.f,68.f),I%2?9.:-7.);
            Beds[I%3].Small.Emplace(R.Quaternion(),At*100.,FVector(S,S*.82,S*.66));
        }
    }
    for(const auto& Bed:Beds){InstallBed(District,Bed,true);InstallBed(District,Bed,false);}
}
