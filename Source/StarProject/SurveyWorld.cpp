#include "SurveyWorld.h"
#include "SurveyAtmosphereModel.h"
#include "SurveyTerrain.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/VolumetricCloudComponent.h"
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
const FLinearColor ClearSkyTint(.78f,.96f,1.38f);
const FLinearColor LowSunTint(1.18f,.66f,.39f);
// The finite shadow map follows the observer under the cloud deck. Fade to
// the planet-fixed shell integral before its clamped border fills the disk.
float OrbitShadowBlend(double AltitudeKm)
{
    return float(FMath::SmoothStep(5.,32.,AltitudeKm));
}
static_assert(SurveyTerrain::Cells%TileCells==0 && TileCells%4==0);
int GridIndex(int X,int Y) { return Y*Stride+X; }

// Each coarse quad has a central vertex. Along tile boundaries its fan includes
// every original edge vertex, even if the adjacent tile is using the fine mesh.
TArray<int32> CoarseIndices()
{
    TArray<int32> Indices;
    constexpr int Step=4;
    for (int Y=0;Y<TileCells;Y+=Step)
        for (int X=0;X<TileCells;X+=Step)
        {
            TArray<int32,TInlineAllocator<16>> Ring;
            for(int I=0; I<Step; I+=(X==0 ? 1 : Step)) Ring.Add(GridIndex(X,Y+I));
            for(int I=0; I<Step; I+=(Y+Step==TileCells ? 1 : Step)) Ring.Add(GridIndex(X+I,Y+Step));
            for(int I=0; I<Step; I+=(X+Step==TileCells ? 1 : Step)) Ring.Add(GridIndex(X+Step,Y+Step-I));
            for(int I=0; I<Step; I+=(Y==0 ? 1 : Step)) Ring.Add(GridIndex(X+Step-I,Y));
            const int Center=GridIndex(X+Step/2,Y+Step/2);
            for(int I=0; I<Ring.Num(); ++I)
                Indices.Append({Center,Ring[I],Ring[(I+1)%Ring.Num()]});
        }
    return Indices;
}
}

ASurveyPlanet::ASurveyPlanet()
{
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("PlanetOrigin")));
    Atmosphere=CreateDefaultSubobject<USkyAtmosphereComponent>(TEXT("SurveyAtmosphere"));
    Atmosphere->SetupAttachment(RootComponent);
    Atmosphere->TransformMode=ESkyAtmosphereTransformMode::PlanetCenterAtComponentTransform;
    Clouds = CreateDefaultSubobject<UVolumetricCloudComponent>(TEXT("MeridianCloudDeck"));
    Clouds->SetupAttachment(RootComponent);
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> CloudMaterial(TEXT("/Game/Survey/Atmosphere/M_BasinCloud"));
    if (CloudMaterial.Succeeded()) Clouds->SetMaterial(CloudMaterial.Object);
    PrimaryActorTick.bCanEverTick=true;
    PrimaryActorTick.TickInterval=.1f;
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> M(TEXT("/Game/Survey/M_Regolith"));
    Rock=M.Object;
    for(int I=0;I<6*Across*Across;++I)
    {
        auto* Tile=CreateDefaultSubobject<UProceduralMeshComponent>(*FString::Printf(TEXT("Tile_%02d"),I));
        Tile->SetupAttachment(RootComponent);
        Tile->SetCollisionProfileName(TEXT("BlockAll"));
        Tile->SetCollisionResponseToChannel(ECC_GameTraceChannel1,ECR_Ignore);
        Tiles.Add(Tile);
    }
}
void ASurveyPlanet::ConfigureAtmosphere()
{
    const auto& Planet = SurveyAtmosphere::GetPlanet(0);
    // The native renderer uses one spherical density profile. Sample at the
    // latitude whose sin² is the area mean, and put its floor below the basins.
    constexpr double BasinAllowanceKm = 2.;
    const auto Optics = SurveyAtmosphere::SampleOptics(Planet, -1000. * BasinAllowanceKm, DustOpticalDepth);
    // Cloud altitude is relative to the atmosphere floor, 2 km below datum.
    Clouds->SetLayerBottomAltitude(BasinAllowanceKm + 3.);
    Clouds->SetLayerHeight(4.f);
    Clouds->SetTracingStartMaxDistance(100000.f);
    Clouds->SetTracingMaxDistance(340.f);
    Clouds->SetbUsePerSampleAtmosphericLightTransmittance(true);
    Clouds->SetViewSampleCountScale(1.25f);
    Clouds->SetShadowTracingDistance(9.f);
    Clouds->SetShadowViewSampleCountScale(.5f);
    Atmosphere->SetBottomRadius(Planet.RadiusKm - BasinAllowanceKm);
    Atmosphere->SetAtmosphereHeight(8. * Optics.GasHeightKm + BasinAllowanceKm);
    Atmosphere->SetRayleighExponentialDistribution(Optics.GasHeightKm);
    Atmosphere->SetRayleighScattering(FLinearColor(Optics.Red, Optics.Green, Optics.Blue));
    // Calibrate visible scattering at the game's fixed exposure.
    Atmosphere->SetRayleighScatteringScale(.46f);
    Atmosphere->SetSkyAndAerialPerspectiveLuminanceFactor(ClearSkyTint);
    Atmosphere->SetMieExponentialDistribution(Optics.DustHeightKm);
    Atmosphere->SetMieScattering(FLinearColor(.98f,.93f,.80f));
    Atmosphere->SetMieScatteringScale(.93 * Optics.DustExtinction);
    Atmosphere->SetMieAbsorption(FLinearColor(.65f,1.3f,4.2f));
    Atmosphere->SetMieAbsorptionScale(.07 * Optics.DustExtinction);
    Atmosphere->SetMieAnisotropy(.84f);
    Atmosphere->SetOtherAbsorptionScale(0.f); // No prescribed ozone layer.
    Atmosphere->SetGroundAlbedo(FColor(111, 91, 76));
}
void ASurveyPlanet::BuildTerrain()
{
    if(Tiles[0]->GetNumSections()==2) return;
    TArray<int32> Fine;
    for(int Y=0;Y<TileCells;++Y)
        for(int X=0;X<TileCells;++X)
        {
            const int A=GridIndex(X,Y), B=A+1, C=A+Stride;
            Fine.Append({A,C,B,B,C,C+1});
        }
    const TArray<int32> Coarse=CoarseIndices();
    // Compact the far vertex buffer and keep exactly the positions used by the near mesh.
    TArray<int32> CompactIndices, SourceIndices;
    TMap<int32,int32> Remap;
    for(int Index:Coarse)
    {
        if(!Remap.Contains(Index)) Remap.Add(Index,SourceIndices.Add(Index));
        CompactIndices.Add(Remap[Index]);
    }
    for(int I=0;I<Tiles.Num();++I)
    {
        TArray<FVector> V,N,FarV,FarN;
        TArray<FLinearColor> C,FarC;
        const int Face=I/(Across*Across), Col=I%Across, Row=(I/Across)%Across;
        const FVector Origin=SurveyTerrain::Vertex(Face,Col*TileCells+TileCells/2,Row*TileCells+TileCells/2);
        for(int Y=0;Y<=TileCells;++Y)
            for(int X=0;X<=TileCells;++X)
            {
                const FVector P=SurveyTerrain::Vertex(Face,Col*TileCells+X,Row*TileCells+Y);
                const FVector Radial=P.GetSafeNormal(), Normal=SurveyTerrain::Normal(Radial);
                const double Height=P.Size()-SurveyTerrain::MeanRadius;
                const float Elevation=FMath::SmoothStep(-1150.,3100.,Height);
                const float Slope=FMath::SmoothStep(.02,.36,1.-FVector::DotProduct(Radial,Normal));
                FLinearColor Base=FMath::Lerp(FLinearColor(.16f,.075f,.039f),FLinearColor(.34f,.28f,.22f),Elevation);
                Base=FMath::Lerp(Base,FLinearColor(.088f,.082f,.079f),Slope);
                const float Band=1.f+.09f*FMath::Sin(Height*.009+Radial.Z*11.);
                C.Add(Base*Band); V.Add(P-Origin); N.Add(Normal);
            }
        for(int J:SourceIndices) { FarV.Add(V[J]); FarN.Add(N[J]); FarC.Add(C[J]); }
        auto* Tile=Tiles[I].Get();
        Tile->SetRelativeLocation(Origin);
        Tile->CreateMeshSection_LinearColor(1,FarV,CompactIndices,FarN,{},FarC,{},false);
        Tile->CreateMeshSection_LinearColor(0,V,Fine,N,{},C,{},true);
        Tile->SetMaterial(0,Rock); Tile->SetMaterial(1,Rock);
        Tile->SetMeshSectionVisible(1,false);
    }
}
void ASurveyPlanet::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    ConfigureAtmosphere();
    BuildTerrain();
}
void ASurveyPlanet::BeginPlay()
{
    Super::BeginPlay();
    ConfigureAtmosphere(); // Also update previously saved levels in cooked games.
    for (const auto& Tile : Tiles) Tile->SetCollisionResponseToChannel(ECC_GameTraceChannel1,ECR_Ignore);
    BuildTerrain();
    TerrainLighting=UMaterialInstanceDynamic::Create(Rock,this);
    if(TerrainLighting){
        TerrainLighting->SetVectorParameterValue(TEXT("WeatherOffsetKm"),FLinearColor(WeatherOffsetKm.X,WeatherOffsetKm.Y,WeatherOffsetKm.Z));
        for(const auto& Tile:Tiles)
            for(int Section=0;Section<2;++Section)
                if(Tile->GetMaterial(Section)==Rock)Tile->SetMaterial(Section,TerrainLighting);
    }
    SelectDetail(FVector(SurveyTerrain::MeanRadius,0,0));
}
void ASurveyPlanet::SetStarlight(FVector Direction,FLinearColor Irradiance,float SurfaceCloudShadowStrength)
{
    DirectionToStar=Direction;
    CloudShadowStrength=SurfaceCloudShadowStrength;
    if(!CloudLighting && Clouds->GetMaterial()){
        CloudLighting=UMaterialInstanceDynamic::Create(Clouds->GetMaterial(),this);
        Clouds->SetMaterial(CloudLighting);
        if(CloudLighting)CloudLighting->SetVectorParameterValue(TEXT("WeatherOffsetKm"),FLinearColor(WeatherOffsetKm.X,WeatherOffsetKm.Y,WeatherOffsetKm.Z));
    }
    if(CloudLighting){
        CloudLighting->SetVectorParameterValue(TEXT("DirectionToStar"),FLinearColor(Direction.X,Direction.Y,Direction.Z));
        CloudLighting->SetVectorParameterValue(TEXT("Starlight"),Irradiance);
    }
}
void ASurveyPlanet::Tick(float Dt)
{
    Super::Tick(Dt);
    auto* PC=GetWorld()->GetFirstPlayerController();
    if(PC)
    {
        FVector Eye; FRotator Rotation;
        PC->GetPlayerViewPoint(Eye,Rotation);
        const double HeightKm=(Eye.Size()-SurveyTerrain::MeanRadius)*1.e-5;
        if(TerrainLighting){
            static const IConsoleVariable* CloudCVar=IConsoleManager::Get().FindConsoleVariable(TEXT("r.VolumetricCloud"));
            static const IConsoleVariable* ShadowCVar=IConsoleManager::Get().FindConsoleVariable(TEXT("r.VolumetricCloud.ShadowMap"));
            const bool Visible=Clouds->IsVisible() && !DirectionToStar.IsNearlyZero() &&
                (!CloudCVar || CloudCVar->GetInt()>0) && (!ShadowCVar || ShadowCVar->GetInt()>0);
            TerrainLighting->SetVectorParameterValue(TEXT("MeridianShadowSun"),
                FLinearColor(DirectionToStar.X,DirectionToStar.Y,DirectionToStar.Z,Visible ? CloudShadowStrength*OrbitShadowBlend(HeightKm) : 0.f));
        }
        const double SolarElevationSine=Eye.GetSafeNormal().Dot(DirectionToStar);
        // Low-angle light in the dusty lower atmosphere grades the scattered sky and distant haze.
        const float Dusk=(1.-FMath::SmoothStep(2.,30.,HeightKm))*FMath::SmoothStep(-.17,-.04,SolarElevationSine)
            *(1.-FMath::SmoothStep(.02,.32,SolarElevationSine));
        const FLinearColor Tint=FMath::Lerp(ClearSkyTint,LowSunTint,Dusk);
        if(!Atmosphere->SkyAndAerialPerspectiveLuminanceFactor.Equals(Tint,.008f))
            Atmosphere->SetSkyAndAerialPerspectiveLuminanceFactor(Tint);
        SelectDetail(Eye);
    }
}
void ASurveyPlanet::SelectDetail(const FVector& Viewer)
{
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
    return FVector(.58,.72,-.38).GetSafeNormal()*(SurveyTerrain::MeanRadius*16.);
}
ASurveyStar::ASurveyStar()
{
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("StarCenter")));
    DistantStars=CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("DistantStars"));
    DistantStars->SetupAttachment(RootComponent);
    DistantStars->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    DistantStars->SetCastShadow(false);
    DistantStars->SetVisibleInRayTracing(false);
    DistantStars->bUseAsOccluder=false;
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Backdrop(TEXT("/Game/Survey/M_DeepSky"));
    LegacySkyMaterial=Backdrop.Object;
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Starlight(TEXT("/Engine/EngineMaterials/EmissiveMeshMaterial"));
    DistantStars->SetMaterial(0,Starlight.Object);
    Photosphere=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Photosphere"));
    Photosphere->SetupAttachment(RootComponent);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> M(TEXT("/Game/Survey/M_Photosphere"));
    Photosphere->SetStaticMesh(Sphere.Object);
    Photosphere->SetMaterial(0,M.Object);
    Photosphere->SetCastShadow(false);
    Photosphere->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Corona=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("StellarHalo"));
    Corona->SetupAttachment(RootComponent);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Plane(TEXT("/Engine/BasicShapes/Plane"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Halo(TEXT("/Game/Survey/M_StellarHalo"));
    Corona->SetStaticMesh(Plane.Object);
    Corona->SetMaterial(0,Halo.Object);
    Corona->SetDefaultCustomPrimitiveDataFloat(0,HaloRadii);
    Corona->SetDefaultCustomPrimitiveDataFloat(1,1.f);
    Corona->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Corona->SetCastShadow(false);
    Corona->SetVisibleInRayTracing(false);
    Corona->SetCanEverAffectNavigation(false);
    Sunlight=CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("StellarLight"));
    Sunlight->SetupAttachment(RootComponent);
    Sunlight->SetMobility(EComponentMobility::Movable);
    Sunlight->SetLightColor(LightTint());
    Sunlight->SetAtmosphereSunLight(true);
    Sunlight->SetAtmosphereSunDiskColorScale(FLinearColor::Black); // The photosphere already supplies the visible disk.
    Sunlight->bCastCloudShadows = true;
    Sunlight->CloudShadowExtent = 60.f;
    Sunlight->CloudShadowOnSurfaceStrength = .72f;
    Sunlight->bPerPixelAtmosphereTransmittance=true;
    Sunlight->DynamicShadowDistanceMovableLight=85000.f;
    Sunlight->DynamicShadowCascades=4;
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
    TArray<FVector> Vertices;
    TArray<int32> Indices;
    constexpr int32 Count=5200;
    const FVector2D Rim[]={{1.,0.},{.5,.8660254},{-.5,.8660254},{-1.,0.},{-.5,-.8660254},{.5,-.8660254}};
    Vertices.Reserve(Count*6);
    Indices.Reserve(Count*12);
    for (int32 I=0; I<Count; ++I)
    {
        const FVector Direction=Stream.VRand();
        FVector Tangent,Unused;
        Direction.FindBestAxisVectors(Tangent,Unused);
        const FVector Bitangent=FVector::CrossProduct(Direction,Tangent);
        const double Size=.00014+.00058*FMath::Pow(Stream.FRand(),3.f);
        const FVector Center=Direction*1000.;
        const int Base=Vertices.Num();
        for(const FVector2D& Point:Rim)
            Vertices.Add(Center+(Tangent*Point.X+Bitangent*Point.Y)*(Size*1000.));
        for(int J=1;J<5;++J)Indices.Append({Base,Base+J,Base+J+1});
    }
    DistantStars->SetAbsolute(true,true,true);
    DistantStars->SetWorldLocationAndRotation(FVector::ZeroVector,FRotator::ZeroRotator);
    DistantStars->SetWorldScale3D(FVector(5.e8));
    DistantStars->CreateMeshSection_LinearColor(0,Vertices,Indices,{},{},{},{},false);
    Sunlight->SetAtmosphereSunLight(true);
    Sunlight->SetLightColor(LightTint());
    Sunlight->SetAtmosphereSunDiskColorScale(FLinearColor::Black);
}
void ASurveyStar::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    Photosphere->SetRelativeScale3D(FVector(Radius/50.));
    Corona->SetRelativeScale3D(FVector(Radius*HaloRadii/50.));
    Sunlight->SetIntensity(Illuminance);
    const FVector Center=GetActorLocation();
    if(!Center.IsNearlyZero())
    {
        Sunlight->SetWorldRotation((-Center).Rotation());
        Sunlight->SetLightSourceAngle(FMath::RadiansToDegrees(2.*FMath::Asin(FMath::Clamp(Radius/Center.Size(),0.,1.))));
    }
}

float ASurveyStar::GetSurfaceCloudShadowStrength() const
{
    return Sunlight->bCastCloudShadows ? LocalSurfaceShadow : 0.f;
}

void ASurveyStar::PlaceInSystem(FVector Center,FVector Eye,double Lux,double PhysicalRadius,double VisibleFraction)
{
    const float ShadowBlend=OrbitShadowBlend((Eye.Size()-SurveyTerrain::MeanRadius)*1.e-5);
    if(LastShadowBlend<0.f){
        LocalSurfaceShadow=Sunlight->CloudShadowOnSurfaceStrength;
        LocalAirShadow=Sunlight->CloudShadowOnAtmosphereStrength;
    }
    if(FMath::Abs(ShadowBlend-LastShadowBlend)>.005f || ((ShadowBlend==0.f || ShadowBlend==1.f) && ShadowBlend!=LastShadowBlend)){
        Sunlight->CloudShadowOnSurfaceStrength=LocalSurfaceShadow*(1.f-ShadowBlend);
        Sunlight->CloudShadowOnAtmosphereStrength=LocalAirShadow*(1.f-ShadowBlend);
        Sunlight->MarkRenderStateDirty();
        LastShadowBlend=ShadowBlend;
    }
    Radius=PhysicalRadius;Illuminance=Lux;
    SetActorLocation(Center);
    const FVector ToLight=Center-Eye;
    const double Range=FMath::Max(PhysicalRadius,ToLight.Size());
    // True render depth lets terrain, orbital structures and distant planets occult the disc.
    Photosphere->SetWorldScale3D(FVector(PhysicalRadius/50.));
    Corona->SetWorldScale3D(FVector(PhysicalRadius*HaloRadii/50.));
    Corona->SetCustomPrimitiveDataFloat(1,VisibleFraction);
    Corona->SetWorldRotation(FRotationMatrix::MakeFromZ(-ToLight).Rotator());
    Sunlight->SetWorldRotation((-ToLight).Rotation());
    Sunlight->SetIntensity(Lux);
    Sunlight->SetLightSourceAngle(FMath::RadiansToDegrees(2.*FMath::Asin(PhysicalRadius/Range)));
    DistantStars->SetWorldLocation(Eye);
    // Re-scale only when an observer leaves this sky shell, including custom outer orbits.
    const double Shell=FMath::Max(3.e12,2.*Range);
    const double PreviousShell=DistantStars->GetComponentScale().X*1000.;
    if(PreviousShell<Shell*.75 || PreviousShell>Shell*1.5)
        DistantStars->SetWorldScale3D(FVector(Shell/1000.));
}



