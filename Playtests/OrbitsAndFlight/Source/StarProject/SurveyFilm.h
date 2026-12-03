#pragma once
#include "CoreMinimal.h"
#if !UE_BUILD_SHIPPING
#include "Tasks/Task.h"

class ASurveyPawn;
class FFrameGrabber;
class UGameViewportClient;

class FSurveyFilm
{
public:
    static TSharedPtr<FSurveyFilm> Start(ASurveyPawn& Pilot);
    ~FSurveyFilm();
    void Stop();

private:
    void OnDraw();
    void WriteAvailableFrames();
    FString ReadFrame(int32 Number,double Clock,double FrameMS) const;
    TWeakObjectPtr<ASurveyPawn> Pilot;
    TWeakObjectPtr<UGameViewportClient> Viewport;
    TUniquePtr<FFrameGrabber> Grabber;
    TUniquePtr<FArchive> Telemetry;
    TArray<UE::Tasks::FTask> Writes;
    FString Directory;
    int32 Next=0;
    bool bPrimeReadback=true;
    double StartTime=0.,Previous=0.;
    FDelegateHandle Delegate;
};
#endif
