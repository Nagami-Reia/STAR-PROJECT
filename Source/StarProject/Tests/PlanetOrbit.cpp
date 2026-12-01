#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "../PlanetProxyComponent.h"
#include "../SurveyAtmosphereModel.h"
#include "../SurveyWorld.h"
#include "Camera/CameraActor.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "UnrealClient.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPlanetOrbitRegistryTest,"StarProject.Orbit.SYS-001",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPlanetOrbitRegistryTest::RunTest(const FString& Parameters)
{
    const auto Profiles = PlanetOrbit::Profiles();
    TestEqual(TEXT("Four orbit profiles"), Profiles.Num(), 4);
    TestEqual(TEXT("Orbit profile version"), FString(PlanetOrbit::DataVersion), FString(TEXT("1.0")));
    TSet<FName> Ids;
    for (const auto& Profile : Profiles)
    {
        TestFalse(TEXT("Unique BodyId"), Ids.Contains(Profile.BodyId));
        Ids.Add(Profile.BodyId);
        TestTrue(TEXT("Weather parameters are finite and positive"),
            FMath::IsFinite(Profile.WeatherOpticalDepth) && Profile.WeatherOpticalDepth > 0.f &&
            FMath::IsFinite(Profile.WeatherDriftPeriodS) && Profile.WeatherDriftPeriodS > 0.f &&
            FMath::IsFinite(Profile.WeatherLayerM) && Profile.WeatherLayerM > 0.f);
        const auto* Planet = PlanetOrbit::FindOptics(Profile);
        if (TestNotNull(TEXT("Profile matches a physical optics definition"), Planet))
        {
            const auto Optics = SurveyAtmosphere::SampleOptics(*Planet, 0., Planet->DustOpticalDepth);
            TestTrue(TEXT("Positive finite gas scale height"), FMath::IsFinite(Optics.GasHeightKm) && Optics.GasHeightKm > 0.);
            TestTrue(TEXT("Positive radius"), Planet->RadiusKm > 0.);
        }
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPlanetOrbitGalleryTest,"StarProject.Orbit.REND-001",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPlanetOrbitGalleryTest::RunTest(const FString& Parameters)
{
    if (!FParse::Param(FCommandLine::Get(), TEXT("OrbitProxyGallery")))
    {
        AddInfo(TEXT("Fixed-view capture skipped. Run with -OrbitProxyGallery to exercise REND-001."));
        return true;
    }
    auto* World = GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
    if (!TestNotNull(TEXT("Game world"), World)) return false;
    TActorIterator<ASurveyStar> Stars(World);
    if (!Stars) { AddError(TEXT("Missing star actor")); return false; }
    TInlineComponentArray<UPlanetProxyComponent*> Proxies(*Stars);
    TestEqual(TEXT("Four surfaces and four atmosphere shells"), Proxies.Num(), 8);
    TMap<FName, int32> Counts;
    for (const auto* Proxy : Proxies)
    {
        Counts.FindOrAdd(Proxy->GetBodyId())++;
        TestTrue(TEXT("Proxy mesh participates in rendering"), Proxy->IsRegistered() && Proxy->IsVisible());
        TestEqual(TEXT("One section per proxy pass"), Proxy->GetNumSections(), 1);
        TestNotNull(TEXT("Proxy has generated orbit material"), Proxy->GetMaterial(0));
        TestTrue(TEXT("Proxy mesh has no collision"), Proxy->GetCollisionEnabled() == ECollisionEnabled::NoCollision);
    }
    for (const auto& Profile : PlanetOrbit::Profiles())
        TestEqual(*Profile.BodyId.ToString(), Counts.FindRef(Profile.BodyId), 2);
    auto* PC = World->GetFirstPlayerController();
    if (!TestNotNull(TEXT("Player controller"), PC)) return false;
    auto* Camera = World->SpawnActor<ACameraActor>();
    if (!TestNotNull(TEXT("Fixed capture camera"), Camera)) return false;
    auto* Previous = PC->GetViewTarget();
    auto* HUD = PC->GetHUD();
    const bool bShowHUD = HUD && HUD->bShowHUD;
    if (HUD) HUD->bShowHUD = false;
    TActorIterator<ASurveyPlanet> Planets(World);
    const FVector Center = Planets ? Planets->GetActorLocation() : FVector::ZeroVector;
    const FVector Eye = Center + FVector(0., PlanetOrbit::GalleryDistanceM * 100., 0.);
    Camera->SetActorLocationAndRotation(Eye, (Center - Eye).Rotation());
    PC->SetViewTarget(Camera);
    auto& Framework = FAutomationTestFramework::Get();
    Framework.EnqueueLatentCommand(MakeShared<FDelayedFunctionLatentCommand>([] {
        FScreenshotRequest::RequestScreenshot(TEXT("PlanetOrbitGallery.png"), false, false);
    }, 2.f));
    Framework.EnqueueLatentCommand(MakeShared<FDelayedFunctionLatentCommand>([=] {
        PC->SetViewTarget(Previous);
        if (HUD) HUD->bShowHUD = bShowHUD;
        Camera->Destroy();
    }, 1.f));
    return true;
}
#endif
