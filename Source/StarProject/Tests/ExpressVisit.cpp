#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "../SurveyMode.h"
#include "../SurveyPort.h"
#include "../SurveySettlement.h"
#include "EngineUtils.h"
#include "Engine/GameViewportClient.h"
#include "Framework/Application/SlateApplication.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/SViewport.h"
#include "InputKeyEventArgs.h"
#include "Misc/FileHelper.h"
#include "ImageUtils.h"
#include "Async/Async.h"
#include "UnrealClient.h"
#include "DynamicRHI.h"
#include "RenderTimer.h"
#if PLATFORM_WINDOWS
#include "Windows/AllowWindowsPlatformTypes.h"
#include <dxgi1_4.h>
#include <d3d12.h>
#include "Windows/HideWindowsPlatformTypes.h"
#endif

namespace
{
enum class EVisit { Ride, Walk, Look, Open, Select, Lift, Dispatch, Journal };
struct FVisitStep { EVisit Action; const TCHAR* Name; FVector At; };

// A separate, capture-free performance pass. Both runs start on the same
// walking surface, settle visibility, then advance with the pawn's normal W input.
class FCityFrameSample final : public IAutomationLatentCommand
{
public:
    FCityFrameSample(ASurveyPawn* InPawn,ASurveyPort* InPort,FString Output,FAutomationTestBase* InTest)
        : Pawn(InPawn),Port(InPort),File(MoveTemp(Output)),Test(InTest) {}
    bool Update() override
    {
        const double Now=FPlatformTime::Seconds();
        auto* PC=CastChecked<APlayerController>(Pawn->GetController());
        if(!Start){
            const FVector P=Port->TradeHallLocal()+FVector(1.8,Stage==0?-340.:-232.,1.75);
            Pawn->TeleportDeveloper(Port->GetActorTransform().TransformPosition(P*100.),
                Port->GetActorTransform().GetUnitAxis(EAxis::Y));
            Start=Now;
            return false;
        }
        if(Now-Start<4.)return false;
        if(!StartedWalk){
            PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::W,IE_Pressed,1.f));
            Initial=Pawn->GetActorLocation();
            StartedWalk=true;
        }else{
            Data+=FString::Printf(TEXT("%s,%.6f,%.4f\n"),Stage==0?TEXT("GlassBridge"):TEXT("DomeThreshold"),
                Now-Start-4.,FApp::GetDeltaTime()*1000.);
        }
        if(Now-Start<13.)return false;
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::W,IE_Released,0.f));
        Test->TestTrue(TEXT("Measured walking segment covers at least forty metres"),
            FVector::Dist(Initial,Pawn->GetActorLocation())>4000.);
        Start=0.;StartedWalk=false;
        if(++Stage<2)return false;
        Test->TestTrue(TEXT("Wrote uncaptured frame sample"),FFileHelper::SaveStringToFile(Data,*File));
        return true;
    }
private:
    ASurveyPawn* Pawn; ASurveyPort* Port; FString File; FAutomationTestBase* Test;
    FString Data=TEXT("section,time,ms\n"); FVector Initial=FVector::ZeroVector;
    int Stage=0; double Start=0.; bool StartedWalk=false;
};

// Look up the visible labelled button in the same live Slate tree the player uses.
TSharedPtr<SButton> FindSkywalk(const TSharedRef<SWidget>& Widget,TSharedPtr<SButton> Button={})
{
    if(Widget->GetType()==FName("SButton"))Button=StaticCastSharedRef<SButton>(Widget);
    if(Button && Widget->GetType()==FName("STextBlock") &&
        StaticCastSharedRef<STextBlock>(Widget)->GetText().ToString()==TEXT("Trade skywalk"))return Button;
    FChildren* Children=Widget->GetChildren();
    for(int I=0;I<Children->Num();++I)
        if(auto Hit=FindSkywalk(Children->GetChildAt(I),Button))return Hit;
    return {};
}
class FExpressVisit final : public IAutomationLatentCommand
{
public:
    FExpressVisit(ASurveyPawn* Pilot,ASurveyPort* Station,FAutomationTestBase* Check,FString Output)
        : Pawn(Pilot),Port(Station),Test(Check),Dir(MoveTemp(Output))
    {
        PC=CastChecked<APlayerController>(Pawn->GetController());
        Basis=Port->GetActorTransform();
        const FVector H=Port->TradeHallLocal(),D=H+FVector(22,-38,0);
        const FVector R=Port->RailPoint(Port->Spans);
        const auto* Lobby=Port->Stops().FindByPredicate([](const FInteriorStop& Stop){return Stop.Label==TEXT("Civic station / lobby");});
        const FVector L=Lobby->Local,S=H-FVector(0,580,0);
        auto Walk=[&](const TCHAR* Tag,FVector P){Steps.Add({EVisit::Walk,Tag,P});};
        auto Look=[&](const TCHAR* Tag,FVector P){Steps.Add({EVisit::Look,Tag,P});};
        Steps.Add({EVisit::Ride,TEXT("01-Ride"),{}});
        Look(TEXT("02-Alight"),R+FVector(12,5.2,1.75));
        Look(TEXT("03-Portal"),R+FVector(0,29,5.8));
        Walk(TEXT("PlatformEdge"),R+FVector(2.1,26,0));
        Walk(TEXT("Gateway"),R+FVector(2.1,32,0));
        Walk(TEXT("04-Hub"),{R.X,49,L.Z});
        Look(TEXT("05-LiftApproach"),L+FVector(0,0,2.4));
        Walk(TEXT("Lobby"),{R.X+2,74,L.Z});
        Walk(TEXT("Reapproach"),L+FVector(4.,2.,0));
        Look(TEXT("06-TurnBack"),L+FVector(0,0,2.5));
        Walk(TEXT("Terminal"),L);
        Steps.Add({EVisit::Open,TEXT("07-LiftMenu"),{}});
        Steps.Add({EVisit::Select,TEXT("SelectSkywalk"),{}});
        Steps.Add({EVisit::Lift,TEXT("08-LiftArrival"),S});
        Look(TEXT("09-SkywalkDirection"),S+FVector(0,70,3));
        Walk(TEXT("CrossHub"),S+FVector(0,67,0));
        Walk(TEXT("GlassBridge"),H+FVector(2.45,-245,0));
        Look(TEXT("10-BridgeReturn"),S+FVector(0,70,3.));
        Look(TEXT("11-DomeEntrance"),H+FVector(0,-210,2.8));
        Walk(TEXT("DomeThreshold"),H+FVector(1.8,-206,0));
        Look(TEXT("12-FindDesk"),D+FVector(0,0,6));
        Walk(TEXT("MarketAisle"),D+FVector(2.,-10.,0));
        Walk(TEXT("Counter"),D+FVector(1.15,.0,0));
        Look(TEXT("13-Desk"),D+FVector(.5,2,1.6));
        Steps.Add({EVisit::Dispatch,TEXT("14-Dispatch"),{}});
        Steps.Add({EVisit::Journal,TEXT("15-Journal"),{}});
        IFileManager::Get().MakeDirectory(*Dir,true);
        // The only placement is before recording, at the airport boarding point.
        Pawn->TeleportDeveloper(Port->StationExit(false),Basis.GetUnitAxis(EAxis::X));
        Key(EKeys::T,true);
        PendingKey=EKeys::T;
        bRecord=!FParse::Param(FCommandLine::Get(),TEXT("SurfaceMetricsOnly"));
        if(bRecord) CaptureHandle=UGameViewportClient::OnScreenshotCaptured().AddRaw(this,&FExpressVisit::StoreFrame);
#if PLATFORM_WINDOWS
        if(FString(GDynamicRHI->GetName())==TEXT("D3D12")){
            auto* Device=static_cast<ID3D12Device*>(GDynamicRHI->RHIGetNativeDevice());
            IDXGIFactory4* Factory=nullptr;
            if(Device && SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&Factory)))){
                Factory->EnumAdapterByLuid(Device->GetAdapterLuid(),IID_PPV_ARGS(&Adapter));
                Factory->Release();
            }
        }
#endif
        Test->AddInfo(FString::Printf(TEXT("Route viewport %s adapter %s capture %d"),*GEngine->GameViewport->Viewport->GetSizeXY().ToString(),*GRHIAdapterName,bRecord));
        StepStart=FPlatformTime::Seconds();
    }
    bool Update() override
    {
        const double Now=FPlatformTime::Seconds(),Age=Now-StepStart;
        if(PendingKey.IsValid()){Key(PendingKey,false);PendingKey=FKey();}
        auto& Step=Steps[Index];
        if(!Start && Pawn->IsOnExpress())Start=Now;
        if(Start){
            if(Now-MemoryAt>=.20){
#if PLATFORM_WINDOWS
                DXGI_QUERY_VIDEO_MEMORY_INFO Info{};
                if(Adapter && SUCCEEDED(Adapter->QueryVideoMemoryInfo(0,DXGI_MEMORY_SEGMENT_GROUP_LOCAL,&Info))) LocalMiB=Info.CurrentUsage/1048576.;
#endif
                MemoryAt=Now;
            }
            Metrics+=FString::Printf(TEXT("%.5f,%s,%.4f,%llu,%.4f,%.2f\n"),Now-Start,Step.Name,FApp::GetDeltaTime()*1000.,GFrameCounter,FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles()),LocalMiB);
            if(bRecord && Now-LastFrame>=1./15.){
                FScreenshotRequest::RequestScreenshot(PC->bShowMouseCursor,true);
                LastFrame=Now;
            }
        }
        const FVector P=Pawn->GetActorLocation(),Up=P.GetSafeNormal();
        const FVector Delta=FVector::VectorPlaneProject(Basis.TransformPosition(Step.At*100.)-P,Up);
        bool Done=false;
        if(Step.Action==EVisit::Walk || Step.Action==EVisit::Look){
            const double Yaw=FMath::RadiansToDegrees(FMath::Atan2(Delta.Dot(Pawn->GetActorRightVector()),Delta.Dot(Pawn->GetActorForwardVector())));
            const double Mouse=FMath::Clamp(Yaw,-75.*FApp::GetDeltaTime(),75.*FApp::GetDeltaTime())/(.16*.07);
            PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::MouseX,IE_Axis,Mouse,1));
            const bool Move=Step.Action==EVisit::Walk && Delta.Size()>65. && FMath::Abs(Yaw)<24.;
            if(Move!=Walking){Key(EKeys::W,Move);Walking=Move;}
            Done=Step.Action==EVisit::Walk?Delta.Size()<=65.:FMath::Abs(Yaw)<3. && Age>3.;
        }else if(Step.Action==EVisit::Ride){
            Done=Start && !Pawn->IsOnExpress() && Port->NearbyStation(P)==1;
        }else if(Step.Action==EVisit::Open){
            if(!Pressed){Tap(EKeys::F);Pressed=true;}
            Done=Age>2. && PC->bShowMouseCursor;
        }else if(Step.Action==EVisit::Select){
            if(Age>1.5){
                auto Window=GEngine->GameViewport->GetWindow();
                if(auto Button=FindSkywalk(Window.ToSharedRef())){Button->SimulateClick();Done=true;}
            }
        }else if(Step.Action==EVisit::Lift){
            Done=FVector::Dist(P,Basis.TransformPosition((Step.At+FVector(0,0,1.75))*100.))<150. && Age>3.;
        }else if(Step.Action==EVisit::Dispatch){
            if(!Pressed){Tap(EKeys::F);Pressed=true;}
            Done=Age>2. && Pawn->TargetLabel(Pawn->Destination).Contains(TEXT("Quarry 04"));
            if(Done)Test->TestTrue(TEXT("Walking visitor receives exchange dispatch"),Pawn->Marks.ContainsByPredicate([](const FSurveyMark& M){return M.Source==TEXT("Exchange dispatch");}));
        }else{
            if(!Pressed){Tap(EKeys::N);Pressed=true;}
            Done=Age>3. && PC->bShowMouseCursor;
        }
        if(Done){
            UE_LOG(LogTemp,Display,TEXT("Arrival audit: %s"),Step.Name);
            Test->AddInfo(FString::Printf(TEXT("Reached %s at %.2f seconds"),Step.Name,Now-Start));
            if(++Index==Steps.Num())return Finish();
            StepStart=Now;Pressed=false;
        }else if(Age>(Step.Action==EVisit::Ride?150.:Step.Action==EVisit::Walk?90.:13.)){
            Test->AddError(FString::Printf(TEXT("Timed out at %s, local position %s, direction %s"),Step.Name,*(Basis.InverseTransformPosition(P)/100.).ToString(),*Basis.InverseTransformVector(Pawn->GetActorForwardVector()).ToString()));
            return Finish();
        }
        return false;
    }
private:
    FDelegateHandle CaptureHandle;
    void StoreFrame(int32 Width,int32 Height,const TArray<FColor>& Bitmap)
    {
        const double Now=FPlatformTime::Seconds();
        const TCHAR* Tag=Steps[Index].Name;
        const FIntPoint Size(Width,Height);
        TArray<FColor> Pixels=Bitmap;
        const FString File=FString::Printf(TEXT("%06d.jpg"),Frame++);
        Times+=FString::Printf(TEXT("%.6f,%s,%s\n"),Now-Start,*File,Tag);
        const FString Path=Dir/File;
        Writes.RemoveAll([](const TFuture<bool>& Job){return Job.IsReady() && Job.Get();});
        Writes.Add(Async(EAsyncExecution::ThreadPool,[Path,Size,Pixels=MoveTemp(Pixels)]{
            return FImageUtils::SaveImageByExtension(*Path,FImageView(Pixels.GetData(),Size.X,Size.Y),83);
        }));
    }
    bool Finish(){
        if(bRecord){
            UGameViewportClient::OnScreenshotCaptured().Remove(CaptureHandle);
            Test->TestTrue(TEXT("Captured rendered frames"),Frame>100);
        }
#if PLATFORM_WINDOWS
        if(Adapter) Adapter->Release();
#endif
        Key(EKeys::W,false);
        Pawn->CloseNavigation();
        for(auto& Job:Writes)Test->TestTrue(TEXT("Frame written"),Job.Get());
        FFileHelper::SaveStringToFile(Times,*(Dir/TEXT("frames.csv")));
        FFileHelper::SaveStringToFile(Metrics,*(Dir/TEXT("frametimes.csv")));
        return true;
    }
    void Key(FKey K,bool Down){PC->InputKey(FInputKeyEventArgs::CreateSimulated(K,Down?IE_Pressed:IE_Released,Down?1.f:0.f));}
    void Tap(FKey K){Key(K,true);PendingKey=K;}
    ASurveyPawn* Pawn; ASurveyPort* Port; FAutomationTestBase* Test; APlayerController* PC;
    FTransform Basis; FString Dir,Times=TEXT("time,file,section\n"),Metrics=TEXT("time,section,ms,frame,gpu_ms,local_mib\n");
    bool bRecord=true; double LocalMiB=-1.,MemoryAt=0.;
#if PLATFORM_WINDOWS
    IDXGIAdapter3* Adapter=nullptr;
#endif
    TArray<FVisitStep> Steps; TArray<TFuture<bool>> Writes;
    int Index=0,Frame=0; double Start=0.,LastFrame=0.,StepStart=0.;
    FKey PendingKey;bool Walking=false,Pressed=false;
};
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FExpressVisitTest,"StarProject.Settlement.ExpressToExchange",EAutomationTestFlags::ClientContext|EAutomationTestFlags::PerfFilter)
bool FExpressVisitTest::RunTest(const FString&)
{
    FString Dir;
    FString Timing;
    const bool Record=FParse::Value(FCommandLine::Get(),TEXT("RouteAudit="),Dir);
    const bool Sample=FParse::Value(FCommandLine::Get(),TEXT("RouteTiming="),Timing);
    if(!Record && !Sample){AddInfo(TEXT("Supply -RouteAudit=<capture folder> or -RouteTiming=<CSV file>"));return true;}
    auto* W=GEngine->GameViewport->GetWorld();
    auto* Port=*TActorIterator<ASurveyPort>(W);
    if(Sample){
        FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FCityFrameSample>(
            CastChecked<ASurveyPawn>(W->GetFirstPlayerController()->GetPawn()),Port,Timing,this));
        return true;
    }
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FExpressVisit>(
        CastChecked<ASurveyPawn>(W->GetFirstPlayerController()->GetPawn()),Port,this,Dir));
    return true;
}
#endif
