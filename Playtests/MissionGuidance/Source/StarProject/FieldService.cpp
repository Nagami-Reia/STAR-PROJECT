#include "SurveyMode.h"
#include "FieldReportView.h"
#include "SurveyFieldDistrict.h"
#include "SurveyOrbitalStation.h"
#include "Camera/CameraComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

namespace
{
bool AtCounter(const ASurveyPawn& Pilot,const ASurveyFieldDistrict& District)
{
    return !Pilot.IsFlying() && !Pilot.IsOnExpress() &&
        FVector::DistSquared(Pilot.GetActorLocation(),District.ServicePoint())<FMath::Square(340.);
}

FText Named(FText Pattern,const TCHAR* Key,FText Value)
{
    FFormatNamedArguments Args;
    Args.Add(Key,Value);
    return FText::Format(Pattern,Args);
}

FString FieldSource(ESurveyBody Body,bool Hall)
{
    return FString::Printf(TEXT("FieldSurvey.%d.%s"),uint8(Body),Hall?TEXT("Office"):TEXT("Mine"));
}
}

const FFieldInvestigation* ASurveyPawn::Investigation(ESurveyBody Body) const
{
    return Investigations.FindByPredicate([Body](const auto& File) {return File.Body==Body;});
}
FFieldInvestigation& ASurveyPawn::FieldBook(ESurveyBody Body)
{
    if(auto* File=Investigations.FindByPredicate([Body](const auto& F) {return F.Body==Body;})) return *File;
    auto& Created=Investigations.AddDefaulted_GetRef();
    Created.Body=Body;
    return Created;
}
ASurveyFieldDistrict* ASurveyPawn::CurrentDistrict() const
{
    for(const auto& District : FieldDistricts)
        if(District && District->Planet()==BodyFrame) return District.Get();
    return nullptr;
}

void ASurveyPawn::AimAtCityApproach(const FVector& Position)
{
    auto* District=CurrentDistrict();
    if(!District) {SystemFlight.bViewingCityApproach=false; return;}
    const FVector Up=SurveySystem::LocalCm(BodyFrame,Position).GetSafeNormal();
    const FVector TowardHall=District->ServicePoint()+Up*180.-Position;
    const FVector Along=FVector::VectorPlaneProject(TowardHall,Up);
    if(Along.SizeSquared()<1.) {SystemFlight.bViewingCityApproach=false; return;}
    Heading=Along.GetSafeNormal();
}

bool ASurveyPawn::SightField(ASurveyFieldDistrict& District,FFieldObservation& Sample) const
{
    if(bFlying || bRiding || FVector::DistSquared(GetActorLocation(),District.FieldWaypoint())>FMath::Square(4400.)) return false;
    FHitResult Hit;
    return TraceFieldSurface(520.,Hit) && District.ReadExposure(Hit,Sample);
}

FString ASurveyPawn::FieldAction() const
{
    auto* District=CurrentDistrict();
    if(!District || bFlying) return {};
    const auto* Book=Investigation(BodyFrame);
    if(AtCounter(*this,*District))
    {
        if(!Book || !Book->bAccepted) return District->Copy(BodyFrame,TEXT("Accept")).ToString();
        if(Book->IsFiled()) return District->Text(TEXT("Office.Read")).ToString();
        if(Book->EvidenceComplete()) return District->Text(TEXT("Office.Review")).ToString();
        return Named(District->Text(TEXT("Office.Replot")),TEXT("field"),District->Copy(BodyFrame,TEXT("Field"))).ToString();
    }
    FFieldObservation Sample;
    if((Book && Book->EvidenceComplete()) || !SightField(*District,Sample)) return {};
    if(BodyFrame==ESurveyBody::Ferrum)
    {
        if(Book && Book->Reading(Sample.Exposure)) return {};
        return Named(District->Copy(BodyFrame,TEXT("Read")),TEXT("cut"),
            District->Copy(BodyFrame,Sample.Exposure==EFieldExposure::CutA?TEXT("CutA"):TEXT("CutB"))).ToString();
    }
    return District->Copy(BodyFrame,BodyFrame==ESurveyBody::Rime?TEXT("Mark"):TEXT("Observe")).ToString();
}

bool ASurveyPawn::FieldInteraction()
{
    auto* District=CurrentDistrict();
    if(!District || bFlying || bRiding) return false;
    if(AtCounter(*this,*District))
    {
        auto& Book=FieldBook(BodyFrame);
        if(Book.bAccepted && (Book.EvidenceComplete() || Book.IsFiled())) { OpenFieldReport(BodyFrame); return true; }
        const bool NewCommission=!Book.bAccepted;
        Book.bAccepted=true;
        const bool Return=Book.EvidenceComplete();
        MarkPosition(District->Copy(BodyFrame,Return?TEXT("Hall"):TEXT("Field")).ToString(),
            Return?District->ServicePoint():District->FieldWaypoint(),FieldSource(BodyFrame,Return));
        Report(District->Copy(BodyFrame,Return?TEXT("Return"):TEXT("Route")).ToString());
        if(bCheckpointEnabled) WriteCheckpoint();
        if(NewCommission) OpenFieldReport(BodyFrame);
        return true;
    }
    FFieldObservation Sample;
    if(!SightField(*District,Sample)) return false;
    auto& Book=FieldBook(BodyFrame);
    if(Book.IsFiled()) return false;
    const bool Added=Book.Record(Sample);
    if(Added && Book.EvidenceComplete())
        MarkPosition(District->Copy(BodyFrame,TEXT("Hall")).ToString(),District->ServicePoint(),FieldSource(BodyFrame,true));
    if(BodyFrame==ESurveyBody::Ferrum)
    {
        FFormatNamedArguments Values;
        Values.Add(TEXT("cut"),District->Copy(BodyFrame,Sample.Exposure==EFieldExposure::CutA?TEXT("CutA"):TEXT("CutB")));
        Values.Add(TEXT("value"),FText::FromString(FString::Printf(TEXT("%.1f"),Sample.IronMassPercent)));
        Report(FText::Format(District->Copy(BodyFrame,TEXT("Recorded")),Values).ToString());
    }
    else if(BodyFrame==ESurveyBody::Cinder) Report(District->Copy(BodyFrame,TEXT("Recorded")).ToString());
    else if(Book.EvidenceComplete())
        Report(Named(District->Copy(BodyFrame,TEXT("Pair")),TEXT("distance"),
            FText::FromString(FString::Printf(TEXT("%.1f"),Book.ContactDistanceM()))).ToString());
    else Report(District->Copy(BodyFrame,Added?TEXT("Next"):TEXT("TooClose")).ToString());
    if(Added && bCheckpointEnabled) WriteCheckpoint();
    return true;
}

bool ASurveyPawn::FileInvestigation(ESurveyBody Body,EFieldFinding Choice)
{
    auto* District=CurrentDistrict();
    if(!District || BodyFrame!=Body || !AtCounter(*this,*District)) return false;
    auto& Book=FieldBook(Body);
    if(!Book.File(Choice)) return false;
    if(bCheckpointEnabled && !WriteCheckpoint())
    {
        Book.Finding=EFieldFinding::Open;
        CloseNavigation();
        return false;
    }
    FString Receipt=District->Text(TEXT("Atlas.Filed")).ToString();
    AdvanceFiledAssignment();
    if(FiledCount()==1) Receipt+=TEXT("   ")+LogText(TEXT("Sample.Wide")).ToString();
    Report(Receipt);
    return true;
}

bool ASurveyPawn::HasFieldAtlas() const
{
    return Investigations.ContainsByPredicate([](const auto& Book) {return Book.IsFiled();});
}

void ASurveyPawn::ShowFieldPanel(TSharedRef<SWidget> Panel)
{
    auto* PC=Cast<APlayerController>(GetController());
    auto* Viewport=GetWorld()->GetGameViewport();
    if(!PC || !Viewport) return;
    CloseNavigation();
    NavigationPanel=Panel;
    Viewport->AddViewportWidgetContent(Panel,20);
    FInputModeUIOnly Mode;
    Mode.SetWidgetToFocus(Panel);
    PC->SetInputMode(Mode);
    PC->bShowMouseCursor=true;
}

void ASurveyPawn::OpenFieldReport(ESurveyBody Body,bool bFromAtlas)
{
    const auto* Book=Investigation(Body);
    auto* District=CurrentDistrict();
    if(!Book || (!Book->IsFiled() && (!Book->bAccepted || !District || Body!=BodyFrame || !AtCounter(*this,*District)))) return;
    TWeakObjectPtr<ASurveyPawn> Pilot(this);
    ShowFieldPanel(MakeFieldReport(*Book,bFromAtlas,[Pilot,Body](EFieldFinding Choice){return Pilot.IsValid() && Pilot->FileInvestigation(Body,Choice);},
        FSimpleDelegate::CreateWeakLambda(this,[this,bFromAtlas]{if(bFromAtlas) OpenFieldAtlas(Station.AtArchive()); else CloseNavigation();})));
}

void ASurveyPawn::OpenFieldAtlas(bool bAllowEmpty)
{
    TArray<ESurveyBody> Filed;
    if(QuarryCommission.IsFiled()) Filed.Add(ESurveyBody::Meridian);
    for(auto Body : {ESurveyBody::Ferrum,ESurveyBody::Rime,ESurveyBody::Cinder})
        if(const auto* Book=Investigation(Body); Book && Book->IsFiled()) Filed.Add(Body);
    if(Filed.IsEmpty() && !bAllowEmpty) return;
    TWeakObjectPtr<ASurveyPawn> Pilot(this);
    ShowFieldPanel(MakeFieldAtlas(Filed,[Pilot](ESurveyBody Body)
    {
        if(!Pilot.IsValid()) return;
        if(Body==ESurveyBody::Meridian) Pilot->OpenQuarryReport();
        else Pilot->OpenFieldReport(Body,true);
    },FSimpleDelegate::CreateWeakLambda(this,[this]{CloseNavigation();}),bAllowEmpty?ASurveyOrbitalStation::Text(TEXT("Archive.Empty")):FText::GetEmpty(),
    bAllowEmpty && Station.AtArchive()?FSimpleDelegate::CreateWeakLambda(this,[this]
        {if(bAtlasSubmitted) OpenAtlasReceipt(false); else SubmitAtlas();}):FSimpleDelegate{},bAtlasSubmitted));
}
