#pragma once

#include "CoreMinimal.h"
#include "SurveyAtmosphereModel.h"

namespace SurveyWeather
{
    struct FColumn
    {
        double Nitrogen = 0., CarbonDioxide = 0., Inert = 0.; // kg/m²
        double CondensedN = 0., CondensedCO2 = 0.;
        double GroundK = 0., AirHeat = 0.; // K and J/m²
        double AirDust = 0., SurfaceDust = 0.; // kg/m²
        FVector Wind = FVector::ZeroVector; // tangent, m/s

        double Gas() const { return Nitrogen + CarbonDioxide + Inert; }
        double HeatCapacity() const;
        double AirK() const;
    };

    struct FReading
    {
        double GroundK = 0., AirK = 0., PressurePa = 0., DustDepth = 0.;
        double DensityKgM3 = 0., GravityMS2 = 0.;
        FVector Wind = FVector::ZeroVector;
    };

    struct FInventory
    {
        double Nitrogen = 0., CarbonDioxide = 0., Inert = 0., Dust = 0.;
    };

    class FGlobe
    {
    public:
        static constexpr int Rings = 12, Sectors = 24, Count = Rings * Sectors + 2;
        static constexpr int ValuesPerColumn = 12;
        void Initialize(int32 Body);
        void Step(double Seconds, const FVector& SunDirection, double AbsorbedFlux=-1.);
        FReading Read(const FVector& Direction) const;
        FReading ReadAtAltitude(const FVector& Direction, double AltitudeM) const;
        FInventory Inventory() const;
        void Pack(TArray<double>& Out) const;
        void Unpack(TConstArrayView<double> Data);
        static bool ValidData(TConstArrayView<double> Data);
        const FColumn& Column(int32 Index) const { return Columns[Index]; }
        const FVector& Normal(int32 Index) const { return Normals[Index]; }
        double AreaM2() const { return CellArea; }
        static void ExchangePhase(FColumn& Column, double Gravity, double GroundCapacity, double Seconds);
    private:
        struct FFace { int32 A, B; FVector Across; double LengthOverArea, ArcM; };
        int32 BodyId = 0;
        double CellArea = 0., Gravity = 0., GroundCapacity = 0., StellarFlux = 0.;
        TArray<FVector> Normals;
        TArray<double> ReferenceK;
        TArray<FFace> Faces;
        TArray<FColumn> Columns, Next;
        TArray<FVector> Acceleration;
        TArray<double> Potential;
    };

    constexpr int32 GlobeCount = SurveyAtmosphere::PlanetCount;
    FVector EastAt(const FVector& Direction);
    double BaselineOpticalDepth(int32 Body);
    FVector SunAt(int32 Body, double Seconds, const FVector& InitialSun);
}
