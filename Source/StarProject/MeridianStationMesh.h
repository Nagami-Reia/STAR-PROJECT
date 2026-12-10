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
    constexpr double ReceivingDoorY = 55., ReceivingRearY = 35., ReceivingHalfWidth = 7.5;
    constexpr double GalleryHalfWidth = 3.6;
    constexpr int GalleryBays = 8;
    constexpr double GalleryBayLength = (GalleryEntryY-2.-ReceivingDoorY)/GalleryBays;
    constexpr double GalleryBayCenter(int Bay) { return ReceivingDoorY+(Bay+.5)*GalleryBayLength; }
    constexpr int FirstDetailSection=9;
    // Fine fittings and secondary webs fade over the last third of each range.
    inline double DetailRangeM(int Section) { return ((Section-FirstDetailSection)%2)==0 ? 1350. : 6800.; }
    void BuildHull(UProceduralMeshComponent& Hull,UProceduralMeshComponent& Rotor,UProceduralMeshComponent& Glass);
    void BuildLiftCar(UProceduralMeshComponent& Mesh);
    void BuildLiftLeaf(UProceduralMeshComponent& Mesh);
    void BuildPressureLeaf(UProceduralMeshComponent& Mesh,double Width,double Height);
    void BuildBridge(UProceduralMeshComponent& Mesh);
    void BuildBerthHall(UProceduralMeshComponent& ShellMesh,UProceduralMeshComponent& Glass);
}
