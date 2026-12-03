#include "SurveyMode.h"
#include "QuarryBasaltOutcrop.h"
#include "SurveyPort.h"
#include "SurveyReportView.h"
#include "SurveySettlement.h"
#include "Camera/CameraComponent.h"
#include "Engine/GameViewportClient.h"
#include "GameFramework/PlayerController.h"

FText ASurveyPawn::ExpeditionText(FName Key)
{
    return FText::FromStringTable(TEXT("MeridianExpedition"), Key.ToString());
}

bool ASurveyPawn::TraceFieldSurface(double ReachCm,FHitResult& Hit) const
{
    const FVector Eye=GetActorLocation(),Lens=Camera->GetComponentLocation();
    const FVector End=Lens+Camera->GetForwardVector()*(ReachCm+FVector::Dist(Eye,Lens));
    const FCollisionQueryParams Params(SCENE_QUERY_STAT(FieldSurfaceSight),true,this);
    if(!GetWorld()->LineTraceSingleByChannel(Hit,Lens,End,ECC_GameTraceChannel1,Params) ||
        FVector::DistSquared(Eye,Hit.ImpactPoint)>FMath::Square(ReachCm)) return false;
    if(Eye.Equals(Lens,2.)) return true;
    // The operator must be able to see what the shoulder camera has framed.
    FHitResult Blocker;
    const FVector NearFace=Hit.ImpactPoint+(Eye-Hit.ImpactPoint).GetSafeNormal()*2.;
    return !GetWorld()->LineTraceSingleByChannel(Blocker,Eye,NearFace,ECC_GameTraceChannel1,Params);
}

bool ASurveyPawn::SightedExposure(FHitResult& Hit) const
{
    if (bFlying || bRiding || !Quarry ||
        FVector::DistSquared(GetActorLocation(), Quarry->ServicePoint()) > FMath::Square(2200.)) return false;
    return TraceFieldSurface(500.,Hit) &&
        Hit.GetActor() && Hit.GetActor()->IsA<AQuarryBasaltOutcrop>();
}

FName ASurveyPawn::DeskAction(bool bAtQuarry) const
{
    if (bAtQuarry)
    {
        if (!QuarryCommission.bObserved) return TEXT("Action.FindRock");
        return QuarryCommission.bHasCore ? TEXT("Action.Sampled") : TEXT("Action.Sample");
    }
    if (!QuarryCommission.bAccepted) return TEXT("Action.Accept");
    if (QuarryCommission.IsFiled()) return TEXT("Action.Atlas");
    return QuarryCommission.CanFile() ? TEXT("Action.Review") : TEXT("Action.Route");
}

void ASurveyPawn::RecordExpeditionStep(FName NoticeKey)
{
    Report(ExpeditionText(NoticeKey).ToString());
    if (bCheckpointEnabled) WriteCheckpoint();
}

bool ASurveyPawn::InteractWithSurveySite()
{
    if(BodyFrame!=ESurveyBody::Meridian) return FieldInteraction();
    if (NearbyDesk()) return UseSurveyDesk();
    FHitResult Hit;
    if (!SightedExposure(Hit)) return false;
    if (QuarryCommission.bObserved)
    {
        Report(ExpeditionText(TEXT("Notice.Observed")).ToString());
        return true;
    }
    QuarryCommission.Exposure = FSurveyFix::At(Hit.ImpactPoint,ESurveyBody::Meridian,GetWorld());
    QuarryCommission.bObserved = true;
    if (QuarryCommission.bHasCore && Exchange)
        MarkPosition(ExpeditionText(TEXT("Mark.Exchange")).ToString(), Exchange->ServicePoint(), TEXT("Quarry return"));
    RecordExpeditionStep(TEXT("Notice.Observed"));
    return true;
}

bool ASurveyPawn::UseSurveyDesk()
{
    const ASurveySettlement* Desk = NearbyDesk();
    if (!Desk || !Quarry || !Exchange) return false;
    if (Desk->IsQuarry())
    {
        if (!QuarryCommission.bObserved) return false;
        if (QuarryCommission.bHasCore) return true;
        QuarryCommission.SampleCounter = FSurveyFix::At(Desk->ServicePoint(),ESurveyBody::Meridian,GetWorld());
        QuarryCommission.bHasCore = true;
        MarkPosition(ExpeditionText(TEXT("Mark.Core")).ToString(), Desk->ServicePoint(), TEXT("Quarry core record"));
        MarkPosition(ExpeditionText(TEXT("Mark.Exchange")).ToString(), Exchange->ServicePoint(), TEXT("Quarry return"));
        RecordExpeditionStep(TEXT("Notice.Sample"));
        return true;
    }
    if (QuarryCommission.CanFile() || QuarryCommission.IsFiled())
    {
        OpenQuarryReport();
        return NavigationPanel.IsValid();
    }
    const bool bNew = !QuarryCommission.bAccepted;
    QuarryCommission.bAccepted = true;
    MarkPosition(ExpeditionText(TEXT("Mark.Quarry")).ToString(), Quarry->ServicePoint(), TEXT("Exchange dispatch"));
    if (QuarryCommission.CanFile())
        MarkPosition(ExpeditionText(TEXT("Mark.Exchange")).ToString(), Exchange->ServicePoint(), TEXT("Quarry return"));
    if (bNew) RecordExpeditionStep(TEXT("Notice.Accept"));
    return true;
}

bool ASurveyPawn::FileQuarryReport(int32 Choice)
{
    if (Choice != 1 || !QuarryCommission.CanFile() || NearbyDesk() != Exchange.Get()) return false;
    QuarryCommission.Finding = EQuarryFinding::ColumnarBasalt;
    if (bCheckpointEnabled && !WriteCheckpoint())
    {
        QuarryCommission.Finding = EQuarryFinding::Unfiled;
        CloseNavigation();
        return false;
    }
    FString Receipt=ExpeditionText(TEXT("Notice.Filed")).ToString();
    AdvanceFiledAssignment();
    if(FiledCount()==1) Receipt+=TEXT("   ")+LogText(TEXT("Sample.Wide")).ToString();
    Report(Receipt);
    return true;
}

void ASurveyPawn::OpenQuarryReport()
{
    if (!QuarryCommission.IsFiled() && (!QuarryCommission.CanFile() || NearbyDesk() != Exchange.Get())) return;
    auto* PC = Cast<APlayerController>(GetController());
    auto* Viewport = GetWorld()->GetGameViewport();
    if (!PC || !Viewport) return;
    CloseNavigation();
    const FVector Face = QuarryCommission.Exposure.Direction;
    const double Lat = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(Face.Z, -1., 1.)));
    const double Lon = FMath::RadiansToDegrees(FMath::Atan2(Face.Y, Face.X));
    const FText Coords = FText::FromString(FString::Printf(TEXT("%.5f° %s   %.5f° %s"),
        FMath::Abs(Lat), Lat < 0. ? TEXT("S") : TEXT("N"), FMath::Abs(Lon), Lon < 0. ? TEXT("W") : TEXT("E")));
    TWeakObjectPtr<ASurveyPawn> Pilot(this);
    NavigationPanel = MakeSurveyReportView(QuarryCommission.IsFiled(), Coords, &ASurveyPawn::ExpeditionText,
        [Pilot](int32 Choice) { return Pilot.IsValid() && Pilot->FileQuarryReport(Choice); },
        FSimpleDelegate::CreateUObject(this, &ASurveyPawn::CloseNavigation));
    Viewport->AddViewportWidgetContent(NavigationPanel.ToSharedRef(), 20);
    FInputModeUIOnly Mode;
    Mode.SetWidgetToFocus(NavigationPanel);
    PC->SetInputMode(Mode);
    PC->bShowMouseCursor = true;
}
