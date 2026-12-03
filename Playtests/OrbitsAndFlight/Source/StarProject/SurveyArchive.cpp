#include "SurveyMode.h"
#include "FieldReportView.h"
#include "Components/AudioComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundWave.h"

bool ASurveyPawn::CanSubmitAtlas() const
{
    if (!Station.AtArchive() || !QuarryCommission.IsFiled()) return false;
    for (const auto Body : {ESurveyBody::Ferrum,ESurveyBody::Rime,ESurveyBody::Cinder})
    {
        const auto* Report=Investigation(Body);
        if (!Report || !Report->IsFiled()) return false;
    }
    return true;
}

void ASurveyPawn::SubmitAtlas()
{
    if (bAtlasSubmitted || !CanSubmitAtlas()) return;
    bAtlasSubmitted=true;
    bArchivistSpeaking=true;
    if (bCheckpointEnabled && !WriteCheckpoint())
    {
        bAtlasSubmitted=false;
        bArchivistSpeaking=false;
        return;
    }
    OpenAtlasReceipt(true);
}

void ASurveyPawn::OpenAtlasReceipt(bool bSpeak)
{
    if (!bAtlasSubmitted || !Station.AtArchive()) return;
    ShowFieldPanel(MakeAtlasReceipt(FSimpleDelegate::CreateWeakLambda(this,[this]{LeaveAtlasReceipt();})));
    if (!bSpeak) return;
    if (ArchivistVoice) ArchivistVoice->Stop();
    if(auto* Speech=LoadObject<USoundWave>(nullptr,TEXT("/Game/Survey/StationArt/ArchiveNarration.ArchiveNarration")))
        ArchivistVoice=UGameplayStatics::SpawnSound2D(this,Speech,.82f*VoiceLevel);
}

void ASurveyPawn::LeaveAtlasReceipt()
{
    if (ArchivistVoice) {ArchivistVoice->Stop(); ArchivistVoice=nullptr;}
    bArchivistSpeaking=false;
    CloseNavigation();
    if (bCheckpointEnabled) WriteCheckpoint();
}
