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

double FerrumSurface::FoldedBasinM(double E,double N)
{
    const double Range=FMath::Sqrt(E*E+N*N);
    if(Range<340. || Range>=14500.) return 0.;
    // Two limbs of an exposed iron formation are divided by gullies draining toward the survey basin.
    const double Crest=2100.+.17*E+310.*FMath::Sin(E/1800.);
    const double Width=(N>Crest)?1080.:490.;
    const double Northern=FMath::Exp(-FMath::Pow(FMath::Abs((N-Crest)/Width),1.40))*
        (470.+74.*FMath::Cos(E/620.))*(1.-FMath::SmoothStep(4200.,8800.,FMath::Abs(E)))*
        (.38+.62*FMath::SmoothStep(80.,590.,FMath::Abs(E+730.)));
    const double South=-1620.+.28*E-210.*FMath::Sin(E/1120.);
    const double Southern=FMath::Exp(-FMath::Square((N-South)/(N>South?510.:840.)))*
        (285.+94.*FMath::Cos((E-590.)/980.))*(1.-FMath::SmoothStep(2700.,6100.,FMath::Abs(E-950.)));
    auto Mesa=[](double X,double Y,double A,double B,double Height)
    {
        const double R=FMath::Sqrt(X*X/(A*A)+Y*Y/(B*B));
        return Height*(.68*(1.-FMath::SmoothStep(.53,1.23,R))+.32*(1.-FMath::SmoothStep(.86,1.65,R)));
    };
    const double Bluffs=Mesa(E-3200.,N-300.,960.,670.,268.)+Mesa(E+2800.,N+150.,890.,570.,182.);
    return (Northern+Southern+Bluffs)*FMath::SmoothStep(340.,890.,Range)*(1.-FMath::SmoothStep(9100.,14500.,Range));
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
    Base=FMath::Lerp(Base,Basalt,Crescent);
    const double Radius=SurveySystem::RadiusM(ESurveyBody::Ferrum);
    const double DistanceM=Distance*Radius;
    if(DistanceM>=14500.)return Base;
    const double E=-Direction.Y*Radius,N=Direction.Z*Radius,H=FoldedBasinM(E,N);
    const double Bed=H*.026+N*.00074+.37*FMath::Sin(E*.0017);
    const double Stripe=FMath::SmoothStep(-.34,.55,FMath::Sin(Bed));
    const double Outcrop=FMath::SmoothStep(32.,145.,H);
    const double Wash=FMath::Abs(N-310.-.14*E-180.*FMath::Sin(E/690.));
    const double Tributary=1.-FMath::SmoothStep(33.,165.,Wash);
    const FLinearColor Band=FMath::Lerp(Hematite,Basalt,.28+.64*Stripe);
    const FLinearColor Fan=FMath::Lerp(Dust,FLinearColor::FromSRGBColor(FColor(115,92,79)),.60*Tributary);
    return FMath::Lerp(Base,FMath::Lerp(Fan,Band,Outcrop),1.-FMath::SmoothStep(9500.,14500.,DistanceM));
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
