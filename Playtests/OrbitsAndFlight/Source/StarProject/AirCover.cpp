#include "AirCover.h"

bool FAirStores::Valid() const
{
    return FMath::IsWithinInclusive(Rounds,0,FullRounds) && FMath::IsWithinInclusive(Radar,0,FullRadar) &&
        FMath::IsWithinInclusive(Infrared,0,FullInfrared) && FMath::IsWithinInclusive(Chaff,0,FullChaff) &&
        FMath::IsWithinInclusive(Flares,0,FullFlares);
}

FVector FAirShot::Position(double Time) const
{
    const double T=FMath::Clamp(Time/Duration(),0.,1.);
    return FMath::Lerp(FromM,EndM,T)+FVector::UpVector*((Store==EAirStore::ActiveRadar?6.:2.)*FMath::Sin(UE_PI*T));
}

bool FAirCover::Valid() const
{
    if(!Stores.Valid() || !ReserveAtCheckpoint.Valid() || (Selected!=EAirStore::ActiveRadar && Selected!=EAirStore::Infrared) ||
        uint8(Warning)>uint8(EAirWarning::Infrared) || Condition<0 || Condition>12 || Defeated<0 || Defeated>3 ||
        Deflections<0 || CheckpointDeflections<0 || IncomingCount<0 || Shots.Num()>6)return false;
    for(double V:{Track,Heat,GunWait,RailWait,DispenserWait,WarningLeft,NextWarning,BreakAway})
        if(!FMath::IsFinite(V) || V<0. || V>60.)return false;
    for(const auto& Shot:Shots)
        if((Shot.Store!=EAirStore::ActiveRadar && Shot.Store!=EAirStore::Infrared) || Shot.FromM.ContainsNaN() ||
            Shot.EndM.ContainsNaN() || !FMath::IsWithinInclusive(Shot.Age,0.,Shot.Duration()))return false;
    return true;
}

void FAirCover::BeginPass(int32 Leg,bool Retry)
{
    if(Retry){Stores=ReserveAtCheckpoint;Deflections=CheckpointDeflections;}
    else {ReserveAtCheckpoint=Stores;CheckpointDeflections=Deflections;}
    Defeated=Leg;Condition=12;Track=0.;Heat=GunWait=RailWait=DispenserWait=0.;
    Warning=EAirWarning::Clear;WarningLeft=BreakAway=0.;IncomingCount=0;NextWarning=2.6;Shots.Reset();
}

bool FAirCover::Gun(bool OnMark)
{
    if(Stores.Rounds<=0 || GunWait>0. || Heat>=1. || Condition==0)return false;
    Stores.Rounds=FMath::Max(0,Stores.Rounds-3);
    Heat=FMath::Min(1.25,Heat+.14);GunWait=.14;
    if(OnMark)Condition=FMath::Max(0,Condition-1);
    return true;
}

bool FAirCover::Ready(bool VisibleNow,bool InSight) const
{
    return Condition>0 && (Selected==EAirStore::ActiveRadar?VisibleNow && Track>=.95:InSight);
}

bool FAirCover::Launch(bool OnMark,FVector FromM,FVector EndM)
{
    int32& Stock=Selected==EAirStore::ActiveRadar?Stores.Radar:Stores.Infrared;
    if(Stock<=0 || RailWait>0. || Condition==0)return false;
    --Stock;RailWait=.42;
    auto& Shot=Shots.AddDefaulted_GetRef();
    Shot.Store=Selected;Shot.FromM=FromM;Shot.EndM=EndM;Shot.OnMark=OnMark;
    return true;
}

bool FAirCover::Dispense(EAirStore Type)
{
    if((Type!=EAirStore::Chaff && Type!=EAirStore::Flare) || DispenserWait>0.)return false;
    int32& Stock=Type==EAirStore::Chaff?Stores.Chaff:Stores.Flares;
    if(Stock<=0)return false;
    --Stock;DispenserWait=.3;
    if((Type==EAirStore::Chaff && Warning==EAirWarning::Radar) ||
       (Type==EAirStore::Flare && Warning==EAirWarning::Infrared))
    {Warning=EAirWarning::Clear;WarningLeft=0.;++Deflections;}
    return true;
}

void FAirCover::Tick(double Dt,int32 Leg,int32 Difficulty,bool Airborne,bool VisibleNow,double& Hull)
{
    GunWait=FMath::Max(0.,GunWait-Dt);RailWait=FMath::Max(0.,RailWait-Dt);
    DispenserWait=FMath::Max(0.,DispenserWait-Dt);Heat=FMath::Max(0.,Heat-Dt*.28);
    Track=FMath::Clamp(Track+(VisibleNow?Dt:-Dt*2.),0.,1.);
    for(int32 I=Shots.Num()-1;I>=0;--I)
    {
        auto& Shot=Shots[I];Shot.Age+=Dt;
        if(Shot.Age<Shot.Duration())continue;
        if(Shot.OnMark)Condition=FMath::Max(0,Condition-(Shot.Store==EAirStore::ActiveRadar?8:7));
        Shots.RemoveAt(I);
    }
    if(Condition==0){Warning=EAirWarning::Clear;WarningLeft=0.;BreakAway+=Dt;return;}
    if(!Airborne)return;
    if(Warning!=EAirWarning::Clear)
    {
        WarningLeft=FMath::Max(0.,WarningLeft-Dt);
        if(WarningLeft<=0.)
        {Hull=FMath::Max(0.,Hull-.34);Warning=EAirWarning::Clear;}
        return;
    }
    NextWarning=FMath::Max(0.,NextWarning-Dt);
    if(NextWarning<=0.)
    {
        Warning=((Leg+IncomingCount++)%2==0)?EAirWarning::Radar:EAirWarning::Infrared;
        WarningLeft=5.6-Difficulty*.65;NextWarning=5.8-Difficulty*.6;
    }
}

FVector FAirCover::Course(double T,int32 Leg)
{
    const double A=T*(.115+.012*Leg);
    return FVector(235.*FMath::Sin(A),102.*(1.-FMath::Cos(A)),11.*FMath::Sin(2.*A));
}
