#include "StationResidence.h"
#include "SurveyOrbitalStation.h"
#include "Components/AudioComponent.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundWave.h"

using namespace StationLife;
namespace
{
enum {Vent, Heat, Wash, Lift, Plant, Shower, Voices};
int Emitter(EAction A)
{
    switch(A) {
    case EAction::Rest:return Vent;
    case EAction::Serve:return Heat;
    case EAction::Clean:return Wash;
    case EAction::Filter:return Plant;
    default:return INDEX_NONE;
    }
}
}
void UStationResidence::InstallAudio()
{
    const TCHAR* Names[]={TEXT("Vent"),TEXT("Heat"),TEXT("Wash"),TEXT("Lift"),TEXT("Plant"),TEXT("Shower")};
    SoundAnchors.Init(INDEX_NONE,Voices);SoundVolumes.Init(0.f,Voices);
    for(int I=0;I<Voices;++I) {
        auto* A=NewObject<UAudioComponent>(OwnerStation);
        A->bAutoActivate=false;A->bAllowSpatialization=true;
        A->SetupAttachment(I==Lift?OwnerStation->LiftParent():OwnerStation->ResidenceParent(1));
        A->SetSound(LoadObject<USoundWave>(nullptr,*(FString(TEXT("/Game/Survey/OrbitalStation/Residence/S_"))+Names[I])));
        FSoundAttenuationSettings Shape;Shape.bSpatialize=true;Shape.bAttenuate=true;
        Shape.AttenuationShape=EAttenuationShape::Sphere;Shape.AttenuationShapeExtents=FVector(I==Lift?140.:180.,0,0);
        Shape.FalloffDistance=I==Plant?2300.:1600.;A->AdjustAttenuation(Shape);
        A->SetVolumeMultiplier(0.f);A->SetLowPassFilterEnabled(true);A->RegisterComponent();Sources.Add(A);
    }
}

int UStationResidence::ActiveSoundCount() const
{
    int N=0;for(float Volume:SoundVolumes)if(Volume>.008f)++N;return N;
}
void UStationResidence::UpdateAudio(int Zone,FVector Eye,double Dt,bool Moved)
{
    if(Sources.Num()!=Voices)return;
    if(Moved) {
        SoundAnchors.Init(INDEX_NONE,Voices);
        if(Zone>0) {
            double Nearest[Voices];for(double& D:Nearest)D=FMath::Square(2600.);
            const FIntVector Cell=FLayout::Cell(Eye);
            for(int X=-2;X<=2;++X)for(int Y=-2;Y<=2;++Y)for(int Z=-2;Z<=2;++Z) {
                const auto* List=Plan.DeviceCells.Find(Cell+FIntVector(X,Y,Z));if(!List)continue;
                for(int I:*List) {
                    const auto& D=Plan.Devices[I];const int K=Emitter(D.Action);
                    if(K==INDEX_NONE || D.Zone!=Zone)continue;
                    const double D2=FVector::DistSquared(D.Touch,Eye);
                    if(D2<Nearest[K]){Nearest[K]=D2;SoundAnchors[K]=I;}
                }
            }
        }
        for(int K : {Vent,Heat,Wash,Plant})if(SoundAnchors[K]!=INDEX_NONE)
            Sources[K]->SetRelativeLocation(Plan.Devices[SoundAnchors[K]].Touch);
    }
    const FDevice* ActiveShower=Plan.Find(State.Shower);
    if(ActiveShower)Sources[Shower]->SetRelativeLocation(ActiveShower->Touch);
    const FVector WorldEye=OwnerStation->ResidenceParent(Zone==0?0:1)->GetComponentTransform().TransformPosition(Eye);
    const FVector Inside=OwnerStation->CarFrame().InverseTransformPosition(WorldEye);
    const bool InCar=FMath::Abs(Inside.X)<195. && FMath::Abs(Inside.Y)<241. && Inside.Z>0. && Inside.Z<301.;
    bool Closed=InCar && OwnerStation->LiftPhase()!=EStationLiftPhase::Open;
    if(Zone>0 && !Closed) {
        const auto Cell=FLayout::Cell(Eye);
        for(int X=-1;X<=1 && !Closed;++X)for(int Y=-1;Y<=1 && !Closed;++Y)for(int Z=-1;Z<=1 && !Closed;++Z)
            if(const auto* List=Plan.DeviceCells.Find(Cell+FIntVector(X,Y,Z)))for(int I:*List) {
                const auto& D=Plan.Devices[I];if(D.Zone!=Zone || D.Parent.IsNone() || Setting(D.Parent))continue;
                if(FVector::DistSquared(D.Approach,Eye)<FMath::Square(115.)){Closed=true;break;}
            }
    }
    ListenerFilter=FMath::FInterpTo(ListenerFilter,Closed?1450.f:18000.f,Dt,6.f);
    const auto S=Shift();
    for(int K=0;K<Voices;++K) {
        float Level=0.f;
        if(K==Lift) {
            if(InCar || Inside.SizeSquared()<FMath::Square(1600.))
                Level=OwnerStation->LiftPhase()==EStationLiftPhase::Travelling?.68f:
                    OwnerStation->LiftPhase()==EStationLiftPhase::Opening || OwnerStation->LiftPhase()==EStationLiftPhase::Closing?.40f:.10f;
        } else if(K==Shower) {
            if(ActiveShower && ActiveShower->Zone==Zone && FVector::DistSquared(Eye,ActiveShower->Touch)<FMath::Square(1800.))Level=.72f;
        } else if(SoundAnchors[K]!=INDEX_NONE) {
            switch(K) {
            case Vent:Level=S==EShift::Quiet?.20f:.30f;break;
            case Heat:Level=Serving(S)?.63f:.08f;break;
            case Wash:Level=S==EShift::Cleaning?.78f:S==EShift::Clearing?.52f:.15f;break;
            case Plant:Level=.37f;break;
            }
        }
        if(Closed && K!=Shower && !(InCar && K==Lift))Level*=.37f;
        auto* A=Sources[K].Get();
        const float V=FMath::FInterpTo(SoundVolumes[K],Level,Dt,5.f);
        if(!FMath::IsNearlyEqual(V,SoundVolumes[K],.0001f) || (Level==0 && SoundVolumes[K]>.001f))A->SetVolumeMultiplier(V);
        SoundVolumes[K]=V;
        if(V>.001f && A->Sound && !A->IsPlaying())A->Play(FMath::Fmod(State.ClockSeconds/16.,7.98));
        else if(V<=.001f && Level==0 && A->IsPlaying())A->Stop();
        if(V>.001f)A->SetLowPassFilterFrequency(K==Shower || (K==Lift && InCar)?18000.f:ListenerFilter);
    }
}
