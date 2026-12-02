#include "DistrictSound.h"
#include "Components/AudioComponent.h"
#include "Sound/SoundWaveProcedural.h"

namespace
{
constexpr int32 Rate=24000,Seconds=6;

TSharedRef<TArray<int16>,ESPMode::ThreadSafe> MachineCycle(ESurveyBody Body)
{
    auto Samples=MakeShared<TArray<int16>,ESPMode::ThreadSafe>();
    Samples->SetNumUninitialized(Rate*Seconds);
    FRandomStream Noise(43967+701*uint8(Body));
    double Fast=0.,Slow=0.;
    for(int32 I=0; I<Samples->Num(); ++I)
    {
        const double T=double(I)/Rate,Phase=2.*PI*T;
        const double White=Noise.FRandRange(-1.f,1.f);
        Fast+=.31*(White-Fast);
        Slow+=.035*(Fast-Slow);
        double Signal=0.;
        switch(Body)
        {
        case ESurveyBody::Meridian:
        {
            const double Joint=FMath::Fmod(T,.5);
            const double Taps=FMath::Exp(-43.*Joint)+.52*FMath::Exp(-57.*FMath::Fmod(Joint+.415,.5));
            Signal=.12*FMath::Sin(Phase*94.)+.045*FMath::Sin(Phase*188.)+Taps*(.28*Fast+.17*FMath::Sin(Phase*511.));
            break;
        }
        case ESurveyBody::Ferrum:
        {
            const double Stroke=FMath::Fmod(T,.75);
            const double Jaw=FMath::Exp(-25.*Stroke);
            Signal=.065*FMath::Sin(Phase*60.)+.08*FMath::Sin(Phase*120.)+
                Jaw*(.55*Fast+.27*FMath::Sin(Phase*197.)+.16*FMath::Sin(Phase*431.));
            break;
        }
        case ESurveyBody::Rime:
        {
            const double Valve=FMath::Pow(.5+.5*FMath::Sin(Phase/3.),3.);
            Signal=(.12+.78*Valve)*(Fast-Slow)+.085*FMath::Sin(Phase*133.)*(.7+.3*FMath::Cos(Phase*4.));
            break;
        }
        case ESurveyBody::Cinder:
        {
            const double Draught=.60+.31*FMath::Sin(Phase*4./3.)+.09*FMath::Sin(Phase*3.);
            Signal=Draught*(.24*FMath::Sin(Phase*48.)+.12*FMath::Sin(Phase*96.)+.68*Slow)+.065*Fast;
            break;
        }
        default: break;
        }
        const double Fade=FMath::Clamp(FMath::Min(T,double(Seconds)-T)*140.,0.,1.);
        (*Samples)[I]=int16(32760.*FMath::Clamp(Signal*Fade,-1.,1.));
    }
    return Samples;
}
}

void SurveySound::StartDistrictSource(UAudioComponent& Source,ESurveyBody Body)
{
    USoundWaveProcedural* Wave=NewObject<USoundWaveProcedural>(&Source);
    Wave->SetSampleRate(Rate);
    Wave->NumChannels=1;
    Wave->Duration=INDEFINITELY_LOOPING_DURATION;
    Wave->bLooping=true;
    Wave->VirtualizationMode=EVirtualizationMode::Restart;
    const auto Samples=MachineCycle(Body);
    const auto Queue=[Samples](USoundWaveProcedural* Sound,int32)
    {
        Sound->QueueAudio(reinterpret_cast<const uint8*>(Samples->GetData()),Samples->Num()*sizeof(int16));
    };
    Queue(Wave,0);
    Wave->OnSoundWaveProceduralUnderflow.BindLambda(Queue);
    Source.bAllowSpatialization=true;
    Source.bOverrideAttenuation=true;
    Source.AttenuationOverrides.bAttenuate=true;
    Source.AttenuationOverrides.bSpatialize=true;
    Source.AttenuationOverrides.AttenuationShapeExtents=FVector(450.);
    Source.AttenuationOverrides.FalloffDistance=10500.f;
    Source.SetVolumeMultiplier(Body==ESurveyBody::Meridian?.12f:.68f);
    Source.SetSound(Wave);
    Source.Play();
}
