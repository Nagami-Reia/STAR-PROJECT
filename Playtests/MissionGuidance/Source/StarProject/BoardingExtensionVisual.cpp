#include "ShipMechanisms.h"
#include "CrewStairs.h"
#include "SurveyShip.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"

void FShipMechanisms::InstallBoardingExtension(ASurveyShip& Ship)
{
    auto Install=[&](const TCHAR* Name)
    {
        auto* Parts=Ship.CreateDefaultSubobject<UInstancedStaticMeshComponent>(Name);
        Parts->SetupAttachment(Shell);
        Parts->SetCanEverAffectNavigation(false);
        Parts->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        const FString Path=FString(TEXT("/Game/Survey/CrewCabin/"))+Name;
        Parts->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,*Path));
        return Parts;
    };
    ExtensionTreads=Install(TEXT("CrewExtensionTread"));
    ExtensionSlides=Install(TEXT("CrewExtensionSlide"));
    ExtensionRails=Install(TEXT("CrewExtensionRail"));
    ExtensionPosts=Install(TEXT("CrewExtensionPost"));
    ExtensionShoes=Install(TEXT("CrewExtensionShoe"));
}

void FShipMechanisms::SetBoardingExtension(const FCrewStairExtension& Layout)
{
    // Preserve the fitted direction while the moving ship folds the exposed flight into its cassette.
    if(!Layout.Risers && bBoarded && Stair>.001) return;
    if(Layout.Risers==ExtensionLayout.Risers && Layout.Bottom.Equals(ExtensionLayout.Bottom,.25)
        && Layout.Up.Equals(ExtensionLayout.Up,.001) && Layout.Across.Equals(ExtensionLayout.Across,.001)) return;
    ExtensionLayout=Layout;
    LastExtensionPhase=-1.;
    Pose();
}

void FShipMechanisms::AdvanceStair(double Dt,bool Open)
{
    const double Goal=Open?1.:0.;
    if(!ExtensionLayout.Risers)
    {
        Stair=FMath::FInterpConstantTo(Stair,Goal,Dt,1./.84);
        return;
    }
    // The latch interlocks both stages. Normalising across both keeps the take-off interlock closed
    // from the first motion of the outer flight until the main bay has finished closing.
    const double SlideSeconds=.24+.12*ExtensionLayout.Risers;
    const double DriveTime=Stair<=MainStairPhase?.84*Stair/MainStairPhase:
        .84+SlideSeconds*(Stair-MainStairPhase)/(1.-MainStairPhase);
    const double Travel=FMath::Clamp(DriveTime+(Open?Dt:-Dt),0.,.84+SlideSeconds);
    Stair=Travel<=.84?MainStairPhase*Travel/.84:
        MainStairPhase+(1.-MainStairPhase)*(Travel-.84)/SlideSeconds;
    if(!Open && Stair<=UE_SMALL_NUMBER)
    {
        Stair=0.;
        ExtensionLayout=FCrewStairExtension();
    }
}

void FShipMechanisms::PoseBoardingExtension()
{
    const FCrewStairExtension& Layout=ExtensionLayout;
    const double Phase=Layout.Risers?FMath::SmoothStep(MainStairPhase,1.,Stair):0.;
    if(LastExtensionPhase==Phase) return;
    LastExtensionPhase=Phase;
    TArray<FTransform> Treads,Slides,Rails,Posts,GroundPads;
    if(Phase>0.)
    {
        const FVector Up=Layout.Up,Across=Layout.Across;
        const FQuat Level=FRotationMatrix::MakeFromXZ(Across,Up).ToQuat();
        auto Span=[&](TArray<FTransform>& Parts,FVector A,FVector B)
        {
            const FVector D=B-A;
            if(D.SizeSquared()<.04) return;
            Parts.Emplace(FRotationMatrix::MakeFromZX(D,Across).ToQuat(),A,FVector(1.,1.,D.Size()*.01));
        };
        const FVector Delta=Layout.Tread(1)-Layout.Top;
        const double Travel=Phase*Layout.Risers;
        const FVector Tip=Layout.Top+Delta*Travel;
        const double RailRise=FMath::SmoothStep(0.,.13,Phase);
        const FVector RailOffset=Layout.Rail(0)-Layout.Top-Up*(86.*(1.-RailRise));

        // Each tread emerges from the same slot. The leading shoes reach the ground, which is
        // the final walking surface and does not receive a buried extra tread.
        Treads.Emplace(Level,Layout.Top);
        for(int I=1;I<Layout.Risers && Travel>I;++I)
            Treads.Emplace(Level,Tip-Delta*I);
        for(int Side:{-1,1})
        {
            const FVector SideOffset=Across*(Side*45.);
            const FVector InboardShoe(Side<0?40.5:134.5,424.,-217.);
            FVector Previous=Layout.Top+SideOffset-Up*4.;
            Span(Slides,InboardShoe,Previous);
            for(int I=FMath::CeilToInt(Travel)-1;I>0;--I)
            {
                const FVector Joint=Tip-Delta*I+SideOffset-Up*4.;
                Span(Slides,Previous,Joint);
                Previous=Joint;
            }
            const FVector Sole=Tip+SideOffset;
            Span(Slides,Previous,Sole+Up*8.5);
            GroundPads.Emplace(Level,Sole);
        }
        const FVector OldRailEnd=CrewStairs::RailCentre(413.);
        const FVector RailHead=Layout.Top+RailOffset;
        Span(Rails,OldRailEnd,FMath::Lerp(OldRailEnd,RailHead,RailRise));
        Span(Rails,RailHead,Tip+RailOffset);
        for(int I=0;I<Layout.Risers;I+=3)
        {
            if(Travel<=I+.12) break;
            const FVector Head=Tip-Delta*I+RailOffset;
            Span(Posts,Head-Up*(86.*RailRise),Head);
        }
        Span(Posts,RailHead-Up*(86.*RailRise),RailHead);
    }
    auto SetTransforms=[](UInstancedStaticMeshComponent* Part,const TArray<FTransform>& Instances)
    {
        if(Instances.Num()==Part->GetInstanceCount())
        {
            if(!Instances.IsEmpty()) Part->BatchUpdateInstancesTransforms(0,Instances,false,true,true);
            return;
        }
        Part->ClearInstances();
        if(!Instances.IsEmpty()) Part->AddInstances(Instances,false,false,false);
    };
    SetTransforms(ExtensionTreads,Treads);
    SetTransforms(ExtensionSlides,Slides);
    SetTransforms(ExtensionRails,Rails);
    SetTransforms(ExtensionPosts,Posts);
    SetTransforms(ExtensionShoes,GroundPads);
}
