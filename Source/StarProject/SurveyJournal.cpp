#include "SurveyJournal.h"
#include "SurveyMode.h"
#include "SurveyTerrain.h"
#include "SurveyVessel.h"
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
    if(HullVelocity.ContainsNaN() || SuitDrift.ContainsNaN() || !FMath::IsFinite(RollRate) ||
        (ExteriorSuit && (InCabin || Flying || !FMath::IsFinite(CabinYaw)))) return false;
    if(InCabin && (Flying || CabinEye.ContainsNaN() || !FMath::IsFinite(CabinYaw) ||
        CabinEye.X<129. || CabinEye.X>461. || CabinEye.Y<SurveyVessel::AirlockSillY-1. || CabinEye.Y>112. ||
        FMath::Abs(CabinEye.Z-SurveyVessel::AisleEye.Z)>1.)) return false;
    for(const auto& M:Marks) if(!M.Fix.Valid() || M.Name.IsEmpty() || M.Name.Len()>64) return false;
    return FreightEconomy.Valid() && (FreightEconomy.Schema != 0 || Logistics.Valid());
}
