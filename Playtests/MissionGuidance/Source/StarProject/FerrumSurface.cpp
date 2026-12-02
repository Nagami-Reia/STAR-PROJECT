#include "FerrumSurface.h"
#include "SurveyTerrain.h"
#include "ProceduralMeshComponent.h"
#include "Camera/CameraComponent.h"

void FerrumSurface::SetDaylightExposure(UCameraComponent& Camera, double SunElevation, double AltitudeM)
{
    const double Weight=FMath::SmoothStep(-.04,.22,SunElevation)*(1.-FMath::SmoothStep(90000.,350000.,AltitudeM));
    Camera.PostProcessSettings.bOverride_AutoExposureBias=Weight>.002;
    if (Weight>.002)
        Camera.PostProcessSettings.AutoExposureBias=GetDefault<UCameraComponent>()->PostProcessSettings.AutoExposureBias-2.4f*float(Weight);
}

FLinearColor FerrumSurface::Albedo(const FVector& Direction)
{
    static const FLinearColor Dust = FLinearColor::FromSRGBColor(FColor(185,118,75));
    static const FLinearColor Hematite = FLinearColor::FromSRGBColor(FColor(142,59,36));
    static const FLinearColor Basalt = FLinearColor::FromSRGBColor(FColor(58,46,42));
    const FVector P = Direction * 2.15 + FVector(1.72,4.19,-2.46);
    const float Relief = FMath::PerlinNoise3D(P) + .24f*FMath::PerlinNoise3D(P*2.7);
    FLinearColor Base = FMath::Lerp(Dust,Hematite,FMath::SmoothStep(.01f,.19f,Relief));
    Base = FMath::Lerp(Base,Basalt,FMath::SmoothStep(.15f,.32f,Relief));

    // The landing basin sits inside a broken crescent of older, dark lava.
    const double Distance = FVector::Dist(Direction,-FVector::XAxisVector);
    const double Front = .22 + .034*FMath::Sin(9.*Direction.Z+2.) + .022*FMath::Sin(15.*Direction.Y);
    const double Crescent = (1.-FMath::SmoothStep(.019,.085,FMath::Abs(Distance-Front))) *
        FMath::SmoothStep(-.13,.09,Direction.Y+.55*Direction.Z);
    Base = FMath::Lerp(Dust,Base,FMath::SmoothStep(.095,.29,Distance));
    return FMath::Lerp(Base,Basalt,Crescent);
}

void FerrumSurface::BuildLandingReference(UProceduralMeshComponent& Mesh, UMaterialInterface* Regolith)
{
    constexpr ESurveyBody Body = ESurveyBody::Ferrum;
    const FVector Up = -FVector::XAxisVector;
    const FVector East = -FVector::YAxisVector;
    const FVector North = FVector::ZAxisVector;
    const double Radius = SurveyTerrain::GroundRadius(Up,Body);
    const FVector Origin = Up*Radius;
    const FVector OriginM=Origin*.01;
    const FVector PhaseM(FMath::Fmod(OriginM.X,1024.),FMath::Fmod(OriginM.Y,1024.),FMath::Fmod(OriginM.Z,1024.));
    Mesh.SetRelativeLocation(Origin);
    TArray<FVector> Vertices, Normals;
    TArray<FVector2D> UV, HeightUV, RadialXY, RadialZ;
    TArray<int32> Indices;
    TArray<FLinearColor> Colors;
    const FLinearColor Gravel = FLinearColor::FromSRGBColor(FColor(34,29,27));
    const FLinearColor RedRock = FLinearColor::FromSRGBColor(FColor(137,63,42));
    const FLinearColor Ochre = FLinearColor::FromSRGBColor(FColor(182,125,77));
    auto Vertex = [&](FVector2D Metres, double Height, FLinearColor Color)
    {
        const FVector Direction = (Origin + 100.*(Metres.X*East + Metres.Y*North)).GetSafeNormal();
        const FVector Local = Direction*(SurveyTerrain::GroundRadius(Direction,Body) + Height*100.) - Origin;
        const int32 Index = Vertices.Add(Local);
        Normals.Add(FVector::ZeroVector);
        Colors.Add(Color);
        const FVector Meters=Local*.01+PhaseM;
        UV.Emplace(Meters.X,Meters.Y);
        HeightUV.Emplace(Meters.Z,1.);
        RadialXY.Emplace(Direction.X,Direction.Y);
        RadialZ.Emplace(Direction.Z,1.);
        return Index;
    };
    auto Triangle = [&](int32 A, int32 B, int32 C)
    {
        Indices.Append({A,C,B}); // Unreal's front-face winding is clockwise.
        const FVector Normal = FVector::CrossProduct(Vertices[B]-Vertices[A],Vertices[C]-Vertices[A]);
        Normals[A] += Normal; Normals[B] += Normal; Normals[C] += Normal;
    };
    constexpr int32 Segments = 80;
    for (int32 I=0; I<Segments; ++I)
    {
        const double Angle = 2.*PI*I/Segments;
        const FVector2D Radial(FMath::Cos(Angle),FMath::Sin(Angle));
        const double ClearStreet=Radial.X>0. ? FMath::SmoothStep(3.6,6.,FMath::Abs(26.25*Radial.Y)) : 1.;
        Vertex(Radial*22.5, .035, Gravel);
        Vertex(Radial*26.25, .035+ClearStreet*(.565+.035*FMath::Sin(11.*Angle)), Gravel*1.16f);
        Vertex(Radial*30., .035, Gravel);
    }
    for (int32 I=0; I<Segments; ++I)
    {
        const int32 Start = 3*I, Next = 3*((I+1)%Segments);
        for (int32 Band=0; Band<2; ++Band)
        {
            Triangle(Start+Band,Start+Band+1,Next+Band+1);
            Triangle(Start+Band,Next+Band+1,Next+Band);
        }
    }
    for (int32 Arm=0; Arm<4; ++Arm)
    {
        const double Angle = .5*PI*Arm;
        const FVector2D Axis(FMath::Cos(Angle),FMath::Sin(Angle));
        const FVector2D HalfWidth(-2.5*Axis.Y,2.5*Axis.X);
        const double End = Arm==1 ? 60. : 45.;
        auto Inlay=[&](double From, double To)
        {
            const int32 A=Vertex(From*Axis-HalfWidth,.042,Gravel);
            Vertex(To*Axis-HalfWidth,.042,Gravel);
            Vertex(To*Axis+HalfWidth,.042,Gravel);
            Vertex(From*Axis+HalfWidth,.042,Gravel);
            Triangle(A,A+1,A+2); Triangle(A,A+2,A+3);
        };
        Inlay(29.9,End);
        Inlay(Arm==1 ? 8. : 12.,22.6);
    }
    // Low wind ridges and two flat-topped mesas sit beyond the clear landing area.
    auto Outcrop = [&](FVector2D Centre, FVector2D Extent, double Height, bool bMesa, double Phase)
    {
        constexpr int32 Sides = 13;
        const int32 Start = Vertices.Num();
        for (int32 I=0; I<Sides; ++I)
        {
            const double A = 2.*PI*I/Sides;
            const double Edge = 1.+.12*FMath::Sin(3.*A+Phase)+.045*FMath::Cos(5.*A-Phase);
            const FVector2D Rim(Extent.X*Edge*FMath::Cos(A),Extent.Y*Edge*FMath::Sin(A));
            Vertex(Centre+Rim,-1.,RedRock);
            Vertex(Centre+Rim*(bMesa?.70:.16),Height*(.95+.05*FMath::Sin(2.*A+Phase)),bMesa?Ochre:RedRock);
        }
        const int32 Summit = Vertex(Centre,Height,bMesa?Ochre:RedRock);
        for (int32 I=0; I<Sides; ++I)
        {
            const int32 A = Start+2*I, B = Start+2*((I+1)%Sides);
            Triangle(A,B,B+1); Triangle(A,B+1,A+1); Triangle(A+1,B+1,Summit);
        }
    };
    Outcrop({710.,310.},{97.,24.},5.5,false,.7);
    Outcrop({1070.,-440.},{154.,32.},7.8,false,1.3);
    Outcrop({-790.,-280.},{107.,27.},4.9,false,2.9);
    Outcrop({2320.,970.},{174.,91.},51.,true,1.7);
    Outcrop({-2450.,-820.},{202.,135.},44.,true,3.8);
    for (FVector& N : Normals) N.Normalize();
    Mesh.SetCollisionResponseToChannel(ECC_GameTraceChannel1,ECR_Block);
    Mesh.CreateMeshSection_LinearColor(0,Vertices,Indices,Normals,UV,HeightUV,RadialXY,RadialZ,Colors,{},true);
    Mesh.SetMaterial(0,Regolith);
}
