#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "../MeridianHabitat.h"
#include "../SurveyOrbitalStation.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/RectLightComponent.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "GameFramework/HUD.h"
#include "ImageUtils.h"
#include "ProceduralMeshComponent.h"

namespace
{
struct FHabitatView
{
    const TCHAR* Name;
    double Angle;
    FVector Eye, Target; // metres from the centre of this slice of deck
    bool AdditionalOnly=false;
    bool ParcelOnly=false;
};
const FHabitatView Views[]={
    {TEXT("crew-quarters"),0.,{93.4,7.2,1.72},{86.3,11.1,1.65}},
    {TEXT("mess"),183.,{-93.8,-4.8,1.72},{-87.5,.5,1.0}},
    {TEXT("window-lounge"),-3.,{94.4,2.5,1.72},{100.,-1.2,2.05}},
    {TEXT("concourse"),180.,{62.,-3.5,1.72},{-14.,1.,2.35}},
    {TEXT("open-deck"),42.,{5.,-9.,1.72},{-3.,38.,3.0}},
    {TEXT("washroom"),0.,{92.5,-7.4,1.75},{87.,-14.65,1.63}},
    {TEXT("meal-service"),180.,{92.,-28.,2.04},{86.,-37.5,1.83}},
    {TEXT("clinic"),0.,{77.3,10.25,1.75},{71.6,15.,1.3}},
    {TEXT("court-lanterns"),0.,{72.,-6.8,1.75},{63.2,8.,1.22},true},
    {TEXT("garden-reading"),1.2,{101.2,-2.,1.7},{97.9,4.1,1.1},true},
    {TEXT("market-awning"),183.,{94.,-26.3,1.75},{87.2,-20.3,1.35},true},
    {TEXT("terrace-table"),183.,{101.7,42.8,1.75},{97.9,40.1,1.18},true},
    {TEXT("residential-loggia"),18.75,{87.4,-11.,1.68},{84.9,-14.,.91},false,true},
    {TEXT("residential-door"),198.75,{40.,-10.7,1.72},{38.1,-10.9,1.6},false,true}
};
enum class ELightSample { Settle, Lit, Unlit };

class FHabitatLightRun final : public IAutomationLatentCommand
{
    FAutomationTestBase& Test;
    ASurveyOrbitalStation& Station;
    APlayerController& PC;
    ACameraActor* Camera;
    AActor* Previous;
    const bool HadHUD;
    const bool WasTicking;
    FString Output;
    FDelegateHandle Hook;
    TArray<URectLightComponent*> Fixtures;
    TArray<int> LitLuma;
    ELightSample Phase=ELightSample::Settle;
    int View=0;
    double Time=0.;
    bool Received=false;

    void PositionCamera() {
        const auto& V=Views[View];
        const auto Deck=MeridianHabitat::DeckFrame(0.,V.Angle);
        const auto Aim=FRotationMatrix::MakeFromXZ(V.Target-V.Eye,FVector::ZAxisVector).ToQuat();
        Camera->GetRootComponent()->SetRelativeTransform(FTransform(Aim,V.Eye*100.)*Deck);
    }
    void Capture(int32 Width,int32 Height,const TArray<FColor>& Pixels) {
        if(Phase==ELightSample::Settle || Received) return;
        Received=true;
        const bool Lit=Phase==ELightSample::Lit;
        const FString Name=FString(Views[View].Name)+(Lit?TEXT(".jpg"):TEXT("-unlit.jpg"));
        FImageUtils::SaveImageByExtension(*(Output/Name),FImageView(Pixels.GetData(),Width,Height),95);
        int Count=0,Brighter=0;
        double Delta=0.;
        for(int Y=Height*3/8;Y<Height*7/8;Y+=4) for(int X=Width/10;X<Width*9/10;X+=4) {
            const FColor C=Pixels[Y*Width+X];
            const int Luma=(54*C.R+183*C.G+19*C.B)/256;
            if(Lit) LitLuma.Add(Luma);
            else if(LitLuma.IsValidIndex(Count)) {
                const int Gain=LitLuma[Count]-Luma;
                Delta+=Gain;
                if(Gain>=8) ++Brighter;
            }
            ++Count;
        }
        if(!Lit && Count) {
            const double Gain=Delta/Count, Coverage=100.*Brighter/Count;
            Test.AddInfo(FString::Printf(TEXT("%s: %d nearby fixtures, mean luma gain %.1f/255, %.1f%% of samples gain >=8"),
                Views[View].Name,Fixtures.Num(),Gain,Coverage));
            Test.TestTrue(FString::Printf(TEXT("%s fixtures visibly illuminate nearby surfaces"),Views[View].Name),
                Count==LitLuma.Num() && Gain>2. && Coverage>6.);
        }
    }
public:
    FHabitatLightRun(FAutomationTestBase& T,ASurveyOrbitalStation& S,APlayerController& P)
        : Test(T),Station(S),PC(P),Previous(P.GetViewTarget()),HadHUD(P.GetHUD()->bShowHUD),WasTicking(S.IsActorTickEnabled()) {
        Output=FPaths::ProjectSavedDir()/TEXT("HabitatLighting");
        FParse::Value(FCommandLine::Get(),TEXT("HabitatOutput="),Output);
        IFileManager::Get().MakeDirectory(*Output,true);
        Camera=S.GetWorld()->SpawnActor<ACameraActor>();
        Camera->AttachToComponent(S.RotorMesh(),FAttachmentTransformRules::KeepRelativeTransform);
        Camera->GetCameraComponent()->SetFieldOfView(81.f);
        PositionCamera();PC.GetHUD()->bShowHUD=false;PC.SetViewTarget(Camera);
        Hook=UGameViewportClient::OnScreenshotCaptured().AddRaw(this,&FHabitatLightRun::Capture);
    }
    ~FHabitatLightRun() {
        UGameViewportClient::OnScreenshotCaptured().Remove(Hook);
        for(auto* Light:Fixtures) Light->SetVisibility(true);
        Station.SetActorTickEnabled(WasTicking);
        PC.SetViewTarget(Previous);PC.GetHUD()->bShowHUD=HadHUD;Camera->Destroy();
    }
    bool Update() override {
        Time+=Station.GetWorld()->GetDeltaSeconds();
        if(Time>5.) {Test.AddError(TEXT("Viewport did not return a lighting comparison"));return true;}
        if(Phase==ELightSample::Settle && Time>.65) {
            // Pin this phase for the exposure pair so window daylight stays identical.
            Station.SetActorTickEnabled(false);
            TInlineComponentArray<URectLightComponent*> All(&Station);
            for(auto* Light:All) {
                const bool NearbyCity=Light->ComponentHasTag(TEXT("LivingFixture")) &&
                    FVector::DistSquared(Camera->GetActorLocation(),Light->GetComponentLocation())<FMath::Square(5000.);
                const bool Compare=Views[View].ParcelOnly?Light->ComponentHasTag(TEXT("ParcelTaskLight")):
                    NearbyCity || (!Views[View].AdditionalOnly && Light->GetAttachParent()==Station.RotorMesh());
                if(Light->IsVisible() && Compare)
                    Fixtures.Add(Light);
            }
            Phase=ELightSample::Lit;Time=0.;
        } else if(Received) {
            Received=false;Time=0.;
            if(Phase==ELightSample::Lit) {
                for(auto* Light:Fixtures) Light->SetVisibility(false);
                Phase=ELightSample::Unlit;
            } else {
                for(auto* Light:Fixtures) Light->SetVisibility(true);
                Fixtures.Reset();LitLuma.Reset();
                if(++View==UE_ARRAY_COUNT(Views)) return true;
                Phase=ELightSample::Settle;Station.SetActorTickEnabled(true);PositionCamera();
            }
        } else if(Phase!=ELightSample::Settle && Time>.55) FScreenshotRequest::RequestScreenshot(false);
        return false;
    }
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHabitatLightingTest,"StarProject.Orbit.HabitatLighting",
    EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FHabitatLightingTest::RunTest(const FString&)
{
    UWorld* World=GEngine->GameViewport->GetWorld();
    TActorIterator<ASurveyOrbitalStation> Station(World);
    if(!Station || !World->GetFirstPlayerController()) return false;
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FHabitatLightRun>(*this,**Station,*World->GetFirstPlayerController()));
    return true;
}
#endif
