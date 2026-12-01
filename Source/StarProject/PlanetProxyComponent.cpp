#include "PlanetProxyComponent.h"

#include "Algo/Find.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "SurveyAtmosphereModel.h"
#include "SurveyTerrain.h"

namespace PlanetOrbit
{
TArrayView<const FProfile> Profiles()
{
    static const FProfile Definitions[] = {
#define PLANET_PROXY(Id, Key, X, Y, Z, LR, LG, LB, HR, HG, HB, Night, Contrast, Limb, Soft, Style, Chroma, Depth, Period, Layer) \
        {FName(TEXT(#Id)), TEXT(#Key), FVector(X,Y,Z), FLinearColor(LR,LG,LB), FLinearColor(HR,HG,HB), Night,Contrast,Limb,Soft,Style,Chroma,Depth,Period,Layer},
#include "PlanetProxyProfiles.inl"
#undef PLANET_PROXY
    };
    return MakeArrayView(Definitions);
}

const FProfile* FindProfile(FName BodyId)
{
    return Algo::FindBy(Profiles(), BodyId, &FProfile::BodyId);
}

FLinearColor BalanceRayleigh(const FLinearColor& Scatter, float Chroma)
{
    const float Neutral = .2126f * Scatter.R + .7152f * Scatter.G + .0722f * Scatter.B;
    return FMath::Lerp(FLinearColor(Neutral,Neutral,Neutral), Scatter, Chroma);
}

const SurveyAtmosphere::FPlanet* FindOptics(const FProfile& Profile)
{
    for (int32 Index = 0; Index < SurveyAtmosphere::PlanetCount; ++Index)
    {
        const auto& Planet = SurveyAtmosphere::GetPlanet(Index);
        if (FCString::Strcmp(Planet.Name, Profile.OpticsKey) == 0) return &Planet;
    }
    return nullptr;
}

FLinearColor MeridianAlbedo(const FVector& Radial, const FVector& Normal, double HeightM)
{
    static const FProfile* Profile = FindProfile(FName(TEXT("meridian")));
    check(Profile);
    const float Elevation = FMath::SmoothStep(-11.5, 31., HeightM);
    const float Slope = FMath::SmoothStep(.02, .36, 1. - FVector::DotProduct(Radial, Normal));
    const FLinearColor Base = FMath::Lerp(Profile->Lowland, Profile->Highland, Elevation);
    const float Band = 1.f + .09f * FMath::Sin(HeightM * .9 + Radial.Z * 11.);
    return FMath::Lerp(Base, FLinearColor(.088f,.082f,.079f), Slope) * Band;
}
}

UPlanetProxyComponent::UPlanetProxyComponent()
{
    SetCollisionEnabled(ECollisionEnabled::NoCollision);
    SetGenerateOverlapEvents(false);
    SetCastShadow(false);
    SetVisibleInRayTracing(false);
    SetCanEverAffectNavigation(false);
}

bool UPlanetProxyComponent::Initialize(const PlanetOrbit::FProfile& Profile, bool bAtmosphere)
{
    const auto* Planet = PlanetOrbit::FindOptics(Profile);
    if (!Planet) return false;
    const TCHAR* MaterialPath = bAtmosphere
        ? TEXT("/Game/Survey/Orbit/M_PlanetProxyAtmosphere.M_PlanetProxyAtmosphere")
        : TEXT("/Game/Survey/Orbit/M_PlanetProxy.M_PlanetProxy");
    auto* Parent = LoadObject<UMaterialInterface>(nullptr, MaterialPath);
    if (!Parent) return false;

    BodyId = Profile.BodyId;
    OrbitMaterial = UMaterialInstanceDynamic::Create(Parent, this);
    if (!OrbitMaterial) return false;
    const auto Optics = SurveyAtmosphere::SampleOptics(*Planet, 0., Planet->DustOpticalDepth);
    const double RadiusM = Planet->RadiusKm * 1000.;
    const double WeatherAltitude = Profile.WeatherLayerM / RadiusM;
    const double ShellRatio = 1. + FMath::Max(8. * Optics.GasHeightKm / Planet->RadiusKm, WeatherAltitude * 1.3);
    OrbitMaterial->SetVectorParameterValue(TEXT("Lowland"), Profile.Lowland);
    OrbitMaterial->SetVectorParameterValue(TEXT("Highland"), Profile.Highland);
    FLinearColor Optical = PlanetOrbit::BalanceRayleigh(FLinearColor(Optics.Red * Planet->RadiusKm,
        Optics.Green * Planet->RadiusKm, Optics.Blue * Planet->RadiusKm), Profile.RayleighChroma);
    Optical.A = Optics.DustExtinction * Planet->RadiusKm;
    OrbitMaterial->SetVectorParameterValue(TEXT("Optical"), Optical);
    OrbitMaterial->SetVectorParameterValue(TEXT("Atmosphere"), FLinearColor(
        Optics.GasHeightKm / Planet->RadiusKm, Optics.DustHeightKm / Planet->RadiusKm, ShellRatio, .76f));
    OrbitMaterial->SetVectorParameterValue(TEXT("Art"), FLinearColor(
        Profile.NightFloor, Profile.MacroContrast, Profile.LimbBoost, Profile.TerminatorSoftness));
    OrbitMaterial->SetScalarParameterValue(TEXT("MockStyle"), Profile.MockStyle);
    OrbitMaterial->SetVectorParameterValue(TEXT("Weather"), FLinearColor(
        Profile.WeatherOpticalDepth, Profile.WeatherDriftPeriodS, Profile.MockStyle, WeatherAltitude));

    struct FFace { FVector N, U, V; };
    static const FFace Faces[] = {
        {{1,0,0},{0,1,0},{0,0,1}}, {{-1,0,0},{0,-1,0},{0,0,1}},
        {{0,1,0},{-1,0,0},{0,0,1}}, {{0,-1,0},{1,0,0},{0,0,1}},
        {{0,0,1},{1,0,0},{0,1,0}}, {{0,0,-1},{1,0,0},{0,-1,0}}
    };
    constexpr int32 Cells = 24;
    TArray<FVector> Points, Normals;
    TArray<FLinearColor> Colors;
    TArray<int32> Indices;
    const bool bSharedTerrain = BodyId == FName(TEXT("meridian")) && !bAtmosphere;
    for (const FFace& Face : Faces)
    {
        const int32 Base = Points.Num();
        for (int32 Y = 0; Y <= Cells; ++Y)
        for (int32 X = 0; X <= Cells; ++X)
        {
            const FVector Direction = (Face.N + Face.U * (2. * X / Cells - 1.)
                + Face.V * (2. * Y / Cells - 1.)).GetSafeNormal();
            const double HeightM = bSharedTerrain ? SurveyTerrain::GroundRadius(Direction) * .01 - RadiusM : 0.;
            const FVector Normal = bSharedTerrain ? SurveyTerrain::Normal(Direction) : Direction;
            const double ShellM = bAtmosphere ? RadiusM * ShellRatio : RadiusM + HeightM;
            Points.Add(Direction * (ShellM * 100.));
            Normals.Add(Normal);
            Colors.Add(bSharedTerrain ? PlanetOrbit::MeridianAlbedo(Direction, Normal, HeightM) : FLinearColor::White);
            if (X < Cells && Y < Cells)
            {
                const int32 A = Base + Y * (Cells + 1) + X;
                const int32 B = A + 1, C = A + Cells + 1;
                Indices.Append({A, C, B, B, C, C + 1});
            }
        }
    }
    CreateMeshSection_LinearColor(0, Points, Indices, Normals, {}, Colors, {}, false);
    SetMaterial(0, OrbitMaterial);
    bUseAsOccluder = !bAtmosphere;
    return true;
}

void UPlanetProxyComponent::UpdateIllumination(const FVector& StarCenterCm)
{
    if (!OrbitMaterial) return;
    const FVector ToStar = (StarCenterCm - GetComponentLocation()).GetSafeNormal();
    OrbitMaterial->SetVectorParameterValue(TEXT("ToStar"), FLinearColor(ToStar.X, ToStar.Y, ToStar.Z));
}
