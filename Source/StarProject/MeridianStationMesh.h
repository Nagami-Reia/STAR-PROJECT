#pragma once
class UProceduralMeshComponent;

namespace MeridianStation
{
    // Mesh coordinates are metres, with +Z away from the planet.
    constexpr double DiscRadius = 2000.;
    constexpr double ForkTip = -4500.;
    constexpr double AntennaTip = 6500.;
    constexpr double PadCenterX = 410., PadCenterY = 300., DeckZ = 90.;
    constexpr double DeckHalfWidth = 88., GalleryEntryY = 157.;
    constexpr int FirstDetailSection=6;
    // Fine fittings and secondary webs fade over the last third of each range.
    inline double DetailRangeM(int Section) { return ((Section-FirstDetailSection)%2)==0 ? 1350. : 6800.; }
    void BuildHull(UProceduralMeshComponent& Hull);
}
