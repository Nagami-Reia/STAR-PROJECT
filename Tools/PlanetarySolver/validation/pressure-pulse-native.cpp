#include "../../../Playtests/OrbitsAndFlight/Source/StarProject/Physics/PressurePulse.h"

#include <cassert>
#include <iomanip>
#include <iostream>

int main()
{
    using namespace CommonApp;
    const PressurePulse Pulse{{0.,0.,0.},1.,10.,8.,180.,true};
    const Vector Near{4.,0.,0.}, NearCentre{4.,-1.,0.}, Far{8.,0.,0.};
    const Vector Outside{11.,0.,0.};
    const auto NearHit=SamplePressurePulse(Pulse,0.,3.,Near,Near,NearCentre,NearCentre);
    const auto FarHit=SamplePressurePulse(Pulse,0.,3.,Far,Far,Far,Far);
    assert(NearHit && FarHit);
    const auto close=[](double actual,double expected){return std::abs(actual-expected)<1.e-10;};
    assert(close(NearHit->ElapsedS,1.5) && close(FarHit->ElapsedS,2.));
    assert(close(NearHit->ImpulseNS[0],64.8) && close(FarHit->ImpulseNS[0],7.2));
    assert(close(NearHit->AngularImpulseNMS[2],-64.8));
    assert(!SamplePressurePulse(Pulse,0.,3.,Outside,Outside,Outside,Outside));
    auto Vacuum=Pulse;
    Vacuum.Atmosphere=false;
    assert(!SamplePressurePulse(Vacuum,0.,3.,Near,Near,NearCentre,NearCentre));
    const auto Covered=SamplePressurePulse(Pulse,0.,3.,Near,Near,NearCentre,NearCentre,0.);
    assert(Covered && close(Covered->ImpulseNS[0],0.));
    const Vector Before{-16.,3.,0.}, After{16.,3.,0.};
    const auto Moving=SamplePressurePulse(Pulse,1.,2.25,Before,After,Before,After);
    assert(Moving && close(std::sqrt(Dot(Moving->PointM,Moving->PointM)),8.*(Moving->ElapsedS-1.)));

    std::cout << std::setprecision(16) << "{\"nearS\":" << NearHit->ElapsedS << ",\"farS\":" << FarHit->ElapsedS
              << ",\"nearNS\":" << NearHit->ImpulseNS[0] << ",\"farNS\":" << FarHit->ImpulseNS[0]
              << ",\"nearTorqueNMS\":" << NearHit->AngularImpulseNMS[2] << ",\"movingS\":" << Moving->ElapsedS << "}\n";
}
