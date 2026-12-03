#include "SurveyMode.h"
#include "SurveyShip.h"
#include "SurveyFieldDistrict.h"
#include "Components/AudioComponent.h"
#include "Sound/SoundWaveProcedural.h"
#include <cmath>

namespace
{
enum EBed { FieldWind, CabinFans, HabitatVent, LockRegulator, Propulsion, Beds };
constexpr int32 BedSampleRate=24000, BedSampleCount=BedSampleRate*5;

TSharedRef<TArray<int16>,ESPMode::ThreadSafe> MakeBed(EBed Bed)
{
    auto Samples=MakeShared<TArray<int16>,ESPMode::ThreadSafe>();
    Samples->SetNumUninitialized(BedSampleCount);
    FRandomStream Random(67013+int(Bed)*719);
    double High=0.,Low=0.,Slow=0.;
    for (int I=0;I<BedSampleCount;++I)
    {
        const double T=double(I)/BedSampleRate,Phase=2.*UE_DOUBLE_PI*T;
        const double Grain=Random.FRandRange(-1.f,1.f);
        High+=.37*(Grain-High); Low+=.082*(Grain-Low); Slow+=.014*(Low-Slow);
        double Amplitude=0.;
        switch (Bed)
        {
        case FieldWind:
            Amplitude=(.47+.14*std::cos(.4*Phase)+.08*std::sin(.6*Phase))*(1.8*Low-1.3*Slow)
                +.019*std::sin(Phase*191.+.32*std::sin(.6*Phase));
            break;
        case CabinFans:
            Amplitude=.15*std::sin(Phase*74.)+.049*std::sin(Phase*148.)+.29*(Low-Slow)
                +.022*std::cos(Phase*311.+.14*std::sin(Phase*.8));
            break;
        case HabitatVent:
            Amplitude=.12*std::sin(Phase*127.)+.029*std::sin(Phase*254.)+.48*(Low-.7*Slow);
            break;
        case LockRegulator:
            Amplitude=.85*(High-Low)+.19*(Low-Slow)+.045*std::sin(Phase*531.);
            break;
        case Propulsion:
            Amplitude=.29*std::sin(Phase*48.)+.16*std::sin(Phase*96.+.32*std::sin(Phase*4.))
                +.085*std::sin(Phase*192.)+.46*(Low-Slow);
            break;
        default: break;
        }
        (*Samples)[I]=int16(FMath::Clamp(Amplitude,-1.,1.)*31000.);
    }
    // Join the noise tails smoothly while keeping the fan blade frequencies periodic.
    constexpr int Splice=120;
    for(int I=0;I<Splice;++I)
    {
        const double Weight=(I+1.)/Splice;
        (*Samples)[BedSampleCount-Splice+I]=FMath::RoundToInt(FMath::Lerp(double((*Samples)[BedSampleCount-Splice+I]),
            double((*Samples)[0]),Weight));
    }
    return Samples;
}
}

void ASurveyPawn::StartEnvironmentAudio()
{
    if (!GetWorld() || !GetWorld()->AllowAudioPlayback() || GetNetMode()==NM_DedicatedServer) return;
    for (int I=0;I<Beds;++I)
    {
        auto* Source=NewObject<UAudioComponent>(this);
        Source->bAutoActivate=false;
        Source->bAllowSpatialization=false;
        Source->SetupAttachment(RootComponent);
        Source->RegisterComponent();
        auto* Wave=NewObject<USoundWaveProcedural>(Source);
        Wave->SetSampleRate(BedSampleRate);
        Wave->NumChannels=1; Wave->Duration=INDEFINITELY_LOOPING_DURATION; Wave->bLooping=true;
        Wave->VirtualizationMode=EVirtualizationMode::PlayWhenSilent;
        const auto Samples=MakeBed(EBed(I));
        auto Refill=[Samples](USoundWaveProcedural* Sound,int32)
        {
            Sound->QueueAudio(reinterpret_cast<const uint8*>(Samples->GetData()),Samples->Num()*sizeof(int16));
        };
        Refill(Wave,0);
        Wave->OnSoundWaveProceduralUnderflow.BindLambda(Refill);
        Source->SetSound(Wave);
        Source->SetVolumeMultiplier(.0001f);
        Source->Play();
        EnvironmentAudio.Add(Source);
    }
}

void ASurveyPawn::MixEnvironmentAudio(double Dt)
{
    if (EnvironmentAudio.Num()!=Beds) return;
    double Gain[Beds]={};
    if (Station.OnFoot())
    {
        const bool CabinSide=Station.Access==EStationAccess::OuterLock || Station.Access==EStationAccess::ReturnLock;
        Gain[CabinFans]=CabinSide?.095:0.;
        Gain[HabitatVent]=CabinSide?.045:.21;
        if (Station.Cycling())
        {
            const double Target=Station.Access==EStationAccess::CyclingIn?SurveyOrbit::InteriorPressurePa:SurveyOrbit::CabinPressurePa;
            const double Opening=FMath::Abs(Station.LockPressurePa()-Target)/(SurveyOrbit::CabinPressurePa-SurveyOrbit::InteriorPressurePa);
            Gain[LockRegulator]=.07+.76*FMath::Sqrt(Opening);
        }
    }
    else if (bFlying)
    {
        const bool Exterior=PilotLog.bChase;
        Gain[CabinFans]=Exterior?0.:SystemFlight.Drive==ESurveyDrive::Cruise?.33:.22;
        const double Power=SystemFlight.Drive==ESurveyDrive::Cruise?.84:
            FMath::Max(Ship->Hardware.Exhaust,Ship->Hardware.LiftExhaust*.76);
        const auto Air=(!Station.Attached() && !SystemFlight.InTransfer())?WeatherHere():SurveyWeather::FReading{};
        const double Coupling=SurveyAtmosphere::SoundPressureGain(Air.DensityKgM3,
            SurveyAtmosphere::SoundSpeedMS(SurveyAtmosphere::GetPlanet(uint8(BodyFrame)),Air.AirK));
        const double Airspeed=(SystemFlight.VelocityMS-Air.Wind).Size();
        Gain[FieldWind]=FMath::SmoothStep(12.,270.,Airspeed)*Coupling*(Exterior?.72:.15);
        Gain[Propulsion]=(Exterior?Coupling:1.)*(.016+.68*Power);
        EnvironmentAudio[Propulsion]->SetPitchMultiplier(.68f+.73f*Power);
        if(Station.Access==EStationAccess::Berthed) Gain[HabitatVent]=.045;
    }
    else if (SurveySystem::IsLandable(BodyFrame))
    {
        const auto Air=WeatherHere();
        const double Coupling=SurveyAtmosphere::SoundPressureGain(Air.DensityKgM3,
            SurveyAtmosphere::SoundSpeedMS(SurveyAtmosphere::GetPlanet(uint8(BodyFrame)),Air.AirK));
        Gain[FieldWind]=(.09+.035*FMath::Min(Air.Wind.Size(),12.))*Coupling;
        if (auto* District=CurrentDistrict())
        {
            const FVector Position=District->RoadPosition(GetActorLocation());
            const bool Enclosed=Position.X>58. && Position.X<72. && FMath::Abs(Position.Y)<7.6 && Position.Z<4.6;
            if (Enclosed) Gain[FieldWind]*=.18;
            if (BodyFrame==ESurveyBody::Ferrum)
            {
                const double Grains=MineDust.Extinction(Position.X,Position.Y,Position.Z);
                Gain[FieldWind]+=.23*FMath::Clamp(Grains/.25,0.,1.);
                if (MineDust.InGallery(Position.X,Position.Y,Position.Z)) Gain[FieldWind]*=.24;
            }
        }
        if (bRiding) Gain[FieldWind]*=.15;
    }
    if(!bFlying && Crew.Place==ECrewPlace::Cabin)
    {
        const double Gap=FMath::SmoothStep(.23,1.,Crew.Hatch);
        Gain[FieldWind]*=.05+.60*Gap;
        Gain[CabinFans]=.17+.05*(1.-Gap);
    }
    if(Crew.Place==ECrewPlace::Gangway) Gain[HabitatVent]=.15;
    for (int I=0;I<Beds;++I)
    {
        const float Current=EnvironmentAudio[I]->VolumeMultiplier;
        const float Next=FMath::Lerp(double(Current),Gain[I],-std::expm1(-FMath::Min(.5,Dt)*4.));
        if (FMath::Abs(Next-Current)>.00002f) EnvironmentAudio[I]->SetVolumeMultiplier(Next);
    }
}
