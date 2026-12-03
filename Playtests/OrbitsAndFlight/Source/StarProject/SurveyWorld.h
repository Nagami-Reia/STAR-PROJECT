#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SurveySystemCoordinates.h"
#include "SurveyWorld.generated.h"

class UProceduralMeshComponent;
class UDirectionalLightComponent;
class USkyLightComponent;
class USkyAtmosphereComponent;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;

// Fixed fine boundaries on both LODs keep neighbouring tiles watertight.
UCLASS()
class ASurveyPlanet : public AActor
{
    GENERATED_BODY()
public:
    ASurveyPlanet();
    virtual void OnConstruction(const FTransform& Transform) override;
    virtual void BeginPlay() override;
    virtual void Tick(float Dt) override;
    void SelectDetail(const FVector& Viewer);
    void PrepareSurfaceAt(const FVector& Viewer,bool bComplete=false);
    int32 FineCount() const;
    UPROPERTY(EditAnywhere, Category="Planet") ESurveyBody BodyId = ESurveyBody::Meridian;
    void SetAtmosphereActive(bool bActive);
    void SetWeatherDust(double OpticalDepth);
    void LightOrbitalSurface(const FVector& Direction);
    UPROPERTY(VisibleAnywhere, Category="Atmosphere") TObjectPtr<USkyAtmosphereComponent> Atmosphere;
    // Vertical extinction optical depth of suspended dust at the reference surface.
    UPROPERTY(EditAnywhere, Category="Atmosphere", meta=(ClampMin="0", UIMax="1"))
    float DustOpticalDepth = .075f;
    const TArray<TObjectPtr<UProceduralMeshComponent>>& GetTiles() const { return Tiles; }
private:
    UPROPERTY() TArray<TObjectPtr<UProceduralMeshComponent>> Tiles;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> LandingReference;
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInterface>> GroundMaterials;
    UPROPERTY(Transient) TObjectPtr<UMaterialInterface> GeologicalOrbit;
    UMaterialInterface* GroundMaterial() const;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> OrbitalSurface;
    UPROPERTY(Transient) TArray<TObjectPtr<UProceduralMeshComponent>> SurfacePatches;
    TMap<FIntVector,int32> SurfacePatchSlots;
    UPROPERTY() ESurveyBody BuiltFor = ESurveyBody::Meridian;
    UPROPERTY() int32 TerrainGeometryRevision=0;
    void BuildTerrain();
    void ConfigureAtmosphere();
    double DustHeightKm=1.;
};

UCLASS()
class ASurveyStar : public AActor
{
    GENERATED_BODY()
public:
    ASurveyStar();
    virtual void OnConstruction(const FTransform& Transform) override;
    virtual void BeginPlay() override;
    virtual void Tick(float Dt) override;
    UPROPERTY(VisibleAnywhere, Category="Star") TObjectPtr<UStaticMeshComponent> Photosphere;
    UPROPERTY(VisibleAnywhere, Category="Star") TObjectPtr<UDirectionalLightComponent> Sunlight;
    UPROPERTY(EditAnywhere, Category="Star", meta=(ClampMin="1", Units="cm")) double Radius = 126000000.;
    UPROPERTY(EditAnywhere, Category="Star", meta=(ClampMin="0", Units="lux")) float Illuminance = 12.f;
    static FVector InitialPosition();
    void IlluminateAt(const FVector& FocusWorldCm,double BodyTurnDeg=0.);
    FVector VisiblePosition() const;
    double VisibleSun=1.,DirectLux=0.,ReflectedLux=0.;
    UPROPERTY(VisibleAnywhere,Category="Star") TObjectPtr<UDirectionalLightComponent> Planetshine;
    void SetSkyGlare(float Glare, const FVector& Up);
    void UpdateSkyLighting(const FVector& Eye,const FVector& Up,double Daylight,double SurfaceLight);
private:
    void BuildPlanetDiscs();
    UPROPERTY(Transient) TArray<TObjectPtr<UProceduralMeshComponent>> PlanetDiscs;
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> DiscMaterials;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> DistantStars;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> NightSky;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> StarBrightness;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> NightGlow;
    UPROPERTY() TObjectPtr<USkyLightComponent> SkyFill;
    FVector SkySample=FVector::ZeroVector, SampleSun=FVector::ZeroVector;
    double NextSkySample=0., PreviousDay=0.;
    float LastSkyGlare=-1.f;
    FVector LastSkyUp=FVector::ZAxisVector;
    UPROPERTY() TObjectPtr<UMaterialInterface> LegacySkyMaterial;
};
