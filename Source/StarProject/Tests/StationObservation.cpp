#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "../SurveyOrbitalStation.h"
#include "../SurveyWorld.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "DynamicRHI.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "GameFramework/HUD.h"
#include "HAL/FileManager.h"
#include "ImageUtils.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "../MeridianStationMesh.h"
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
constexpr int LegFrames=72, Half=5*LegFrames, Frames=Half*2;
struct FShot { FVector Eye, Aim; };
const TCHAR* Legs[]={TEXT("backlight"),TEXT("oblique"),TEXT("rim"),TEXT("strafe"),TEXT("joint")};

class FStationRun : public IAutomationLatentCommand
{
    FAutomationTestBase& Test;
    ASurveyOrbitalStation& Station;
    APlayerController& PC;
    ACameraActor* Camera;
    AActor* SavedView;
    bool ShowHUD, Study;
    FString Dir, CSV;
    int Frame=-45, Pass=0, FilmIndex=0;
    double Last=0.,VRAM=-1.;
    FShot Knots[6];
    TArray<UProceduralMeshComponent*> Parts;
    TArray<TArray<TStrongObjectPtr<UMaterialInterface>>> Materials;
    FDelegateHandle CaptureHandle;
#if PLATFORM_WINDOWS
    IDXGIAdapter3* Adapter=nullptr;
#endif
    void SampleMemory()
    {
#if PLATFORM_WINDOWS
        DXGI_QUERY_VIDEO_MEMORY_INFO Info{};
        if(Adapter && SUCCEEDED(Adapter->QueryVideoMemoryInfo(0,DXGI_MEMORY_SEGMENT_GROUP_LOCAL,&Info)))
            VRAM=Info.CurrentUsage/1048576.;
#endif
    }
    void SetView(int Index)
    {
        const int T=FMath::Min(Index,Frames-Index);
        const int Leg=FMath::Min(T/LegFrames,4);
        const double A=(T-Leg*LegFrames)/double(LegFrames);
        const FVector Eye=FMath::Lerp(Knots[Leg].Eye,Knots[Leg+1].Eye,A);
        const FVector Aim=FMath::Lerp(Knots[Leg].Aim,Knots[Leg+1].Aim,A);
        Camera->GetRootComponent()->SetRelativeLocationAndRotation(Eye*100.,FRotationMatrix::MakeFromXZ(Aim-Eye,FVector::ZAxisVector).Rotator());
    }
    void SaveFilm(int32 W,int32 H,const TArray<FColor>& Pixels)
    {
        const FString Path=Dir/FString::Printf(TEXT("film/%04d.jpg"),FilmIndex++);
        if(!FImageUtils::SaveImageByExtension(*Path,FImageView(Pixels.GetData(),W,H),95))
            Test.AddError(TEXT("Could not write route frame"));
    }
public:
    FStationRun(FAutomationTestBase& InTest,ASurveyOrbitalStation& S,APlayerController& Controller)
        : Test(InTest),Station(S),PC(Controller)
    {
        Study=FParse::Param(FCommandLine::Get(),TEXT("StationStudy"));
        Dir=FPaths::ProjectSavedDir()/TEXT("StationRoute");
        FParse::Value(FCommandLine::Get(),TEXT("StationOutput="),Dir);
        IFileManager::Get().MakeDirectory(*(Dir/TEXT("film")),true);
        Parts={CastChecked<UProceduralMeshComponent>(Station.GetRootComponent()),Station.RotorMesh()};
        for(auto* Part:Parts) {
            auto& Slots=Materials.AddDefaulted_GetRef();
            for(int I=0;I<Part->GetNumSections();++I) Slots.Emplace(Part->GetMaterial(I));
        }
        SavedView=PC.GetViewTarget(); ShowHUD=PC.GetHUD()->bShowHUD; PC.GetHUD()->bShowHUD=false;
        Camera=PC.GetWorld()->SpawnActor<ACameraActor>();
        Camera->GetCameraComponent()->SetFieldOfView(66);
        Camera->GetCameraComponent()->bConstrainAspectRatio=false;
        Camera->AttachToActor(&Station,FAttachmentTransformRules::KeepRelativeTransform);
        const FVector Sun=Station.GetActorTransform().InverseTransformPosition(ASurveyStar::InitialPosition()).GetSafeNormal();
        Knots[0]={-Sun*17000.,{0,0,0}};
        Knots[1]={-Sun*12500.,{0,0,0}};
        Knots[2]={{-2850,2850,2050},{0,650,100}};
        Knots[3]={{-405,1640,1280},{0,1620,1040}};
        Knots[4]={{-405,1640,-1280},{0,1620,-1040}};
        Knots[5]={{-124,841,63},{0,854,2}};
        SetView(0); PC.SetViewTarget(Camera);
#if PLATFORM_WINDOWS
        if(FString(GDynamicRHI->GetName())==TEXT("D3D12")){
            auto* Device=static_cast<ID3D12Device*>(GDynamicRHI->RHIGetNativeDevice());
            IDXGIFactory4* Factory=nullptr;
            if(Device && SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&Factory)))) {
                Factory->EnumAdapterByLuid(Device->GetAdapterLuid(),IID_PPV_ARGS(&Adapter)); Factory->Release();
            }
        }
#endif
        CSV=TEXT("pass,frame,leg,wall_ms,gpu_ms,game_ms,render_ms,draws,primitives,local_mib,visible_detail_mask,partial_detail_mask\n");
        for(int I=0;I<6;++I) Test.AddInfo(FString::Printf(TEXT("Route knot %d eye %s aim %s (m)"),I,*Knots[I].Eye.ToString(),*Knots[I].Aim.ToString()));
        Test.AddInfo(FString::Printf(TEXT("Viewport %s GPU %s FOV 66"),*GEngine->GameViewport->Viewport->GetSizeXY().ToString(),*GRHIAdapterName));
        for(const TCHAR* Name : {TEXT("r.ScreenPercentage"),TEXT("r.AntiAliasingMethod"),TEXT("r.DynamicRes.OperationMode"),TEXT("r.VSync"),TEXT("t.MaxFPS"),TEXT("sg.ShadowQuality"),TEXT("sg.EffectsQuality")})
            Test.AddInfo(FString::Printf(TEXT("%s = %.1f"),Name,IConsoleManager::Get().FindConsoleVariable(Name)->GetFloat()));
    }
    bool Update() override
    {
        const double Now=FPlatformTime::Seconds();
        if(Frame>=0 && Frame<Frames && Pass<6 && Study) {
            const int Leg=FMath::Min(FMath::Min(Frame,Frames-Frame)/LegFrames,4);
            if(Frame%12==0) SampleMemory();
            uint32 Visible=0,Partial=0;
            for(auto* Hull:Parts) for(int I=MeridianStation::FirstDetailSection; I<Hull->GetNumSections(); ++I) {
                const auto* Sec=Hull->GetProcMeshSection(I);
                if(Sec->ProcVertexBuffer.IsEmpty() || !Sec->bSectionVisible) continue;
                const uint32 Bit=1u<<(I-MeridianStation::FirstDetailSection);
                Visible|=Bit;
                if(auto* M=Cast<UMaterialInstanceDynamic>(Hull->GetMaterial(I))) {
                    const float A=M->K2_GetScalarParameterValue(TEXT("Collapse"));
                    if(A>0.f && A<1.f) Partial|=Bit;
                }
            }
            CSV+=FString::Printf(TEXT("%d,%d,%s,%.4f,%.4f,%.4f,%.4f,%d,%d,%.2f,%u,%u\n"),
                Pass,Frame,Legs[Leg],(Now-Last)*1000.,FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles()),
                FPlatformTime::ToMilliseconds(GGameThreadTime),FPlatformTime::ToMilliseconds(GRenderThreadTime),
                GNumDrawCallsRHI[0],GNumPrimitivesDrawnRHI[0],VRAM,Visible,Partial);
        }
        Last=Now;
        if(++Frame<0) return false;
        if(Frame<Frames){
            SetView(Frame);
            if(Pass==6 && Frame%2==0) FScreenshotRequest::RequestScreenshot(false);
            return false;
        }
        if(Study && ++Pass<=6){
            Station.SetActorHiddenInGame(Pass==4);
            for(int P=0;P<Parts.Num();++P) for(int I=0;I<Materials[P].Num();++I)
                Parts[P]->SetMaterial(I,Pass==5?UMaterial::GetDefaultMaterial(MD_Surface):Materials[P][I].Get());
            if(Pass==6)
                CaptureHandle=UGameViewportClient::OnScreenshotCaptured().AddRaw(this,&FStationRun::SaveFilm);
            Frame=-45; SetView(0); return false;
        }
        if(CaptureHandle.IsValid()) UGameViewportClient::OnScreenshotCaptured().Remove(CaptureHandle);
        if(Study){
            Test.TestEqual(TEXT("Complete continuous route capture"),FilmIndex,Frames/2);
            Test.TestTrue(TEXT("Per-frame timing CSV"),FFileHelper::SaveStringToFile(CSV,*(Dir/TEXT("frames.csv"))));
        }
        PC.SetViewTarget(SavedView); PC.GetHUD()->bShowHUD=ShowHUD; Camera->Destroy();
#if PLATFORM_WINDOWS
        if(Adapter) Adapter->Release();
#endif
        return true;
    }
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStationObservation,"StarProject.Orbit.ObservationRoute",
    EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FStationObservation::RunTest(const FString&)
{
    UWorld* World=GEngine->GameViewport?GEngine->GameViewport->GetWorld():nullptr;
    if(!World) return false;
    TActorIterator<ASurveyOrbitalStation> Station(World);
    if(!Station) { AddError(TEXT("Station missing")); return false; }
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FStationRun>(*this,**Station,*World->GetFirstPlayerController()));
    return true;
}
#endif

