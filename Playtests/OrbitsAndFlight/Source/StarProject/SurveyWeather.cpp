#include "SurveyWeather.h"
#include "SurveyEphemeris.h"

#include <cmath>

namespace SurveyWeather
{
namespace
{
    constexpr double Sigma = 5.670374419e-8, GasR = 8.314462618;
    constexpr double MN = .0280134, MC = .0440095, MA = .039948;
    constexpr double CpN = 29.12 / MN, CpC = 37.13 / MC, CpA = 20.79 / MA;
    constexpr double DustOpacity = 430.; // m²/kg of suspended mineral dust
    constexpr double PoleStep = 2. / FGlobe::Count;
    constexpr double RingStep = PoleStep * FGlobe::Sectors;
    constexpr double SectorAngle = 2. * UE_DOUBLE_PI / FGlobe::Sectors;
    int32 Index(int32 Ring, int32 Sector)
    {
        return 1 + Ring * FGlobe::Sectors + (Sector + FGlobe::Sectors) % FGlobe::Sectors;
    }
    double ThermalRadiation(double K) { return Sigma * FMath::Square(K*K); }

    double SaturationPa(bool bCO2, double K)
    {
        // NIST Chemistry WebBook Antoine fits in bar. These inventories have pressures
        // below the CO2 triple point. Extend its measured frost curve with Clausius–Clapeyron.
        if (bCO2)
        {
            const double T = FMath::Clamp(K, 154.26, 195.89);
            const double Fitted = 1.e5 * std::pow(10., 6.81228 - 1301.679/(T - 3.494));
            return Fitted * std::exp((25900./GasR)*(1./T - 1./FMath::Max(20., K)));
        }
        // Only the measured liquid–vapour branch participates in nitrogen exchange.
        const double T = FMath::Clamp(K, 63.14, 126.);
        return K > 126. ? 3.4e6 : 1.e5 * std::pow(10., 3.7362 - 264.651/(T - 6.788));
    }

    void TransferPhase(FColumn& C, bool bCO2, double Gravity, double Capacity, double Dt)
    {
        double& Gas = bCO2 ? C.CarbonDioxide : C.Nitrogen;
        double& Condensed = bCO2 ? C.CondensedCO2 : C.CondensedN;
        if ((Gas + Condensed) <= 0. || (!bCO2 && C.GroundK < 63.14)) return;
        if (Condensed == 0. && C.GroundK > (bCO2 ? 216.58 : 126.)) return;
        const double Molar = bCO2 ? MC : MN;
        const double Latent = bCO2 ? 25900./MC : 5600./MN;
        const double Cp=bCO2?CpC:CpN;
        const double GroundHeatCapacity=Capacity+C.CondensedN*CpN+C.CondensedCO2*CpC;
        const double GasK=C.AirK();
        auto GroundAfter=[&](double Deposit)
        {
            const double TransferK=Deposit>=0.?GasK:C.GroundK;
            return (GroundHeatCapacity*C.GroundK+Deposit*(Latent+Cp*TransferK))/(GroundHeatCapacity+Deposit*Cp);
        };
        const double OtherMoles = (bCO2 ? C.Nitrogen/MN : C.CarbonDioxide/MC) + C.Inert/MA;
        auto Excess = [&](double Deposit)
        {
            const double Moles = (Gas-Deposit)/Molar;
            const double Partial = Gravity*(C.Gas()-Deposit)*Moles / FMath::Max(1.e-12, Moles+OtherMoles);
            return Partial-SaturationPa(bCO2,GroundAfter(Deposit));
        };
        const double Start = Excess(0.);
        if ((Start <= 0. && Condensed <= 0.) || (Start >= 0. && Gas <= 0.)) return;
        double Lower = Start > 0. ? 0. : -Condensed;
        double Upper = Start > 0. ? Gas : 0.;
        if (!bCO2) Lower=FMath::Max(Lower,(63.14-C.GroundK)*GroundHeatCapacity/(Latent+Cp*(C.GroundK-63.14)));
        if (Excess(Lower) <= 0.) Upper=Lower;
        else if (Excess(Upper) >= 0.) Lower=Upper;
        else for (int I=0; I<32; ++I)
        {
            const double Middle=.5*(Lower+Upper);
            if (Excess(Middle)>0.) Lower=Middle; else Upper=Middle;
        }
        const double Deposit = .5*(Lower+Upper)*-std::expm1(-Dt/180.);
        const double TransferK=Deposit>=0.?GasK:C.GroundK;
        C.GroundK=GroundAfter(Deposit);
        Gas-=Deposit;
        Condensed+=Deposit;
        C.AirHeat-=Deposit*Cp*TransferK;
    }
}

double FColumn::HeatCapacity() const { return Nitrogen*CpN + CarbonDioxide*CpC + Inert*CpA; }
double FColumn::AirK() const { return AirHeat/FMath::Max(1.e-12, HeatCapacity()); }
double BaselineOpticalDepth(int32 Body)
{
    static constexpr double Depth[] = {.075, .075, .012, .006};
    return Depth[FMath::Clamp(Body,0,GlobeCount-1)];
}
FVector SunAt(int32 Body,double Seconds,const FVector& InitialSun)
{
    const double Period=SurveyAtmosphere::GetPlanet(Body).RotationHours*3600.;
    return InitialSun.RotateAngleAxis(-360.*std::fmod(Seconds,Period)/Period,FVector::ZAxisVector);
}
void FGlobe::Initialize(int32 Body)
{
    BodyId=FMath::Clamp(Body,0,GlobeCount-1);
    const auto& P=SurveyAtmosphere::GetPlanet(BodyId);
    const double Radius=P.RadiusKm*1000.;
    CellArea=4.*UE_DOUBLE_PI*Radius*Radius/Count;
    Gravity=SurveyAtmosphere::GravityAtAltitude(P,0.);
    constexpr double SurfaceHeat[] = {3.2e5, 1.7e5, 2.9e5, 2.2e5}; // J/(m² K), active skin
    GroundCapacity=SurfaceHeat[BodyId];
    const auto& Orbit=SurveyEphemeris::Body(ESurveyBody(BodyId));
    StellarFlux=(1.-Orbit.Albedo)*SurveyEphemeris::LuminosityW()/(4.*UE_DOUBLE_PI*Orbit.SemiMajorM*Orbit.SemiMajorM);
    Normals.SetNum(Count); ReferenceK.SetNum(Count);
    Normals[0]=-FVector::ZAxisVector;
    Normals.Last()=FVector::ZAxisVector;
    for (int R=0; R<Rings; ++R)
    {
        const double Z=-1.+PoleStep+(R+.5)*RingStep;
        const double Horizontal=std::sqrt(1.-Z*Z);
        for (int S=0; S<Sectors; ++S)
            Normals[Index(R,S)]={Horizontal*std::cos(S*SectorAngle), Horizontal*std::sin(S*SectorAngle),Z};
    }
    Faces.Reset();
    auto Face=[&](int A,int B,double Metres)
    {
        Faces.Add({A,B,(Normals[B]-Normals[A]).GetSafeNormal(),Metres/CellArea,
            Radius*std::acos(FMath::Clamp(Normals[A].Dot(Normals[B]),-1.,1.))});
    };
    for (int R=0; R<Rings; ++R)
    {
        const double Bottom=-1.+PoleStep+R*RingStep, Top=Bottom+RingStep;
        for (int S=0; S<Sectors; ++S)
        {
            Face(Index(R,S),Index(R,S+1),Radius*(std::asin(Top)-std::asin(Bottom)));
            if (R==0) Face(0,Index(0,S),Radius*std::sqrt(1.-Bottom*Bottom)*SectorAngle);
            Face(Index(R,S),R+1==Rings?Count-1:Index(R+1,S),Radius*std::sqrt(1.-Top*Top)*SectorAngle);
        }
    }
    const double Mass=P.AtmosphereMassKg/(Count*CellArea);
    const double Molecular=P.Gas.Nitrogen*MN+P.Gas.CarbonDioxide*MC+P.Gas.Argon*MA;
    double MeanZ2=0.;
    for (const FVector& N : Normals) MeanZ2+=N.Z*N.Z/Count;
    Columns.Init(FColumn{},Count); Next.SetNum(Count); Potential.SetNum(Count); Acceleration.SetNum(Count);
    for (int I=0; I<Count; ++I)
    {
        const FVector N=Normals[I];
        const double ColumnMass=Mass*(1.+.014*(N.Z*N.Z-MeanZ2));
        auto& C=Columns[I];
        C.Nitrogen=ColumnMass*P.Gas.Nitrogen*MN/Molecular;
        C.CarbonDioxide=ColumnMass*P.Gas.CarbonDioxide*MC/Molecular;
        C.Inert=ColumnMass*P.Gas.Argon*MA/Molecular;
        C.GroundK=ReferenceK[I]=P.SurfaceTemperatureK-P.PoleCoolingK*N.Z*N.Z;
        C.AirHeat=C.HeatCapacity()*C.GroundK;
        C.AirDust=BaselineOpticalDepth(BodyId)/DustOpacity;
        C.SurfaceDust=.08;
        const FVector East=FVector::CrossProduct(FVector::ZAxisVector,N).GetSafeNormal();
        const auto Wind=SurveyAtmosphere::Sample(P,0.,std::asin(N.Z));
        C.Wind=East*Wind.EastWindMS+FVector::CrossProduct(N,East)*Wind.NorthWindMS;
    }
}

void FGlobe::ExchangePhase(FColumn& C,double Gravity,double Capacity,double Dt)
{
    TransferPhase(C,true,Gravity,Capacity,Dt);
    TransferPhase(C,false,Gravity,Capacity,Dt);
}

void FGlobe::Step(double Seconds,const FVector& Sun,double AbsorbedFlux)
{
    const auto& P=SurveyAtmosphere::GetPlanet(BodyId);
    const double Mass=P.AtmosphereMassKg/(Count*CellArea);
    const double Rotation=2.*UE_DOUBLE_PI/(P.RotationHours*3600.);
    while (Seconds>1.e-9)
    {
        const double Dt=FMath::Min(30.,Seconds);
        Seconds-=Dt;
        Next=Columns;
        for (int I=0; I<Count; ++I)
        {
            const auto& C=Columns[I];
            const double Moles=C.Nitrogen/MN+C.CarbonDioxide/MC+C.Inert/MA;
            // Geopotential on a pressure surface half a scale height above the ground.
            Potential[I]=GasR*Moles/C.Gas()*(C.AirK()*(.5+std::log(C.Gas()/Mass)));
            Acceleration[I]=FVector::ZeroVector;
        }
        for (const auto& F : Faces)
        {
            const auto& A=Columns[F.A]; const auto& B=Columns[F.B];
            const FVector Force=-.5*F.LengthOverArea*(Potential[F.B]-Potential[F.A])*F.Across;
            Acceleration[F.A]+=Force;
            Acceleration[F.B]+=Force;
            const double Speed=(.5*(A.Wind+B.Wind)).Dot(F.Across);
            const auto& Donor=Speed>=0.?A:B;
            auto& NA=Next[F.A]; auto& NB=Next[F.B];
            const double Volume=Speed*F.LengthOverArea*Dt;
            auto Move=[Volume](double Value,double& Left,double& Right)
            {
                const double Flux=Volume*Value;
                Left-=Flux; Right+=Flux;
            };
            Move(Donor.Nitrogen,NA.Nitrogen,NB.Nitrogen);
            Move(Donor.CarbonDioxide,NA.CarbonDioxide,NB.CarbonDioxide);
            Move(Donor.Inert,NA.Inert,NB.Inert);
            Move(Donor.AirHeat,NA.AirHeat,NB.AirHeat);
            Move(Donor.AirDust,NA.AirDust,NB.AirDust);
            const double Mixing=800.*Dt*F.LengthOverArea/F.ArcM*(A.AirDust-B.AirDust);
            NA.AirDust-=Mixing; NB.AirDust+=Mixing;
        }
        for (int I=0; I<Count; ++I)
        {
            auto& C=Next[I];
            const FVector& N=Normals[I];
            const double Coriolis=2.*Rotation*N.Z;
            const FVector Force=Acceleration[I]-Coriolis*FVector::CrossProduct(N,C.Wind)-C.Wind/14400.;
            C.Wind=FVector::VectorPlaneProject(C.Wind+Dt*Force,N).GetClampedToMaxSize(95.);
            const double Solar=(AbsorbedFlux>=0.?AbsorbedFlux:StellarFlux)*FMath::Max(0.,N.Dot(Sun));
            const double Down=FMath::Max(0.,ThermalRadiation(ReferenceK[I])-StellarFlux*.25);
            const double Sensible=2.8*(C.GroundK-C.AirK());
            const double SkinCapacity=GroundCapacity+C.CondensedN*CpN+C.CondensedCO2*CpC;
            C.GroundK+=Dt*(Solar+Down-ThermalRadiation(C.GroundK)-Sensible)/SkinCapacity;
            C.AirHeat+=Dt*Sensible;
            const double Entrain=C.SurfaceDust * -std::expm1(-Dt*FMath::Max(0.,C.Wind.Size()-6.)*1.e-7);
            const double Settle=C.AirDust * -std::expm1(-Dt/172800.);
            C.AirDust+=Entrain-Settle; C.SurfaceDust+=Settle-Entrain;
            ExchangePhase(C,Gravity,GroundCapacity,Dt);
        }
        Swap(Columns,Next);
    }
}

FVector EastAt(const FVector& Direction)
{
    const double Longitude=std::atan2(Direction.Y,Direction.X);
    return FVector(-std::sin(Longitude),std::cos(Longitude),0.);
}

FReading FGlobe::Read(const FVector& Direction) const
{
    FReading Out;
    if (Columns.IsEmpty()) return Out;
    const FVector N=Direction.GetSafeNormal();
    const double Longitude=std::atan2(N.Y,N.X)/SectorAngle;
    const int S=FMath::FloorToInt(Longitude);
    const double ES=Longitude-S;
    const double Row=(N.Z-(-1.+PoleStep+.5*RingStep))/RingStep;
    int R=FMath::FloorToInt(Row);
    double NS=Row-R;
    if (R<0) {R=-1; NS=FMath::Clamp((N.Z+1.)/(PoleStep+.5*RingStep),0.,1.);}
    else if (R>=Rings-1) {R=Rings-1; NS=FMath::Clamp(1.-(1.-N.Z)/(PoleStep+.5*RingStep),0.,1.);}
    double ColumnMoles=0.;
    auto Sample=[&](int RowIndex,int Sector,double Weight)
    {
        const auto& C=Columns[RowIndex<0?0:(RowIndex>=Rings?Count-1:Index(RowIndex,Sector))];
        Out.GroundK+=Weight*C.GroundK;
        Out.AirK+=Weight*C.AirK();
        Out.PressurePa+=Weight*C.Gas()*Gravity;
        ColumnMoles+=Weight*(C.Nitrogen/MN+C.CarbonDioxide/MC+C.Inert/MA);
        Out.Wind+=Weight*C.Wind;
        Out.DustDepth+=Weight*C.AirDust*DustOpacity;
    };
    Sample(R,S,(1.-ES)*(1.-NS)); Sample(R,S+1,ES*(1.-NS));
    Sample(R+1,S,(1.-ES)*NS); Sample(R+1,S+1,ES*NS);
    Out.GravityMS2=Gravity;
    if (ColumnMoles>0. && Out.AirK>0.)
    {
        const double MolarMass=(Out.PressurePa/Gravity)/ColumnMoles;
        Out.DensityKgM3=Out.PressurePa*MolarMass/(GasR*Out.AirK);
    }
    Out.Wind=FVector::VectorPlaneProject(Out.Wind,N);
    return Out;
}

FReading FGlobe::ReadAtAltitude(const FVector& Direction,double AltitudeM) const
{
    const FVector Normal=Direction.GetSafeNormal();
    FReading Out=Read(Normal);
    const auto& Planet=SurveyAtmosphere::GetPlanet(BodyId);
    const double Latitude=std::asin(FMath::Clamp(Normal.Z,-1.,1.));
    const auto Height=SurveyAtmosphere::Sample(Planet,AltitudeM,Latitude);
    Out.GravityMS2=Height.GravityMS2;
    if (Height.PressurePa<=0. || Out.PressurePa<=0.)
    {
        Out.AirK=Out.PressurePa=Out.DensityKgM3=0.;
        Out.Wind=FVector::ZeroVector;
        return Out;
    }

    const auto Datum=SurveyAtmosphere::Sample(Planet,0.,Latitude);
    const double PressureRatio=Height.PressurePa/Datum.PressurePa;
    const double TemperatureRatio=Height.TemperatureK/Datum.TemperatureK;
    Out.PressurePa*=PressureRatio;
    Out.AirK*=TemperatureRatio;
    Out.DensityKgM3*=PressureRatio/TemperatureRatio;
    const FVector East=EastAt(Normal),North=FVector::CrossProduct(Normal,East);
    const FVector SurfaceAnomaly=Out.Wind-East*Datum.EastWindMS-North*Datum.NorthWindMS;
    Out.Wind=East*Height.EastWindMS+North*Height.NorthWindMS+SurfaceAnomaly*Height.SurfaceWindWeight;
    return Out;
}

FInventory FGlobe::Inventory() const
{
    FInventory M;
    for (const auto& C : Columns)
    {
        M.Nitrogen+=(C.Nitrogen+C.CondensedN)*CellArea;
        M.CarbonDioxide+=(C.CarbonDioxide+C.CondensedCO2)*CellArea;
        M.Inert+=C.Inert*CellArea;
        M.Dust+=(C.AirDust+C.SurfaceDust)*CellArea;
    }
    return M;
}
void FGlobe::Pack(TArray<double>& Out) const
{
    for (const auto& C : Columns)
        Out.Append({C.Nitrogen,C.CarbonDioxide,C.Inert,C.CondensedN,C.CondensedCO2,C.GroundK,
            C.AirHeat,C.AirDust,C.SurfaceDust,C.Wind.X,C.Wind.Y,C.Wind.Z});
}
bool FGlobe::ValidData(TConstArrayView<double> Data)
{
    if (Data.Num()!=Count*ValuesPerColumn) return false;
    for (int I=0; I<Data.Num(); I+=ValuesPerColumn)
    {
        for (int J=0; J<ValuesPerColumn; ++J)
            if (!FMath::IsFinite(Data[I+J]) || (J<9 && Data[I+J]<0.)) return false;
        const double Capacity=Data[I]*CpN+Data[I+1]*CpC+Data[I+2]*CpA;
        if (Capacity<1.e-6 || Data[I+5]<20. || Data[I+5]>1000. ||
            Data[I+6]<20.*Capacity || Data[I+6]>1000.*Capacity ||
            FVector(Data[I+9],Data[I+10],Data[I+11]).SizeSquared()>96.*96.) return false;
    }
    return true;
}
void FGlobe::Unpack(TConstArrayView<double> Data)
{
    check(Data.Num()==Count*ValuesPerColumn);
    for (int I=0; I<Count; ++I)
    {
        const double* V=Data.GetData()+I*ValuesPerColumn;
        Columns[I]={V[0],V[1],V[2],V[3],V[4],V[5],V[6],V[7],V[8],FVector(V[9],V[10],V[11])};
    }
}
}
