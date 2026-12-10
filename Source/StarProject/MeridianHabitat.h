#pragma once
#include "CoreMinimal.h"

namespace MeridianHabitat
{
    constexpr double FloorRadius=1948., Gravity=9.81, HalfArc=66., WindowHalfArc=63.;
    constexpr double WindowX=104.5, WindowHeight=4.5, Sill=.68, RowPitch=5.05, Ceiling=16.25;
    constexpr double FloorStep=.5, EyeM=1.75, CarFront=1.9, DoorHalfWidth=1.1;
    constexpr int Dock=0, HabitatA=1, HabitatB=2, AxialHub=3, StopCount=4;
    inline bool FixedStop(int Stop) {return Stop==Dock || Stop==AxialHub;}
    constexpr double RoomX=85., WindowSeatX=99., RoomLightZ=3.95, ReadingLightZ=1.69;
    constexpr double CanopyLightZ=4.58, HallLightZ=7.11, DeckLightZ=Ceiling-.08;
    constexpr double AisleLightX=5.45, AisleLightZ=3.94;
    constexpr double LoungeLightX=3.36, LoungeLightY=2.8, LoungeLightZ=5.206;
    constexpr int LastRoomBay=21, HallSpan=3, DeckColumns=3, LastLightRow=static_cast<int>(HalfArc)-1;
    inline double BayOffset(int Bay) { return Bay==0?11.:0.; }
    inline bool HasCanopy(int Bay) { return Bay%3==0 || FMath::Abs(Bay)==1; }
    inline double DeckLightX(int Column) {
        return FMath::Abs(Column)==DeckColumns?FMath::Sign(Column)*WindowSeatX:Column*32.;
    }
    inline double Rate() { return FMath::Sqrt(Gravity/FloorRadius); }
    // Each half-degree strip of the floor mesh is a chord, not a cylinder.
    // Intersect a local radial ray with the flat plate in double precision.
    inline double DeckRadiusCm(const FVector& Local) {
        const double A=FMath::Atan2(Local.Z,Local.Y);
        constexpr double Step=FloorStep*UE_DOUBLE_PI/180.;
        const double Offset=A-(FMath::FloorToDouble(A/Step)+.5)*Step;
        return FloorRadius*100.*FMath::Cos(.5*Step)/FMath::Cos(Offset);
    }
    inline FVector Radial(double Degrees) {
        const double Angle=FMath::DegreesToRadians(Degrees);
        return {0,FMath::Cos(Angle),FMath::Sin(Angle)};
    }
    inline FTransform DeckFrame(double X,double Degrees) {
        const FVector Out=Radial(Degrees);
        return {FRotationMatrix::MakeFromZX(-Out,FVector::XAxisVector).ToQuat(),
            (FVector(X,0,0)+FloorRadius*Out)*100.};
    }
    // Landing frames use car coordinates: +X looks out through the doors.
    inline FTransform Landing(int Stop) {
        if(Stop==AxialHub)return FTransform(FVector(273.,120.,24.)*100.);
        return Stop==Dock ? FTransform(FVector(400.45,51.3,90.025)*100.) : DeckFrame(83.,Stop==HabitatA?0.:180.);
    }
    inline const TCHAR* Name(int Stop) {
        if(Stop==AxialHub)return TEXT("Axial hub / Dock & Tender");
        return Stop==HabitatA?TEXT("Lantern Court / Habitat A"):Stop==HabitatB?TEXT("Kiln Market / Habitat B"):TEXT("Dock 01 / Receiving");
    }
}
