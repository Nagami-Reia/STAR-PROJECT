#include "SurveyWorld.h"
#include "SurveyMode.h"
#include "Camera/CameraComponent.h"
#include "SurveyScene.h"
#include "SurveyTerrain.h"
#include "GameFramework/PlayerController.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"

namespace
{
    // Compress distance monotonically so nearer discs still pass in front of farther ones.
    double SkyDistanceM(double DistanceM)
    {
        constexpr double ShellM=2.e8;
        return ShellM*DistanceM/(ShellM+DistanceM);
    }

    double ReferenceFlux()
    {
        static const double Flux=SurveyEphemeris::LuminosityW()/(4.*UE_DOUBLE_PI*
            FMath::Square(SurveyEphemeris::Body(ESurveyBody::Meridian).SemiMajorM));
        return Flux;
    }
}

void ASurveyStar::BuildPlanetDiscs()
{
    auto* Material=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Survey/Geology/Scans/M_OrbitalGeology.M_OrbitalGeology"));
    constexpr int32 N=24;
    static_assert(SurveyTerrain::Cells%N==0);
    for(int32 I=0; I<SurveySystem::LandableBodies; ++I)
    {
        const auto Id=ESurveyBody(I);
        auto* Disc=NewObject<UProceduralMeshComponent>(this);
        Disc->SetupAttachment(GetRootComponent());
        Disc->SetAbsolute(true,true,true);
        Disc->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Disc->SetCastShadow(false);
        Disc->SetVisibleInRayTracing(false);
        Disc->SetCanEverAffectNavigation(false);
        Disc->RegisterComponent();
        TArray<FVector> Vertices,Normals;
        TArray<FVector2D> XY,Z;
        TArray<int32> Faces;
        TArray<FLinearColor> Colours;
        const double SurfaceRadius=SurveySystem::RadiusM(Id)*100.;
        for(int32 Face=0;Face<6;++Face)
        {
            const int32 Base=Vertices.Num();
            for(int32 Y=0;Y<=N;++Y)
                for(int32 X=0;X<=N;++X)
                {
                    const FVector P=SurveyTerrain::Vertex(Face,X*SurveyTerrain::Cells/N,Y*SurveyTerrain::Cells/N,Id);
                    const FVector Up=P.GetSafeNormal(),Normal=SurveyTerrain::Normal(Up,Id);
                    Vertices.Add(P/SurfaceRadius*100.); Normals.Add(Normal);
                    XY.Emplace(Up.X,Up.Y); Z.Emplace(Up.Z,1.);
                    Colours.Add(SurveyTerrain::Albedo(Id,Up,Normal,P.Size()-SurfaceRadius));
                    if(X<N && Y<N)
                    {
                        const int32 A=Base+Y*(N+1)+X,B=A+1,C=A+N+1;
                        Faces.Append({A,C,B,B,C,C+1});
                    }
                }
        }
        Disc->CreateMeshSection_LinearColor(0,Vertices,Faces,Normals,{},{},XY,Z,Colours,{},false);
        Disc->SetMaterial(0,Material);
        DiscMaterials.Add(Disc->CreateDynamicMaterialInstance(0));
        if(DiscMaterials.Last()) DiscMaterials.Last()->SetScalarParameterValue(TEXT("SurfaceFacies"),float(I));
        PlanetDiscs.Add(Disc);
    }
}

void ASurveyStar::IlluminateAt(const FVector& Eye,double)
{
    const auto* Scene=GetWorld()?GetWorld()->GetSubsystem<USurveyScene>():nullptr;
    if(!Scene) return;
    const double T=Scene->Seconds;
    const FVector PhysicalEye=Scene->UnprojectM(Eye*.01);
    const double Distance=FMath::Max(PhysicalEye.Size(),SurveyEphemeris::StarRadiusM());
    const double Display=SkyDistanceM(Distance);
    const FQuat Inverse=Scene->Axes().Inverse();
    const FVector ToSun=Inverse.RotateVector(-PhysicalEye/Distance);
    const FVector Apparent=Eye+ToSun*(Display*100.);
    SetActorLocation(Apparent);
    Photosphere->SetWorldLocation(Apparent);
    Photosphere->SetWorldScale3D(FVector(SurveyEphemeris::StarRadiusM()*Display/Distance*2.));
    Radius=SurveyEphemeris::StarRadiusM()*Display/Distance*100.;
    DistantStars->SetWorldLocationAndRotation(Eye,Inverse);
    NightSky->SetWorldLocation(Eye);
    Sunlight->SetWorldRotation((-ToSun).Rotation());
    Sunlight->LightSourceAngle=FMath::RadiansToDegrees(2.*FMath::Asin(FMath::Clamp(SurveyEphemeris::StarRadiusM()/Distance,0.,1.)));
    const float FluxScale=float(SurveyEphemeris::Flux(PhysicalEye)/ReferenceFlux());
    VisibleSun=SurveyEphemeris::SunFraction(PhysicalEye,T);
    DirectLux=SurveyEphemeris::Flux(PhysicalEye)*SurveyEphemeris::PhotopicLumensPerWatt*VisibleSun;
    Sunlight->SetIntensity(Illuminance*FluxScale*float(VisibleSun));
    ReflectedLux=0.;
    double Brightest=0.,ApparentSize=0.;
    FVector ReflectionRay=FVector::ZeroVector;
    int BrightWorld=0;
    for(int I=0;I<SurveySystem::LandableBodies;++I)
    {
        const auto Id=ESurveyBody(I);
        const auto& Body=SurveyEphemeris::Body(Id);
        const auto Centre=SurveyEphemeris::Planet(Id,T).PositionM;
        const FVector Ray=Centre-PhysicalEye;
        const double Range=Ray.Size(),Radii=Range/Body.RadiusM;
        // Surface and low-atmosphere bounce is already captured in the local skylight.
        double Emergence=Id==Scene->Resident?FMath::SmoothStep(1.005,1.025,Radii):1.;
        if(Emergence<=0. || Range<1.) continue;
        if(Id!=Scene->Resident && SurveySystem::IsPlanet(Scene->Resident))
        {
            const FVector ToHome=SurveyEphemeris::Planet(Scene->Resident,T).PositionM-PhysicalEye;
            const double Along=ToHome.Dot(Ray/Range),HomeRadius=SurveyEphemeris::Body(Scene->Resident).RadiusM;
            if(Along>0. && Along<Range && (ToHome-Ray*(Along/Range)).SizeSquared()<HomeRadius*HomeRadius) continue;
        }
        const double Phase=(-Ray/Range).Dot(-Centre.GetSafeNormal());
        const double AlbedoFraction=SurveyEphemeris::DiffuseReflection(Body.Albedo,Radii,Phase);
        const double Lux=Emergence*SurveyEphemeris::Flux(Centre)*SurveyEphemeris::PhotopicLumensPerWatt*AlbedoFraction;
        ReflectedLux+=Lux;
        if(Lux>Brightest) {Brightest=Lux;ReflectionRay=Inverse.RotateVector(Ray/Range);BrightWorld=I;
            ApparentSize=FMath::RadiansToDegrees(2.*FMath::Asin(FMath::Min(1.,1./Radii)));}
    }
    Planetshine->SetVisibility(Brightest>.0001);
    if(Brightest>.0001)
    {
        const FLinearColor BounceColour[]={FLinearColor(1.f,.78f,.56f),FLinearColor(1.f,.49f,.31f),
            FLinearColor(.86f,.94f,1.f),FLinearColor(.84f,.71f,.60f)};
        Planetshine->SetWorldRotation((-ReflectionRay).Rotation());
        Planetshine->SetLightColor(BounceColour[BrightWorld]);
        Planetshine->LightSourceAngle=FMath::Min(90.,ApparentSize);
        Planetshine->SetIntensity(Illuminance*Brightest/(SurveyEphemeris::PhotopicLumensPerWatt*ReferenceFlux()));
    }
    for(int32 I=0;I<PlanetDiscs.Num();++I)
    {
        const auto Id=ESurveyBody(I);
        auto* Disc=PlanetDiscs[I].Get();
        const auto State=SurveyEphemeris::Planet(Id,T);
        const FVector Ray=State.PositionM-PhysicalEye;
        const double R=FMath::Max(Ray.Size(),1.);
        // A reference change is independent of the visual LOD. Keep the existing disc in view
        // while the far surface enters the renderer. Its compressed near face is in front of the surface.
        const bool Show=Id!=Scene->Resident || R>2.85*SurveyEphemeris::Body(Id).RadiusM;
        Disc->SetVisibility(Show);
        if(!Show) continue;
        const double Compressed=SkyDistanceM(R);
        Disc->SetWorldLocationAndRotation(Eye+Inverse.RotateVector(Ray)*(100.*Compressed/R),
            Inverse*SurveyEphemeris::BodyRotation(Id,T));
        Disc->SetWorldScale3D(FVector(SurveyEphemeris::Body(Id).RadiusM*Compressed/R));
        if(auto* MI=DiscMaterials[I].Get())
        {
            const FVector Light=Inverse.RotateVector(-State.PositionM.GetSafeNormal());
            MI->SetVectorParameterValue(TEXT("DirectionToStar"),FLinearColor(Light.X,Light.Y,Light.Z));
            MI->SetVectorParameterValue(TEXT("Starlight"),Sunlight->GetLightColor()*
                (Illuminance*float(SurveyEphemeris::Flux(State.PositionM)/ReferenceFlux())/PI));
        }
    }
}


void ASurveyStar::Tick(float Dt)
{
    Super::Tick(Dt);
    if(auto* Controller=GetWorld()->GetFirstPlayerController())
    {
        FVector Eye; FRotator Orientation;
        Controller->GetPlayerViewPoint(Eye,Orientation);
        if(const auto* Pilot=Cast<ASurveyPawn>(Controller->GetViewTarget()))
            if(const auto* Camera=Pilot->FindComponentByClass<UCameraComponent>())Eye=Camera->GetComponentLocation();
        IlluminateAt(Eye);
    }
}
