#pragma once

#include "CoreMinimal.h"

enum class EServiceWeave { Cable, Foil };

struct FServiceParticle
{
    FVector P=FVector::ZeroVector,V=FVector::ZeroVector,Previous=FVector::ZeroVector;
    double InverseMass=0.;
};

struct FServiceThread
{
    int32 A=0,B=0;
    double Rest=0.,Compliance=0.,Lambda=0.;
};

struct FServiceWeave
{
    EServiceWeave Type=EServiceWeave::Cable;
    int Width=0,Height=0;
    double Area=0.,Remainder=0.;
    TArray<FServiceParticle> Points;
    TArray<FServiceThread> Threads;
    void Cable(FVector A,FVector B,double SagM);
    void Foil();
    void Advance(double Seconds,double GravityMS2,double DensityKgM3,FVector WindMS,TOptional<FVector> ContactM={});
    int Index(int X,int Y) const {return Y*Width+X;}
private:
    void Link(int A,int B,double Compliance,double Slack=1.);
    void Step(double H,double GravityMS2,double DensityKgM3,FVector WindMS,TOptional<FVector> ContactM);
};

struct FLiquidSightGlass
{
    static constexpr double LengthM=.264,DepthM=.057,SurfaceTension=.031,Density=860.;
    double Amplitude=0.,Velocity=0.;
    static double FrequencySquared(double GravityMS2);
    void Advance(double Seconds,double DownMS2,double AlongMS2);
    double Level(double XFromLeftM) const;
};
