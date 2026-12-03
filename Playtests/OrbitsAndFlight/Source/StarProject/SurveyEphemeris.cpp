#include "SurveyEphemeris.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/MemoryReader.h"

namespace SurveyEphemeris
{
namespace
{
    constexpr int32 Count = SurveySystem::LandableBodies;

    FVector ReadVector(FArchive& Reader)
    {
        FVector V;
        Reader << V.X << V.Y << V.Z;
        return V;
    }

    struct FTable
    {
        int32 Objects = 0, Rows = 0;
        double Step = 0.;
        TArray<FState> Keys;

        double End() const { return (Rows-1)*Step; }

        FState Sample(int32 Index, double T) const
        {
            const double At = FMath::Clamp(T/Step, 0., double(Rows-1));
            const int32 I = FMath::Min(FMath::FloorToInt32(At), Rows-2);
            const double S = At-I, S2 = S*S, S3 = S2*S;
            const FState& A = Keys[I*Objects+Index];
            const FState& B = Keys[(I+1)*Objects+Index];
            const FVector Delta = B.PositionM-A.PositionM;
            return {A.PositionM + Delta*(3*S2-2*S3) + Step*(A.VelocityMS*(S3-2*S2+S)+B.VelocityMS*(S3-S2)),
                    Delta*((6*S-6*S2)/Step)+A.VelocityMS*(3*S2-4*S+1)+B.VelocityMS*(3*S2-2*S)};
        }
    };

    struct FCatalog
    {
        double Mu = 0., Radius = 0., Power = 0.;
        FBody Bodies[Count];
        FTable Planets, Station;

        FCatalog()
        {
            Load(Planets, TEXT("PlanetTracks.bin"), "STARORB1", Count);
            Load(Station, TEXT("StationTrack.bin"), "STARSTN1", 1);
        }

        void Load(FTable& Table, const TCHAR* Name, const ANSICHAR* Expected, int32 Objects)
        {
            TArray<uint8> Bytes;
            const FString Path = FPaths::ProjectContentDir()/TEXT("SurveyData")/Name;
            if (!FFileHelper::LoadFileToArray(Bytes, *Path))
                UE_LOG(LogTemp, Fatal, TEXT("Missing survey ephemeris %s"), *Path);
            FMemoryReader Reader(Bytes);
            ANSICHAR Magic[8] = {};
            uint32 Version = 0;
            Reader.Serialize(Magic, sizeof(Magic));
            Reader << Version << Table.Rows << Table.Step;
            Table.Objects = Objects;
            if (Reader.IsError() || FMemory::Memcmp(Magic,Expected,8) || Version!=1 || Table.Rows<2 || Table.Step<=0.)
                UE_LOG(LogTemp, Fatal, TEXT("Invalid survey ephemeris header in %s"), *Path);
            if (Objects == Count)
            {
                Reader << Mu << Radius << Power;
                for (FBody& B : Bodies)
                {
                    Reader << B.Mu << B.RadiusM << B.SemiMajorM << B.PeriodS;
                    B.Pole = ReadVector(Reader);
                    Reader << B.PrimeRad << B.Albedo;
                }
            }
            if (int64(Table.Rows)*Objects*6*sizeof(double) != Reader.TotalSize()-Reader.Tell())
                UE_LOG(LogTemp, Fatal, TEXT("Truncated survey ephemeris %s"), *Path);
            Table.Keys.SetNumUninitialized(Table.Rows*Objects);
            for (FState& Key : Table.Keys)
            {
                Key.PositionM = ReadVector(Reader);
                Key.VelocityMS = ReadVector(Reader);
            }
        }
    };

    const FCatalog& Catalog()
    {
        static const FCatalog Data;
        return Data;
    }

    // Continue an elliptic osculating orbit from its last tabulated state without wrapping the table.
    FState Kepler(const FState& Start, double Mu, double Dt)
    {
        const FVector R = Start.PositionM, V = Start.VelocityMS;
        const double R0 = R.Size(), A = 1./(2./R0-V.SizeSquared()/Mu);
        const double N = FMath::Sqrt(Mu/(A*A*A));
        const double ESin0 = R.Dot(V)/FMath::Sqrt(Mu*A), ECos0 = 1.-R0/A;
        const double Mean = FMath::Fmod(N*Dt, 2.*UE_DOUBLE_PI);
        double E = Mean;
        for (int Iteration=0; Iteration<8; ++Iteration)
        {
            const double Cos = FMath::Cos(E), Sin = FMath::Sin(E);
            const double Correction = (E-ECos0*Sin+ESin0*(1.-Cos)-Mean)/(1.-ECos0*Cos+ESin0*Sin);
            E -= Correction;
            if (FMath::Abs(Correction)<1.e-14) break;
        }
        const double Cos = FMath::Cos(E), Sin = FMath::Sin(E);
        const FVector P = R*(1.-A/R0*(1.-Cos)) + V*((Mean-E+Sin)/N);
        const double R1 = P.Size();
        return {P, R*(-FMath::Sqrt(Mu*A)*Sin/(R0*R1)) + V*(1.-A/R1*(1.-Cos))};
    }

    FVector Attraction(const FVector& ToCentre, double Mu, double Radius)
    {
        const double R2 = FMath::Max(ToCentre.SizeSquared(), Radius*Radius);
        return ToCentre*(Mu/(R2*FMath::Sqrt(R2)));
    }

    double DiscOverlap(double Separation, double StarAngle, double BodyAngle)
    {
        if (Separation>=StarAngle+BodyAngle) return 0.;
        if (Separation<=FMath::Abs(StarAngle-BodyAngle)) return FMath::Min(1.,FMath::Square(BodyAngle/StarAngle));
        const double X = (Separation*Separation+StarAngle*StarAngle-BodyAngle*BodyAngle)/(2.*Separation);
        const double H = FMath::Sqrt(FMath::Max(0.,StarAngle*StarAngle-X*X));
        const double Area = StarAngle*StarAngle*FMath::Acos(FMath::Clamp(X/StarAngle,-1.,1.))
            + BodyAngle*BodyAngle*FMath::Acos(FMath::Clamp((Separation-X)/BodyAngle,-1.,1.))-Separation*H;
        return FMath::Clamp(Area/(UE_DOUBLE_PI*StarAngle*StarAngle),0.,1.);
    }
}

const FBody& Body(ESurveyBody Id) { return Catalog().Bodies[SurveySystem::IsPlanet(Id)?uint8(Id):0]; }
double StarMu() { return Catalog().Mu; }
double StarRadiusM() { return Catalog().Radius; }
double LuminosityW() { return Catalog().Power; }
double Duration() { return Catalog().Planets.End(); }

FState Planet(ESurveyBody Id, double Seconds)
{
    if (!SurveySystem::IsPlanet(Id)) return {};
    const FTable& T = Catalog().Planets;
    if (Seconds>=0. && Seconds<=T.End()) return T.Sample(uint8(Id),Seconds);
    const double Boundary = Seconds<0. ? 0. : T.End();
    return Kepler(T.Sample(uint8(Id),Boundary),StarMu()+Body(Id).Mu,Seconds-Boundary);
}

FState StationRelative(double Seconds)
{
    const FTable& T = Catalog().Station;
    if (Seconds>=0. && Seconds<=T.End()) return T.Sample(0,Seconds);
    const double Boundary = Seconds<0. ? 0. : T.End();
    return Kepler(T.Sample(0,Boundary),Body(ESurveyBody::Meridian).Mu,Seconds-Boundary);
}

FQuat BodyRotation(ESurveyBody Id, double Seconds)
{
    if (!SurveySystem::IsPlanet(Id)) return FQuat::Identity;
    const FBody& B = Body(Id);
    const double Angle = B.PrimeRad+2.*UE_DOUBLE_PI*FMath::Fmod(Seconds,B.PeriodS)/B.PeriodS;
    return FQuat(B.Pole,Angle)*FQuat::FindBetweenNormals(FVector::ZAxisVector,B.Pole);
}

FState FromBody(ESurveyBody Id, const FState& Local, double Seconds)
{
    if (!SurveySystem::IsPlanet(Id)) return Local;
    const FState Centre = Planet(Id,Seconds);
    const FQuat Q = BodyRotation(Id,Seconds);
    const FVector R = Q.RotateVector(Local.PositionM);
    const FVector Omega = Body(Id).Pole*(2.*UE_DOUBLE_PI/Body(Id).PeriodS);
    return {Centre.PositionM+R,Centre.VelocityMS+Q.RotateVector(Local.VelocityMS)+FVector::CrossProduct(Omega,R)};
}

FState InBody(ESurveyBody Id, const FState& System, double Seconds)
{
    if (!SurveySystem::IsPlanet(Id)) return System;
    const FState Centre = Planet(Id,Seconds);
    const FQuat Q = BodyRotation(Id,Seconds);
    const FVector R = System.PositionM-Centre.PositionM;
    const FVector Omega = Body(Id).Pole*(2.*UE_DOUBLE_PI/Body(Id).PeriodS);
    return {Q.UnrotateVector(R),Q.UnrotateVector(System.VelocityMS-Centre.VelocityMS-FVector::CrossProduct(Omega,R))};
}

FVector Gravity(const FVector& P, double Seconds)
{
    FVector A = Attraction(-P,StarMu(),StarRadiusM());
    for (int32 I=0; I<Count; ++I)
    {
        const ESurveyBody Id = ESurveyBody(I);
        const FVector Centre = Planet(Id,Seconds).PositionM;
        A += Attraction(Centre-P,Body(Id).Mu,Body(Id).RadiusM)-Attraction(Centre,Body(Id).Mu,Body(Id).RadiusM);
        if(Id==ESurveyBody::Meridian)
        {
            const auto& B=Body(Id);
            const FVector R=P-Centre;
            const double D2=FMath::Max(B.RadiusM*B.RadiusM,R.SizeSquared());
            const double Omega=2.*UE_DOUBLE_PI/B.PeriodS;
            const double J2=.30*Omega*Omega*FMath::Cube(B.RadiusM)/B.Mu;
            const double Z=R.Dot(B.Pole);
            A+=(R*(5.*Z*Z/D2-1.)-B.Pole*(2.*Z))*(1.5*J2*B.Mu*B.RadiusM*B.RadiusM/(D2*D2*FMath::Sqrt(D2)));
        }
    }
    return A;
}

FVector GravityInBody(ESurveyBody Id, const FState& Local, double Seconds)
{
    const FState Centre = Planet(Id,Seconds);
    const FQuat Q = BodyRotation(Id,Seconds);
    const FVector P = Centre.PositionM+Q.RotateVector(Local.PositionM);
    const FVector Omega(0.,0.,2.*UE_DOUBLE_PI/Body(Id).PeriodS);
    const FVector Relative = Q.UnrotateVector(Gravity(P,Seconds)-Gravity(Centre.PositionM,Seconds));
    return Relative-2.*FVector::CrossProduct(Omega,Local.VelocityMS)
        -FVector::CrossProduct(Omega,FVector::CrossProduct(Omega,Local.PositionM));
}

ESurveyBody ReferenceAt(const FVector& P, double Seconds)
{
    double Nearest = 12000000.;
    ESurveyBody Frame = ESurveyBody::DeepSpace;
    for (int32 I=0; I<Count; ++I)
    {
        const ESurveyBody Id = ESurveyBody(I);
        const double Height = FVector::Distance(P,Planet(Id,Seconds).PositionM)-Body(Id).RadiusM;
        if (Height<Nearest) { Nearest=Height; Frame=Id; }
    }
    return Frame;
}

double SunFraction(const FVector& EyeM, double Seconds)
{
    const double DS = EyeM.Size();
    if (DS<=StarRadiusM()) return 1.;
    const FVector Sun = -EyeM/DS;
    const double A = FMath::Asin(StarRadiusM()/DS);
    double Uncovered = 1.;
    for (int32 I=0; I<Count; ++I)
    {
        const ESurveyBody Id = ESurveyBody(I);
        const FVector Ray = Planet(Id,Seconds).PositionM-EyeM;
        const double D = Ray.Size(), Radius = Body(Id).RadiusM;
        if (D<=UE_SMALL_NUMBER || D>=DS || Ray.Dot(Sun)<=0.) continue;
        const FVector Direction = Ray/D;
        const double Separation = FMath::Atan2(FVector::CrossProduct(Sun,Direction).Size(),Sun.Dot(Direction));
        const double B = FMath::Asin(FMath::Min(1.,Radius/D));
        Uncovered = FMath::Min(Uncovered,1.-DiscOverlap(Separation,A,B));
    }
    return Uncovered;
}

double Flux(const FVector& EyeM)
{
    return LuminosityW()/(4.*UE_DOUBLE_PI*FMath::Max(EyeM.SizeSquared(), FMath::Square(StarRadiusM())));
}

double DiffuseReflection(double BondAlbedo,double RangeInRadii,double PhaseCosine)
{
    const double D=FMath::Max(1.,RangeInRadii),C=FMath::Clamp(PhaseCosine,-1.,1.);
    if(C<=-1.+1.e-12 || BondAlbedo<=0.) return 0.;
    const double S=FMath::Sqrt(FMath::Max(0.,1.-C*C));
    const double Far=(2./3.)*(S+(UE_DOUBLE_PI-FMath::Acos(C))*C)/UE_DOUBLE_PI;
    const double Area=BondAlbedo/(D*D);
    if(D>=40.) return Area*Far;
    // Equal projected-area rings integrate cos(theta) dOmega directly on the observer's disc.
    constexpr int Rings=8,Arcs=16;
    double Sum=0.;
    for(int Ring=0;Ring<Rings;++Ring)
    {
        const double U=(Ring+.5)/Rings,Sin=FMath::Sqrt(U)/D,Mu=FMath::Sqrt(1.-Sin*Sin);
        const double Ray=(D*D-1.)/(D*Mu+FMath::Sqrt(1.-U));
        const double Axial=(D-Ray*Mu)*C,Lateral=Ray*Sin*S;
        for(int I=0;I<Arcs;++I)
            Sum+=FMath::Max(0.,Axial+Lateral*FMath::Cos(2.*UE_DOUBLE_PI*(I+.5)/Arcs));
    }
    return Area*FMath::Lerp(Sum/double(Rings*Arcs),Far,FMath::SmoothStep(20.,40.,D));
}

}
