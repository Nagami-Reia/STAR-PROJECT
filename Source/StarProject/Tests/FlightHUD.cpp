#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "SurveyFlightFixture.h"
#include "../SurveyOrbitalStation.h"
#include "Components/WidgetComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/TextureRenderTarget2D.h"
#include "EngineUtils.h"
#include "UnrealClient.h"

namespace
{
// Read the rendered ink separately from the hull and scenery behind the glass.
void CheckReadout(FAutomationTestBase& Test,AActor* Ship,const TCHAR* Display,const TCHAR* Label,FIntRect Area,FIntPoint Gap)
{
    auto* Widget=FindObjectFast<UWidgetComponent>(Ship,FName(Display));
    auto* Target=Widget?Widget->GetRenderTarget():nullptr;
    if(!Test.TestNotNull(Label,Target)) return;
    TArray<FColor> Pixels;
    if(!Test.TestTrue(Label,Target->GameThread_GetRenderTargetResource()->ReadPixels(Pixels,{},Area) &&
        Pixels.Num()==Area.Area())) return;
    int32 Visible=0;
    for(const FColor Pixel:Pixels)
        Visible+=Pixel.A>=128;
    uint8 GapAlpha=0;
    for(int32 Y=Gap.Y-1;Y<=Gap.Y+1;++Y)
        for(int32 X=Gap.X-1;X<=Gap.X+1;++X)
            GapAlpha=FMath::Max(GapAlpha,Pixels[(Y-Area.Min.Y)*Area.Width()+X-Area.Min.X].A);
    Test.TestEqual(FString(Label)+TEXT(" background alpha"),int32(GapAlpha),0);
    Test.TestTrue(FString(Label)+TEXT(" retains visible markings"),Visible>0);
    Test.AddInfo(FString::Printf(TEXT("%s (%s): background alpha %d/255, %d ink pixels"),Label,Display,GapAlpha,Visible));
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFlightHUDTransparency,"StarProject.Flight.HUDTransparency",
    EAutomationTestFlags::ClientContext|EAutomationTestFlags::NonNullRHI|EAutomationTestFlags::ProductFilter)

bool FFlightHUDTransparency::RunTest(const FString&)
{
    auto* World=GEngine->GameViewport?GEngine->GameViewport->GetWorld():nullptr;
    auto* PC=World?World->GetFirstPlayerController():nullptr;
    auto* Pilot=PC?Cast<ASurveyPawn>(PC->GetPawn()):nullptr;
    if(!TestNotNull(TEXT("Pilot"),Pilot)) return false;
    AActor* Ship=nullptr;
    for(TActorIterator<AActor> It(World);It;++It)
        if(FindObjectFast<UWidgetComponent>(*It,TEXT("CockpitHologram"))){Ship=*It;break;}
    TActorIterator<ASurveyOrbitalStation> Station(World);
    if(!TestNotNull(TEXT("Ship"),Ship) || !TestTrue(TEXT("Dock 01 available"),bool(Station))) return false;
    const FTransform Dock=Station->GetActorTransform();
    const int OriginalDestination=Pilot->Destination;
    auto Key=[PC](FKey K,bool Down){
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(K,Down?IE_Pressed:IE_Released,Down?1.f:0.f));
    };
    auto After=[](float Seconds,TFunction<void()> Action){
        FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FDelayedFunctionLatentCommand>(MoveTemp(Action),Seconds));
    };
    const bool Evidence=FParse::Param(FCommandLine::Get(),TEXT("HudEvidence"));
    auto Capture=[Evidence](const TCHAR* Name,bool WithUI=false){
        if(Evidence) FScreenshotRequest::RequestScreenshot(Name,WithUI,false);
    };
    Pilot->CloseNavigation();
    Pilot->ResetDeveloperPosition();
    Pilot->Destination=0;
    FSurveyFlightFixture::AtSeat(Pilot);
    Key(EKeys::F,true);
    After(.3f,[=,this]{
        Key(EKeys::F,false);
        if(!TestTrue(TEXT("Seated in Hangar 01"),Pilot->IsFlying())) return;
        CheckReadout(*this,Ship,TEXT("CockpitHologram"),TEXT("Hangar approach"),{12,3,367,80},{352,72});
        CheckReadout(*this,Ship,TEXT("CockpitHologram"),TEXT("Speed"),{137,178,210,206},{199,198});
        CheckReadout(*this,Ship,TEXT("CockpitHologram"),TEXT("Altitude"),{814,178,887,206},{881,182});
        for(const TCHAR* Screen:{TEXT("FlightMFD"),TEXT("NavigationMFD")})
        {
            CheckReadout(*this,Ship,Screen,Screen,{0,0,600,51},{440,38});
            CheckReadout(*this,Ship,Screen,Screen,{0,55,600,350},{580,180});
        }
        CheckReadout(*this,Ship,TEXT("NavigationMFD"),TEXT("Navigation progress track"),{23,258,578,276},{440,262});
        CheckReadout(*this,Ship,TEXT("BeaconBearingScope"),TEXT("Bearing scope"),{0,0,256,256},{146,142});
        CheckReadout(*this,Ship,TEXT("LandingScreen"),TEXT("Landing annunciator"),{0,0,480,160},{16,16});
        Key(EKeys::V,true);
    });
    After(.25f,[=]{Capture(TEXT("HUD-Hangar-Atmosphere.png"));});
    After(.25f,[=]{Key(EKeys::V,false);Pilot->OpenNavigation();});
    After(.3f,[=]{Capture(TEXT("HUD-NavigationBook.png"),true);});
    After(.3f,[=]{
        Pilot->CloseNavigation();
        const FVector Eye=Dock.TransformPosition(FVector(410,555,158)*100.);
        const FVector Aim=Dock.TransformPosition(FVector(410,300,92.2)*100.);
        const FQuat Rotation=FRotationMatrix::MakeFromXZ(Aim-Eye,Dock.GetUnitAxis(EAxis::Z)).ToQuat();
        Ship->SetActorLocationAndRotation(Eye,Rotation);
        Pilot->SetActorLocationAndRotation(Eye,Rotation);
        Pilot->Destination=ASurveyPawn::StationBeacon;
    });
    After(.5f,[=,this]{
        CheckReadout(*this,Ship,TEXT("CockpitHologram"),TEXT("Dock 01 approach"),{12,3,357,77},{345,70});
        Capture(TEXT("HUD-Dock01.png"));
        Key(EKeys::B,true);
    });
    FSurveyFlightFixture::When(World,[Pilot]{return Pilot->QuantumPhase()!=EQuantumPhase::Idle;},[=]{Key(EKeys::B,false);});
    After(.3f,[=,this]{
        TestTrue(TEXT("Quantum drive is preparing"),Pilot->QuantumPhase()==EQuantumPhase::Calibrating);
        CheckReadout(*this,Ship,TEXT("CockpitHologram"),TEXT("Quantum status"),{397,2,627,36},{620,27});
        Capture(TEXT("HUD-Quantum.png"));
    });
    After(.2f,[=]{Pilot->ResetDeveloperPosition();Pilot->Destination=OriginalDestination;});
    return true;
}
#endif
