#include "SurveyMode.h"
#include "SurveySuit.h"
#include "CrewHandContact.h"
#include "ExpeditionDeskView.h"
#include "QuarryBasaltOutcrop.h"
#include "SurveyFieldDistrict.h"
#include "SurveyOrbitalStation.h"
#include "SurveyPort.h"
#include "SurveySettlement.h"
#include "SurveyShip.h"
#include "Camera/CameraComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"

namespace
{
const TCHAR* const Assignments[]={TEXT("Dispatch.Meridian"),TEXT("Dispatch.Ferrum"),TEXT("Dispatch.Rime"),
    TEXT("Dispatch.Cinder"),TEXT("Dispatch.Archive")};
}
FText ASurveyPawn::LogText(FName Key){return FText::FromStringTable(TEXT("SurveyRelease"),Key.ToString());}

int32 ASurveyPawn::FiledCount() const
{
    int Count=QuarryCommission.IsFiled()?1:0;
    for(const auto& Book:Investigations) if(Book.IsFiled()) ++Count;
    return Count;
}

FString ASurveyPawn::AssignmentStep(int32 Index) const
{
    if(Index==4) return LogText(bAtlasSubmitted?TEXT("Dispatch.ArchiveDone"):
        FiledCount()==4?TEXT("Dispatch.ArchiveGo"):TEXT("Dispatch.ArchiveNeed")).ToString();
    if(Index==0)
    {
        if(QuarryCommission.IsFiled()) return ExpeditionText(TEXT("Notice.Filed")).ToString();
        if(!QuarryCommission.bAccepted)
            return !bFlying && BodyFrame==ESurveyBody::Meridian && Port &&
                FVector::Dist(GetActorLocation(),Port->StationExit(false))<80000.?
                LogText(TEXT("Dispatch.Transit")).ToString():LogText(TEXT("Guide.Assignment")).ToString();
        return ExpeditionText(QuarryCommission.bHasCore?TEXT("Route.Return"):
            QuarryCommission.bObserved?TEXT("Route.Sample"):TEXT("Route.Observe")).ToString();
    }
    const ESurveyBody Body=static_cast<ESurveyBody>(Index);
    const auto* Book=Investigation(Body);
    if(!Book || !Book->bAccepted) return ASurveyFieldDistrict::Copy(Body,TEXT("Offer")).ToString();
    if(Book->IsFiled() && Body==ESurveyBody::Ferrum)
    {
        const auto* A=Book->Reading(EFieldExposure::CutA);
        const auto* B=Book->Reading(EFieldExposure::CutB);
        if(A && B)
        {
            FFormatNamedArguments Values;
            const bool West=A->IronMassPercent>B->IronMassPercent;
            Values.Add(TEXT("cut"),ASurveyFieldDistrict::Copy(Body,West?TEXT("CutA"):TEXT("CutB")));
            Values.Add(TEXT("rich"),FText::FromString(FString::Printf(TEXT("%.1f"),FMath::Max(A->IronMassPercent,B->IronMassPercent))));
            Values.Add(TEXT("lean"),FText::FromString(FString::Printf(TEXT("%.1f"),FMath::Min(A->IronMassPercent,B->IronMassPercent))));
            return FText::Format(ASurveyFieldDistrict::Copy(Body,TEXT("Finding")),Values).ToString();
        }
    }
    if(Book->IsFiled()) return ASurveyFieldDistrict::Copy(Body,TEXT("Finding")).ToString();
    if(Book->EvidenceComplete()) return ASurveyFieldDistrict::Copy(Body,TEXT("Return")).ToString();
    if(Body==ESurveyBody::Rime && Book->Observations.Num()==1) return ASurveyFieldDistrict::Copy(Body,TEXT("Next")).ToString();
    return ASurveyFieldDistrict::Copy(Body,TEXT("Route")).ToString();
}

FVector ASurveyPawn::SurfaceGuideTarget() const
{
    return PilotLog.CircuitLeg?CircuitTarget():AssignmentTarget(PilotLog.Assignment);
}

FVector ASurveyPawn::AssignmentTarget(int32 Index) const
{
    if(Index==INDEX_NONE) return TargetPosition();
    if(Index==4) return !bFlying && !Station.Attached()?RouteToShip():SurveyOrbit::FrameM(Station.PhaseRad,GetWorld()).GetLocation()*100.;
    const ESurveyBody Body=static_cast<ESurveyBody>(Index);
    if(BodyFrame!=Body && !bFlying) return RouteToShip();
    if(Index==0 && Exchange && Quarry && Port)
    {
        if(!QuarryCommission.bAccepted && !bFlying && !bRiding &&
            FVector::Dist(GetActorLocation(),Port->StationExit(false))<80000.) return Port->PlatformTarget(false);
        if(QuarryCommission.bHasCore && !bFlying && !bRiding &&
            FVector::DistSquared(GetActorLocation(),Exchange->ServicePoint())>FMath::Square(80000.))
        {
            if(FVector::DistSquared(GetActorLocation(),Port->StationExit(false))<FMath::Square(80000.))
                return Port->PlatformTarget(false);
            return ShipPosition();
        }
        if(!QuarryCommission.bAccepted || QuarryCommission.bHasCore) return Exchange->ServicePoint();
        if(!bFlying && FVector::Dist(GetActorLocation(),Quarry->ServicePoint())>100000.)
            return RouteToShip();
        if(!QuarryCommission.bObserved)
        {
            for(TActorIterator<AQuarryBasaltOutcrop> It(GetWorld());It;++It) return It->GetActorLocation();
        }
        return Quarry->ServicePoint();
    }
    for(const auto& District:FieldDistricts)
    {
        if(!District || District->Planet()!=Body) continue;
        const auto* Book=Investigation(Body);
        return !Book || !Book->bAccepted || Book->EvidenceComplete()?District->ServicePoint():District->SignalPoint(Book);
    }
    return TargetPosition();
}

FString ASurveyPawn::TrackedSiteLabel() const
{
    const int I=PilotLog.Assignment;
    if(I<0) return TargetLabel(Destination);
    if(I==4) return ASurveyOrbitalStation::Text(TEXT("Station.Name")).ToString();
    if(I==0 && Port)
    {
        const FVector Goal=AssignmentTarget(I);
        if(Goal.Equals(Port->PlatformTarget(false),10.)) return LogText(TEXT("Dispatch.Platform")).ToString();
        if(Goal.Equals(Port->PlatformTarget(true),10.)) return TargetLabel(1);
        if(Goal.Equals(ShipPosition(),10.)) return FlightText(TEXT("Target.ParkedShip")).ToString();
        return ExpeditionText(!QuarryCommission.bAccepted || QuarryCommission.bHasCore?TEXT("Mark.Exchange"):
            QuarryCommission.bObserved?TEXT("Mark.Core"):TEXT("Mark.Quarry")).ToString();
    }
    const auto Body=static_cast<ESurveyBody>(I);
    const auto* Book=Investigation(Body);
    return ASurveyFieldDistrict::Copy(Body,!Book || !Book->bAccepted || Book->EvidenceComplete()?TEXT("Hall"):TEXT("Field")).ToString();
}

void ASurveyPawn::TrackAssignment(int32 Index)
{
    if(Index<0 || Index>4 || (Index==4 && !ArchiveUnlocked())) return;
    CloseNavigation();
    if(Index==4)
    {
        SelectSystemCourse(ESurveyBody::Meridian); Station.bCourse=true; Station.bDeparting=false;
    }
    else if(BodyFrame!=static_cast<ESurveyBody>(Index) || Station.Attached() || SystemFlight.InTransfer())
        SelectSystemCourse(static_cast<ESurveyBody>(Index));
    else SelectLocalDestination(Destination);
    PilotLog.Assignment=Index;
    PilotLog.CircuitLeg=0;
    bLocateShip=false;
    if(bCheckpointEnabled) WriteCheckpoint();
}

FString ASurveyPawn::ActiveNavigationLabel() const
{
    if(bFlying && SystemFlight.bCoursePlotted) return CourseLabel().ToString();
    if(!bFlying && !bRiding && (bLocateShip || (PilotLog.Assignment<0?IsLocatingShip():
        PilotLog.Assignment==4 || PilotLog.Assignment!=int32(BodyFrame))))
        return FlightText(TEXT("Target.ParkedShip")).ToString();
    return TrackedSiteLabel();
}

void ASurveyPawn::AdvanceFiledAssignment()
{
    const int Active=PilotLog.Assignment;
    auto Filed=[this](int Index)
    {
        if(Index==0) return QuarryCommission.IsFiled();
        const auto* Book=Investigation(static_cast<ESurveyBody>(Index));
        return Book && Book->IsFiled();
    };
    if(Active<0 || Active>=4 || !Filed(Active)) return;
    int Next=0;
    while(Next<4 && Filed(Next)) ++Next;
    if(Next==4 && bAtlasSubmitted) { PilotLog.Assignment=INDEX_NONE;return; }
    if(Next!=int32(BodyFrame) || Next==4)
    {
        SelectSystemCourse(Next==4?ESurveyBody::Meridian:static_cast<ESurveyBody>(Next));
        Station.bCourse=Next==4;
    }
    PilotLog.Assignment=Next;
    bLocateShip=false;
}

void ASurveyPawn::OpenDispatch()
{
    TArray<FExpeditionAssignment> Entries;
    for(int I=0;I<5;++I)
    {
        FExpeditionAssignment Row;
        const auto Body=static_cast<ESurveyBody>(I);
        const auto* Book=Investigation(Body);
        Row.Name=LogText(Assignments[I]);
        Row.Site=I==4?ASurveyOrbitalStation::Text(TEXT("Station.Name")):I==0?
            ExpeditionText(TEXT("Mark.Exchange")):ASurveyFieldDistrict::Copy(Body,TEXT("Hall"));
        Row.bFiled=I==4?bAtlasSubmitted:I==0?QuarryCommission.IsFiled():Book && Book->IsFiled();
        const bool Working=I==0?QuarryCommission.bAccepted:I==4?FiledCount()>0:Book && Book->bAccepted;
        Row.bCanTrack=I!=4 || ArchiveUnlocked();
        Row.Status=LogText(!Row.bCanTrack?TEXT("Dispatch.Locked"):Row.bFiled?(I==4?TEXT("Dispatch.Delivered"):TEXT("Dispatch.Finished")):
            Working?TEXT("Dispatch.Working"):TEXT("Dispatch.Available"));
        Row.Objective=FText::FromString(AssignmentStep(I));
        Entries.Add(MoveTemp(Row));
    }
    const FText Summary=FText::FormatNamed(LogText(TEXT("Dispatch.Filed")),TEXT("count"),FiledCount());
    FString Header=Summary.ToString();
    if(PilotLog.bCircuitFiled) Header+=TEXT("    ")+LogText(TEXT("Dispatch.CircuitBadge")).ToString();
    ShowFieldPanel(MakeExpeditionDesk(Entries,FMath::Max(0,PilotLog.Assignment),FText::FromString(Header),
        [this](int I){TrackAssignment(I);},FSimpleDelegate::CreateUObject(this,&ASurveyPawn::CloseNavigation)));
}

bool ASurveyPawn::TargetSample(FSurveyFix& Point,EFieldExposure& Kind) const
{
    if(bFlying || bRiding || Station.Attached()) return false;
    if(BodyFrame==ESurveyBody::Meridian)
    {
        FHitResult Hit;
        if(QuarryCommission.bObserved || !SightedExposure(Hit)) return false;
        Kind=EFieldExposure::CutA; Point=FSurveyFix::At(Hit.ImpactPoint,BodyFrame,GetWorld());
        return true;
    }
    auto* District=CurrentDistrict();
    FFieldObservation Reading;
    if(!District || !SightField(*District,Reading)) return false;
    const auto* Book=Investigation(BodyFrame);
    if(Book && Book->EvidenceComplete()) return false;
    Point=Reading.Site; Kind=Reading.Exposure;
    return true;
}

void ASurveyPawn::PulseScanner()
{
    if(bRiding || !SurveySystem::IsLandable(BodyFrame)) return;
    Scan();
    ScanUntil=0.;
    const FVector Sight=Camera->GetComponentLocation(),Ray=Camera->GetForwardVector();
    FCollisionQueryParams Query(SCENE_QUERY_STAT(SuitProbeSight),false,this);
    FHitResult Hit;
    const FVector Focus=GetWorld()->LineTraceSingleByChannel(Hit,Sight,Sight+Ray*2400.,ECC_GameTraceChannel1,Query)?
        Hit.ImpactPoint:Sight+Ray*2400.;
    const FVector Shoulder=GetActorLocation()+GetActorRightVector()*23.-GetActorUpVector()*42.;
    ReachForControl(Shoulder+(Focus-Shoulder).GetSafeNormal()*40.);
    bUseSuitPanel=false;
    const ESurveyBody Body=BodyFrame;
    CrewHandContact::OnTouch(*this,[this,Focus,Body]{
        if(BodyFrame!=Body || bFlying || bRiding || Crew.Place!=ECrewPlace::Ground)return;
        const FVector Tip=Suit->GloveSurface(1,true);
        Ship->LaunchProbe(Body,Tip,(Focus-Tip).GetSafeNormal());
    });
}

void ASurveyPawn::TickSampler(APlayerController& PC,double Dt)
{
    if(bFlying || bRiding){AcquireTime=0.;return;}
    FVector Impact;
    if(Ship->AdvanceProbe(BodyFrame,Impact))
    {
        bool Found=false;
        if(auto* Site=CurrentDistrict()){ScanPoint=Site->SignalPoint(Investigation(BodyFrame));Found=true;}
        else if(BodyFrame==ESurveyBody::Meridian)
        {
            for(TActorIterator<AQuarryBasaltOutcrop> It(GetWorld());It;++It){ScanPoint=It->GetActorLocation();Found=true;break;}
        }
        const double Range=FiledCount()?220.:80.;
        const double Distance=FVector::Dist(Impact,ScanPoint)*.01;
        if(Found && Distance<=Range)
        {
            ScanUntil=GetWorld()->GetTimeSeconds()+12.;
            Report(FString::Printf(TEXT("%s   %.0f m"),*LogText(TEXT("Sample.Signal")).ToString(),Distance));
        }
        else Report(LogText(TEXT("Sample.Empty")).ToString()+TEXT("   ")+
            FText::FormatNamed(LogText(TEXT("Sample.Range")),TEXT("range"),int32(Range)).ToString());
    }
    if(AcquireTime<=0. && !PC.WasInputKeyJustPressed(EKeys::F)) return;
    FSurveyFix Fix;
    EFieldExposure Kind;
    const bool Valid=TargetSample(Fix,Kind);
    if(AcquireTime<=0.)
    {
        if(Valid){AcquirePoint=Fix;AcquireExposure=Kind;AcquireTime=.001;}
        return;
    }
    if(!Valid || Kind!=AcquireExposure || FVector::DistSquared(Fix.Resolve(GetWorld()),AcquirePoint.Resolve(GetWorld()))>FMath::Square(65.))
    {
        AcquireTime=0.; Report(LogText(TEXT("Sample.Lost")).ToString()); return;
    }
    AcquireTime+=FMath::Min(Dt,.12);
    if(AcquireTime>=1.10)
    {
        AcquireTime=0.; InteractWithSurveySite(); RefreshFieldMarkers();
    }
}

void ASurveyPawn::RefreshFieldMarkers()
{
    if(!FieldStakes || !FieldTags) return;
    FieldStakes->ClearInstances(); FieldTags->ClearInstances();
    TArray<FVector> Points;
    if(BodyFrame==ESurveyBody::Meridian && QuarryCommission.bObserved) Points.Add(QuarryCommission.Exposure.Resolve(GetWorld()));
    if(const auto* Book=Investigation(BodyFrame))
        for(const auto& Observation:Book->Observations) Points.Add(Observation.Site.Resolve(GetWorld()));
    if(Points.IsEmpty()) return;
    const FVector Anchor=Points[0];
    FieldStakes->SetWorldLocation(Anchor); FieldTags->SetWorldLocation(Anchor);
    for(FVector P:Points)
    {
        const FVector Up=SurveySystem::LocalCm(BodyFrame,P,GetWorld()).GetSafeNormal();
        const FQuat Q=FQuat::FindBetweenNormals(FVector::ZAxisVector,Up);
        FieldStakes->AddInstance(FTransform(Q,P-Anchor+Up*19.,FVector(.035,.035,.40)));
        FieldTags->AddInstance(FTransform(Q,P-Anchor+Up*43.,FVector(.13,.13,.08)));
    }
    if(BodyFrame==ESurveyBody::Rime && Points.Num()==2)
    {
        const FVector Span=Points[1]-Points[0],Up=SurveySystem::LocalCm(BodyFrame,Anchor,GetWorld()).GetSafeNormal();
        FieldTags->AddInstance(FTransform(FQuat::FindBetweenNormals(FVector::ZAxisVector,Span.GetSafeNormal()),
            Span*.5+Up*43.,FVector(.014,.014,Span.Size()*.01)));
    }
}
