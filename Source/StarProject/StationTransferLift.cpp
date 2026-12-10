#include "SurveyOrbitalStation.h"
#include "MeridianHabitat.h"
#include "MeridianStationMesh.h"
#include "StationResidence.h"
#include "StationCity.h"
#include "Components/PointLightComponent.h"
#include "Components/RectLightComponent.h"
#include "Components/TextRenderComponent.h"
#include "GameFramework/PlayerController.h"
#include "ProceduralMeshComponent.h"
#include "Materials/MaterialInterface.h"

namespace Habitat = MeridianHabitat;

namespace
{
enum class ELamp { Overhead, Berth, Mess, Reading, Canopy, Concourse, Washroom, Galley, Medical, Street, Loggia, Entrance, Aisle, Lounge };
constexpr int LightCapacity=48;
struct FLampSpec
{
    float Lumens, RadiusM, WidthM, HeightM, DrawM;
    FLinearColor Tint;
};
const FLampSpec& LampSpec(ELamp Kind)
{
    static const FLampSpec Lamps[]={
        {1650.f,48.f,6.62f,.43f,94.f,{.81f,.90f,1.f}},
        {220.f,11.f,6.61f,.19f,51.f,{1.f,.83f,.64f}},
        {285.f,13.f,6.61f,.19f,51.f,{1.f,.94f,.82f}},
        {11.f,3.4f,.82f,.05f,31.f,{1.f,.64f,.34f}},
        {295.f,14.f,1.8f,1.8f,55.f,{1.f,.80f,.55f}},
        {660.f,25.f,11.9f,.22f,76.f,{.87f,.96f,1.f}},
        {230.f,11.f,5.20f,.17f,45.f,{.84f,.96f,1.f}},
        {275.f,14.f,6.40f,.17f,52.f,{1.f,.93f,.78f}},
        {310.f,9.f,4.8f,.17f,40.f,{.88f,1.f,.98f}},
        {890.f,27.f,5.2f,.29f,47.f,{.93f,.89f,.75f}},
        {185.f,8.f,3.85f,.10f,24.f,{1.f,.84f,.66f}},
        {290.f,9.5f,.78f,.09f,22.f,{.79f,.93f,1.f}},
        {128.f,9.5f,5.64f,.12f,39.f,{1.f,.77f,.51f}},
        {198.f,12.f,3.52f,.13f,48.f,{.76f,.92f,1.f}}
    };
    return Lamps[static_cast<int>(Kind)];
}
struct FNearbyFixture
{
    int Id;
    ELamp Kind;
    FTransform Pose;
    float Gain;
};
}

FTransform ASurveyOrbitalStation::WheelFrame() const { return Rotor->GetComponentTransform(); }
FTransform ASurveyOrbitalStation::CarFrame() const { return LiftCar->GetComponentTransform(); }
FTransform ASurveyOrbitalStation::LandingFrame(int Stop) const {
    return Habitat::Landing(Stop)*(Habitat::FixedStop(Stop)?GetActorTransform():WheelFrame());
}
int ASurveyOrbitalStation::NearestFixedLanding(FVector Eye) const {
    const auto P=GetActorTransform().InverseTransformPosition(Eye);
    return FVector::DistSquared(P,Habitat::Landing(Habitat::AxialHub).GetLocation())<
        FVector::DistSquared(P,Habitat::Landing(Habitat::Dock).GetLocation())?Habitat::AxialHub:Habitat::Dock;
}

void ASurveyOrbitalStation::InstallHabitatSystems()
{
    // Bank 0 is on the moving car. The independent sets of landing
    // doors remain sealed whenever the car is travelling or at another stop.
    for(int Bank=0;Bank<=Habitat::StopCount;++Bank) for(int Side=0;Side<2;++Side) {
        auto* Leaf=CreateDefaultSubobject<UProceduralMeshComponent>(*FString::Printf(TEXT("TransferDoor%d_%d"),Bank,Side));
        Leaf->SetupAttachment(Bank==0?LiftCar.Get():Habitat::FixedStop(Bank-1)?Hull.Get():Rotor.Get());
        Leaf->SetMobility(EComponentMobility::Movable);
        Leaf->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
        Leaf->SetCollisionResponseToAllChannels(ECR_Block);
        for(int I=0;I<MeridianStation::FirstDetailSection;++I) Leaf->SetMaterial(I,Hull->GetMaterial(I));
        LiftLeaves.Add(Leaf);
    }
    auto Label=[this](USceneComponent* Parent,FName Id,FTransform Base,FVector Offset,double Yaw,
                      const TCHAR* Caption,float Size,FColor Ink) {
        auto* Text=CreateDefaultSubobject<UTextRenderComponent>(Id);
        Text->SetupAttachment(Parent);
        Text->SetRelativeTransform(FTransform(FRotator(0,Yaw,0),Offset*100.)*Base);
        Text->SetWorldSize(Size); Text->SetText(FText::FromString(Caption));
        Text->SetHorizontalAlignment(EHTA_Center); Text->SetTextRenderColor(Ink);
        Text->SetTextMaterial(LoadObject<UMaterialInterface>(nullptr,TEXT("/Engine/EngineMaterials/UnlitText")));
        Text->SetCullDistance(30000.f); Text->SetCastShadow(false);
    };
    const FColor Ice(161,233,224),Honey(248,195,100);
    for(int Stop=0;Stop<Habitat::StopCount;++Stop) {
        auto* Parent=Habitat::FixedStop(Stop)?Hull.Get():Rotor.Get();
        Label(Parent,*FString::Printf(TEXT("LiftTitle%d"),Stop),Habitat::Landing(Stop),{2.205,0,3.17},0,
            Habitat::FixedStop(Stop)?TEXT("HABITAT   /   LIFT 01"):Stop==Habitat::HabitatA?TEXT("A   /   RESIDENTIAL LIFT"):TEXT("B   /   RESIDENTIAL LIFT"),22,Honey);
        Label(Parent,*FString::Printf(TEXT("CallPlate%d"),Stop),Habitat::Landing(Stop),{2.384,1.61,1.63},0,TEXT("CALL"),9,Ice);
    }
    Label(LiftCar,TEXT("CabinDirectory"),FTransform::Identity,{-1.615,0,1.91},0,TEXT("01   /   TRANSFER"),15,Honey);
    Label(LiftCar,TEXT("CabinStops"),FTransform::Identity,{-1.602,0,1.54},0,TEXT("DOCK   A   B   AXIAL"),10,Ice);
    auto Lamp=[this](FName Id,USceneComponent* Parent,float Flux,float Radius) {
        auto* Light=CreateDefaultSubobject<UPointLightComponent>(Id);
        Light->SetupAttachment(Parent); Light->SetMobility(EComponentMobility::Movable);
        Light->SetIntensityUnits(ELightUnits::Lumens); Light->SetIntensity(Flux);
        Light->SetAttenuationRadius(Radius); Light->SetSourceRadius(35.);
        Light->SetLightColor(FLinearColor(.87,.93,1.)); Light->SetCastShadows(false); Light->SetSpecularScale(.06f);
        return Light;
    };
    Lamp(TEXT("LiftInteriorLight"),LiftCar,155.f,510.f)->SetRelativeLocation({0,0,267});
    // Only fixtures within their distance fade need a light component.
    ActiveFixtures.Init(INDEX_NONE,LightCapacity);
    for(int I=0;I<LightCapacity;++I) {
        auto* Light=CreateDefaultSubobject<URectLightComponent>(*FString::Printf(TEXT("HabitatFixture%d"),I));
        Light->SetupAttachment(Rotor); Light->SetMobility(EComponentMobility::Movable);
        Light->SetIntensityUnits(ELightUnits::Lumens);
        Light->SetSpecularScale(.04f); Light->SetCastShadows(false);
        Light->SetVisibility(false); PromenadeLights.Add(Light);
    }
}

void ASurveyOrbitalStation::UpdatePromenadeLights(FVector Eye)
{
    using namespace MeridianHabitat;
    const FVector P=WheelFrame().InverseTransformPosition(Eye)*.01;
    const int Sector=P.Y>=0.?0:180;
    const double Angle=FMath::FindDeltaAngleDegrees(Sector,FMath::RadiansToDegrees(FMath::Atan2(P.Z,P.Y)));
    const double Radius=FMath::Sqrt(P.Y*P.Y+P.Z*P.Z);
    const uint32 Revision=Residence?Residence->LightRevision:0;
    const bool Changed=Revision!=AppliedLightRevision;
    AppliedLightRevision=Revision;
    const bool Near=FMath::Abs(P.X)<205. && FMath::Abs(Radius-FloorRadius)<115. && FMath::Abs(Angle)<HalfArc+3.;
    if(!Near && LastLightEye.IsZero()) return;
    if(Near && !Changed && FVector::DistSquared(P,LastLightEye)<1.) return;
    LastLightEye=Near?P:FVector::ZeroVector;
    TArray<FNearbyFixture,TInlineAllocator<LightCapacity>> Wanted;
    if(Near) {
        const int Closest=FMath::RoundToInt(Angle);
        for(int Row=FMath::Max(-LastLightRow,Closest-4);Row<=FMath::Min(LastLightRow,Closest+4);++Row) {
            const FTransform Deck=DeckFrame(0.,Sector+Row);
            int Id=(Sector+Row+LastLightRow)*64;
            auto Add=[&](ELamp Kind,FVector Mount,FVector Aim=-FVector::ZAxisVector,float Gain=1.f) {
                const int FixtureId=Id++;
                if(Gain<=0.f)return;
                const FVector At=Deck.TransformPosition(Mount*100.);
                if(FVector::DistSquared(P,At*.01)>FMath::Square(LampSpec(Kind).DrawM+3.)) return;
                const FQuat Rotation=Deck.GetRotation()*FRotationMatrix::MakeFromXY(Aim,FVector::YAxisVector).ToQuat();
                Wanted.Add({FixtureId,Kind,FTransform(Rotation,At),Gain});
            };
            for(int C=-DeckColumns;C<=DeckColumns;++C) Add(ELamp::Overhead,{DeckLightX(C),0,DeckLightZ-.025});
            if(Row%3==0 && FMath::Abs(Row/3)<=LastRoomBay) {
                const int Bay=Row/3;
                const double Y=BayOffset(Bay);
                for(double S : {-1.,1.}) {
                    const StationLife::FBay A{Sector==0?1:2,Bay,int(S)};
                    const auto Shift=Residence?Residence->Shift():StationLife::EShift::Lunch;
                    const bool Quiet=Shift==StationLife::EShift::Quiet;
                    const FVector Down=-FVector::ZAxisVector;
                    Add(A.Bunks()?ELamp::Berth:ELamp::Mess,{S*(RoomX+3.),Y,RoomLightZ-.03},Down,Quiet?.55f:1.f);
                    Add(ELamp::Aisle,{S*(RoomX+AisleLightX),Y,AisleLightZ-.035},{S*.38,0,-1.},Quiet?.32f:1.f);
                    if(A.Bunks()) for(int Bed=0;Bed<2;++Bed) {
                        const bool Off=Residence && Residence->Setting(A.Key(TEXT("LAMP"),Bed));
                        Add(ELamp::Reading,{S*(RoomX+.415),Y+(Bed?.66:-2.22),ReadingLightZ},{S*.72,0,-.69},Off?0.f:1.f);
                    }
                    if(HasCanopy(Bay) && A.WindowSeats()>0) {
                        Add(ELamp::Canopy,{S*(WindowSeatX+.65),0,CanopyLightZ-.02},Down,Quiet?.64f:1.f);
                        for(double V:{-LoungeLightY,LoungeLightY})
                            Add(ELamp::Lounge,{S*(WindowSeatX-LoungeLightX),V,LoungeLightZ-.025},Down,Quiet?.46f:1.f);
                    }
                    if(A.HasWC())for(double V:{-18.1,-12.1})Add(ELamp::Washroom,{S*(RoomX+3.),V,3.082},Down,Quiet?.78f:1.f);
                    if(A.Dining())for(double V:{-40.6,-33.6})Add(ELamp::Galley,{S*(RoomX+2.6),V,3.082},Down,
                        StationLife::Serving(Shift)?1.f:Shift==StationLife::EShift::Cleaning?1.18f:.54f);
                    if(A.Use()==StationLife::EUse::Clinic || (Bay==0 && S>0.))
                        Add(ELamp::Medical,{S*(RoomX-11.9),15.,3.082});
                }
            }
            if(Row==0) for(int C=-HallSpan;C<=HallSpan;++C)
                Add(ELamp::Concourse,{C*24.,0,HallLightZ-.045});
        }
        if(City) {
            const auto Cell=City->LampCell(P);
            for(int X=-1;X<=1;++X)for(int Y=-1;Y<=1;++Y)for(int Z=-1;Z<=1;++Z) {
                const auto* Ids=City->LampCells.Find(Cell+FIntVector(X,Y,Z));
                if(!Ids)continue;
                for(int I:*Ids) {
                    const auto& F=City->DistrictLamps[I];
                    const ELamp Kind=F.Kind==UStationCity::EParcelLamp::Loggia?ELamp::Loggia:
                        F.Kind==UStationCity::EParcelLamp::Entrance?ELamp::Entrance:ELamp::Street;
                    if(FVector::DistSquared(P,F.Pose.GetLocation()*.01)<FMath::Square(LampSpec(Kind).DrawM+2.))
                        Wanted.Add({30000+I,Kind,F.Pose,1.f});
                }
            }
        }
    }
    if(Wanted.Num()>LightCapacity) {
        // Do not swap a broad light that still reaches the player for a nearer
        // but out-of-range doorway. Give the current lamps a 2 m retention band.
        auto Priority=[&](const FNearbyFixture& F) {
            const double D=FVector::Distance(P,F.Pose.GetLocation()*.01);
            return D-LampSpec(F.Kind).RadiusM-(ActiveFixtures.Contains(F.Id)?2.:0.);
        };
        Wanted.StableSort([&](const auto& A,const auto& B){ return Priority(A)<Priority(B); });
        Wanted.SetNum(LightCapacity);
    }
    for(int Slot=0;Slot<ActiveFixtures.Num();++Slot) {
        const int Id=ActiveFixtures[Slot];
        if(Id!=INDEX_NONE && !Wanted.ContainsByPredicate([Id](const auto& F){return F.Id==Id;})) {
            ActiveFixtures[Slot]=INDEX_NONE; PromenadeLights[Slot]->SetVisibility(false);
        }
    }
    for(const auto& F:Wanted) {
        if(const int Existing=ActiveFixtures.Find(F.Id);Existing!=INDEX_NONE) {
            if(Changed)PromenadeLights[Existing]->SetIntensity(LampSpec(F.Kind).Lumens*F.Gain);
            continue;
        }
        const int Slot=ActiveFixtures.Find(INDEX_NONE);
        if(!ensure(Slot!=INDEX_NONE)) break;
        ActiveFixtures[Slot]=F.Id;
        const auto& Spec=LampSpec(F.Kind);
        auto* Light=PromenadeLights[Slot].Get();
        Light->ComponentTags.Remove(TEXT("ParcelTaskLight"));
        if(F.Kind==ELamp::Loggia || F.Kind==ELamp::Entrance)Light->ComponentTags.Add(TEXT("ParcelTaskLight"));
        Light->SetRelativeTransform(F.Pose); Light->SetLightColor(Spec.Tint);
        Light->SetIntensity(Spec.Lumens*F.Gain); Light->SetAttenuationRadius(Spec.RadiusM*100.f);
        const bool Across=F.Kind==ELamp::Lounge;
        Light->SetSourceWidth((Across?Spec.HeightM:Spec.WidthM)*100.f);
        Light->SetSourceHeight((Across?Spec.WidthM:Spec.HeightM)*100.f);
        Light->SetCastShadows(F.Kind==ELamp::Berth || F.Kind==ELamp::Mess || F.Kind==ELamp::Canopy || F.Kind==ELamp::Washroom || F.Kind==ELamp::Galley);
        Light->MaxDrawDistance=Spec.DrawM*100.f; Light->MaxDistanceFadeRange=1400.f;
        Light->SetVisibility(true);
    }
}

bool ASurveyOrbitalStation::RequestLift(int Stop)
{
    if(Stop<Habitat::Dock || Stop>=Habitat::StopCount || Phase==EStationLiftPhase::Travelling ||
       Phase==EStationLiftPhase::Closing || Phase==EStationLiftPhase::Opening) return false;
    TargetStop=Stop;
    if(Stop==CurrentStop) { if(Phase==EStationLiftPhase::Closed) Phase=EStationLiftPhase::Opening; }
    else if(DoorOpen>0.) Phase=EStationLiftPhase::Closing;
    else {TravelFraction=0.;Phase=EStationLiftPhase::Travelling;}
    return true;
}

void ASurveyOrbitalStation::RestoreLanding(int Stop)
{
    CurrentStop=TargetStop=FMath::Clamp(Stop,Habitat::Dock,Habitat::StopCount-1);
    TravelFraction=0.; DoorOpen=1.; Phase=EStationLiftPhase::Open; PlaceLift();
}

void ASurveyOrbitalStation::AdvanceLift(double Dt)
{
    constexpr double DoorSeconds=1.25;
    switch(Phase) {
    case EStationLiftPhase::Opening:
        DoorOpen=FMath::Min(1.,DoorOpen+Dt/DoorSeconds);
        if(DoorOpen==1.) Phase=EStationLiftPhase::Open;
        break;
    case EStationLiftPhase::Closing:
        if(const auto* PC=GetWorld()->GetFirstPlayerController(); PC && PC->GetPawn()) {
            const FVector Eye=CarFrame().InverseTransformPosition(PC->GetPawn()->GetActorLocation())*.01;
            if(FMath::Abs(Eye.X-Habitat::CarFront)<.55 && FMath::Abs(Eye.Y)<1.52 && Eye.Z>.30 && Eye.Z<2.94) {
                TargetStop=CurrentStop;Phase=EStationLiftPhase::Opening;break;
            }
        }
        DoorOpen=FMath::Max(0.,DoorOpen-Dt/DoorSeconds);
        if(DoorOpen==0.) {TravelFraction=0.;Phase=EStationLiftPhase::Travelling;}
        break;
    case EStationLiftPhase::Travelling:
        TravelFraction=FMath::Min(1.,TravelFraction+Dt/(!Habitat::FixedStop(CurrentStop) && !Habitat::FixedStop(TargetStop)?23.:17.));
        if(TravelFraction==1.) {CurrentStop=TargetStop;Phase=EStationLiftPhase::Opening;}
        break;
    default:break;
    }
    PlaceLift();
}

void ASurveyOrbitalStation::PlaceLift()
{
    auto DockingPose=[this](int Stop) {
        return Habitat::FixedStop(Stop)?Habitat::Landing(Stop):Habitat::Landing(Stop)*Rotor->GetRelativeTransform();
    };
    FTransform Pose=DockingPose(CurrentStop);
    if(Phase==EStationLiftPhase::Travelling) {
        // Transfer through the axial rotary coupling. The outer leg is always
        // sampled in the current wheel frame, even while the doors are sealed.
        const FTransform Coupling(FVector(82.,0,0)*100.);
        if(TravelFraction<.5) Pose.Blend(DockingPose(CurrentStop),Coupling,FMath::SmoothStep(0.,.5,TravelFraction));
        else Pose.Blend(Coupling,DockingPose(TargetStop),FMath::SmoothStep(.5,1.,TravelFraction));
    }
    LiftCar->SetRelativeTransform(Pose);
    for(int I=0;I<LiftLeaves.Num();++I) {
        const int Bank=I/2;
        const double Open=Bank==0 || Bank-1==CurrentStop?FMath::SmoothStep(0.,1.,DoorOpen):0.;
        const FTransform Local(FVector(Bank==0?1.87:2.04,(I%2?1.:-1.)*(.551+1.12*Open),0)*100.);
        LiftLeaves[I]->SetRelativeTransform(Bank==0?Local:Local*Habitat::Landing(Bank-1));
    }
}
