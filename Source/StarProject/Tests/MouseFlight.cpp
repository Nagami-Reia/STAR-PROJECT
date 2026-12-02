#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "SurveyFlightFixture.h"
#include "Camera/CameraComponent.h"
#include "Components/TextRenderComponent.h"
#include "Components/WidgetComponent.h"
#include "Materials/Material.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "InputKeyEventArgs.h"
#include "ProceduralMeshComponent.h"
#include "UnrealClient.h"

namespace
{
class FMouseFlightLeg : public IAutomationLatentCommand
{
public:
    FMouseFlightLeg(APlayerController* InController,FVector2D Rate,double Seconds,bool CaptureTurn=false)
        : Controller(InController), CountsPerSecond(Rate), Remaining(Seconds), CaptureAt(CaptureTurn?Seconds*.5:-1.) {}

    bool Update() override
    {
        const float Dt=Controller->GetWorld()->GetDeltaSeconds();
        for(const auto& Axis : {TPair<FKey,double>(EKeys::MouseX,CountsPerSecond.X),
                                TPair<FKey,double>(EKeys::MouseY,CountsPerSecond.Y)})
            Controller->InputKey(FInputKeyEventArgs::CreateSimulated(Axis.Key,IE_Axis,Axis.Value*Dt,1));
        Remaining-=Dt;
        if(CaptureAt>=0. && Remaining<=CaptureAt)
        {
            FScreenshotRequest::RequestScreenshot(TEXT("CockpitMfdTurning.png"),false,false);
            CaptureAt=-1.;
        }
        return Remaining<=0.;
    }
private:
    APlayerController* Controller;
    FVector2D CountsPerSecond;
    double Remaining,CaptureAt;
};

// Measure signed travel from the rendered vessel rather than Euler pitch,
// which reports the same angle on either side of vertical.
class FVerticalAimLoop : public IAutomationLatentCommand
{
public:
    FVerticalAimLoop(FAutomationTestBase* Test,APlayerController* PC,AActor* Hull,double Target)
        : Test(Test),PC(PC),Hull(Hull),Target(Target) {}

    bool Update() override
    {
        const FVector Nose=Hull->GetActorForwardVector();
        if(Elapsed==0.)
        {
            Previous=Nose;
            Wing=Hull->GetActorRightVector();
        }
        const double Step=FMath::RadiansToDegrees(FMath::Atan2(
            FVector::CrossProduct(Nose,Previous).Dot(Wing),Nose.Dot(Previous)));
        Travel+=Step;
        Previous=Nose;
        const double Dt=PC->GetWorld()->GetDeltaSeconds();
        Elapsed+=Dt;
        if(Step*FMath::Sign(Target)<-1. || FMath::Abs(Step)>40.)
        {
            Test->AddError(TEXT("Pitch reversed or jumped during continuous vertical input"));
            return true;
        }
        if(Travel*FMath::Sign(Target)>=FMath::Abs(Target))
        {
            Test->AddInfo(FString::Printf(TEXT("Continuous measured pitch travel %.2f degrees"),Travel));
            return true;
        }
        if(Elapsed>15.)
        {
            Test->AddError(FString::Printf(TEXT("Pitch stalled at %.2f degrees"),Travel));
            return true;
        }
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::MouseY,IE_Axis,
            FMath::Sign(Target)*4800.*FMath::Min(.05,Dt),1));
        return false;
    }
private:
    FAutomationTestBase* Test;
    APlayerController* PC;
    AActor* Hull;
    double Target;
    double Travel=0., Elapsed=0.;
    FVector Wing,Previous;
};

}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSurveyMouseFlight,"StarProject.Flight.MouseAttitude",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FSurveyMouseFlight::RunTest(const FString&)
{
    auto* World=GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
    auto* PC=World ? World->GetFirstPlayerController() : nullptr;
    auto* Pilot=PC ? Cast<ASurveyPawn>(PC->GetPawn()) : nullptr;
    if(!TestNotNull(TEXT("Survey pilot"),Pilot)) return false;
    AActor* Ship=nullptr;
    for(TActorIterator<AActor> It(World);It;++It)
        if(FindObjectFast<UProceduralMeshComponent>(*It,TEXT("SurveyVesselHull"))){Ship=*It;break;}
    if(!TestNotNull(TEXT("Active vessel"),Ship)) return false;
    for(const TCHAR* Name : {TEXT("CockpitHologram"),TEXT("FlightMFD"),TEXT("NavigationMFD")})
    {
        auto* Display=FindObjectFast<UWidgetComponent>(Ship,FName(Name));
        if(!TestNotNull(Name,Display)) return false;
        auto* Ink=Display->GetMaterial(0);
        TestTrue(TEXT("Cockpit ink bypasses temporal history"),Ink && Ink->GetMaterial()->TranslucencyPass==MTP_AfterMotionBlur);
    }
    auto Key=[PC](FKey K,bool Pressed){
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(K,Pressed?IE_Pressed:IE_Released,Pressed?1.f:0.f));
    };
    auto After=[](float Delay,TFunction<void()> F){
        FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FDelayedFunctionLatentCommand>(MoveTemp(F),Delay));
    };
    auto Fly=[PC](double X,double Y,double Seconds){
        FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FMouseFlightLeg>(PC,FVector2D(X,Y),Seconds));
    };
    auto Attitude=[Ship]{
        const FVector Up=Ship->GetActorLocation().GetSafeNormal();
        const FQuat Level=FRotationMatrix::MakeFromZX(Up,Ship->GetActorForwardVector()).ToQuat();
        return (Level.Inverse()*Ship->GetActorQuat()).Rotator();
    };
    auto Check=[=,this](bool LeftUp){
        const FRotator A=Attitude();
        AddInfo(FString::Printf(TEXT("Measured hull pitch %.2f and roll %.2f degrees"),A.Pitch,A.Roll));
        TestTrue(TEXT("Mouse Y pitches the nose in the requested direction"),LeftUp ? A.Pitch>4. : A.Pitch< -4.);
        TestTrue(TEXT("Turn lowers the inside wing"),LeftUp ? A.Roll< -2. : A.Roll>2.);
        TestTrue(TEXT("Bank is gentle"),FMath::Abs(A.Roll)<=12.01);
        TestTrue(TEXT("Pilot sees actual hull attitude"),Pilot->FindComponentByClass<UCameraComponent>()->GetComponentQuat().Equals(Ship->GetActorQuat(),.001));
    };
    Pilot->ResetDeveloperPosition(); FSurveyFlightFixture::AtSeat(Pilot);
    Key(EKeys::F,true);
    After(.15f,[=]{Key(EKeys::F,false);Pilot->SetActorLocation(Pilot->ShipPosition()*1.1);});
    After(.2f,[]{FScreenshotRequest::RequestScreenshot(TEXT("CockpitMfdSteady.png"),false,false);});
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FMouseFlightLeg>(PC,FVector2D(-600,600),.9,true));
    After(.01f,[=]{Check(true);FScreenshotRequest::RequestScreenshot(TEXT("MouseFlightBank.png"),false,false);});
    auto Course=MakeShared<FVector>();
    auto SettledNose=MakeShared<FVector>();
    auto AimPitch=MakeShared<double>();
    After(.12f,[=]{*AimPitch=Attitude().Pitch;*Course=FVector::VectorPlaneProject(Ship->GetActorForwardVector(),Ship->GetActorLocation().GetSafeNormal()).GetSafeNormal();});
    After(1.6f,[=,this]{
        const FRotator A=Attitude();
        TestTrue(TEXT("Neutral mouse holds nose-up aim and levels bank"),FMath::IsNearlyEqual(A.Pitch,*AimPitch,.05) && FMath::Abs(A.Roll)<.2);
        TestTrue(TEXT("Leveling retains the new heading"),FVector::DotProduct(*Course,FVector::VectorPlaneProject(Ship->GetActorForwardVector(),Ship->GetActorLocation().GetSafeNormal()).GetSafeNormal())>.999);
    });
    Fly(600,-600,1.8);
    After(.01f,[=]{Check(false);});
    After(.12f,[=]{*AimPitch=Attitude().Pitch;});
    After(1.6f,[=,this]{
        TestTrue(TEXT("Neutral mouse holds nose-down aim"),FMath::IsNearlyEqual(Attitude().Pitch,*AimPitch,.05));
    });
    Fly(600,0,.6);
    After(.01f,[=,this]{
        Key(EKeys::X,true);
    });
    auto Held=MakeShared<FQuat>();
    After(.18f,[=,this]{Key(EKeys::X,false);*Held=Ship->GetActorQuat();*SettledNose=Ship->GetActorForwardVector();TestTrue(TEXT("Leave seat while banked"),Pilot->InCabin());});
    After(.4f,[=,this]{TestTrue(TEXT("Uncrewed hover holds attitude"),Held->Equals(Ship->GetActorQuat(),.001));Key(EKeys::F,true);});
    After(.2f,[=]{Key(EKeys::F,false);});
    After(1.5f,[=,this]{
        TestTrue(TEXT("Reseating preserves aim and levels bank"),Pilot->IsFlying() && Ship->GetActorForwardVector().Equals(*SettledNose,.006) && FMath::Abs(Attitude().Roll)<.2);
        Pilot->ResetDeveloperPosition(); FSurveyFlightFixture::AtSeat(Pilot);
        Key(EKeys::F,true);
    });
    After(.2f,[=]{Key(EKeys::F,false);});
    auto* Display=FindObjectFast<UTextRenderComponent>(Ship,TEXT("LandingScreen"));
    if(!TestNotNull(TEXT("Centre cockpit display"),Display)) return false;
    After(.12f,[=]{*Held=Ship->GetActorQuat();});
    Fly(700,700,.45);
    After(.1f,[=,this]{
        TestTrue(TEXT("Parked ship ignores both mouse axes"),Held->Equals(Ship->GetActorQuat(),.0001));
        Key(EKeys::SpaceBar,true);
    });
    After(.35f,[=]{Key(EKeys::SpaceBar,false);Key(EKeys::LeftControl,true);Key(EKeys::LeftAlt,true);});
    After(.35f,[=,this]{
        TestTrue(TEXT("Approach cue on physical display"),Display->Text.ToString().Contains(TEXT("LANDING")));
        FScreenshotRequest::RequestScreenshot(TEXT("CockpitLanding.png"),false,false);
        Key(EKeys::LeftAlt,false);
    });
    After(.6f,[=,this]{
        Key(EKeys::LeftControl,false);
        TestTrue(TEXT("Touchdown confirmation on display"),Display->Text.ToString().Contains(TEXT("AIM LOCKED")));
        *Held=Ship->GetActorQuat();
        FScreenshotRequest::RequestScreenshot(TEXT("CockpitTouchdown.png"),false,false);
    });
    Fly(-700,-700,.4);
    After(.15f,[=,this]{
        TestTrue(TEXT("Touchdown freezes pitch, yaw and bank"),Held->Equals(Ship->GetActorQuat(),.0001));
        Key(EKeys::SpaceBar,true);
    });
    After(.45f,[=]{Key(EKeys::SpaceBar,false);});
    auto Loop=[=,this](double Degrees){
        FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FVerticalAimLoop>(this,PC,Ship,Degrees));
    };
    Loop(500.);
    After(.25f,[=]{*Held=Ship->GetActorQuat();});
    After(.6f,[=,this]{
        TestTrue(TEXT("Inverted aim holds after stopping"),Held->Equals(Ship->GetActorQuat(),.001)
            && Ship->GetActorUpVector().Dot(Ship->GetActorLocation().GetSafeNormal())<0.);
        Key(EKeys::X,true);
    });
    After(.18f,[=]{Key(EKeys::X,false);Key(EKeys::F,true);});
    After(.2f,[=,this]{
        Key(EKeys::F,false);
        TestTrue(TEXT("Taking the seat preserves inverted aim"),Pilot->IsFlying() && Held->Equals(Ship->GetActorQuat(),.001));
    });
    Loop(-720.);
    After(.25f,[=]{*Held=Ship->GetActorQuat();});
    After(.6f,[=,this]{
        TestTrue(TEXT("Reverse loop holds final aim"),Held->Equals(Ship->GetActorQuat(),.001));
        Pilot->ResetDeveloperPosition(); FSurveyFlightFixture::AtSeat(Pilot);
        Key(EKeys::F,true);
    });
    After(.15f,[=]{Key(EKeys::F,false); Key(EKeys::Q,true);});
    After(.25f,[=,this]{
        Key(EKeys::Q,false);
        TestTrue(TEXT("Q banks left at ground contact and does not disembark"),Pilot->IsFlying() && Attitude().Roll< -12.);
        TestFalse(TEXT("Rolled hull contact leaves aim unlocked"),Display->Text.ToString().Contains(TEXT("LOCKED")));
        *Held=Ship->GetActorQuat();
    });
    Fly(0,700,.55);
    After(.15f,[=,this]{
        TestTrue(TEXT("Mouse pitches a banked ship at ground contact"),Attitude().Pitch>4. && !Held->Equals(Ship->GetActorQuat(),.01));
        Key(EKeys::E,true);
    });
    After(.65f,[=,this]{
        Key(EKeys::E,false);
        TestTrue(TEXT("E banks right through level without leaving seat"),Pilot->IsFlying() && Attitude().Roll>12.);
        Key(EKeys::LeftControl,true);
    });
    After(.5f,[=,this]{
        Key(EKeys::LeftControl,false);
        TestFalse(TEXT("Pitched and rolled contact is not a touchdown"),Display->Text.ToString().Contains(TEXT("LANDED")));
        Pilot->ResetDeveloperPosition(); FSurveyFlightFixture::AtSeat(Pilot); Key(EKeys::F,true);
    });
    After(.15f,[=]{Key(EKeys::F,false);Key(EKeys::SpaceBar,true);});
    After(.45f,[=]{Key(EKeys::SpaceBar,false);});
    Fly(0,-1050,.7);
    After(.12f,[=]{Key(EKeys::LeftControl,true);});
    After(.8f,[=,this]{
        Key(EKeys::LeftControl,false); *Held=Ship->GetActorQuat();
        TestTrue(TEXT("Nose-low contact alone requests gear alignment"),Attitude().Pitch< -8.
            && Display->Text.ToString().Contains(TEXT("ALIGN GEAR")));
        FScreenshotRequest::RequestScreenshot(TEXT("CockpitAlignGear.png"),false,false);
    });
    Fly(0,600,.2);
    After(.1f,[=,this]{
        TestFalse(TEXT("Pitch contact still accepts mouse input"),Held->Equals(Ship->GetActorQuat(),.001));
        Key(EKeys::SpaceBar,true);
    });
    After(.8f,[=]{Key(EKeys::SpaceBar,false);});
    // Seed the hull, then feed real mouse events and measure nose travel in
    // the starting cockpit camera axes, independently of world Euler angles.
    auto* Camera=Pilot->FindComponentByClass<UCameraComponent>();
    auto StartView=MakeShared<FQuat>();
    const FRotator Poses[]={FRotator(0,0,90),FRotator(0,0,180),FRotator(90,0,0),
        FRotator(-90,0,135),FRotator(142,53,-123)};
    for(const FRotator Pose : Poses)
    {
        for(const FVector2D Drag : {FVector2D(1,0),FVector2D(0,-1),FVector2D(-1,1)})
        {
            After(.8f,[=]{
                const FVector Up=Ship->GetActorLocation().GetSafeNormal();
                const FQuat Level=FRotationMatrix::MakeFromZX(Up,FVector::YAxisVector).ToQuat();
                Ship->SetActorRotation(Level*Pose.Quaternion());
            });
            After(.1f,[=]{*StartView=Camera->GetComponentQuat();});
            Fly(Drag.X*420.,Drag.Y*420.,.12);
            After(.12f,[=,this]{
                const FVector Local=StartView->UnrotateVector(Ship->GetActorForwardVector());
                const FVector2D Screen(Local.Y,Local.Z);
                TestTrue(FString::Printf(TEXT("Screen drag %s at attitude %s"),*Drag.ToString(),*Pose.ToString()),
                    Local.X>0 && Screen.Size()>.01 && Screen.GetSafeNormal().Dot(Drag.GetSafeNormal())>.995);
                FVector2D Pixel;
                int32 Width,Height;
                PC->GetViewportSize(Width,Height);
                const FVector Ahead=Camera->GetComponentLocation()+Ship->GetActorForwardVector()*1.e5;
                TestTrue(TEXT("Hull direction projects to the cockpit aiming mark"),
                    PC->ProjectWorldLocationToScreen(Ahead,Pixel) &&
                    Pixel.Equals(FVector2D(Width*.5,Height*.5),1.));
                TestTrue(TEXT("Cockpit sightline follows the nose"),Camera->GetForwardVector().Equals(Ship->GetActorForwardVector(),.0001));
            });
        }
    }
    After(.1f,[=]{
        Pilot->ResetDeveloperPosition();
    });
    return true;
}
#endif
