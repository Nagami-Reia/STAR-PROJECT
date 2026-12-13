#include "SurveyJournal.h"
#include "SurveyMode.h"
#include "SurveyTerrain.h"
#include "SurveyVessel.h"
#include "MeridianBerth.h"
#include "MeridianHabitat.h"
FVector FSurveyFix::Resolve() const
{
    const FVector N=Direction.GetSafeNormal();
    return N*(SurveyTerrain::GroundRadius(N)+Height);
}
FSurveyFix FSurveyFix::At(const FVector& P)
{
    FSurveyFix F;
    F.Direction=P.GetSafeNormal();
    F.Height=P.Size()-SurveyTerrain::GroundRadius(F.Direction);
    return F;
}
bool FSurveyFix::Valid() const
{
    return !Direction.ContainsNaN() && Direction.IsUnit(.001) && FMath::IsFinite(Height) && Height>=-10000. && Height<1.e14;
}
bool USurveyJournal::Valid() const
{
    if((Version!=1 && Version!=2) || Planet!=TEXT("Survey-01") || Generation<=0 || !Pilot.Valid() || !Vessel.Valid() ||
        !FMath::IsFinite(HatchTravel) || !FMath::IsFinite(WingDeployment) ||
        Forward.ContainsNaN() || ShipForward.ContainsNaN() || (!FMath::IsFinite(MouseBank) || VesselTilt.ContainsNaN()) || !FMath::IsFinite(Pitch) ||
        !FMath::IsFinite(CommsOrbitSeconds) || CommsOrbitSeconds<0. || !FMath::IsFinite(SystemSeconds) || SystemSeconds< -1. ||
        (Version==2 && Destination>ASurveyPawn::CommsBeacon && Destination<20) || Destination<0 || Destination>=20+Marks.Num()) return false;
    if(HullVelocity.ContainsNaN() || SuitDrift.ContainsNaN() || PersonalUp.ContainsNaN() ||
        !FMath::IsFinite(InteriorVerticalSpeed) || !FMath::IsFinite(RollRate) ||
        (ExteriorSuit && (InCabin || Flying || !FMath::IsFinite(CabinYaw)))) return false;
    if(WheelRegion==3 && CrosslineStop!=TEXT("GARDEN.A") && CrosslineStop!=TEXT("MARKET.B"))return false;
    if((AxialPort!=INDEX_NONE && !MeridianBerth::ValidPort(AxialPort)) || !FMath::IsFinite(AirlockPressurePa) ||
        AirlockPressurePa<0. || AirlockPressurePa>MeridianBerth::CabinPa)return false;
    if(WheelRegion<INDEX_NONE || WheelRegion>3 || (WheelRegion!=INDEX_NONE &&
       (Flying || InCabin || ExteriorSuit || StationLanding<0 || StationLanding>=MeridianHabitat::StopCount || WheelEye.ContainsNaN() ||
        WheelHeading.ContainsNaN() || !WheelHeading.IsNormalized()))) return false;
    if(InCabin && (Flying || CabinEye.ContainsNaN() || !FMath::IsFinite(CabinYaw) ||
        CabinEye.X<129. || CabinEye.X>461. || CabinEye.Y<SurveyVessel::AirlockSillY-1. || CabinEye.Y>112. ||
        CabinEye.Z<SurveyVessel::AisleEye.Z-1. || CabinEye.Z>SurveyVessel::MaxEyeZ+1.)) return false;
    for(const auto& M:Marks) if(!M.Fix.Valid() || M.Name.IsEmpty() || M.Name.Len()>64) return false;
    return FreightEconomy.Valid() && (FreightEconomy.Schema != 0 || Logistics.Valid());
}
