#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "../MeridianHabitat.h"
#include "../SurveyOrbitalStation.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "DynamicRHI.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "GameFramework/HUD.h"
#include "ImageUtils.h"
#include "Misc/FileHelper.h"
#include "ProceduralMeshComponent.h"
#include "RenderTimer.h"
#include "RHIStats.h"
#include "UnrealClient.h"
#if PLATFORM_WINDOWS
#include "Windows/AllowWindowsPlatformTypes.h"
#include <dxgi1_4.h>
#include <d3d12.h>
#include "Windows/HideWindowsPlatformTypes.h"
#endif

namespace
{
struct FSurveyView { const TCHAR* Name; double Azimuth; FVector Eye,Target; };
const FSurveyView ResidenceViews[]={
    {TEXT("quarters"),0.,{93.4,7.2,1.72},{86.3,11.1,1.65}},
    {TEXT("mess"),183.,{-93.8,-4.8,1.72},{-87.5,.5,1.0}},
    {TEXT("concourse"),180.,{62.,-3.5,1.72},{-14.,1.,2.35}},
    {TEXT("open-deck"),42.,{5.,-9.,1.72},{-3.,38.,3.}},
    {TEXT("window-lounge"),-3.,{94.4,2.5,1.72},{100.,-1.2,2.05}},
    {TEXT("dense-berths"),0.,{92.,22.,1.72},{86.6,8.,1.45}},
    {TEXT("main-dining"),180.,{93.,17.5,1.72},{86.8,4.8,1.48}},
    {TEXT("oblique-windows"),3.,{94.8,3.2,1.75},{105.2,-33.,5.35}}
};
const FSurveyView CityViews[]={
    {TEXT("central-station"),-1000.,{424.4,44.2,91.775},{445.,51.,97.}},
    {TEXT("window-park"),1.2,{93.,-2.,1.75},{106.,17.,2.2}},
    {TEXT("night-market"),183.,{94.,-27.,1.75},{91.,9.,3.1}},
    {TEXT("assembly-yard"),184.5,{113.,-34.,1.85},{191.,5.,7.5}}
};
class FHabitatSurveyRun final : public IAutomationLatentCommand
{
    FAutomationTestBase& Test;
    ASurveyOrbitalStation& Station;
    APlayerController& PC;
    ACameraActor* Camera;
    AActor* Previous;
    bool HUD,Received=false;
    TConstArrayView<FSurveyView> Views;
    FDelegateHandle Hook;
    FString Dir,CSV=TEXT("view,frame,wall_ms,gpu_ms,draws,triangles,local_mib\n");
    int View=0,Frame=-90;
    double Last=0.;
#if PLATFORM_WINDOWS
    IDXGIAdapter3* Adapter=nullptr;
#endif
    void SetView() {
        const auto& V=Views[View];
        const auto Aim=FRotationMatrix::MakeFromXZ(V.Target-V.Eye,FVector::ZAxisVector).ToQuat();
        const bool Fixed=V.Azimuth < -900.;
        Camera->AttachToComponent(Station.ResidenceParent(Fixed?0:1),FAttachmentTransformRules::KeepRelativeTransform);
        Camera->GetRootComponent()->SetRelativeTransform(FTransform(Aim,V.Eye*100.)*(Fixed?FTransform::Identity:MeridianHabitat::DeckFrame(0.,V.Azimuth)));
        Test.AddInfo(FString::Printf(TEXT("%s angle %.2f eye %s target %s; metres, deck-local"),V.Name,V.Azimuth,*V.Eye.ToString(),*V.Target.ToString()));
    }
    void Save(int32 W,int32 H,const TArray<FColor>& Pixels) {
        Received=FImageUtils::SaveImageByExtension(*(Dir/(FString(Views[View].Name)+TEXT(".jpg"))),FImageView(Pixels.GetData(),W,H),96);
    }
public:
    FHabitatSurveyRun(FAutomationTestBase& T,ASurveyOrbitalStation& S,APlayerController& P,TConstArrayView<FSurveyView> InViews)
        :Test(T),Station(S),PC(P),Previous(P.GetViewTarget()),HUD(P.GetHUD()->bShowHUD),Views(InViews) {
        Dir=FPaths::ProjectSavedDir()/TEXT("HabitatSurvey");
        FParse::Value(FCommandLine::Get(),TEXT("HabitatOutput="),Dir); IFileManager::Get().MakeDirectory(*Dir,true);
        Camera=S.GetWorld()->SpawnActor<ACameraActor>();Camera->AttachToComponent(S.RotorMesh(),FAttachmentTransformRules::KeepRelativeTransform);
        Camera->GetCameraComponent()->SetFieldOfView(81.f);Camera->GetCameraComponent()->bConstrainAspectRatio=false;
        // Match the exterior and the lighting direction across different builds and resolutions.
        S.Tick(float(FMath::Fmod(S.SpinRadians()+2.*UE_DOUBLE_PI+.70,2.*UE_DOUBLE_PI)/MeridianHabitat::Rate()));
        SetView(); PC.SetViewTarget(Camera);PC.GetHUD()->bShowHUD=false;
        Hook=UGameViewportClient::OnScreenshotCaptured().AddRaw(this,&FHabitatSurveyRun::Save);
#if PLATFORM_WINDOWS
        if(FString(GDynamicRHI->GetName())==TEXT("D3D12")) {
            auto* Device=static_cast<ID3D12Device*>(GDynamicRHI->RHIGetNativeDevice());
            IDXGIFactory4* Factory=nullptr;
            if(Device && SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&Factory)))) {
                Factory->EnumAdapterByLuid(Device->GetAdapterLuid(),IID_PPV_ARGS(&Adapter));Factory->Release();
            }
        }
#endif
        Test.AddInfo(FString::Printf(TEXT("Viewport %s, %s, FOV 81"),*GEngine->GameViewport->Viewport->GetSizeXY().ToString(),*GRHIAdapterName));
        for(const TCHAR* Name:{TEXT("r.ScreenPercentage"),TEXT("r.AntiAliasingMethod"),TEXT("r.DynamicRes.OperationMode"),TEXT("r.VSync"),TEXT("t.MaxFPS"),TEXT("sg.ShadowQuality"),TEXT("sg.TextureQuality"),TEXT("sg.EffectsQuality"),TEXT("sg.PostProcessQuality")})
            Test.AddInfo(FString::Printf(TEXT("%s %.1f"),Name,IConsoleManager::Get().FindConsoleVariable(Name)->GetFloat()));
    }
    ~FHabitatSurveyRun() {
        UGameViewportClient::OnScreenshotCaptured().Remove(Hook);PC.SetViewTarget(Previous);PC.GetHUD()->bShowHUD=HUD;Camera->Destroy();
#if PLATFORM_WINDOWS
        if(Adapter) Adapter->Release();
#endif
    }
    bool Update() override {
        const double Now=FPlatformTime::Seconds();const double Ms=(Now-Last)*1000.;Last=Now;
        if(Frame>=0 && Frame<240) {
            double Memory=-1.;
#if PLATFORM_WINDOWS
            DXGI_QUERY_VIDEO_MEMORY_INFO Info{};
            if(Adapter && SUCCEEDED(Adapter->QueryVideoMemoryInfo(0,DXGI_MEMORY_SEGMENT_GROUP_LOCAL,&Info))) Memory=Info.CurrentUsage/1048576.;
#endif
            CSV+=FString::Printf(TEXT("%s,%d,%.4f,%.4f,%d,%d,%.2f\n"),Views[View].Name,Frame,Ms,
                FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles()),GNumDrawCallsRHI[0],GNumPrimitivesDrawnRHI[0],Memory);
        }
        if(Frame==240) FScreenshotRequest::RequestScreenshot(false);
        if(Frame>240 && (Received || Frame>300)) {
            Test.TestTrue(TEXT("Fixed view reached the viewport"),Received);
            if(++View==Views.Num()) {
                Test.TestTrue(TEXT("Saved frame timings"),FFileHelper::SaveStringToFile(CSV,*(Dir/TEXT("frames.csv"))));return true;
            }
            Frame=-91;Received=false;SetView();
        }
        ++Frame;return false;
    }
};
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHabitatSurvey,"StarProject.Orbit.HabitatSurvey",EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FHabitatSurvey::RunTest(const FString&) {
    auto* W=GEngine->GameViewport->GetWorld();TActorIterator<ASurveyOrbitalStation> S(W);
    if(!S || !W->GetFirstPlayerController()) return false;
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FHabitatSurveyRun>(*this,**S,*W->GetFirstPlayerController(),MakeArrayView(ResidenceViews)));return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStationCitySurvey,"StarProject.Orbit.StationCitySurvey",EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FStationCitySurvey::RunTest(const FString&) {
    auto* W=GEngine->GameViewport->GetWorld();TActorIterator<ASurveyOrbitalStation> S(W);
    if(!S || !W->GetFirstPlayerController())return false;
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FHabitatSurveyRun>(*this,**S,*W->GetFirstPlayerController(),MakeArrayView(CityViews)));return true;
}
#endif
