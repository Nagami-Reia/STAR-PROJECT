#pragma once

#include "CoreMinimal.h"

namespace SurveyWeather
{
    // Control volumes run across the exposed ore road from the loading plant to the gallery.
    class FRedbankDust
    {
    public:
        static constexpr int Bands=24;
        static constexpr double WidthM=2., NorthEdgeM=40., GalleryY=2.;
        void Reset();
        void Step(double Seconds,double BlastPhaseSeconds,double RegionalNorthMS);
        double Extinction(double EastM,double NorthM,double EyeHeightM) const;
        bool InGallery(double EastM,double NorthM,double HeightM) const;
        static double CrosswindMS(double Elapsed,double RegionalNorthMS);
        double MassKg() const;
        void Pack(TArray<double>& Out) const;
        double BandMass(int Index) const { return AirKg[Index]; }
        bool Unpack(TConstArrayView<double> Values);
        static bool ValidData(TConstArrayView<double> Values);
        static constexpr int PackedCount=Bands+2;
    private:
        double LoadKg=320., SettledKg=0.;
        double AirKg[Bands]={};
    };
}
