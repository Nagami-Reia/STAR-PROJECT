#include "SurveyWorld.h"
#include "SurveyEphemeris.h"
#include "FerrumSurface.h"
#include "SurveyAtmosphereModel.h"
#include "SurveyTerrain.h"
#include "ApproachSurface.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
constexpr int TileCells=24;
constexpr int Stride=TileCells+1;
constexpr int Across=SurveyTerrain::Cells/TileCells;
// The renderer's procedural vertex buffer stores UVs as half floats. A base tile
// spans hundreds of kilometres. Keep its coordinate endpoints representable.
constexpr double BaseTileMetresPerUV=32.;
static_assert(SurveyTerrain::Cells%TileCells==0 && TileCells%4==0);
int GridIndex(int X,int Y) { return Y*Stride+X; }

constexpr int GeometryRevision=2;
}

ASurveyPlanet::ASurveyPlanet()
{
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("PlanetOrigin")));
    Atmosphere=CreateDefaultSubobject<USkyAtmosphereComponent>(TEXT("SurveyAtmosphere"));
    Atmosphere->SetupAttachment(RootComponent);
    Atmosphere->TransformMode=ESkyAtmosphereTransformMode::PlanetCenterAtComponentTransform;
    PrimaryActorTick.bCanEverTick=true;
    PrimaryActorTick.TickInterval=.1f;
    for(const TCHAR* Name : {TEXT("Meridian"),TEXT("Ferrum"),TEXT("Rime"),TEXT("Cinder")})
    {
        const FString Path=FString::Printf(TEXT("/Game/Survey/Geology/Scans/MI_Terrain%s"),Name);
        ConstructorHelpers::FObjectFinder<UMaterialInterface> Finish(*Path);
        GroundMaterials.Add(Finish.Object);
    }
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Orbit(TEXT("/Game/Survey/Geology/Scans/M_OrbitalGeology"));
    GeologicalOrbit=Orbit.Object;
    for(int I=0;I<6*Across*Across;++I)
    {
        auto* Tile=CreateDefaultSubobject<UProceduralMeshComponent>(*FString::Printf(TEXT("Tile_%02d"),I));
        Tile->SetupAttachment(RootComponent);
        Tile->SetCollisionProfileName(TEXT("BlockAll"));
        Tile->SetCollisionResponseToChannel(ECC_GameTraceChannel1,ECR_Ignore);
        Tiles.Add(Tile);
    }
}
UMaterialInterface* ASurveyPlanet::GroundMaterial() const
{
    return GroundMaterials.IsValidIndex(uint8(BodyId))?GroundMaterials[uint8(BodyId)].Get():nullptr;
}
void ASurveyPlanet::ConfigureAtmosphere()
{
    if (!SurveySystem::IsLandable(BodyId)) BodyId=ESurveyBody::Meridian;
    const auto& Planet = SurveyAtmosphere::GetPlanet(uint8(BodyId));
    // The native renderer uses one spherical density profile. Sample at the
    // latitude whose sin² is the area mean, and put its floor below the basins.
    constexpr double BasinAllowanceKm = 2.;
    const double RepresentativeLatitude = FMath::Asin(1. / FMath::Sqrt(3.));
    const auto Surface = SurveyAtmosphere::Sample(Planet, 0., RepresentativeLatitude);
    const double ScaleKm = Surface.ScaleHeightM / 1000.;
    const double ReferenceDensity = Surface.PressurePa / (1.380649e-23 * Surface.TemperatureK);
    const auto& Gas = Planet.Gas;
    // n-based molecular cross sections at 525.07 nm, in 10^-31 m².
    // Jordan et al., Atmos. Meas. Tech. 12 (2019), Table 1, doi:10.5194/amt-12-1277-2019.
    const double Sigma = 1.e-31 * (5.60 * Gas.Nitrogen + 4.93 * Gas.Oxygen
        + 14.1 * Gas.CarbonDioxide + 4.82 * Gas.Argon);
    const double Beta = ReferenceDensity * Sigma * 1000. * FMath::Exp(BasinAllowanceKm / ScaleKm);
    auto Rayleigh = [Beta](double WavelengthNm) { return float(Beta * FMath::Pow(525.07/WavelengthNm, 4.)); };
    Atmosphere->SetBottomRadius(Planet.RadiusKm - BasinAllowanceKm);
    Atmosphere->SetAtmosphereHeight(8. * ScaleKm + BasinAllowanceKm);
    Atmosphere->SetRayleighExponentialDistribution(ScaleKm);
    Atmosphere->SetRayleighScattering(FLinearColor(Rayleigh(680.), Rayleigh(550.), Rayleigh(440.)));
    Atmosphere->SetRayleighScatteringScale(1.f);
    // Dust height and single-scattering albedo are authored aerosol properties.
    DustHeightKm = .12 * ScaleKm;
    const float Dust = BodyId==ESurveyBody::Rime ? .012f : BodyId==ESurveyBody::Cinder ? .001f :
        BodyId==ESurveyBody::Ferrum ? DustOpticalDepth*.45f : DustOpticalDepth;
    const double DustExtinction = FMath::Max(0.f,Dust) / DustHeightKm
        * FMath::Exp(BasinAllowanceKm / DustHeightKm);
    Atmosphere->SetMieExponentialDistribution(DustHeightKm);
    Atmosphere->SetMieScattering(FLinearColor(.98f, .95f, .87f));
    Atmosphere->SetMieScatteringScale(.93 * DustExtinction);
    Atmosphere->SetMieAbsorption(FLinearColor(.65f, 1.f, 1.7f));
    Atmosphere->SetMieAbsorptionScale(.07 * DustExtinction);
    Atmosphere->SetMieAnisotropy(.76f);
    Atmosphere->SetOtherAbsorptionScale(0.f); // No prescribed ozone layer.
    static const FColor Albedos[]={FColor(111,91,76),FColor(113,55,38),FColor(173,196,201),FColor(54,46,45)};
    Atmosphere->SetGroundAlbedo(Albedos[uint8(BodyId)]);
}
void ASurveyPlanet::SetAtmosphereActive(bool bActive)
{
    Atmosphere->SetVisibility(bActive);
    Atmosphere->SetHiddenInGame(!bActive);
    if (OrbitalSurface)
    {
        UMaterialInterface* SurfaceMaterial = bActive ? GroundMaterial() : OrbitalSurface.Get();
        for (const auto& Tile : Tiles)
        {
            Tile->SetMaterial(0,SurfaceMaterial);
            Tile->SetMaterial(1,SurfaceMaterial);
        }
    }
}

void ASurveyPlanet::SetWeatherDust(double OpticalDepth)
{
    const double Extinction=OpticalDepth/DustHeightKm*FMath::Exp(2./DustHeightKm);
    Atmosphere->SetMieScatteringScale(.93*Extinction);
    Atmosphere->SetMieAbsorptionScale(.07*Extinction);
}

void ASurveyPlanet::LightOrbitalSurface(const FVector& Direction)
{
    if (OrbitalSurface) OrbitalSurface->SetVectorParameterValue(TEXT("DirectionToStar"),
        FLinearColor(Direction.X,Direction.Y,Direction.Z));
}
void ASurveyPlanet::BuildTerrain()
{
    const auto* Cached=Tiles[0]->GetProcMeshSection(0);
    if(TerrainGeometryRevision==GeometryRevision && Tiles[0]->GetNumSections()==2 && BuiltFor==BodyId && Cached && !Cached->ProcVertexBuffer.IsEmpty() &&
        Cached->ProcVertexBuffer[0].UV1.Y==BaseTileMetresPerUV && !Cached->ProcVertexBuffer[0].UV3.IsNearlyZero()) return;
    BuiltFor = BodyId;TerrainGeometryRevision=GeometryRevision;
    TArray<int32> Fine;
    for(int Y=0;Y<TileCells;++Y)
        for(int X=0;X<TileCells;++X)
        {
            const int A=GridIndex(X,Y), B=A+1, C=A+Stride;
            Fine.Append({A,C,B,B,C,C+1});
        }
    const double FloorRadiusCm=double(Atmosphere->BottomRadius)*100000.;
    for(int I=0;I<Tiles.Num();++I)
    {
        TArray<FVector> V,N,FarV,FarN;
        TArray<FLinearColor> C,FarC;
        TArray<FVector2D> XY,Z,RadialXY,RadialZ,FarXY,FarZ,FarRadialXY,FarRadialZ;
        const int Face=I/(Across*Across), Col=I%Across, Row=(I/Across)%Across;
        const FVector Origin=SurveyTerrain::Vertex(Face,Col*TileCells+TileCells/2,Row*TileCells+TileCells/2,BodyId);
        if(Face==SurveyTerrain::ApproachFace(BodyId) && Col>0 && Row>0 && Col<Across-1 && Row<Across-1)
        {
            BuildApproachSurface(*Tiles[I],BodyId,Face,Col*TileCells,Row*TileCells,TileCells,Origin,FloorRadiusCm,GroundMaterial());
            continue;
        }
        const FVector OriginM=Origin*.01;
        const FVector PhaseM(FMath::Fmod(OriginM.X,1024.),FMath::Fmod(OriginM.Y,1024.),FMath::Fmod(OriginM.Z,1024.));
        for(int Y=0;Y<=TileCells;++Y)
            for(int X=0;X<=TileCells;++X)
            {
                const FVector P=SurveyTerrain::Vertex(Face,Col*TileCells+X,Row*TileCells+Y,BodyId);
                const FVector MeterUV=((P-Origin)*.01+PhaseM)/BaseTileMetresPerUV;
                XY.Emplace(MeterUV.X,MeterUV.Y);
                Z.Emplace(MeterUV.Z,BaseTileMetresPerUV);
                const FVector Radial=P.GetSafeNormal(), Normal=SurveyTerrain::Normal(Radial,BodyId);
                RadialXY.Emplace(Radial.X,Radial.Y); RadialZ.Emplace(Radial.Z,1.);
                const double Height=P.Size()-SurveySystem::RadiusM(BodyId)*100.;
                C.Add(SurveyTerrain::Albedo(BodyId,Radial,Normal,Height)); V.Add(P-Origin); N.Add(Normal);
            }
        const auto Coarse=OrbitSurfaceIndices(V,Stride,Stride,4,Origin,FloorRadiusCm);
        TArray<int32> CompactIndices,SourceIndices;
        TArray<int32> Remap;
        Remap.Init(INDEX_NONE,V.Num());
        CompactIndices.Reserve(Coarse.Num());
        for(int Index:Coarse)
        {
            if(Remap[Index]==INDEX_NONE) Remap[Index]=SourceIndices.Add(Index);
            CompactIndices.Add(Remap[Index]);
        }
        for(int J:SourceIndices) { FarV.Add(V[J]); FarN.Add(N[J]); FarC.Add(C[J]); }
        for (int J:SourceIndices)
        {
            FarXY.Add(XY[J]); FarZ.Add(Z[J]); FarRadialXY.Add(RadialXY[J]); FarRadialZ.Add(RadialZ[J]);
        }
        auto* Tile=Tiles[I].Get();
        Tile->SetRelativeLocation(Origin);
        Tile->CreateMeshSection_LinearColor(1,FarV,CompactIndices,FarN,FarXY,FarZ,FarRadialXY,FarRadialZ,FarC,{},false);
        Tile->CreateMeshSection_LinearColor(0,V,Fine,N,XY,Z,RadialXY,RadialZ,C,{},true);
        UMaterialInterface* Ground = GroundMaterial();
        Tile->SetMaterial(0,Ground); Tile->SetMaterial(1,Ground);
        Tile->SetMeshSectionVisible(1,false);
    }
}
void ASurveyPlanet::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    ConfigureAtmosphere();
    SetAtmosphereActive(BodyId == ESurveyBody::Meridian);
    BuildTerrain();
}
void ASurveyPlanet::BeginPlay()
{
    Super::BeginPlay();
    ConfigureAtmosphere(); // Also update previously saved levels in cooked games.
    for (const auto& Tile : Tiles) Tile->SetCollisionResponseToChannel(ECC_GameTraceChannel1,ECR_Ignore);
    BuildTerrain();
    if (BodyId==ESurveyBody::Ferrum)
    {
        if(!LandingReference)
        {
            LandingReference=NewObject<UProceduralMeshComponent>(this,TEXT("SurveyGravel"));
            LandingReference->SetupAttachment(RootComponent);
            LandingReference->SetCollisionProfileName(TEXT("BlockAll"));
            LandingReference->RegisterComponent();
        }
        FerrumSurface::BuildLandingReference(*LandingReference,GroundMaterial());
    }
    if (GeologicalOrbit)
    {
        OrbitalSurface=UMaterialInstanceDynamic::Create(GeologicalOrbit,this);
        OrbitalSurface->SetScalarParameterValue(TEXT("SurfaceFacies"),float(uint8(BodyId)));
        for (TActorIterator<ASurveyStar> Star(GetWorld()); Star; ++Star)
        {
            const FVector ToStar=(Star->GetActorLocation()-GetActorLocation()).GetSafeNormal();
            OrbitalSurface->SetVectorParameterValue(TEXT("DirectionToStar"),FLinearColor(ToStar.X,ToStar.Y,ToStar.Z));
            OrbitalSurface->SetVectorParameterValue(TEXT("Starlight"),Star->Sunlight->GetLightColor()*(Star->Illuminance/PI));
            break;
        }
    }
    SetAtmosphereActive(BodyId == ESurveyBody::Meridian);
    SelectDetail(GetActorLocation() + FVector(SurveySystem::RadiusM(BodyId)*100.,0,0));
}
void ASurveyPlanet::Tick(float Dt)
{
    Super::Tick(Dt);
    auto* PC=GetWorld()->GetFirstPlayerController();
    if(PC)
    {
        FVector Eye; FRotator Rotation;
        PC->GetPlayerViewPoint(Eye,Rotation);
        SelectDetail(Eye);
    }
}
void ASurveyPlanet::SelectDetail(const FVector& Viewer)
{
    PrepareSurfaceAt(Viewer);
    for(const auto& Tile:Tiles)
    {
        const bool WasFine=Tile->IsMeshSectionVisible(0);
        const double Limit=Tile->Bounds.SphereRadius+(WasFine ? 11500. : 9000.);
        const bool Fine=FVector::DistSquared(Tile->Bounds.Origin,Viewer)<Limit*Limit;
        if(Fine!=WasFine)
        {
            Tile->SetMeshSectionVisible(0,Fine);
            Tile->SetMeshSectionVisible(1,!Fine);
        }
    }
}
int32 ASurveyPlanet::FineCount() const
{
    int Count=0;
    for(const auto& Tile:Tiles) Count+=Tile->IsMeshSectionVisible(0);
    return Count;
}

FVector ASurveyStar::InitialPosition()
{
    const auto Home=ESurveyBody::Meridian;
    return SurveyEphemeris::BodyRotation(Home,0.).UnrotateVector(-SurveyEphemeris::Planet(Home,0.).PositionM.GetSafeNormal())*1.8e10;
}
ASurveyStar::ASurveyStar()
{
    PrimaryActorTick.bCanEverTick=true;
    PrimaryActorTick.TickGroup=TG_PostUpdateWork;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("StarCenter")));
    DistantStars=CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("DistantStars"));
    DistantStars->SetupAttachment(RootComponent);
    DistantStars->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    DistantStars->SetCastShadow(false);
    DistantStars->SetVisibleInRayTracing(false);
    DistantStars->bUseAsOccluder=false;
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Backdrop(TEXT("/Game/Survey/M_DeepSky"));
    LegacySkyMaterial=Backdrop.Object;
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Starlight(TEXT("/Game/Survey/M_SurveyStarlight"));
    DistantStars->SetMaterial(0,Starlight.Object);
    Photosphere=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Photosphere"));
    Photosphere->SetupAttachment(RootComponent);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> M(TEXT("/Game/Survey/M_Photosphere"));
    Photosphere->SetStaticMesh(Sphere.Object);
    Photosphere->SetMaterial(0,M.Object);
    Photosphere->SetCastShadow(false);
    Photosphere->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    NightSky=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("NightSky"));
    NightSky->SetupAttachment(RootComponent);
    NightSky->SetStaticMesh(Sphere.Object);
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Night(TEXT("/Game/Survey/M_NightHorizon"));
    NightSky->SetMaterial(0,Night.Object);
    NightSky->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    NightSky->SetCastShadow(false);
    NightSky->SetVisibleInRayTracing(false);
    NightSky->bUseAsOccluder=false;
    Sunlight=CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("StellarLight"));
    Sunlight->SetupAttachment(RootComponent);
    Sunlight->SetMobility(EComponentMobility::Movable);
    SkyFill=CreateDefaultSubobject<USkyLightComponent>(TEXT("SurfaceSkylight"));
    SkyFill->SetupAttachment(RootComponent);
    SkyFill->SetMobility(EComponentMobility::Movable);
    SkyFill->SetAbsolute(true,true,true);
    SkyFill->SourceType=SLS_CapturedScene;
    SkyFill->bLowerHemisphereIsBlack=false;
    SkyFill->SkyDistanceThreshold=180.f;
    SkyFill->CubemapResolution=128;
    SkyFill->bCaptureEmissiveOnly=false;
    SkyFill->SetIntensity(1.35f);
    Planetshine=CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("ReflectedPlanetLight"));
    Planetshine->SetupAttachment(RootComponent);
    Planetshine->SetMobility(EComponentMobility::Movable);
    Planetshine->SetAtmosphereSunLight(false);
    Planetshine->SetIntensity(0.f);
    Planetshine->DynamicShadowDistanceMovableLight=30000.f;
    Planetshine->DynamicShadowCascades=1;
    Planetshine->SetVisibility(false);
    Sunlight->SetLightColor(FLinearColor::White);
    Sunlight->SetUseTemperature(true);
    Sunlight->SetTemperature(2591.f);
    Sunlight->SetAtmosphereSunLight(true);
    Sunlight->SetAtmosphereSunDiskColorScale(FLinearColor::Black); // The photosphere already supplies the visible disk.
    Sunlight->bPerPixelAtmosphereTransmittance=true;
    Sunlight->DynamicShadowDistanceMovableLight=85000.f;
    Sunlight->DynamicShadowCascades=4;
    Sunlight->SetCascadeDistributionExponent(3.5f);
    Sunlight->ShadowBias=.29f;
    Sunlight->ShadowSlopeBias=.40f;
    Sunlight->ContactShadowLength=.13f;
}

void ASurveyStar::BeginPlay()
{
    Super::BeginPlay();
    // The legacy opaque "Is Sky" sphere suppresses the native scattering pass.
    // Only retire that specific material. Sparse emissive stars leave empty
    // pixels for the renderer and are attenuated along with other distant bodies.
    for (TActorIterator<AStaticMeshActor> It(GetWorld()); It; ++It)
    {
        auto* Mesh=It->GetStaticMeshComponent();
        if (LegacySkyMaterial && Mesh->GetMaterial(0)==LegacySkyMaterial)
            Mesh->SetVisibility(false);
    }
    FRandomStream Stream(743219);
    FRandomStream Temperatures(978123);
    TArray<FVector> Vertices;
    TArray<int32> Indices;
    TArray<FVector2D> UV;
    TArray<FLinearColor> Colours;
    constexpr int32 Count=5200;
    Vertices.Reserve(Count*4);
    Indices.Reserve(Count*6);
    UV.Reserve(Count*4);
    Colours.Reserve(Count*4);
    for (int32 I=0; I<Count; ++I)
    {
        const FVector Direction=Stream.VRand();
        FVector Tangent,Unused;
        Direction.FindBestAxisVectors(Tangent,Unused);
        const FVector Bitangent=FVector::CrossProduct(Direction,Tangent);
        const float Flux=FMath::Pow(Stream.FRand(),5.f);
        const float Temperature=Temperatures.FRand();
        FLinearColor Tint=FMath::Lerp(FLinearColor(1.f,.67f,.45f),FLinearColor(.61f,.78f,1.f),Temperature);
        Tint=FMath::Lerp(FLinearColor::White,Tint,.40f+.56f*Flux);
        Tint.A=.075f+.925f*Flux;
        const double Size=1.14+.78*Flux;
        const FVector Center=Direction*1000.;
        for(const FVector2D Corner:{FVector2D(-1.,-1.),FVector2D(1.,-1.),FVector2D(1.,1.),FVector2D(-1.,1.)})
        {
            Vertices.Add(Center+(Tangent*Corner.X+Bitangent*Corner.Y)*Size);
            UV.Add(Corner*.5+FVector2D(.5,.5));
            Colours.Add(Tint);
        }
        Indices.Append({4*I,4*I+1,4*I+2,4*I,4*I+2,4*I+3});
    }
    DistantStars->SetAbsolute(true,true,true);
    DistantStars->SetWorldLocationAndRotation(FVector::ZeroVector,FRotator::ZeroRotator);
    DistantStars->SetWorldScale3D(FVector(5.e8)); // Celestial sphere radius 5 million km.
    DistantStars->CreateMeshSection_LinearColor(0,Vertices,Indices,{},UV,Colours,{},false);
    StarBrightness=DistantStars->CreateDynamicMaterialInstance(0);
    NightSky->SetAbsolute(true,true,true);
    NightSky->SetWorldLocationAndRotation(FVector::ZeroVector,FRotator::ZeroRotator);
    NightSky->SetWorldScale3D(FVector(1.18e10));
    NightGlow=NightSky->CreateDynamicMaterialInstance(0);
    BuildPlanetDiscs();
    IlluminateAt(FVector::ZeroVector);
    Sunlight->SetAtmosphereSunLight(true);
    Sunlight->SetAtmosphereSunDiskColorScale(FLinearColor::Black);
}
void ASurveyStar::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    Photosphere->SetRelativeScale3D(FVector(Radius/50.));
    Sunlight->SetIntensity(Illuminance);
    if(HasActorBegunPlay()) IlluminateAt(FVector::ZeroVector);
}
FVector ASurveyStar::VisiblePosition() const { return Photosphere->GetComponentLocation(); }

void ASurveyStar::UpdateSkyLighting(const FVector& Eye,const FVector& Up,double Daylight,double SurfaceLight)
{
    const double Now=GetWorld()->GetTimeSeconds();
    const float Strength=FMath::Lerp(.08f,float(.10+1.25*VisibleSun),float(SurfaceLight));
    if(!FMath::IsNearlyEqual(SkyFill->Intensity,Strength)) SkyFill->SetIntensity(Strength);
    if(SurfaceLight<=0.) { NextSkySample=0.; return; }
    const FVector Sun=(VisiblePosition()-Eye).GetSafeNormal();
    const bool NewRegion=FVector::DistSquared(SkySample,Eye)>FMath::Square(65000.);
    if(NextSkySample>0. && (Now<NextSkySample || (!NewRegion && FMath::Abs(Daylight-PreviousDay)<.08 && Sun.Dot(SampleSun)>.998))) return;
    // Capture the incident radiance above the landed player, including sunlit paving and rock.
    // Neither hemisphere is clipped: local up depends on latitude and the active planet.
    SkySample=Eye;
    SampleSun=Sun;
    PreviousDay=Daylight;
    NextSkySample=Now+8.;
    SkyFill->SetWorldLocation(Eye+Up*420.);
    SkyFill->RecaptureSky();
}

void ASurveyStar::SetSkyGlare(float Glare, const FVector& Up)
{
    if (!StarBrightness || !NightGlow) return;
    if (FMath::Abs(Glare-LastSkyGlare)<.006f && FVector::DotProduct(Up,LastSkyUp)>.9998) return;
    LastSkyGlare=Glare;
    LastSkyUp=Up;
    const float Dark=1.f-Glare;
    StarBrightness->SetScalarParameterValue(TEXT("StarLevel"),Dark*Dark*Dark);
    NightGlow->SetScalarParameterValue(TEXT("NightLevel"),3.f*Dark);
    NightGlow->SetVectorParameterValue(TEXT("LocalUp"),FLinearColor(Up.X,Up.Y,Up.Z));
}



