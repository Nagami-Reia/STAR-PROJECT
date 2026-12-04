#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>

namespace CommonApp
{
using Vector = std::array<double, 3>;

struct PressurePulse
{
    Vector OriginM;
    double StartS;
    double ReachM;
    double SpeedMS;
    double PeakImpulseNS;
    bool Atmosphere;
};

struct PulseContact
{
    double ElapsedS;
    Vector PointM;
    Vector ImpulseNS;
    Vector AngularImpulseNMS;
};

inline Vector Add(const Vector& a, const Vector& b) { return {a[0]+b[0], a[1]+b[1], a[2]+b[2]}; }
inline Vector Subtract(const Vector& a, const Vector& b) { return {a[0]-b[0], a[1]-b[1], a[2]-b[2]}; }
inline Vector Scale(const Vector& v, double k) { return {v[0]*k, v[1]*k, v[2]*k}; }
inline double Dot(const Vector& a, const Vector& b) { return a[0]*b[0]+a[1]*b[1]+a[2]*b[2]; }
inline Vector Cross(const Vector& a, const Vector& b)
{
    return {a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0]};
}

inline Vector Lerp(const Vector& a, const Vector& b, double u) { return Add(a, Scale(Subtract(b, a), u)); }

inline std::optional<double> FirstPulseCrossing(double a, double b, double c)
{
    if (!(c > 0.)) return std::nullopt;
    const auto valid=[](double u) -> std::optional<double> {
        if (u >= 0. && u <= 1.+1.e-10) return std::min(u,1.);
        return std::nullopt;
    };
    if (a == 0.) return b == 0. ? std::nullopt : valid(-c/b);
    const double discriminant=b*b-4.*a*c;
    if (discriminant < 0.) return std::nullopt;
    const double q=-.5*(b+(b<0.?-1.:1.)*std::sqrt(discriminant));
    if (q == 0.) return valid(-b/(2.*a));
    const double u0=q/a, u1=c/q;
    if (const auto first=valid(std::min(u0,u1))) return first;
    return valid(std::max(u0,u1));
}

inline std::optional<PulseContact> SamplePressurePulse(const PressurePulse& pulse, double fromS, double toS,
    const Vector& previousPointM, const Vector& pointM, const Vector& previousCentreM, const Vector& centreM,
    double transmission=1.)
{
    if (!pulse.Atmosphere || !(toS > fromS) || !(pulse.ReachM > 0.) || !(pulse.SpeedMS > 0.) ||
        !(pulse.PeakImpulseNS >= 0.) || !(transmission >= 0. && transmission <= 1.))
        return std::nullopt;
    const double start=std::max(fromS,pulse.StartS),end=std::min(toS,pulse.StartS+pulse.ReachM/pulse.SpeedMS);
    if (!(end > start)) return std::nullopt;
    const double u0=(start-fromS)/(toS-fromS),u1=(end-fromS)/(toS-fromS);
    const Vector p0=Scale(Subtract(Lerp(previousPointM,pointM,u0),pulse.OriginM),1./pulse.ReachM);
    const Vector p1=Scale(Subtract(Lerp(previousPointM,pointM,u1),pulse.OriginM),1./pulse.ReachM);
    const Vector delta=Subtract(p1,p0);
    const double r0=(start-pulse.StartS)*pulse.SpeedMS/pulse.ReachM, dr=(end-start)*pulse.SpeedMS/pulse.ReachM;
    const auto crossing=FirstPulseCrossing(Dot(delta,delta)-dr*dr,2.*(Dot(p0,delta)-r0*dr),Dot(p0,p0)-r0*r0);
    if (!crossing) return std::nullopt;
    const double u=*crossing,fraction=u0+(u1-u0)*u;
    const Vector offset=Add(p0,Scale(delta,u));
    const double distance=std::hypot(offset[0],offset[1],offset[2]);
    if (!(distance > 0.)) return std::nullopt;
    const double remaining=std::max(0.,1.-distance);
    const Vector point=Lerp(previousPointM,pointM,fraction);
    const Vector impulse=Scale(offset,(pulse.PeakImpulseNS*transmission*remaining*remaining)/distance);
    return PulseContact{start+(end-start)*u,point,impulse,Cross(Subtract(point,Lerp(previousCentreM,centreM,fraction)),impulse)};
}
}
