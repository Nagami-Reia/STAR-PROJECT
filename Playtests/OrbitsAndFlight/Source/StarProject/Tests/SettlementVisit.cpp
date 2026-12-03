#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "../QuarryBasaltOutcrop.h"
#include "../SurveyMode.h"
#include "../SurveyPort.h"
#include "../SurveySettlement.h"
#include "ProceduralMeshComponent.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "UnrealClient.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSettlementVisit, "StarProject.Settlement.FieldExchange",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FSettlementVisit::RunTest(const FString& Parameters)
{
    UWorld* World = GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
    if (!TestNotNull(TEXT("Survey scene"), World)) return false;
    ASurveySettlement *Exchange = nullptr, *Quarry = nullptr;
    int SiteCount = 0;
    for (TActorIterator<ASurveySettlement> It(World); It; ++It)
    {
        ++SiteCount;
        if (It->IsQuarry()) Quarry = *It;
        else Exchange = *It;
    }
    if (!TestEqual(TEXT("Two staffed structures"), SiteCount, 2) ||
        !TestNotNull(TEXT("Exchange"), Exchange) || !TestNotNull(TEXT("Quarry"), Quarry)) return false;
    TActorIterator<ASurveyPort> Port(World);
    if (!TestTrue(TEXT("Meridian port preserved"), bool(Port))) return false;
    TestTrue(TEXT("Short walk from city express to exchange"),
        FVector::Dist(Port->StationExit(true), Exchange->ServicePoint()) < 6500.);
    TestTrue(TEXT("Extraction site beyond city parcels"),
        FVector::Dist(Exchange->ServicePoint(), Quarry->ServicePoint()) > 550000.);
    TActorIterator<AQuarryBasaltOutcrop> Basalt(World);
    TestTrue(TEXT("Authored basalt mesh loaded beside sample counter"), bool(Basalt) && Basalt->HasGeometry() &&
        FVector::Dist(Basalt->GetActorLocation(), Quarry->GetActorLocation()) < 1600.);
    if (Basalt)
    {
        const auto* Face = Cast<UStaticMeshComponent>(Basalt->GetDefaultSubobjectByName(TEXT("QuarryRockFace")));
        TestTrue(TEXT("Quarry's five surface finishes use the survey surface frame"), Face &&
            Face->GetStaticMesh() && Face->GetNumMaterials() == 5 && Face->IsVisible() &&
            Face->GetRelativeTransform().Equals(FTransform::Identity) &&
            Face->GetCollisionEnabled() == ECollisionEnabled::NoCollision);
    }
    for (ASurveySettlement* Site : {Exchange, Quarry})
    {
        const auto* Rock = Site->FindComponentByClass<UProceduralMeshComponent>();
        TestTrue(TEXT("Blender counter specimen loaded without query collision"),
            Rock && Rock->GetNumSections() == 1 && Rock->GetCollisionEnabled() == ECollisionEnabled::NoCollision);
        const double Initial = Site->LockerPressure();
        Site->SwitchLockerValve();
        TestTrue(TEXT("Opening valve keeps initial pressure continuous"),
            Site->IsVenting() && FMath::IsNearlyEqual(Site->LockerPressure(), Initial, 1.e-5));
        Site->SwitchLockerValve();
        const FTransform Frame = Site->GetActorTransform();
        FHitResult Hit;
        const auto P = [&Frame](double X,double Y){return Frame.TransformPosition(FVector(X,Y,120.));};
        const bool bBayBlocked=World->SweepSingleByChannel(Hit,P(-110.,-505.),P(-110.,-105.),Frame.GetRotation(),
            ECC_GameTraceChannel1, FCollisionShape::MakeCapsule(32.f,75.f));
        TestFalse(FString::Printf(TEXT("Visitor can enter the %s from the street (hit %s)"),
            Site->IsQuarry()?TEXT("quarry bay"):TEXT("exchange bay"),*GetPathNameSafe(Hit.GetComponent())),bBayBlocked);
        TestTrue(TEXT("Solid counter separates aisle and sealed samples"),
            World->LineTraceSingleByChannel(Hit,Frame.TransformPosition({0., 0., 75.}),
                Frame.TransformPosition({0., 250., 75.}),ECC_GameTraceChannel1) && Hit.GetActor()==Site);
    }

    auto* Controller = World->GetFirstPlayerController();
    auto* Pawn = Controller ? Cast<ASurveyPawn>(Controller->GetPawn()) : nullptr;
    if (!TestNotNull(TEXT("Playable surveyor"), Pawn)) return false;
    const FTransform Original = Pawn->GetActorTransform();
    const auto Marks = Pawn->Marks;
    const int PreviousTarget = Pawn->Destination;
    const FString PreviousNotice = Pawn->Notice;
    const double PreviousExpiry = Pawn->NoticeUntil;
    TGuardValue<FQuarryCommission> FreshCommission(Pawn->QuarryCommission, FQuarryCommission{});
    TGuardValue<bool> OnFoot(Pawn->bFlying,false);
    TGuardValue<bool> OffTrain(Pawn->bRiding,false);
    TGuardValue<bool> AtTheDesk(Pawn->bLocateShip,false);
    TGuardValue<FSurveyCrewLog> GroundCrew(Pawn->Crew,FSurveyCrewLog{});
    TGuardValue<FSurveyPilotLog> FreshRoute(Pawn->PilotLog,FSurveyPilotLog{});
    TGuardValue<FSurveySystemFlight> ReturnCourse(Pawn->SystemFlight,FSurveySystemFlight{});
    TGuardValue<bool> IsolateCheckpoints(Pawn->bCheckpointEnabled, false);
    const FTransform SavedViewTransform = Pawn->Camera->GetRelativeTransform();
    Pawn->Camera->SetRelativeLocationAndRotation(FVector::ZeroVector,FRotator::ZeroRotator);
    Pawn->SetActorLocation(Quarry->ServicePoint());
    TestFalse(TEXT("A desk visit alone provides no field evidence"), Pawn->InteractWithSurveySite());
    if (Basalt)
    {
        const FTransform Frame = Basalt->GetActorTransform();
        const FVector Eye = Frame.TransformPosition(FVector(-390., -15., 175.));
        Pawn->SetActorLocationAndRotation(Eye, FRotationMatrix::MakeFromXZ(
            -Frame.GetUnitAxis(EAxis::X), Frame.GetUnitAxis(EAxis::Z)).Rotator());
        TestFalse(TEXT("Turning away does not record the rock"), Pawn->InteractWithSurveySite());
        Pawn->SetActorRotation(FRotationMatrix::MakeFromXZ(Frame.GetUnitAxis(EAxis::X), Frame.GetUnitAxis(EAxis::Z)).Rotator());
        FHitResult Exposure;
        if (!Pawn->SightedExposure(Exposure))
        {
            const FVector Lens=Pawn->Camera->GetComponentLocation();
            FHitResult Direct;
            World->LineTraceSingleByChannel(Direct,Lens,Lens+Pawn->Camera->GetForwardVector()*500.,
                ECC_GameTraceChannel1,FCollisionQueryParams(SCENE_QUERY_STAT(QuarryAcceptanceSight),true,Pawn));
            AddInfo(FString::Printf(TEXT("Quarry lens %s cm, direction %s in rock frame, hit %s/%s at %.1f cm, body %d, flying %d, riding %d"),
                *Frame.InverseTransformPosition(Lens).ToString(),
                *Frame.InverseTransformVectorNoScale(Pawn->Camera->GetForwardVector()).ToString(),
                *GetNameSafe(Direct.GetActor()),*GetNameSafe(Direct.GetComponent()),Direct.Distance,
                int32(Pawn->ReferenceBody()),Pawn->IsFlying(),Pawn->IsOnExpress()));
        }
        TestTrue(TEXT("Looking at the exposed face records a pre-commission discovery"),
            Pawn->InteractWithSurveySite() && Pawn->QuarryCommission.bObserved && !Pawn->QuarryCommission.bAccepted);
        const FSurveyFix FirstFix = Pawn->QuarryCommission.Exposure;
        TestTrue(TEXT("Looking again retains the original observation point"),
            Pawn->InteractWithSurveySite() && Pawn->QuarryCommission.Exposure.Direction.Equals(FirstFix.Direction, 1.e-12));
    }
    const FQuarryCommission EarlyObservation = Pawn->QuarryCommission;
    Pawn->SetActorLocation(Exchange->ServicePoint());
    TestTrue(TEXT("Dispatch selects new quarry waypoint"), Pawn->UseSurveyDesk() &&
        FVector::Dist(Pawn->TargetPosition(), Quarry->ServicePoint()) < 2.);
    Pawn->SetActorLocation(Quarry->ServicePoint());
    TestTrue(TEXT("Observed core is ready to return to the Exchange"), Pawn->UseSurveyDesk() &&
        Pawn->QuarryCommission.CanFile() && FVector::Dist(Pawn->TargetPosition(), Exchange->ServicePoint()) < 2.);
    const int Count = Pawn->Marks.Num();
    TestTrue(TEXT("Repeating sample selects same record"), Pawn->UseSurveyDesk() && Pawn->Marks.Num()==Count);
    TestFalse(TEXT("Filing requires the Exchange desk"), Pawn->FileQuarryReport(1));
    Pawn->SetActorLocation(Exchange->ServicePoint());
    TestFalse(TEXT("A different exposure leaves the report open"), Pawn->FileQuarryReport(0));
    TestTrue(TEXT("Jointed columns file one atlas entry"), Pawn->FileQuarryReport(1) && Pawn->QuarryCommission.IsFiled());
    TestFalse(TEXT("Filing is idempotent"), Pawn->FileQuarryReport(1));
    TestTrue(TEXT("Filed record can be read again"), Pawn->UseSurveyDesk());
    Pawn->CloseNavigation();
    Pawn->QuarryCommission = EarlyObservation;
    Pawn->Marks = Marks;
    Pawn->Destination = PreviousTarget;
    Pawn->SetActorLocation(Quarry->ServicePoint());
    TestTrue(TEXT("An independent surveyor may collect an observed core"),
        Pawn->UseSurveyDesk() && Pawn->QuarryCommission.bHasCore && !Pawn->QuarryCommission.bAccepted);
    Pawn->SetActorLocation(Exchange->ServicePoint());
    TestTrue(TEXT("First commission recognizes evidence already collected"),
        Pawn->UseSurveyDesk() && Pawn->QuarryCommission.CanFile() &&
        FVector::Dist(Pawn->TargetPosition(), Exchange->ServicePoint()) < 2.);
    Pawn->Marks = Marks;
    Pawn->Destination = PreviousTarget;
    Pawn->Notice = PreviousNotice;
    Pawn->NoticeUntil = PreviousExpiry;
    Pawn->SetActorTransform(Original);
    Pawn->Camera->SetRelativeTransform(SavedViewTransform);

    auto* Camera = World->SpawnActor<ACameraActor>();
    auto* PreviousCamera = Controller->GetViewTarget();
    const bool Hud = Controller->GetHUD()->bShowHUD;
    Controller->GetHUD()->bShowHUD = false;
    auto Frame = [Camera,Controller](ASurveySettlement* Site, FVector Eye, FVector Aim)
    {
        const FTransform SiteFrame = Site->GetActorTransform();
        const FVector Position = SiteFrame.TransformPosition(Eye*100.);
        const FVector Direction = SiteFrame.TransformPosition(Aim*100.) - Position;
        Camera->SetActorLocationAndRotation(Position,
            FRotationMatrix::MakeFromXZ(Direction,SiteFrame.GetUnitAxis(EAxis::Z)).Rotator());
        Controller->SetViewTarget(Camera);
    };
    auto After = [](float Delay,TFunction<void()> Action)
    {
        FAutomationTestFramework::Get().EnqueueLatentCommand(
            MakeShared<FDelayedFunctionLatentCommand>(MoveTemp(Action),Delay));
    };
    Frame(Exchange, {-12.,-16.,2.4}, {0.,1.,2.7});
    After(.8f, []{ FScreenshotRequest::RequestScreenshot(TEXT("MeridianExchange.png"),false,false); });
    After(.2f, [=]{ Frame(Quarry,{21.,-21.,7.},{-2.,3.,3.}); });
    After(.8f, []{ FScreenshotRequest::RequestScreenshot(TEXT("MeridianQuarry.png"),false,false); });
    After(.2f, [=]{ Controller->SetViewTarget(PreviousCamera); Controller->GetHUD()->bShowHUD=Hud; Camera->Destroy(); });
    return true;
}
#endif
