#pragma once

#include "CoreMinimal.h"
#include "ProceduralMeshComponent.h"
#include "PlanetProxyComponent.generated.h"

namespace SurveyAtmosphere { struct FPlanet; }
class UMaterialInstanceDynamic;

namespace PlanetOrbit
{
    struct FProfile
    {
        FName BodyId;
        const TCHAR* OpticsKey;
        FVector DemoCenterM;
        FLinearColor Lowland, Highland;
        float NightFloor, MacroContrast, LimbBoost, TerminatorSoftness, MockStyle;
        float RayleighChroma, WeatherOpticalDepth, WeatherDriftPeriodS, WeatherLayerM;
    };

    constexpr TCHAR DataVersion[] = TEXT("1.0");
    constexpr double GalleryDistanceM = 48000000.;
    TArrayView<const FProfile> Profiles();
    const FProfile* FindProfile(FName BodyId);
    const SurveyAtmosphere::FPlanet* FindOptics(const FProfile& Profile);
    FLinearColor BalanceRayleigh(const FLinearColor& Scatter, float Chroma);
    FLinearColor MeridianAlbedo(const FVector& Radial, const FVector& Normal, double HeightM);
}

UCLASS()
class UPlanetProxyComponent : public UProceduralMeshComponent
{
    GENERATED_BODY()

public:
    UPlanetProxyComponent();
    bool Initialize(const PlanetOrbit::FProfile& Profile, bool bAtmosphere);
    void UpdateIllumination(const FVector& StarCenterCm);
    FName GetBodyId() const { return BodyId; }

private:
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> OrbitMaterial;
    FName BodyId;
};
