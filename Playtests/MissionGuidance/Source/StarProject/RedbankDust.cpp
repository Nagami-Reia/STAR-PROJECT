#include "RedbankDust.h"

#include <cmath>

namespace SurveyWeather
{
namespace
{
    constexpr double HalfLength=29., DustHeight=3., Opacity=430.;
    // This triangular strip of loading ground is widest at the middle of the working road.
    double AlongRoad(double East) { return FMath::Max(0.,1.-FMath::Abs(East-105.)/HalfLength); }
}
void FRedbankDust::Reset() { LoadKg=320.; SettledKg=0.; FMemory::Memzero(AirKg); }
double FRedbankDust::CrosswindMS(double Elapsed,double RegionalNorthMS)
{
    const double Gust=.5+.5*std::cos(2.*UE_DOUBLE_PI*(std::fmod(Elapsed,108.)-23.)/108.);
    return -FMath::Clamp(1.25+2.8*Gust-.25*RegionalNorthMS,.35,6.);
}
void FRedbankDust::Step(double Seconds,double Start,double RegionalNorthMS)
{
    // The crusher discharges into its exposed loading trough once per conveyor cycle.
    // Settled fines recirculate when the belt returns to the loading plant.
    while (Seconds>1.e-9)
    {
        const double Dt=FMath::Min(.20,Seconds);
        const double T=Start+.5*Dt;
        const double Phase=std::fmod(T,108.);
        const double Drift=-CrosswindMS(T,RegionalNorthMS);
        const double Fraction=Drift*Dt/WidthM;
        const double Settling=-std::expm1(-Dt/12.);
        // The wall and roof at y=4 m intercept dust moving into the crosswind shelter.
        double Incoming=0.;
        for (int B=0; B<Bands; ++B)
        {
            const double Before=AirKg[B], Fall=Before*Settling;
            const double Flow=(Before-Fall)*Fraction;
            SettledKg+=Fall;
            AirKg[B]=Before-Fall-Flow+Incoming;
            Incoming=Flow;
            if (B==17) {SettledKg+=.98*Incoming; Incoming*=.02;}
        }
        SettledKg+=Incoming;
        const double Pulse=Phase>=7. && Phase<=54.?FMath::Square(std::sin(UE_DOUBLE_PI*.5*(Phase-7.)/47.)):0.;
        const double Released=FMath::Min(LoadKg,1.15*Dt*Pulse);
        LoadKg-=Released; AirKg[0]+=Released;
        const double Recovered=SettledKg*-std::expm1(-Dt/88.);
        SettledKg-=Recovered; LoadKg+=Recovered;
        Start+=Dt; Seconds-=Dt;
    }
}
bool FRedbankDust::InGallery(double E,double N,double H) const
{
    return E>=76. && E<=134. && FMath::Abs(N-GalleryY)<1.85 && H>=0. && H<=3.15;
}
double FRedbankDust::Extinction(double E,double N,double H) const
{
    const double Row=(NorthEdgeM-N)/WidthM-.5;
    const int B=FMath::FloorToInt(Row);
    auto At=[&](int I){return I>=0 && I<Bands?AirKg[I]:0.;};
    const double Dust=FMath::Lerp(At(B),At(B+1),Row-B);
    // AlongRoad integrates to HalfLength, the vertical exponential integrates to DustHeight.
    return Opacity*Dust*AlongRoad(E)*std::exp(-FMath::Max(0.,H)/DustHeight)/(HalfLength*WidthM*DustHeight);
}
double FRedbankDust::MassKg() const
{
    double Total=LoadKg+SettledKg;
    for (double Value:AirKg) Total+=Value;
    return Total;
}
void FRedbankDust::Pack(TArray<double>& Out) const
{
    Out.Add(LoadKg); Out.Add(SettledKg); Out.Append(AirKg,Bands);
}
bool FRedbankDust::ValidData(TConstArrayView<double> Values)
{
    if (Values.Num()!=PackedCount) return false;
    double Sum=0.;
    for (double V:Values) {if (!FMath::IsFinite(V) || V<0.) return false; Sum+=V;}
    return FMath::Abs(Sum-320.)<.001;
}
bool FRedbankDust::Unpack(TConstArrayView<double> Values)
{
    if (!ValidData(Values)) return false;
    LoadKg=Values[0]; SettledKg=Values[1];
    FMemory::Memcpy(AirKg,Values.GetData()+2,sizeof(AirKg)); return true;
}
}
