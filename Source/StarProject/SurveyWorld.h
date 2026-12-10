#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SurveyWorld.generated.h"

class UProceduralMeshComponent;
class UDirectionalLightComponent;
class USkyAtmosphereComponent;
class UVolumetricCloudComponent;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;

// Fixed fine boundaries on both LODs keep neighbouring tiles watertight.
UCLASS(config=Game)
class ASurveyPlanet : public AActor
{
    GENERATED_BODY()
public:
    ASurveyPlanet();
    virtual void OnConstruction(const FTransform& Transform) override;
    virtual void BeginPlay() override;
    virtual void Tick(float Dt) override;
    void SelectDetail(const FVector& Viewer);
    void SetStarlight(FVector Direction,FLinearColor Irradiance,float SurfaceCloudShadowStrength);
    int32 FineCount() const;
    UPROPERTY(VisibleAnywhere, Category="Atmosphere") TObjectPtr<USkyAtmosphereComponent> Atmosphere;
    UPROPERTY(VisibleAnywhere, Category="Atmosphere") TObjectPtr<UVolumetricCloudComponent> Clouds;
    // Vertical extinction optical depth of suspended dust at the reference surface.
    UPROPERTY(EditAnywhere, Category="Atmosphere", meta=(ClampMin="0", UIMax="1"))
    float DustOpticalDepth = .075f;
    // Planet-fixed offset shared by the cloud deck and its shadow receivers.
    UPROPERTY(Config, EditAnywhere, Category="Atmosphere", meta=(Units="km"))
    FVector WeatherOffsetKm=FVector::ZeroVector;
    const TArray<TObjectPtr<UProceduralMeshComponent>>& GetTiles() const { return Tiles; }
private:
    UPROPERTY() TArray<TObjectPtr<UProceduralMeshComponent>> Tiles;
    UPROPERTY() TObjectPtr<UMaterialInterface> Rock;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> CloudLighting;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> TerrainLighting;
    FVector DirectionToStar=FVector::ZeroVector;
    float CloudShadowStrength=0.f;
    void BuildTerrain();
    void ConfigureAtmosphere();
};

UCLASS()
class ASurveyStar : public AActor
{
    GENERATED_BODY()
public:
    ASurveyStar();
    virtual void OnConstruction(const FTransform& Transform) override;
    virtual void BeginPlay() override;
    UPROPERTY(VisibleAnywhere, Category="Star") TObjectPtr<UStaticMeshComponent> Photosphere;
    UPROPERTY(VisibleAnywhere, Category="Star") TObjectPtr<UDirectionalLightComponent> Sunlight;
    UPROPERTY(EditAnywhere, Category="Star", meta=(ClampMin="1", Units="cm")) double Radius = 126000000.;
    UPROPERTY(EditAnywhere, Category="Star", meta=(ClampMin="0", Units="lux")) float Illuminance = 12.f;
    static FVector InitialPosition();
    static FLinearColor LightTint() { return FLinearColor(1.f,.86f,.70f); }
    void PlaceInSystem(FVector Center,FVector Eye,double Lux,double PhysicalRadius,double VisibleFraction);
    float GetSurfaceCloudShadowStrength() const;
private:
    float LastShadowBlend=-1.f, LocalSurfaceShadow=0.f, LocalAirShadow=0.f;
    static constexpr float HaloRadii=8.f;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Corona;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> DistantStars;
    UPROPERTY() TObjectPtr<UMaterialInterface> LegacySkyMaterial;
};
