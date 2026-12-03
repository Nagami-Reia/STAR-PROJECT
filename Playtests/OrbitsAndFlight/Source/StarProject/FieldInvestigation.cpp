#include "SurveyJournal.h"

namespace
{
double SeparationM(const FSurveyFix& A,const FSurveyFix& B)
{
    const double Chord=FVector::Distance(A.Direction.GetSafeNormal(),B.Direction.GetSafeNormal());
    return 2.*SurveySystem::RadiusM(A.Body)*FMath::Asin(FMath::Min(1.,.5*Chord));
}
}

const FFieldObservation* FFieldInvestigation::Reading(EFieldExposure Exposure) const
{
    return Observations.FindByPredicate([Exposure](const auto& O) { return O.Exposure==Exposure; });
}

double FFieldInvestigation::ContactDistanceM() const
{
    return Body==ESurveyBody::Rime && Observations.Num()==2 ?
        SeparationM(Observations[0].Site,Observations[1].Site) : 0.;
}

bool FFieldInvestigation::EvidenceComplete() const
{
    switch(Body)
    {
    case ESurveyBody::Ferrum: return Reading(EFieldExposure::CutA) && Reading(EFieldExposure::CutB);
    case ESurveyBody::Rime: return ContactDistanceM()>=8.;
    case ESurveyBody::Cinder: return Reading(EFieldExposure::FlowOverlap)!=nullptr;
    default: return false;
    }
}

bool FFieldInvestigation::Record(const FFieldObservation& O)
{
    if(IsFiled() || O.Site.Body!=Body || !O.Site.Valid() || !FMath::IsFinite(O.IronMassPercent)) return false;
    switch(Body)
    {
    case ESurveyBody::Ferrum:
        if((O.Exposure!=EFieldExposure::CutA && O.Exposure!=EFieldExposure::CutB) ||
            Reading(O.Exposure) || O.IronMassPercent<0. || O.IronMassPercent>100.) return false;
        break;
    case ESurveyBody::Rime:
        if(O.Exposure!=EFieldExposure::IceRockContact || O.IronMassPercent!=0. || Observations.Num()>=2 ||
            (Observations.Num()==1 && SeparationM(Observations[0].Site,O.Site)<8.)) return false;
        break;
    case ESurveyBody::Cinder:
        if(O.Exposure!=EFieldExposure::FlowOverlap || O.IronMassPercent!=0. || !Observations.IsEmpty()) return false;
        break;
    default: return false;
    }
    Observations.Add(O);
    return true;
}

bool FFieldInvestigation::Supports(EFieldFinding Choice) const
{
    if(!EvidenceComplete()) return false;
    if(Body==ESurveyBody::Ferrum)
    {
        const double A=Reading(EFieldExposure::CutA)->IronMassPercent;
        const double B=Reading(EFieldExposure::CutB)->IronMassPercent;
        return (A>B && Choice==EFieldFinding::ProspectA) || (B>A && Choice==EFieldFinding::ProspectB);
    }
    if(Body==ESurveyBody::Rime) return Choice==EFieldFinding::MappedContact;
    return Body==ESurveyBody::Cinder && Choice==EFieldFinding::SmoothFlowFirst;
}

bool FFieldInvestigation::File(EFieldFinding Choice)
{
    if(!bAccepted || IsFiled() || !Supports(Choice)) return false;
    Finding=Choice;
    return true;
}

bool FFieldInvestigation::Valid() const
{
    if(!SurveySystem::IsLandable(Body) || Body==ESurveyBody::Meridian || Observations.Num()>2) return false;
    FFieldInvestigation Replay;
    Replay.Body=Body;
    for(const auto& O : Observations)
        if(!Replay.Record(O)) return false;
    return !IsFiled() || (bAccepted && Replay.Supports(Finding));
}
