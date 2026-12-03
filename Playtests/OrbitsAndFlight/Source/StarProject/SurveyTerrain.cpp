#include "SurveyTerrain.h"
#include "FerrumSurface.h"
#include "FieldLandforms.h"
#include "MeridianLayout.h"

namespace
{
struct FFace { FVector N, U, V; };
const FFace Faces[] = {
    {{1,0,0},{0,1,0},{0,0,1}}, {{-1,0,0},{0,-1,0},{0,0,1}},
    {{0,1,0},{-1,0,0},{0,0,1}}, {{0,-1,0},{1,0,0},{0,0,1}},
    {{0,0,1},{1,0,0},{0,1,0}}, {{0,0,-1},{1,0,0},{0,-1,0}}
};

// A shared cube-face axis keeps borders watertight while resolving the port at
// 40 m intervals. Eight geometric bands link that grid to the planetary mesh.
double MakeAxisCoord(int Index,ESurveyBody Body)
{
    const int Signed=Index-SurveyTerrain::Cells/2, I=FMath::Abs(Signed);
    const double FirstGlobal=1./48.;
    double Distance;
    const double Radius = SurveySystem::RadiusM(Body) * 100.;
    if(I<=16) Distance=I*4000./Radius;
    else if(Body!=ESurveyBody::Meridian)
    {
        // Resolve the regional approach ridges with the same cube-face border grid used by Chaos.
        constexpr double OuterM=640.+96.*18.+4.8*18.*18.;
        if(I<=34)
        {
            const double J=I-16;
            Distance=(640.+96.*J+4.8*J*J)*100./Radius;
        }
        else if(I<=42) Distance=OuterM*100./Radius*FMath::Pow(FirstGlobal*Radius/(OuterM*100.),(I-34)/8.);
        else Distance=FirstGlobal+(I-42)*(1.-FirstGlobal)/30.;
    }
    else if(I<=24) Distance=64000./Radius*FMath::Pow(FirstGlobal*Radius/64000.,(I-16)/8.);
    else Distance=FirstGlobal+(I-24)*(1.-FirstGlobal)/48.;
    return Signed<0?-Distance:Distance;
}
double AxisCoord(int Index,ESurveyBody Body)
{
    struct FAxes
    {
        double Values[SurveySystem::LandableBodies][SurveyTerrain::Cells+1];
        FAxes()
        {
            for(int32 I=0; I<SurveySystem::LandableBodies; ++I)
                for(int32 J=0; J<=SurveyTerrain::Cells; ++J) Values[I][J]=MakeAxisCoord(J,static_cast<ESurveyBody>(I));
        }
    };
    static const FAxes Axes;
    return Axes.Values[uint8(Body)][Index];
}

int32 FaceAt(const FVector& N)
{
    int32 Face=0;
    for(int32 I=1; I<6; ++I) if(N.Dot(Faces[I].N)>N.Dot(Faces[Face].N)) Face=I;
    return Face;
}

int32 DetailFaceCells(ESurveyBody Body)
{
    // A cube-face step measures at most 28 m on the sphere, including the largest world.
    return int32(FMath::RoundUpToPowerOfTwo(uint32(FMath::CeilToInt(2.*SurveySystem::RadiusM(Body)/28.))));
}

double MeridianGradeDistanceM(const FVector& N)
{
    if(N.X<.9995) return 50000.;
    constexpr double RadiusM=SurveyTerrain::MeanRadius*.01;
    const double East=N.Y/N.X*RadiusM,North=N.Z/N.X*RadiusM;
    const double Port=FVector2D(East-265.,North).Size()-1650.;
    // 49 by 45 city parcels on a 200 m grid, the reserved express corridor, and the core yard.
    const double City=FMath::Max(FMath::Abs(East-MeridianLayout::CityStationM)-5000.,FMath::Abs(North)-4650.);
    const double Quarry=FMath::Max(FMath::Abs(East-MeridianLayout::QuarryEastM)-170.,FMath::Abs(North-MeridianLayout::QuarryNorthM)-155.);
    constexpr double HalfRail=(MeridianLayout::CityStationM-MeridianLayout::AirportStationM)*.5;
    const double AlongRail=FMath::Abs(East-MeridianLayout::AirportStationM-HalfRail)-HalfRail;
    const double Rail=FMath::Max(AlongRail,FMath::Abs(North-MeridianLayout::RailNorthM(East))-95.);
    return FMath::Min(FMath::Min(Port,City),FMath::Min(Quarry,Rail));
}

double DetailWeight(ESurveyBody Body,const FVector& N)
{
    if(Body==ESurveyBody::Meridian) return FMath::SmoothStep(0.,1200.,MeridianGradeDistanceM(N));
    const double DistanceM=FVector::Dist(N,SurveySystem::DefaultLandingDirection(Body))*SurveySystem::RadiusM(Body);
    return FMath::SmoothStep(35.,150.,DistanceM);
}

double DetailHeightM(ESurveyBody Body,const FVector& N)
{
    const double Weight=DetailWeight(Body,N);
    if(Weight==0.) return 0.;
    const FVector P=N*SurveySystem::RadiusM(Body);
    const double Bed=P.Dot(FVector(.0041,-.0072,.0033))+.48*FMath::Sin(P.Dot(FVector(.0017,.0011,-.0023)));
    const double Across=P.Dot(FVector(-.011,.014,.008));
    const double Rib=FMath::Square(1.-FMath::Abs(FMath::Sin(Bed)));
    const double Knoll=.5+.5*FMath::Sin(Across)*FMath::Cos(.60*Bed);
    double Height;
    switch(Body)
    {
    case ESurveyBody::Ferrum: Height=1.4+8.8*Rib+2.7*Knoll; break;
    case ESurveyBody::Rime: Height=.8+3.2*Rib+1.3*Knoll; break;
    case ESurveyBody::Cinder: Height=1.1+7.4*FMath::SmoothStep(-.28,.32,FMath::Sin(Bed)) + 2.6*Knoll; break;
    default: Height=1.+4.7*Rib+2.4*Knoll; break;
    }
    return Height*Weight;
}
double GridPosition(double Axis, ESurveyBody Body)
{
    int Low=0, High=SurveyTerrain::Cells;
    while(High-Low>1)
    {
        const int Mid=(Low+High)/2;
        if(AxisCoord(Mid,Body)<=Axis) Low=Mid; else High=Mid;
    }
    const double A=AxisCoord(Low,Body);
    return Low+FMath::Clamp((Axis-A)/(AxisCoord(High,Body)-A),0.,1.);
}
double SmoothRadius(const FVector& N, ESurveyBody Body)
{
    if (Body != ESurveyBody::Meridian)
    {
        const double Radius = SurveySystem::RadiusM(Body) * 100.;
        if (Body==ESurveyBody::Rime || Body==ESurveyBody::Cinder)
        {
            double RegionalM;
            if (Body==ESurveyBody::Rime)
            {
                const double Shelf=N.Z+.29*FMath::Sin(6.*N.Y+N.X)-.18*FMath::Cos(4.*N.X);
                const double Scarp=FMath::SmoothStep(-.15,.07,Shelf);
                const double Ribs=FMath::Sin(19.*N.Y+6.*N.Z);
                RegionalM=480.*Scarp-310.+235.*Ribs*Ribs*(1.-Scarp)+80.*FMath::Cos(7.*N.X-4.*N.Y);
            }
            else
            {
                const double Older=FMath::Sin(5.*N.X-3.*N.Z)+.32*FMath::Cos(9.*N.Y);
                const double Younger=FMath::Cos(8.*N.Z+2.*N.X)+.41*FMath::Sin(6.*N.Y-N.Z);
                RegionalM=625.*FMath::SmoothStep(-.21,.035,Older)+420.*FMath::SmoothStep(.16,.29,Younger)
                    -385.+105.*FMath::Sin(12.*N.Y-9.*N.X);
            }
            const double LandingDistanceM=FVector::Dist(N,SurveySystem::DefaultLandingDirection(Body))*Radius*.01;
            double LandformM=0.;
            if (LandingDistanceM<2500.)
            {
                const double E=(Body==ESurveyBody::Rime ? N.Y : -N.X)*Radius*.01;
                const double North=N.Z*Radius*.01;
                if (Body==ESurveyBody::Rime)
                {
                    // Two rows of ice-scoured rock teeth rise from the open valley.
                    const double Spine=FMath::Abs(North-460.-.18*E-48.*FMath::Sin(E/170.));
                    const double Crest=196.+56.*FMath::Cos(E/117.)+34.*FMath::Cos(E/63.);
                    LandformM=FMath::Max(0.,Crest-.88*Spine)*(1.-FMath::SmoothStep(560.,1250.,FMath::Abs(E)));
                    LandformM+=FMath::Max(0.,164.-.69*FMath::Abs(North+545.+.25*E))*
                        (1.-FMath::SmoothStep(180.,830.,FMath::Abs(E-175.)));
                }
                else
                {
                    // A breached scoria rim and the lower, outlying vent.
                    const double Vent=FMath::Sqrt(FMath::Square(E-545.)+FMath::Square((North+260.)*1.16));
                    LandformM=FMath::Max(0.,134.-.54*FMath::Abs(Vent-91.))*
                        (.62+.38*FMath::SmoothStep(-50.,95.,E-545.));
                    LandformM+=FMath::Max(0.,48.-.39*FVector2D(E-370.,North-325.).Size());
                }
            }
            if(LandingDistanceM<10600.)
                LandformM+=FieldLandforms::Relief(Body,(Body==ESurveyBody::Rime?N.Y:-N.X)*Radius*.01,N.Z*Radius*.01);
            return Radius+100.*(RegionalM*FMath::SmoothStep(220.,7500.,LandingDistanceM)+LandformM);
        }
        const double Belt = FMath::Sin(8.*N.Y + 3.*N.Z - 2.*N.X);
        const double Ridge = FMath::Pow(FMath::Max(0., 1. - FMath::Abs(Belt)), 4.);
        const double Basin = FMath::Square(FMath::Sin(4.*N.X - 6.*N.Y + 2.*N.Z));
        const double Regional = 1100.*Ridge - 420.*Basin + 150.*FMath::Sin(12.*N.Z + 3.*N.X);
        const double LandingRegion = FVector::Dist(N, -FVector::XAxisVector) * Radius * .01;
        const double Local = (1. - FMath::Exp(-FMath::Square(LandingRegion / 1500.))) *
            (23. + 14.*FMath::Sin(N.Y * Radius / 76000. + N.Z * Radius / 121000.));
        const double Exposed=LandingRegion<14500.?FerrumSurface::FoldedBasinM(-N.Y*Radius*.01,N.Z*Radius*.01):0.;
        return Radius+100.*(FMath::Lerp(Local,Regional,FMath::SmoothStep(4000.,16000.,LandingRegion))+Exposed);
    }
    const double Hills = 790.*FMath::Sin(5.*N.Y+3.*N.Z)*FMath::Cos(4.*N.X-2.*N.Z)
        + 230.*FMath::Sin(13.*N.Z+7.*N.X)*FMath::Cos(9.*N.Y);
    // An elongated summit and a neighbouring impact basin near the starting hemisphere.
    const double Ridge = 5100.*FMath::Exp(-FMath::Square((N.Y-.32)/.13)
        -FMath::Square((N.Z-.085)/.24)-5.*FMath::Square(N.X-.94));
    const double BasinDistance = FVector::Dist(N,FVector(.89,.42,-.17).GetSafeNormal());
    const double Basin = -1850.*FMath::Exp(-FMath::Square(BasinDistance/.16))
        + 680.*FMath::Exp(-FMath::Square((BasinDistance-.19)/.055));
    const double SpawnBlend = FMath::SmoothStep(.045,.15,FVector::Dist(N,FVector::XAxisVector));
    const double Natural = SurveyTerrain::MeanRadius + 55.*SpawnBlend*(Hills+Ridge+Basin);
    if(N.X<.85) return Natural;
    // Metropolitan valley: level airport and central avenue, then shallow
    // alluvial fans, rolling dunes and distant foothills, measured in metres.
    const double E=SurveyTerrain::MeanRadius*N.Y/N.X*.01;
    const double S=SurveyTerrain::MeanRadius*N.Z/N.X*.01;
    const double Distance=FMath::Sqrt(FMath::Square((E-265.)/610.)+FMath::Square(S/410.));
    if(Distance>30.) return Natural;
    const double Grade=FMath::SmoothStep(.53,1.55,Distance);
    const double Apron=FMath::SmoothStep(0.,100.,FMath::Max3(-60.-E,E-62.,FMath::Abs(S)-100.));
    const double Fans=8.+6.*FMath::Sin(E/210.+S/155.)+3.*FMath::Cos(S/70.-E/107.);
    const double Foothills=FMath::SmoothStep(1.4,5.3,Distance)*(53.+34.*FMath::Sin(E/690.+S/450.)+18.*FMath::Cos(S/285.));
    const double Local=SurveyTerrain::MeanRadius+(Grade*Apron*Fans+Foothills)*100.;
    return FMath::Lerp(Local,Natural,FMath::SmoothStep(11.,30.,Distance));
}
}

bool SurveyTerrain::IsGradedMeridianGround(const FVector& Direction)
{
    return MeridianGradeDistanceM(Direction.GetSafeNormal())<=0.;
}

FLinearColor SurveyTerrain::Albedo(ESurveyBody Body,const FVector& N,const FVector& SurfaceNormal,double HeightCm)
{
    if (Body==ESurveyBody::Ferrum) return FerrumSurface::Albedo(N);
    if (Body==ESurveyBody::Rime)
    {
        const double Shelf=N.Z+.29*FMath::Sin(6.*N.Y+N.X)-.18*FMath::Cos(4.*N.X);
        const float Ice=FMath::SmoothStep(-.12,.03,Shelf);
        const float Grain=float(.91+.09*FMath::Cos(15.*N.Y+3.*N.Z));
        const float Scoured=FMath::SmoothStep(.025,.16,1.-FVector::DotProduct(N,SurfaceNormal));
        const FLinearColor Cover=FMath::Lerp(FLinearColor(.105f,.128f,.14f),FLinearColor(.48f,.64f,.72f),Ice);
        const auto Base=FMath::Lerp(Cover,FLinearColor(.069f,.104f,.134f),Scoured*.86f)*Grain;
        const double R=SurveySystem::RadiusM(Body);
        return N.X>.999987?FieldLandforms::ExposedColor(Body,N.Y*R,N.Z*R,HeightCm*.01,Base):Base;
    }
    if (Body==ESurveyBody::Cinder)
    {
        const double Lobe=FMath::Cos(8.*N.Z+2.*N.X)+.41*FMath::Sin(6.*N.Y-N.Z);
        const float Cover=FMath::SmoothStep(.13,.30,Lobe);
        const auto Base=FMath::Lerp(FLinearColor(.148f,.091f,.069f),FLinearColor(.067f,.061f,.069f),Cover);
        const double R=SurveySystem::RadiusM(Body);
        return N.Y>.999994?FieldLandforms::ExposedColor(Body,-N.X*R,N.Z*R,HeightCm*.01,Base):Base;
    }
    const float Elevation=FMath::SmoothStep(-1150.,3100.,HeightCm);
    const float Slope=FMath::SmoothStep(.02,.36,1.-FVector::DotProduct(N,SurfaceNormal));
    FLinearColor Base=FMath::Lerp(FLinearColor(.16f,.075f,.039f),FLinearColor(.34f,.28f,.22f),Elevation);
    Base=FMath::Lerp(Base,FLinearColor(.088f,.082f,.079f),Slope);

    return Base*(1.f+.09f*FMath::Sin(HeightCm*.009+N.Z*11.));
}

FVector SurveyTerrain::Vertex(int Face, int X, int Y, ESurveyBody Body)
{
    const FFace& F = Faces[Face];
    const FVector N = (F.N + F.U*AxisCoord(X,Body) + F.V*AxisCoord(Y,Body)).GetSafeNormal();
    return N*SmoothRadius(N,Body);
}

int SurveyTerrain::ApproachFace(ESurveyBody Body)
{
    return Body==ESurveyBody::Rime?0:Body==ESurveyBody::Cinder?2:Body==ESurveyBody::Ferrum?1:INDEX_NONE;
}

int SurveyTerrain::ApproachSubdivisions(int Cell,ESurveyBody Body)
{
    if(FMath::Abs(Cell+.5-Cells*.5)>34.)return 1;
    const double Span=(AxisCoord(Cell+1,Body)-AxisCoord(Cell,Body))*SurveySystem::RadiusM(Body);
    const double SpacingM=Body==ESurveyBody::Rime?16.:30.;
    return FMath::Clamp(FMath::CeilToInt(Span/SpacingM),1,20);
}

double SurveyTerrain::FormationRadius(const FVector& N,ESurveyBody Body) {return SmoothRadius(N,Body);}

namespace
{
double PlaneRadius(const FVector& A,const FVector& B,const FVector& C,const FVector& N)
{
    const FVector Plane=FVector::CrossProduct(B-A,C-A);
    return Plane.Dot(A)/Plane.Dot(N);
}

double CoarseRadius(const FVector& N,int Face,double U,double V,ESurveyBody Body)
{
    using namespace SurveyTerrain;
    const int X=FMath::Clamp(FMath::FloorToInt(U),0,Cells-1),Y=FMath::Clamp(FMath::FloorToInt(V),0,Cells-1);
    const FVector A=U-X+V-Y<=1.?Vertex(Face,X,Y,Body):Vertex(Face,X+1,Y+1,Body);
    return PlaneRadius(A,Vertex(Face,X+1,Y,Body),Vertex(Face,X,Y+1,Body),N);
}
}

FVector SurveyTerrain::ApproachVertex(int Face,double X,double Y,ESurveyBody Body)
{
    const int I=FMath::Clamp(FMath::FloorToInt(X),0,Cells-1),J=FMath::Clamp(FMath::FloorToInt(Y),0,Cells-1);
    const double U=FMath::Lerp(AxisCoord(I,Body),AxisCoord(I+1,Body),X-I);
    const double V=FMath::Lerp(AxisCoord(J,Body),AxisCoord(J+1,Body),Y-J);
    const auto& F=Faces[Face];
    const FVector N=(F.N+F.U*U+F.V*V).GetSafeNormal();
    const double Extent=FMath::Max(FMath::Abs(X-Cells*.5),FMath::Abs(Y-Cells*.5));
    const double Radius=SurveySystem::RadiusM(Body);
    // Preserve the surveyed district and land on the neighbouring undivided triangles at the outer seam.
    const double W=(1.-FMath::SmoothStep(31.,34.,Extent))*
        FMath::SmoothStep(180.,350.,FMath::Max(FMath::Abs(U),FMath::Abs(V))*Radius);
    if(W>=1.)return N*SmoothRadius(N,Body);
    const double Coarse=CoarseRadius(N,Face,X,Y,Body);
    return N*(W>0.?FMath::Lerp(Coarse,SmoothRadius(N,Body),W):Coarse);
}

double SurveyTerrain::BaseGroundRadius(const FVector& Direction,ESurveyBody Body)
{
    const FVector N=Direction.GetSafeNormal();
    if(N.IsNearlyZero())return SurveySystem::RadiusM(Body)*100.;
    const int Face=FaceAt(N);
    const auto& F=Faces[Face];
    const FVector Cube=N/N.Dot(F.N);
    const double U=GridPosition(Cube.Dot(F.U),Body),V=GridPosition(Cube.Dot(F.V),Body);
    if(Face!=ApproachFace(Body) || FMath::Max(FMath::Abs(U-Cells*.5),FMath::Abs(V-Cells*.5))>=34.)
        return CoarseRadius(N,Face,U,V,Body);
    const int X=FMath::FloorToInt(U),Y=FMath::FloorToInt(V);
    const int Nx=ApproachSubdivisions(X,Body),Ny=ApproachSubdivisions(Y,Body);
    const double S=(U-X)*Nx,T=(V-Y)*Ny;
    const int I=FMath::Min(Nx-1,FMath::FloorToInt(S)),J=FMath::Min(Ny-1,FMath::FloorToInt(T));
    const double X0=X+double(I)/Nx,X1=X+double(I+1)/Nx,Y0=Y+double(J)/Ny,Y1=Y+double(J+1)/Ny;
    const FVector A=S-I+T-J<=1.?ApproachVertex(Face,X0,Y0,Body):ApproachVertex(Face,X1,Y1,Body);
    return PlaneRadius(A,ApproachVertex(Face,X1,Y0,Body),ApproachVertex(Face,X0,Y1,Body),N);
}

FVector SurveyTerrain::DetailVertex(ESurveyBody Body,int32 Face,int32 X,int32 Y)
{
    const double CellsPerFace=DetailFaceCells(Body);
    const FFace& F=Faces[Face];
    const FVector N=(F.N+F.U*(2.*X/CellsPerFace-1.)+F.V*(2.*Y/CellsPerFace-1.)).GetSafeNormal();
    return N*(BaseGroundRadius(N,Body)+100.*DetailHeightM(Body,N));
}

double SurveyTerrain::GroundRadius(const FVector& Direction,ESurveyBody Body)
{
    if (!SurveySystem::IsLandable(Body)) return 0.;
    const FVector N=Direction.GetSafeNormal();
    if (N.IsNearlyZero() || DetailWeight(Body,N)==0.) return BaseGroundRadius(N,Body);
    const int32 Face=FaceAt(N), Count=DetailFaceCells(Body);
    const FFace& F=Faces[Face];
    const FVector Cube=N/N.Dot(F.N);
    const double U=(Cube.Dot(F.U)+1.)*(.5*Count),V=(Cube.Dot(F.V)+1.)*(.5*Count);
    const int32 X=FMath::Clamp(FMath::FloorToInt(U),0,Count-1),Y=FMath::Clamp(FMath::FloorToInt(V),0,Count-1);
    const FVector B=DetailVertex(Body,Face,X+1,Y),C=DetailVertex(Body,Face,X,Y+1);
    const FVector A=U-X+V-Y<=1. ? DetailVertex(Body,Face,X,Y) : DetailVertex(Body,Face,X+1,Y+1);
    const FVector Plane=FVector::CrossProduct(B-A,C-A);
    return Plane.Dot(A)/Plane.Dot(N);
}

void SurveyTerrain::NearbyDetailTiles(ESurveyBody Body,const FVector& Direction,TArray<FIntVector>& OutTiles)
{
    OutTiles.Reset();
    const FVector N=Direction.GetSafeNormal();
    if(N.IsNearlyZero()) return;
    const int32 Across=DetailFaceCells(Body)/DetailTileCells;
    const double TileReachM=1.5*SurveySystem::RadiusM(Body)/Across;
    const double Margin=3./Across;
    for(int32 Face=0; Face<6; ++Face)
    {
        const FFace& F=Faces[Face];
        const double Front=N.Dot(F.N);
        if(Front<=0.) continue;
        const double U=N.Dot(F.U)/Front,V=N.Dot(F.V)/Front;
        if(FMath::Abs(U)>1.+Margin || FMath::Abs(V)>1.+Margin) continue;
        const int32 X=FMath::FloorToInt((U+1.)*(.5*Across)),Y=FMath::FloorToInt((V+1.)*(.5*Across));
        for(int32 J=FMath::Max(Y-1,0); J<=FMath::Min(Y+1,Across-1); ++J)
            for(int32 I=FMath::Max(X-1,0); I<=FMath::Min(X+1,Across-1); ++I)
            {
                if(Body==ESurveyBody::Meridian)
                {
                    const FVector Middle=(F.N+F.U*((I+.5)*2./Across-1.)+F.V*((J+.5)*2./Across-1.)).GetSafeNormal();
                    if(MeridianGradeDistanceM(Middle)<-TileReachM) continue;
                }
                OutTiles.Emplace(Face,I,J);
            }
    }
    auto Distance=[&](const FIntVector& Key)
    {
        const FFace& F=Faces[Key.X];
        const FVector Centre=(F.N+F.U*((Key.Y+.5)*2./Across-1.)+F.V*((Key.Z+.5)*2./Across-1.)).GetSafeNormal();
        return FVector::DistSquared(N,Centre);
    };
    OutTiles.Sort([&](const FIntVector& A,const FIntVector& B){return Distance(A)<Distance(B);});
}

FVector SurveyTerrain::Normal(const FVector& N, ESurveyBody Body)
{
    FVector U,V;
    N.FindBestAxisVectors(U,V);
    auto Sample=[Body](FVector P){ P.Normalize(); return P*SmoothRadius(P,Body); };
    const FVector Du=Sample(N+.00001*U)-Sample(N-.00001*U);
    const FVector Dv=Sample(N+.00001*V)-Sample(N-.00001*V);
    const FVector Result=FVector::CrossProduct(Du,Dv).GetSafeNormal();
    return FVector::DotProduct(Result,N)>0. ? Result : -Result;
}
