#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#if WITH_EDITOR
#include "AssetCompilingManager.h"
#endif
#include "../SurveyTerrain.h"
#include "../SurveyWorld.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "ImageUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/FileHelper.h"
#include "ProceduralMeshComponent.h"
#include "UnrealClient.h"

namespace
{
constexpr int Samples = 48;
const TCHAR* Views[] = {TEXT("nadir"), TEXT("disk"), TEXT("limb"), TEXT("arrival")};

// Record the camera basis with each lossless frame. The reviewer can follow
// the same surface point as the camera moves instead of comparing screen pixels.
class FMeridianMotion : public IAutomationLatentCommand
{
    FAutomationTestBase& Test;
    APlayerController& PC;
    ASurveyPlanet& Planet;
    FString Directory, Table;
    AActor* Previous;
    ACameraActor* Camera;
    bool ShowHUD, CloudsVisible;
    int Leg = 0, Pass = 0, Frame = -32, Captured = 0;
    FDelegateHandle Handle;
    FVector Eye, Forward, Right, Up;
    FString Pending;
    double Fov = 55.;

    void Place(int Step)
    {
        const double T = FMath::Clamp((Step-8)/32.,0.,1.);
        const FVector Site=FVector(.89,.42,-.17).GetSafeNormal();
        const FVector Sun=ASurveyStar::InitialPosition().GetSafeNormal();
        const FVector Side=FVector::CrossProduct(FVector::ZAxisVector,Sun).GetSafeNormal();
        const FVector Start = Leg==0 ? Site : Leg==2 ? (Side+.14*Sun).GetSafeNormal() : (Side+.66*Sun).GetSafeNormal();
        const FVector Radial=Start.RotateAngleAxis((T-.5)*(Leg==3 ? 12. : Leg==2 ? 1.8 : 2.4),FVector::ZAxisVector);
        const double Altitude = Leg==0 ? 300. : Leg==1 ? 1600. : Leg==2 ? 55. : FMath::Lerp(2400.,24.,FMath::SmoothStep(0.,1.,T));
        Eye=Radial*(SurveyTerrain::MeanRadius+Altitude*1.e5);
        const FVector East=FVector::CrossProduct(FVector::ZAxisVector,Radial).GetSafeNormal();
        FVector Aim = Leg==2 ? FVector::VectorPlaneProject(Sun,Radial).GetSafeNormal()-.36*Radial : -Radial+.08*East;
        const FRotator Rot=FRotationMatrix::MakeFromXZ(Aim,Leg==2 ? Radial : FVector::ZAxisVector).Rotator();
        Camera->SetActorLocationAndRotation(Eye,Rot);
        const FRotationMatrix Basis(Rot);
        Forward=Basis.GetUnitAxis(EAxis::X);Right=Basis.GetUnitAxis(EAxis::Y);Up=Basis.GetUnitAxis(EAxis::Z);
    }
    void Save(int W,int H,const TArray<FColor>& Pixels)
    {
        if (!FImageUtils::SaveImageByExtension(*(Directory/(Pending+TEXT(".png"))),FImageView(Pixels.GetData(),W,H)))
            Test.AddError(TEXT("Failed to write orbital frame"));
        auto Values=[](FVector V){return FString::Printf(TEXT("%.10f,%.10f,%.10f"),V.X,V.Y,V.Z);};
        Table+=FString::Printf(TEXT("%s,%s,%s,%s,%s,%.2f\n"),*Pending,*Values(Eye*.00001),*Values(Forward),*Values(Right),*Values(Up),Fov);
        ++Captured;
    }
public:
    FMeridianMotion(FAutomationTestBase& T,APlayerController& Controller,ASurveyPlanet& P):Test(T),PC(Controller),Planet(P)
    {
        FParse::Value(FCommandLine::Get(),TEXT("MeridianFrames="),Directory);
        if (!Directory.IsEmpty()) {
            IFileManager::Get().MakeDirectory(*Directory,true);
            Handle=UGameViewportClient::OnScreenshotCaptured().AddRaw(this,&FMeridianMotion::Save);
        }
        Previous=PC.GetViewTarget(); ShowHUD=PC.GetHUD() && PC.GetHUD()->bShowHUD;
        if (auto* HUD=PC.GetHUD()) HUD->bShowHUD=false;
        CloudsVisible=Planet.Clouds->IsVisible();
        Camera=PC.GetWorld()->SpawnActor<ACameraActor>();
        Camera->GetCameraComponent()->SetFieldOfView(Fov);
        Camera->GetCameraComponent()->SetConstraintAspectRatio(false);
        Camera->GetCameraComponent()->bOverrideAspectRatioAxisConstraint=true;
        Camera->GetCameraComponent()->SetAspectRatioAxisConstraint(AspectRatio_MaintainXFOV);
        Place(0); PC.SetViewTarget(Camera);
        Table=TEXT("name,eye_x,eye_y,eye_z,forward_x,forward_y,forward_z,right_x,right_y,right_z,up_x,up_y,up_z,fov\n");
    }
    bool Update() override
    {
        if (++Frame<0) return false;
        if (Frame<Samples) {
            Place(Frame);
            if (Handle.IsValid()) {
                Pending=FString::Printf(TEXT("%s_%s_%02d"),Pass==0?TEXT("live"):TEXT("clear"),Views[Leg],Frame);
                FScreenshotRequest::RequestScreenshot(false);
            }
            return false;
        }
        if (Frame==Samples) return false;
        for (const auto& Tile:Planet.GetTiles()) {
            if(Tile->IsMeshSectionVisible(0)==Tile->IsMeshSectionVisible(1)) {
                Test.AddError(TEXT("A terrain tile has both or neither LOD visible."));break;
            }
        }
        if (++Leg==UE_ARRAY_COUNT(Views)) {Leg=0;++Pass;}
        if (Pass<2) {
            Planet.Clouds->SetVisibility(Pass==0);
            Frame=-32;Place(0);return false;
        }
        if (Handle.IsValid()) {
            UGameViewportClient::OnScreenshotCaptured().Remove(Handle);
            Test.TestEqual(TEXT("All consecutive orbital frames captured"),Captured,2*int(UE_ARRAY_COUNT(Views))*Samples);
            Test.TestTrue(TEXT("Camera track written"),FFileHelper::SaveStringToFile(Table,*(Directory/TEXT("track.csv"))));
        }
        Planet.Clouds->SetVisibility(CloudsVisible);PC.SetViewTarget(Previous);
        if (auto* HUD=PC.GetHUD()) HUD->bShowHUD=ShowHUD;
        Camera->Destroy(); return true;
    }
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMeridianOrbitalMotion,"StarProject.Atmosphere.OrbitalMotion",
    EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FMeridianOrbitalMotion::RunTest(const FString&)
{
#if WITH_EDITOR
    FAssetCompilingManager::Get().FinishAllCompilation();
#endif
    UWorld* World=GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
    if(!World) return false;
    TActorIterator<ASurveyPlanet> Planet(World);
    if(!Planet){AddError(TEXT("Missing Meridian"));return false;}
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FMeridianMotion>(*this,*World->GetFirstPlayerController(),**Planet));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMeridianOrbitalShadow,"StarProject.Atmosphere.OrbitalShadow",
    EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FMeridianOrbitalShadow::RunTest(const FString&)
{
    UWorld* World=GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
    auto* PC=World ? World->GetFirstPlayerController() : nullptr;
    if(!TestNotNull(TEXT("Player camera"),PC)) return false;
    TActorIterator<ASurveyPlanet> It(World);
    if(!It || It->GetTiles().IsEmpty()){AddError(TEXT("Missing Meridian terrain"));return false;}
    auto* Planet=*It;
    auto* Ground=Cast<UMaterialInstanceDynamic>(Planet->GetTiles()[0]->GetMaterial(0));
    if(!TestNotNull(TEXT("Runtime terrain illumination"),Ground))return false;
    for(const auto& Tile:Planet->GetTiles()){
        if(Tile->GetMaterial(0)!=Ground || Tile->GetMaterial(1)!=Ground){
            AddError(TEXT("Fine and coarse ground must receive the same cloud shadows"));return false;
        }
    }
    auto* Camera=World->SpawnActor<ACameraActor>();
    auto* Previous=PC->GetViewTarget();
    auto* HUD=PC->GetHUD();
    const bool ShowHUD=HUD && HUD->bShowHUD, TickEnabled=Planet->IsActorTickEnabled();
    const bool CloudsVisible=Planet->Clouds->IsVisible();
    if(HUD) HUD->bShowHUD=false;
    const FVector Site=FVector(.89,.42,-.17).GetSafeNormal();
    Camera->SetActorLocationAndRotation(Site*(SurveyTerrain::MeanRadius+300.e5),
        FRotationMatrix::MakeFromXZ(-Site,FVector::ZAxisVector).Rotator());
    PC->SetViewTarget(Camera);
    FString Directory=FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("CloudTraverse"));
    IFileManager::Get().MakeDirectory(*Directory,true);
    const FString With=Directory/TEXT("orbit_shadow_on.png"), Without=Directory/TEXT("orbit_shadow_off.png");
    auto After=[](float Delay,TFunction<void()> Action){
        FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FDelayedFunctionLatentCommand>(MoveTemp(Action),Delay));
    };
    // Hide the scattering volume for both images, leaving the same sunlit terrain
    // visible. Freeze its receiver parameters while toggling only transmission.
    After(.8f,[=,this]{
        const FLinearColor Weight=Ground->K2_GetVectorParameterValue(TEXT("MeridianShadowSun"));
        TestTrue(TEXT("Orbital receiver has reached full strength"),Weight.A>.65f);
        Planet->SetActorTickEnabled(false);
        Planet->Clouds->SetVisibility(false);
    });
    After(.8f,[=]{FScreenshotRequest::RequestScreenshot(With,false,false);});
    After(.35f,[=]{Ground->SetVectorParameterValue(TEXT("MeridianShadowSun"),FLinearColor(1.,0.,0.,0.));});
    After(.8f,[=]{FScreenshotRequest::RequestScreenshot(Without,false,false);});
    After(.35f,[=,this]{
        Planet->Clouds->SetVisibility(CloudsVisible);Planet->SetActorTickEnabled(TickEnabled);
        PC->SetViewTarget(Previous);if(HUD)HUD->bShowHUD=ShowHUD;Camera->Destroy();
        FImage On,Off;
        if(!TestTrue(TEXT("Orbital shadow pair captured"),FImageUtils::LoadImage(*With,On) &&
            FImageUtils::LoadImage(*Without,Off) && On.SizeX==Off.SizeX && On.SizeY==Off.SizeY))return;
        int Darker=0, Brighter=0, Total=0;
        for(int Y=8;Y<On.SizeY-8;Y+=6)for(int X=8;X<On.SizeX-8;X+=6){
            const float Delta=Off.GetOnePixelLinear(X,Y).GetLuminance()-On.GetOnePixelLinear(X,Y).GetLuminance();
            Darker+=Delta>.008f;Brighter+=Delta<-.008f;++Total;
        }
        AddInfo(FString::Printf(TEXT("Orbital terrain shadow A/B: %d darker, %d brighter, %d samples"),Darker,Brighter,Total));
        TestTrue(TEXT("Cloud columns cast measurable shadows on orbital terrain"),Darker>Total/100 && Darker>4*Brighter);
    });
    return true;
}
#endif
