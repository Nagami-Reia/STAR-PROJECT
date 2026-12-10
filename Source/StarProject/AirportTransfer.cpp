#include "SurveyPort.h"
#include "CivicInterchange.h"
#include "MeridianStationMesh.h"
#include "Components/PointLightComponent.h"
#include "Components/TextRenderComponent.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"

void ASurveyPort::InstallTransferLifts()
{
    auto* Plate=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Survey/OrbitalStation/M_StationPlate"));
    auto* White=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Survey/Port/M_IceLight"));
    auto* Gold=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Survey/Port/M_AmberLight"));
    auto* Ink=LoadObject<UMaterialInterface>(nullptr,TEXT("/Engine/EngineMaterials/UnlitText"));
    auto Mesh=[&](USceneComponent* Parent,bool CarBody){
        auto* M=NewObject<UProceduralMeshComponent>(this);
        M->SetupAttachment(Parent);
        M->SetMobility(EComponentMobility::Movable);
        M->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
        M->SetCollisionResponseToAllChannels(ECR_Block);
        M->SetCanEverAffectNavigation(false);
        M->SetGenerateOverlapEvents(false);
        for(int I=0;I<MeridianStation::FirstDetailSection;++I)
            M->SetMaterial(I,I==2?White:I==7?Gold:Plate);
        if(CarBody)MeridianStation::BuildLiftCar(*M);
        else MeridianStation::BuildLiftLeaf(*M);
        M->RegisterComponent();
        return M;
    };
    const FColor Ice(152,242,228),Iris(202,184,255),Amber(255,198,117);
    auto Text=[&](USceneComponent* Parent,const FTransform& Base,FVector P,const FString& Caption,
                  float Size,FColor Colour,double Yaw=0.){
        auto* Face=NewObject<UTextRenderComponent>(this);
        Face->SetupAttachment(Parent);Face->SetMobility(Parent->Mobility);
        Face->SetRelativeTransform(FTransform(FRotator(0,Yaw,0),P*100.)*Base);
        Face->SetWorldSize(Size);Face->SetTextMaterial(Ink);
        Face->SetHorizontalAlignment(EHTA_Center);Face->SetVerticalAlignment(EVRTA_TextCenter);
        Face->SetTextRenderColor(Colour);Face->SetText(FText::FromString(Caption));
        Face->SetCullDistance(Size>100.f?72000.f:15000.f);
        Face->SetCastShadow(false);Face->RegisterComponent();
        return Face;
    };
    auto Lamp=[&](USceneComponent* Parent,FVector P,float Flux){
        auto* Light=NewObject<UPointLightComponent>(this);
        Light->SetupAttachment(Parent);Light->SetMobility(EComponentMobility::Movable);
        Light->SetRelativeLocation(P);Light->SetIntensityUnits(ELightUnits::Lumens);
        Light->SetIntensity(Flux);Light->SetAttenuationRadius(650.);Light->SetSourceRadius(35.);
        Light->SetLightColor(FLinearColor(.80f,.92f,1.f));Light->SetCastShadows(false);
        Light->SetSpecularScale(.045f);Light->MaxDrawDistance=6000.f;Light->MaxDistanceFadeRange=1600.f;
        Light->RegisterComponent();
    };
    const FTransform Atrium((RailPoint(0)-FVector(0,0,.30))*100.);
    const double Level=TransferHeight()*100.;
    Text(GetRootComponent(),Atrium,{0,10.97,14.1},TEXT("MERIDIAN"),330.,FColor::White,-90.);
    Text(GetRootComponent(),Atrium,{0,102.19,5.82},TEXT("MERIDIAN"),148.,FColor::White,-90.);
    Text(GetRootComponent(),Atrium,{0,102.12,2.43},TEXT("AIR TERMINAL    /    HANGAR TRANSFER"),61.,Ice,-90.);
    for(int Bank=0;Bank<UE_ARRAY_COUNT(TransferLifts);++Bank){
        const bool Wing=Bank%2!=0;
        auto& Lift=TransferLifts[Bank];
        Lift.Vertical=Bank>=2;
        const FName Net=Lift.Vertical?MeridianCivic::Network(Wing):FName(Wing?"AirEast":"AirWest");
        const FColor Tint=Wing?Ice:Iris;
        for(int I=0;I<InteriorStops.Num();++I)
            if(InteriorStops[I].Network==Net)Lift.Stops.Add(I);
        check(Lift.Stops.Num()==(Lift.Vertical?(Wing?4:5):7));
        Lift.Here=Lift.Target=Lift.Stops[0];
        if(!Lift.Vertical){
            Lift.TransferZ=Level;
            Lift.HallY=(LiftLanding(Lift.Stops[1]).GetLocation().Y+LiftLanding(Lift.Stops[4]).GetLocation().Y)*.5;
        }
        Lift.Cabin=Mesh(GetRootComponent(),true);
        Lamp(Lift.Cabin,{0,0,267.},155.f);
        for(int S=0;S<2;++S)Lift.Leaves.Add(Mesh(Lift.Cabin,false));
        Text(Lift.Cabin,FTransform::Identity,{-1.612,0,1.90},
            Lift.Vertical?(Wing?TEXT("E   /   CIVIC"):TEXT("W   /   CIVIC")):
            (Wing?TEXT("E   /   TRANSFER"):TEXT("W   /   TRANSFER")),14.,Lift.Vertical?Tint:Amber);
        Text(Lift.Cabin,FTransform::Identity,{-1.595,0,1.55},TEXT("[ F ]   DIRECTORY"),9.,Ice);
        Lift.Display=Text(Lift.Cabin,FTransform::Identity,{-1.61,0,1.01},TEXT(""),7.4f,FColor::White);
        if(!Lift.Vertical){
            const double X=Wing?12.:-12.;
            Text(GetRootComponent(),Atrium,{X,74.74,8.94},Wing?TEXT("EAST    /    07 - 12"):TEXT("WEST    /    01 - 06"),84.,Tint,-90.);
            Text(GetRootComponent(),Atrium,{X,75.26,8.94},TEXT("MX   /   CITY EXPRESS"),76.,FColor::White,90.);
            Text(GetRootComponent(),Atrium,{X*1.5,10.97,14.},Wing?TEXT("MX"):TEXT("01"),278.,Tint,-90.);
        }
        for(int N=0;N<Lift.Stops.Num();++N){
            const FTransform Dock=LiftLanding(Lift.Stops[N]);
            for(int S=0;S<2;++S)Lift.Leaves.Add(Mesh(GetRootComponent(),false));
            Text(GetRootComponent(),Dock,{2.56,1.68,1.64},TEXT("CALL"),10.,FColor::White);
            Lamp(GetRootComponent(),Dock.TransformPosition({315.,0,273.}),240.f);
            if(Lift.Vertical)continue;
            Text(GetRootComponent(),Dock,{2.50,0,3.28},N?TEXT("LIFT   /   AIR TERMINAL"):
                Wing?TEXT("EAST   /   HANGARS"):TEXT("WEST   /   HANGARS"),25.,Tint);
            Text(GetRootComponent(),Dock,{2.52,0,6.21},N?FString::Printf(TEXT("%02d"),Wing*6+N):
                Wing?FString(TEXT("E")):FString(TEXT("W")),184.f,Tint);
            if(N){
                Text(GetRootComponent(),Dock,{7.79,0,5.02},FString::Printf(TEXT("HANGAR   %02d"),Wing*6+N),49.,FColor::White,180.);
                Text(GetRootComponent(),Dock,{9.64,0,5.62},TEXT("LIFT   /   CITY EXPRESS"),48.,Tint);
            }
        }
        PlaceTransferLift(Lift);
    }
}

bool ASurveyPort::RequestTransferLift(int Stop)
{
    for(auto& Lift:TransferLifts){
        if(!Lift.Stops.Contains(Stop))continue;
        if(Lift.Phase!=ETransferPhase::Open || Lift.Here==Stop)return false;
        Lift.Target=Stop;
        Lift.Elapsed=0.;
        const FVector A=LiftLanding(Lift.Here).GetLocation(),B=LiftLanding(Stop).GetLocation();
        const double Run=FMath::Abs(A.Y-Lift.HallY)+FMath::Abs(A.X-B.X)+FMath::Abs(B.Y-Lift.HallY);
        Lift.Duration=Lift.Vertical?2.+FMath::Abs(B.Z-A.Z)/5800.:5.+Run/6800.;
        Lift.Phase=ETransferPhase::Closing;
        PlaceTransferLift(Lift);
        return true;
    }
    return false;
}

void ASurveyPort::AdvanceTransferLifts(double Dt)
{
    constexpr double DoorTime=1.25;
    for(auto& Lift:TransferLifts){
        if(Lift.Phase==ETransferPhase::Open)continue;
        if(Lift.Phase==ETransferPhase::Closing){
            if(const auto* PC=GetWorld()->GetFirstPlayerController();PC && PC->GetPawn()){
                const FVector Eye=Lift.Cabin->GetComponentTransform().InverseTransformPosition(PC->GetPawn()->GetActorLocation());
                if(FMath::Abs(Eye.X-195.)<55. && FMath::Abs(Eye.Y)<152. && Eye.Z>30. && Eye.Z<294.){
                    Lift.Target=Lift.Here;
                    Lift.Phase=ETransferPhase::Opening;
                }
            }
            if(Lift.Phase==ETransferPhase::Closing){
                Lift.Door=FMath::Max(0.,Lift.Door-Dt/DoorTime);
                if(Lift.Door==0.)Lift.Phase=ETransferPhase::Travel;
            }
        }else if(Lift.Phase==ETransferPhase::Travel){
            Lift.Elapsed+=Dt;
            if(Lift.Elapsed>=Lift.Duration){
                Lift.Here=Lift.Target;
                Lift.Phase=ETransferPhase::Opening;
            }
        }else{
            Lift.Door=FMath::Min(1.,Lift.Door+Dt/DoorTime);
            if(Lift.Door==1.)Lift.Phase=ETransferPhase::Open;
        }
        PlaceTransferLift(Lift);
    }
}

void ASurveyPort::PlaceTransferLift(FTransferLift& Lift)
{
    FTransform Pose=LiftLanding(Lift.Here);
    if(Lift.Phase==ETransferPhase::Travel && Lift.Vertical){
        const double Blend=FMath::SmoothStep(0.,Lift.Duration,Lift.Elapsed);
        Pose.SetLocation(FMath::Lerp(Pose.GetLocation(),LiftLanding(Lift.Target).GetLocation(),Blend));
    }else if(Lift.Phase==ETransferPhase::Travel){
        // Rise vertically into the guide, traverse the T-shaped passage, then
        // descend in the selected shaft. Turn the cabin only in the wide crossbar.
        const FTransform End=LiftLanding(Lift.Target);
        const FVector A=Pose.GetLocation(),B=End.GetLocation();
        const FVector TopA(A.X,A.Y,Lift.TransferZ),TopB(B.X,B.Y,Lift.TransferZ);
        const FVector JunctionA(A.X,Lift.HallY,Lift.TransferZ),JunctionB(B.X,Lift.HallY,Lift.TransferZ);
        const double T=Lift.Elapsed;
        const double T1=2.,T2=T1+.25+FMath::Abs(A.Y-Lift.HallY)/6800.;
        const double T3=T2+.5+FMath::Abs(A.X-B.X)/6800.,T4=Lift.Duration-2.;
        Pose.SetLocation(T<T1?FMath::Lerp(A,TopA,FMath::SmoothStep(0.,T1,T)):
            T<T2?FMath::Lerp(TopA,JunctionA,FMath::SmoothStep(T1,T2,T)):
            T<T3?FMath::Lerp(JunctionA,JunctionB,FMath::SmoothStep(T2,T3,T)):
            T<T4?FMath::Lerp(JunctionB,TopB,FMath::SmoothStep(T3,T4,T)):
            FMath::Lerp(TopB,B,FMath::SmoothStep(T4,Lift.Duration,T)));
        Pose.SetRotation(FQuat::Slerp(Pose.GetRotation(),End.GetRotation(),FMath::SmoothStep(T2,T3,T)));
    }
    Lift.Cabin->SetRelativeTransform(Pose);
    for(int I=0;I<Lift.Leaves.Num();++I){
        const int Dock=I/2-1;
        const bool Active=Dock<0 || Lift.Stops[Dock]==Lift.Here;
        const double Gap=Active?FMath::SmoothStep(0.,1.,Lift.Door):0.;
        const FTransform Local(FVector(Dock<0?187.:204.,(I%2?1.:-1.)*(55.1+112.*Gap),0));
        Lift.Leaves[I]->SetRelativeTransform(Dock<0?Local:Local*LiftLanding(Lift.Stops[Dock]));
    }
    const FString& Name=InteriorStops[Lift.Target].Label;
    if(Lift.Display->Text.ToString()!=Name)Lift.Display->SetText(FText::FromString(Name));
}
