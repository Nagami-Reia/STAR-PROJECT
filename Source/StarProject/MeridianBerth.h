#pragma once

#include "MeridianStationMesh.h"
#include "CoreMinimal.h"

namespace MeridianBerth
{
    constexpr int PortCount=2;
    constexpr double OutsideGate=MeridianStation::GalleryEntryY-2., InsideGate=OutsideGate-11.;
    constexpr double CabinPa=101325., HubFloor=24., LobbyFaceY=126.;
    constexpr double PassageLength=75., CollarY=LobbyFaceY+PassageLength;
    constexpr int WindowBays=9;
    constexpr double BayPitch=8., EndCap=(PassageLength-BayPitch*WindowBays)*.5;
    constexpr double BayY(int Bay) { return LobbyFaceY+EndCap+(Bay+.5)*BayPitch; }
    constexpr double SideGlassWidth=5.86, SideGlassHeight=1.56, SideGlassZ=1.57;
    constexpr double GalleryGlassWidth=16.3, GalleryGlassHeight=2.76, GalleryGlassZ=1.97;
    inline double PortX(int Port) {return Port==0?282.:308.;}
    inline const TCHAR* PortName(int Port) {return Port==0?TEXT("AXIAL 01 / DOCK"):TEXT("AXIAL 02 / TENDER");}
    inline bool ValidPort(int Port) {return Port>=0 && Port<PortCount;}
    // The mating datum is on the sill outside the port-side armour, in ship centimetres.
    inline const FVector ShipSill(220.,-390.,-96.);
    inline FVector Sill(int Port) {return FVector(PortX(Port),CollarY,HubFloor)*100.;}
    inline FVector ShipCentre(int Port) {return Sill(Port)-ShipSill;}
    struct FAlignment {
        FVector Error; // metres in the berth frame, X along the hull, Y outward, Z up
        FVector Velocity; // m/s in the same frame
        FRotator Attitude;
        bool InApproach() const {return Error.Y>=-.7 && Error.Y<300. && FMath::Abs(Error.X)<38.+.10*Error.Y && FMath::Abs(Error.Z)<28.+.10*Error.Y;}
        bool AxesReady() const {return FMath::Abs(Error.X)<=.28 && FMath::Abs(Error.Z)<=.22 &&
            FMath::Abs(Attitude.Yaw)<=2.5 && FMath::Abs(Attitude.Pitch)<=2.5 && FMath::Abs(Attitude.Roll)<=2.5;}
        bool CanLatch() const {return AxesReady() && Error.Y>=-.18 && Error.Y<=.24 && Velocity.Size()<=.75 && Velocity.Y<=.08;}
    };
    inline FAlignment Measure(int Port,const FTransform& Station,const FTransform& Ship,FVector WorldVelocity) {
        return {(Station.InverseTransformPosition(Ship.TransformPosition(ShipSill))-Sill(Port))*.01,
            Station.InverseTransformVectorNoScale(WorldVelocity)*.01,
            (Station.GetRotation().Inverse()*Ship.GetRotation()).Rotator().GetNormalized()};
    }
}
