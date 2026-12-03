#include "CrewFoley.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundWave.h"

void CrewFoley::Play(UObject* Context,ECue Cue,double Level,double Pitch)
{
    const TCHAR* Names[]={TEXT("BootSoil"),TEXT("BootPaving"),TEXT("BootDeck"),TEXT("PressureLatch"),TEXT("HatchSeal"),TEXT("SeatHarness")};
    const FString Path=FString(TEXT("/Game/Survey/CrewAudio/"))+Names[Cue];
    if(auto* Sound=LoadObject<USoundWave>(nullptr,*Path))
        UGameplayStatics::PlaySound2D(Context,Sound,float(FMath::Clamp(Level,0.,1.)),float(Pitch));
}

