#include "PortFlightLog.h"
#include "MeridianLayout.h"
#include "PortCraftPerformance.h"

void FPortFlightLog::SupplyLegacyTanks()
{
    FuelKg=CheckpointFuelKg=FPortCraftPerformance::Get(Rig).TankKg;
    for(int I=0;I<NearbyTraffic.Num();++I)
        NearbyTraffic[I].FuelKg=FPortCraftPerformance::Get(PortFlight::TrafficRig(I)).TankKg;
}

bool FPortFlightLog::Valid() const
{
    if(uint8(Phase)>uint8(EPortFlightPhase::Missed) || uint8(Contract)>uint8(EPortContract::GlassTide) ||
        !SurveySystem::IsLandable(Body) || Completed<0 || (Completed&~59)!=0 || Difficulty<0 || Difficulty>2 ||
        Leg<0 || Leg>2 || Rig<0 || Rig>2 || Traffic<0 || Traffic>16 || Pulses<0 || Pulses>100000) return false;
    if(!Air.Valid() || !Samples.Valid() || RouteEdition<0 || RouteEdition>1 || NearbyTraffic.Num()>16) return false;
    const double Capacity=FPortCraftPerformance::Get(Rig).TankKg;
    if(!FMath::IsFinite(FuelKg) || !FMath::IsWithinInclusive(FuelKg,0.,Capacity) ||
        !FMath::IsFinite(CheckpointFuelKg) || !FMath::IsWithinInclusive(CheckpointFuelKg,0.,Capacity)) return false;
    for(int I=0;I<NearbyTraffic.Num();++I)
    {
        const auto& Unit=NearbyTraffic[I];
        if(!FMath::IsFinite(Unit.FuelKg) || !FMath::IsWithinInclusive(Unit.FuelKg,0.,FPortCraftPerformance::Get(PortFlight::TrafficRig(I)).TankKg))return false;
        if(Unit.PositionM.ContainsNaN() || Unit.VelocityMS.ContainsNaN() || Unit.AnglesDeg.ContainsNaN() ||
            Unit.PositionM.GetAbsMax()>1.e6 || Unit.VelocityMS.Size()>1500. || Unit.AnglesDeg.GetAbsMax()>720.) return false;
    }
    if(HullContactCount<0 || !FMath::IsFinite(HullContactKJ) || HullContactKJ<0.)return false;
    if(PositionM.ContainsNaN() || VelocityMS.ContainsNaN() || PositionM.GetAbsMax()>1.e6 || VelocityMS.Size()>1500.) return false;
    for(double F:{Throttle,Integrity,Link,Recharge,CheckpointIntegrity})
        if(!FMath::IsFinite(F) || F<0. || F>1.) return false;
    for(double F:{Yaw,Pitch,Bank,Seconds,LegSeconds}) if(!FMath::IsFinite(F)) return false;
    return Seconds>=0. && LegSeconds>=0.;
}

double FPortFlightLog::Deadline() const
{
    if(Contract==EPortContract::Circuit || IsFieldWork()) return 0.;
    const double Durations[]={95.,68.,48.};
    const double Approach=RouteEdition && Contract==EPortContract::Express?(Leg==1?84.:Leg==2?18.:0.):0.;
    return Durations[FMath::Clamp(Difficulty,0,2)]+(Contract==EPortContract::Redbank?8.:0.)+Approach;
}

double FPortFlightLog::RequiredLink() const
{
    return (Contract==EPortContract::Circuit?2.5:Leg==2?5.:3.5)+Difficulty*.50;
}

void FPortFlightLog::Start(EPortContract NewContract,ESurveyBody NewBody,bool Retry)
{
    const int32 KeepLeg=Retry?Leg:0;
    const double KeepSignal=Retry?CheckpointIntegrity:1.;
    if(!Retry) {RouteEdition=1;Samples=FFieldDispatch{};}
    else Samples.RestoreCheckpoint(KeepLeg);
    NearbyTraffic.Reset();
    Contract=NewContract;Body=NewBody;Phase=EPortFlightPhase::Flying;Leg=KeepLeg;
    Integrity=CheckpointIntegrity=KeepSignal;
    PositionM=KeepLeg?PortFlight::GateM(Contract,KeepLeg-1,RouteEdition)+FVector(8.,0.,1.):FVector(0.,0.,RouteEdition?1.80:32.);
    VelocityMS=RouteEdition?FVector::ZeroVector:FVector(12.,0.,0.);
    Yaw=Pitch=Bank=0.;Throttle=.42;LegSeconds=0.;Link=0.;Recharge=1.;
    bRouteAssist=true;bReleasedClaim=false;bGearDown=RouteEdition && !KeepLeg;
    if(!Retry) {Seconds=0.;Pulses=0.;bWingAtRelay=false;}
    if(Contract!=EPortContract::Circuit) Rig=Contract==EPortContract::ColdChain?1:Contract==EPortContract::ShelfSurvey?2:0;
    if(!Retry) CheckpointFuelKg=FPortCraftPerformance::Get(Rig).TankKg;
    FuelKg=CheckpointFuelKg;
    if(IsAirCover())
    {
        if(!Retry)Air=FAirCover{};
        Air.BeginPass(Leg,Retry);
    }
}

void FPortFlightLog::MigrateAirCover()
{
    if(!IsAirCover())return;
    Air=FAirCover{};Air.BeginPass(Leg,false);
    if(InFlight()){LegSeconds=0.;Link=0.;}
    if(Phase==EPortFlightPhase::Safe)Air.Defeated=3;
}

void FPortFlightLog::AdvanceAirCover(double Dt,bool Airborne,bool InFrame)
{
    if(!InFlight() || !IsAirCover() || Dt<=0.)return;
    Seconds+=Dt;LegSeconds+=Dt;
    Air.Tick(Dt,Leg,Difficulty,Airborne,InFrame,Integrity);
    if(Integrity<=0. || LegSeconds>=Deadline()){Phase=EPortFlightPhase::Missed;return;}
    if(Air.BreakAway<1.55)return;
    Air.Defeated=Leg+1;
    if(Leg==2){Phase=EPortFlightPhase::Safe;Completed|=1<<uint8(Contract);return;}
    ++Leg;LegSeconds=0.;Air.BeginPass(Leg,false);
    CheckpointIntegrity=Integrity;CheckpointFuelKg=FuelKg;
}

bool FPortFlightLog::ReleasePulse(bool Inside)
{
    if(!InFlight() || IsFieldWork() || IsAirCover() || Recharge<.995) return false;
    Recharge=0.;++Pulses;
    if(Inside) bReleasedClaim=true;
    return true;
}

void FPortFlightLog::AdvanceLink(double Dt,bool Holding,bool Inside)
{
    if(!InFlight() || IsFieldWork() || IsAirCover() || Dt<=0.) return;
    Seconds+=Dt;LegSeconds+=Dt;Recharge=FMath::Min(1.,Recharge+Dt/5.2);
    const bool Claim=Contract==EPortContract::Express && Leg>0 && !bReleasedClaim;
    if(Inside && Holding && !Claim) Link=FMath::Min(1.,Link+Dt/RequiredLink());
    else if(!Inside) Link=FMath::Max(0.,Link-Dt*.028);
    const double Limit=Deadline();
    if(Limit>0. && LegSeconds>Limit*.55)
    {
        const double Loss=Dt/(Limit*.64)*(Claim?1.22:1.)*(bWingAtRelay?.74:1.);
        Integrity=FMath::Max(0.,Integrity-Loss);
    }
    if(Link>=1.)
    {
        if(Leg==2)
        {
            Phase=EPortFlightPhase::Safe;
            if(Contract!=EPortContract::Circuit) Completed|=1<<uint8(Contract);
            return;
        }
        ++Leg;LegSeconds=0.;Link=0.;bReleasedClaim=false;
        Integrity=FMath::Min(1.,Integrity+.18);CheckpointIntegrity=Integrity;CheckpointFuelKg=FuelKg;
    }
    else if(Integrity<=0. || (Limit>0. && LegSeconds>=Limit)) Phase=EPortFlightPhase::Missed;
}

void FPortFlightLog::AdvanceField(double Dt,bool Holding,bool Steady,int ShelfChoice)
{
    if(!InFlight() || !IsFieldWork() || Dt<=0.)return;
    Seconds+=Dt;LegSeconds+=Dt;
    bool Handled=false;
    if(Contract==EPortContract::ColdChain)
    {
        if(Leg>0)Samples.Cool(Dt);
        if(Samples.CoreK>=FFieldDispatch::LimitK){Phase=EPortFlightPhase::Missed;return;}
        Link=FMath::Clamp(Link+(Steady && Holding?Dt/(3.2+.5*Difficulty):-Dt*.12),0.,1.);
        Handled=Link>=1.;
    }
    else
    {
        if(!Samples.HasReading(Leg))Samples.Sound(Leg,Holding && Steady,Dt);
        Link=FMath::Min(1.,Samples.ProbeSeconds/4.5);
        Handled=Samples.HasReading(Leg);
        if(Handled && Leg==2)
        {
            if(!ShelfChoice)return;
            Samples.Recommendation=ShelfChoice;
            if(!Samples.FirmShelf(ShelfChoice)){Phase=EPortFlightPhase::Missed;return;}
        }
    }
    if(!Handled)return;
    if(Leg==2){Phase=EPortFlightPhase::Safe;Completed|=1<<uint8(Contract);return;}
    ++Leg;Link=0.;LegSeconds=0.;CheckpointFuelKg=FuelKg;Samples.StoreCheckpoint();
}

namespace PortFlight
{
EPortContract LocalContract(ESurveyBody Body)
{
    switch(Body)
    {
        case ESurveyBody::Meridian:return EPortContract::Express;
        case ESurveyBody::Ferrum:return EPortContract::Redbank;
        case ESurveyBody::Rime:return EPortContract::ColdChain;
        case ESurveyBody::Cinder:return EPortContract::ShelfSurvey;
        default:return EPortContract::Circuit;
    }
}
const TCHAR* ContractName(EPortContract Job)
{
    switch(Job) {case EPortContract::GlassTide:return TEXT("Air Cover");case EPortContract::Express:return TEXT("The Last Green Signal");case EPortContract::Redbank:return TEXT("Six at Redbank");case EPortContract::ColdChain:return TEXT("A Sample of Winter");case EPortContract::ShelfSurvey:return TEXT("The Sounding Line");default:return TEXT("Open circuit");}
}
const TCHAR* LegName(EPortContract Job,int Leg)
{
    if(Job==EPortContract::GlassTide){static const TCHAR* Waves[]={TEXT("Advance scout"),TEXT("Strike leader"),TEXT("Last escort")};return Waves[FMath::Clamp(Leg,0,2)];}
    static const TCHAR* Names[5][3]={{TEXT("Departure block"),TEXT("Viaduct repeater"),TEXT("Exchange line")},
        {TEXT("Tram shelter"),TEXT("Old pump house"),TEXT("Recovery carrier")},
        {TEXT("North gate"),TEXT("Turn beacon"),TEXT("Apron return")},
        {TEXT("Sledge pickup"),TEXT("North rift bench"),TEXT("Coldstep archive")},
        {TEXT("Calibration stand"),TEXT("West shelf"),TEXT("East shelf")}};
    return Names[uint8(Job)][FMath::Clamp(Leg,0,2)];
}
const TCHAR* RadioKey(EPortContract Job,int Leg)
{
    if(Job==EPortContract::GlassTide){static const TCHAR* Calls[]={TEXT("AirOpen"),TEXT("AirSecond"),TEXT("AirLast")};return Calls[FMath::Clamp(Leg,0,2)];}
    static const TCHAR* Keys[5][3]={{TEXT("MeridianOpen"),TEXT("MeridianSecond"),TEXT("MeridianLast")},
        {TEXT("FerrumOpen"),TEXT("FerrumSecond"),TEXT("FerrumLast")},{TEXT("PatrolOpen"),TEXT(""),TEXT("")},
        {TEXT("RimeOpen"),TEXT("RimeBench"),TEXT("RimeReturn")},
        {TEXT("CinderOpen"),TEXT("CinderWest"),TEXT("CinderEast")}};
    return Keys[uint8(Job)][FMath::Clamp(Leg,0,2)];
}
const TCHAR* DifficultyName(int D)
{
    static const TCHAR* Names[]={TEXT("Assisted"),TEXT("Line pilot"),TEXT("Senior pilot")};
    return Names[FMath::Clamp(D,0,2)];
}
const TCHAR* RigName(int D)
{
    static const TCHAR* Names[]={TEXT("Tern"),TEXT("Wisp"),TEXT("Bale")};
    return Names[FMath::Clamp(D,0,2)];
}
int TrafficRig(int Index)
{
    if(Index==0 || (Index>3 && Index%7==0)) return 2;
    return Index==1 || (Index>3 && Index%5==0)?0:1;
}
FVector GateM(EPortContract Job,int Leg,int Edition)
{
    if(Job==EPortContract::GlassTide){static const FVector Field[]={{105.,-66.,64.},{205.,-92.,78.},{270.,-25.,90.}};return Field[FMath::Clamp(Leg,0,2)];}
    if(Edition && Job==EPortContract::Express)
    {
        const double X[]={MeridianLayout::AirportStationM+38.,MeridianLayout::CityStationM-3100.,MeridianLayout::CityStationM-48.};
        const double NorthOffset[]={-10.,-22.,-24.},Height[]={24.,108.,47.};
        const int I=FMath::Clamp(Leg,0,2);
        return FVector(X[I]-3.,MeridianLayout::RailNorthM(X[I])+NorthOffset[I]+18.2,Height[I]);
    }
    if(Edition && Job==EPortContract::Redbank)
    {
        // District coordinates start 4 m east and 18.5 m south of the cargo pad.
        static const FVector Sites[]={{92.,17.,27.},{154.,59.,42.},{476.,-102.,61.}};
        return Sites[FMath::Clamp(Leg,0,2)];
    }
    if(Job==EPortContract::ColdChain)
    {
        static const FVector Sites[]={{39.5,12.95,8.},{390.,2070.,12.},{153.5,35.8,8.}};
        return Sites[FMath::Clamp(Leg,0,2)];
    }
    if(Job==EPortContract::ShelfSurvey)
    {
        static const FVector Sites[]={{40.7,13.48,8.},{-540.,1265.,9.},{1060.,1280.,9.}};
        return Sites[FMath::Clamp(Leg,0,2)];
    }
    // Tangent-frame distances from each port's operations pad. Z is clearance above local ground.
    static const FVector Route[3][3]={{{410.,91.,68.},{1060.,-135.,99.},{1790.,125.,115.}},
        {{360.,-95.,56.},{815.,137.,78.},{1340.,-72.,91.}},{{420.,160.,85.},{910.,-220.,140.},{45.,42.,62.}}};
    return Route[uint8(Job)][FMath::Clamp(Leg,0,2)];
}
}
