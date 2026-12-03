#include "FieldDispatch.h"

bool FFieldDispatch::Valid() const
{
    if(!FMath::IsFinite(CoreK) || !FMath::IsWithinInclusive(CoreK,100.,290.) ||
       !FMath::IsFinite(CheckpointK) || !FMath::IsWithinInclusive(CheckpointK,100.,290.) ||
       !FMath::IsFinite(BatteryWh) || !FMath::IsWithinInclusive(BatteryWh,0.,11.) ||
       !FMath::IsFinite(CheckpointWh) || !FMath::IsWithinInclusive(CheckpointWh,0.,11.) ||
       !FMath::IsFinite(ProbeSeconds) || !FMath::IsWithinInclusive(ProbeSeconds,0.,8.) ||
       !FMath::IsFinite(PenetrationM) || !FMath::IsWithinInclusive(PenetrationM,0.,.10) ||
       Recommendation<0 || Recommendation>2 || SoundingsM.Num()>3 || !Window.Valid() || !CheckpointWindow.Valid()) return false;
    for(double Depth:SoundingsM)if(!FMath::IsFinite(Depth) || Depth<0. || Depth>.10)return false;
    return true;
}

void FFieldDispatch::Cool(double Seconds)
{
    constexpr double BayK=285.,ConductanceWK=.58,CompressorW=510.,ThermostatK=124.5;
    for(double Left=Seconds;Left>UE_DOUBLE_SMALL_NUMBER;)
    {
        const double Dt=FMath::Min(Left,.10);Left-=Dt;
        const double LeakJ=ConductanceWK*(BayK-CoreK)*Dt+Window.Step(CoreK,BayK,Dt);
        // The transport refrigerator reaches 32% of the Carnot coefficient of performance.
        const double COP=.32*CoreK/FMath::Max(1.,BayK-CoreK);
        const double WantedJ=FMath::Max(0.,(CoreK-ThermostatK)*CaseCapacityJK+LeakJ);
        const double ElectricJ=bCooler?FMath::Min3(CompressorW*Dt,BatteryWh*3600.,WantedJ/COP):0.;
        BatteryWh=FMath::Max(0.,BatteryWh-ElectricJ/3600.);
        CoreK+=(LeakJ-ElectricJ*COP)/CaseCapacityJK;
    }
}

void FFieldDispatch::StoreCheckpoint()
{
    CheckpointK=CoreK;CheckpointWh=BatteryWh;CheckpointWindow=Window;
    ProbeSeconds=0.;PenetrationM=0.;
}
void FFieldDispatch::RestoreCheckpoint(int Leg)
{
    CoreK=CheckpointK;BatteryWh=CheckpointWh;Window=CheckpointWindow;bCooler=false;
    ProbeSeconds=0.;PenetrationM=0.;Recommendation=0;
    if(SoundingsM.Num()>Leg)SoundingsM.SetNum(Leg);
}

void FFieldDispatch::Sound(int Site,bool Loading,double Seconds)
{
    // The same 90 N test load acts on the reference insert and two different pieces of ground.
    constexpr double StiffnessNM[]={160000.,22000.,4000.};
    constexpr double RelaxationS[]={.55,.86,1.18};
    const int I=FMath::Clamp(Site,0,2);
    const double Goal=Loading?90./StiffnessNM[I]:0.;
    PenetrationM+=(Goal-PenetrationM)*(1.-FMath::Exp(-Seconds/RelaxationS[I]));
    ProbeSeconds=Loading?FMath::Min(8.,ProbeSeconds+Seconds):0.;
    if(ProbeSeconds>=4.5 && SoundingsM.Num()==Site)SoundingsM.Add(PenetrationM);
}

bool FFieldDispatch::FirmShelf(int Answer) const
{
    return (Answer==1 || Answer==2) && HasReading(1) && HasReading(2) &&
        SoundingsM[Answer]<SoundingsM[3-Answer];
}
