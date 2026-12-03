#include "StationPowerWatch.h"
#include "SurveyEphemeris.h"
#include "SurveyEventCalendar.h"

namespace
{
double StationDisc(double Epoch,double Offset)
{
    const auto Orbit=SurveyEphemeris::StationRelative(Epoch);
    const FVector Pole=FVector::CrossProduct(Orbit.PositionM,Orbit.VelocityMS).GetSafeNormal();
    const FVector Eye=SurveyEphemeris::Planet(ESurveyBody::Meridian,Epoch).PositionM+
        FQuat(Pole,Offset).RotateVector(Orbit.PositionM);
    return SurveyEphemeris::SunFraction(Eye,Epoch);
}
}

bool FStationPowerWatch::SelectWindow(double Now,double Offset)
{
    const bool Filed=bComplete;
    *this=FStationPowerWatch{};
    bComplete=Filed;Phase=EWatchPhase::Dispatch;
    if(FMath::Abs(FMath::UnwindRadians(Offset))<.00002)
    {
        const auto* Event=SurveyEventCalendar().FindByPredicate([&](const FSurveyEclipse& E){
            return E.Observer==TEXT("Research Station") && E.Occluder==TEXT("Meridian") && E.Depth>.98 && E.Begin>=Now+80.;});
        if(Event)
        {
            Ingress=Event->Begin;Peak=Event->Peak;Egress=Event->End;bCatalogue=true;return true;
        }
    }
    // Legacy station offsets and epochs beyond the published station calendar use the same propagated orbit.
    // Exclude partial silhouettes from inferior-planet transits with a deep-shadow test.
    const double Start=Now+80.,End=Start+18000.;
    auto Contact=[&](double A,double B,bool Entering)
    {
        for(int I=0;I<23;++I)
        {
            const double Mid=(A+B)*.5;
            if((StationDisc(Mid,Offset)<.99999)==Entering) B=Mid;else A=Mid;
        }
        return (A+B)*.5;
    };
    bool Bright=StationDisc(Start,Offset)>=.99999,Dark=false;
    for(double T=Start+30.;T<=End;T+=30.)
    {
        const double Fraction=StationDisc(T,Offset);
        const bool NextBright=Fraction>=.99999;
        if(Bright && !NextBright) {Ingress=Contact(T-30.,T,true);Dark=false;}
        if(Ingress>0. && Fraction<.02) Dark=true;
        if(!Bright && NextBright && Ingress>0.)
        {
            if(Dark){Egress=Contact(T-30.,T,false);Peak=.5*(Ingress+Egress);return true;}
            Ingress=0.;
        }
        Bright=NextBright;
    }
    Ingress=Peak=Egress=0.;return false;
}

void FStationPowerWatch::Start()
{
    PrimaryWh=118.;ReserveWh=ReserveCapacityWh;TenderWh=0.;
    BrownoutSeconds=SolarWh=ConsumedWh=WasteWh=ChargeLossWh=0.;
    bOven=true;bTie=false;bUmbra=false;
    Phase=EWatchPhase::Waiting;
}

void FStationPowerWatch::Step(double Dt,double SolarFraction,double Epoch,bool ConnectTender,double IrradianceWM2)
{
    if(Phase!=EWatchPhase::OnWatch || Dt<=0.) return;
    const double Sun=FMath::Clamp(SolarFraction,0.,1.);
    bUmbra|=Sun<.015 && Epoch>=Ingress;
    const double Incoming=4.5*.25*FMath::Max(0.,IrradianceWM2)*Sun*Dt/3600.;
    const double Essential=(EssentialW+(bOven?OvenW:0.))*Dt/3600.;
    const double Requested=ConnectTender && bUmbra?FMath::Clamp(GoalWh-TenderWh,0.,LinkW*Dt/3600.*LinkEfficiency)/LinkEfficiency:0.;
    SolarWh+=Incoming;
    const double LimitPrimary=PrimaryWh,LimitReserve=bTie?FMath::Min(ReserveWh,320.*Dt/3600.):0.;
    const double Available=Incoming+LimitPrimary+LimitReserve;
    const double Paid=FMath::Min(Available,Essential);
    const double Link=FMath::Min(FMath::Max(0.,Available-Paid),Requested);
    ConsumedWh+=Paid;TenderWh+=Link*LinkEfficiency;ChargeLossWh+=Link*(1.-LinkEfficiency);
    const double Balance=Incoming-Paid-Link;
    if(Balance>=0.)
    {
        const double Charge=FMath::Min(PrimaryCapacityWh-PrimaryWh,Balance);
        PrimaryWh+=Charge;WasteWh+=Balance-Charge;
    }
    else
    {
        const double FromPrimary=FMath::Min(PrimaryWh,-Balance);
        PrimaryWh-=FromPrimary;ReserveWh=FMath::Max(0.,ReserveWh-(-Balance-FromPrimary));
    }
    if(Paid+.000001<Essential) BrownoutSeconds+=Dt;
    else BrownoutSeconds=FMath::Max(0.,BrownoutSeconds-Dt*.5);
    if(BrownoutSeconds>=8. || (Epoch>Egress+65. && TenderWh<GoalWh-.001)) Phase=EWatchPhase::Missed;
    else if(bUmbra && Epoch>Peak && Sun>.78 && TenderWh>=GoalWh-.001)
    {Phase=EWatchPhase::Safe;bComplete=true;}
}

bool FStationPowerWatch::Valid() const
{
    if(uint8(Phase)>uint8(EWatchPhase::Missed)) return false;
    for(double Value:{Ingress,Peak,Egress,PrimaryWh,ReserveWh,TenderWh,BrownoutSeconds,SolarWh,ConsumedWh,WasteWh,ChargeLossWh})
        if(!FMath::IsFinite(Value) || Value<-.000001) return false;
    if(PrimaryWh>PrimaryCapacityWh+.001 || ReserveWh>ReserveCapacityWh+.001 || TenderWh>GoalWh+.001) return false;
    return !Open() || (Ingress==0. && Phase==EWatchPhase::Dispatch) || (Ingress<Peak && Peak<Egress);
}
