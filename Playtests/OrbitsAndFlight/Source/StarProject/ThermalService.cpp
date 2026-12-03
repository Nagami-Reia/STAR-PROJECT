#include "ThermalService.h"
#include "SurveyEphemeris.h"
#include "SurveyOrbitalFrame.h"
#include "StationPowerWatch.h"

namespace
{
constexpr double Sigma=5.670374419e-8;
}

bool FCoreInspectionPort::Valid() const
{
    return FMath::IsFinite(PaneK) && FMath::IsWithinInclusive(PaneK,100.,330.) &&
        FMath::IsFinite(IceKg) && FMath::IsWithinInclusive(IceKg,0.,WaterKg) &&
        FMath::IsFinite(LiquidKg) && LiquidKg>=0. && IceKg+LiquidKg<=WaterKg+1.e-13;
}

double FCoreInspectionPort::IcePressurePa(double TemperatureK)
{
    // Murphy and Koop (2005), equation 7; pressure above planar ice in Pa.
    const double T=FMath::Clamp(TemperatureK,110.01,273.16);
    return FMath::Exp(9.550426-5723.265/T+3.53068*FMath::Loge(T)-.00728332*T);
}

double FCoreInspectionPort::Step(double ColdK,double BayK,double Seconds)
{
    if(Seconds<=0.)return 0.;
    constexpr double GasR=461.52,TransferMS=.021;
    constexpr double FusionK=273.16,FusionJkg=333550.;
    const double Vapour=FMath::Max(0.,WaterKg-IceKg-LiquidKg);
    const double Rho=Vapour/GasVolumeM3;
    const bool Frozen=PaneK<FusionK || (PaneK==FusionK && IceKg>0.);
    const double Saturation=Frozen?IcePressurePa(PaneK)/(GasR*PaneK):
        (611.657*FMath::Exp(17.27*(PaneK-FusionK)/(PaneK-35.86)))/(GasR*PaneK);
    double& Condensed=Frozen?IceKg:LiquidKg;
    const double Transfer=FMath::Clamp(GlassAreaM2*TransferMS*(Rho-Saturation)*Seconds,-Condensed,Vapour);
    const double ToCoreJ=ColdBridgeWK*(PaneK-ColdK)*Seconds;
    const double FromBayJ=BayBridgeWK*(BayK-PaneK)*Seconds;
    Condensed=FMath::Clamp(Condensed+Transfer,0.,WaterKg);
    double Sensible=GlassCapacityJK*(PaneK-FusionK)+FromBayJ-ToCoreJ+(Frozen?LatentJkg:LatentJkg-FusionJkg)*Transfer;
    const double Melt=FMath::Clamp(Sensible/FusionJkg,-LiquidKg,IceKg);
    IceKg-=Melt;LiquidKg+=Melt;Sensible-=Melt*FusionJkg;
    PaneK=FusionK+Sensible/GlassCapacityJK;
    return ToCoreJ;
}

double FStationHeatRejection::RadiantWm2(double T)
{
    // Both coated faces reject to space. Planetary infrared on the lower face enters the heat input.
    return 2.*Emissivity*Sigma*(FMath::Square(FMath::Square(T))-81.);
}

double FStationHeatRejection::LoopWm2(int Panel)
{
    // The engineering bay is on the port loop; the archive and berth share the opposite loop.
    const double Headers[]={409.,392.,377.,360.,336.,324.,311.,298.};
    return Headers[FMath::Clamp(Panel,0,Panels-1)];
}

double FStationHeatRejection::StepPanel(double InitialK,double HeatWm2,double Seconds)
{
    double T=InitialK;
    for(double Left=Seconds;Left>UE_DOUBLE_SMALL_NUMBER;)
    {
        const double Dt=FMath::Min(Left,4.);Left-=Dt;
        const double Half=T+.5*Dt*(HeatWm2-RadiantWm2(T))/CapacityPerArea;
        T+=Dt*(HeatWm2-RadiantWm2(Half))/CapacityPerArea;
    }
    return T;
}

void FStationHeatRejection::Advance(double StartEpoch,double StartPhase,double Seconds,bool OvenOn)
{
    if(Seconds<=0.)return;
    if(PanelK.IsEmpty()) PanelK.Init(284.,Panels);
    constexpr double Step=2.;
    double Epoch=StartEpoch-RemainderS;
    double Phase=SurveyOrbit::StepPhase(StartPhase,-RemainderS);
    RemainderS+=Seconds;
    const auto Id=ESurveyBody::Meridian;
    const auto& Body=SurveyEphemeris::Body(Id);
    while(RemainderS>=Step)
    {
        const double Middle=Epoch+.5*Step;
        const auto Frame=SurveyOrbit::BodyFrameAt(SurveyOrbit::StepPhase(Phase,.5*Step),Middle);
        const auto Spin=SurveyEphemeris::BodyRotation(Id,Middle);
        const FVector Relative=Spin.RotateVector(Frame.GetLocation());
        const FVector Position=SurveyEphemeris::Planet(Id,Middle).PositionM;
        const FVector Eye=Position+Relative,ToStar=-Eye.GetSafeNormal();
        const FVector Normal=Spin.RotateVector(Frame.TransformVectorNoScale(FVector(-.325796,0.,.945440))).GetSafeNormal();
        const double Irradiance=SurveyEphemeris::Flux(Eye);
        const double Direct=Irradiance*SurveyEphemeris::SunFraction(Eye,Middle)*FMath::Abs(ToStar.Dot(Normal));
        const double R=Relative.Size()/Body.RadiusM;
        const double Incidence=FMath::Abs(Normal.Dot(Relative.GetSafeNormal()));
        // At 350 km the planet subtends 54 degrees. This tilted lower face sees the whole disc.
        const double View=Incidence/FMath::Square(R);
        const double IR=Emissivity*Sigma*FMath::Pow(252.,4.)*View;
        const double PhaseCos=(-Position).GetSafeNormal().Dot(Relative.GetSafeNormal());
        const double Reflected=Irradiance*SurveyEphemeris::DiffuseReflection(Body.Albedo,R,PhaseCos)*Incidence;
        for(int I=0;I<Panels;++I)
        {
            const double Extra=OvenOn && I>=4?FStationPowerWatch::OvenW/(4.*AreaM2):0.;
            PanelK[I]=StepPanel(PanelK[I],LoopWm2(I)+Extra+Absorptivity*(Direct+Reflected)+IR,Step);
        }
        Epoch+=Step;Phase=SurveyOrbit::StepPhase(Phase,Step);RemainderS-=Step;
    }
}

bool FStationHeatRejection::Valid() const
{
    if((!PanelK.IsEmpty() && PanelK.Num()!=Panels) || !FMath::IsFinite(RemainderS) ||
       RemainderS<0. || RemainderS>=2.)return false;
    for(const double T:PanelK)if(!FMath::IsFinite(T) || T<100. || T>450.)return false;
    return true;
}
