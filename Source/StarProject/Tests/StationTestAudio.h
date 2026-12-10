#pragma once
#include "Audio.h"
#include "AudioDeviceManager.h"
#include "AudioMixerDevice.h"
#include "AudioMixerSubmix.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"

// Capture the game's own hardware-clocked master bus. The offscreen viewport
// shares this wall clock, including long frames during lift transitions.
struct FStationTestAudio
{
    Audio::FMixerDevice* Mixer = nullptr;
    TSharedPtr<Audio::FMixerSubmix, ESPMode::ThreadSafe> Master;
    float PreviousBackground = 0.f;
    float PreviousVolume = 1.f;
    double StartTime = 0.;

    bool Start(UObject* WorldContext, float ExpectedSeconds)
    {
        Mixer = FAudioDeviceManager::GetAudioMixerDeviceFromWorldContext(WorldContext);
        if (!Mixer || Mixer->IsNonRealtime()) return false;
        Master = Mixer->GetMasterSubmix().Pin();
        if (!Master) return false;
        PreviousBackground = FApp::GetUnfocusedVolumeMultiplier();
        PreviousVolume = FApp::GetVolumeMultiplier();
        FApp::SetUnfocusedVolumeMultiplier(1.f);
        FApp::SetVolumeMultiplier(1.f);
        StartTime = FPlatformTime::Seconds();
        Master->OnStartRecordingOutput(ExpectedSeconds);
        return true;
    }

    double Elapsed() const { return FPlatformTime::Seconds() - StartTime; }

    void Finish(const FString& Path, FAutomationTestBase& Test)
    {
        if (!Master) { Test.AddError(TEXT("Game master mix unavailable")); return; }
        const double Duration = Elapsed();
        float Channels = 0.f, Rate = 0.f;
        const auto& Samples = Master->OnStopRecordingOutput(Channels, Rate);
        FApp::SetUnfocusedVolumeMultiplier(PreviousBackground);
        FApp::SetVolumeMultiplier(PreviousVolume);
        TArray<int16> PCM;
        PCM.SetNumUninitialized(Samples.Num());
        float Peak = 0.f;
        for (int I = 0; I < Samples.Num(); ++I) {
            Peak = FMath::Max(Peak, FMath::Abs(Samples[I]));
            PCM[I] = int16(FMath::RoundToInt(FMath::Clamp(Samples[I], -1.f, 1.f) * 32767.f));
        }
        const double Recorded = Samples.Num() / FMath::Max(1., double(Rate) * Channels);
        Test.AddInfo(FString::Printf(TEXT("Recorded master mix %.3f s for %.3f s of wall time, %d channels at %.0f Hz, peak %.5f"),
            Recorded, Duration, int(Channels), Rate, Peak));
        Test.TestTrue(TEXT("Master mix has audible samples and stays synchronized to the viewport"),
            Peak > .0005f && FMath::Abs(Duration - Recorded) < .18);
        if (PCM.Num() && Channels > 0 && Rate > 0) {
            TArray<uint8> RIFF;
            SerializeWaveFile(RIFF, reinterpret_cast<const uint8*>(PCM.GetData()), PCM.Num() * sizeof(int16), int(Channels), int(Rate));
            Test.TestTrue(TEXT("Wrote actual game audio"), FFileHelper::SaveArrayToFile(RIFF, *Path));
        }
    }
};
