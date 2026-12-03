#include "SurveyMode.h"
#include "SurveyScene.h"
#include "SurveyFieldDistrict.h"
#include "SurveyWorld.h"
#include "SurveyShip.h"
#include "SurveyPort.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "PortFlightOperations.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"

namespace
{
constexpr int32 PerBody=SurveyWeather::FGlobe::Count*SurveyWeather::FGlobe::ValuesPerColumn;
constexpr double ClimateStep=15.;
}
FText ASurveyPawn::WeatherText(FName Key) { return FText::FromStringTable(TEXT("SurveyWeather"),Key.ToString()); }

void ASurveyPawn::RestoreWeather(const FWeatherLog& Log)
{
    WeatherElapsed=Log.Elapsed; ClimateRemainder=Log.ClimateRemainder; NextWeatherDisplay=0.;
    bReadVisibility=Log.bReadVisibility;
    for (int B=0;B<SurveyWeather::GlobeCount;++B)
    {
        WeatherGlobes[B].Initialize(B);
        if (!Log.Columns.IsEmpty())
            WeatherGlobes[B].Unpack(MakeArrayView(Log.Columns).Slice(B*PerBody,PerBody));
    }
    MineDust.Reset();
    if (!Log.MineDust.IsEmpty()) MineDust.Unpack(Log.MineDust);
}

void ASurveyPawn::StoreWeather(FWeatherLog& Log) const
{
    Log.Elapsed=WeatherElapsed; Log.ClimateRemainder=ClimateRemainder; Log.bReadVisibility=bReadVisibility;
    Log.Columns.Reserve(SurveyWeather::GlobeCount*PerBody);
    for (const auto& Globe:WeatherGlobes) Globe.Pack(Log.Columns);
    MineDust.Pack(Log.MineDust);
}

void ASurveyPawn::AdvanceSurveyClock(double Seconds)
{
    ServiceParkedLaunch(Seconds);
    if(Port) Port->AdvanceService(Seconds);
    auto* Scene=GetWorld()->GetSubsystem<USurveyScene>();
    Station.Thermal.Advance(Scene->Seconds,Station.PhaseRad,Seconds,PowerWatch.Open() && PowerWatch.bOven);
    Station.PhaseRad=SurveyOrbit::StepPhase(Station.PhaseRad,Seconds);
    while(Seconds>0.)
    {
        const double Step=FMath::Min(Seconds,.5);
        Seconds-=Step;
        Scene->Seconds+=Step;
        TickWeather(Step,Seconds<=0.);
    }
}

void ASurveyPawn::TickWeather(double FrameDt,bool UpdateDisplay)
{
    const double Dt=FMath::Clamp(FrameDt,0.,.5);
    double OutsidePa=0.;
    if(Crew.Hatch>.18)
    {
        if(Station.Attached()) OutsidePa=SurveyOrbit::CabinPressurePa;
        else if(SurveySystem::IsLandable(BodyFrame))
        {
            const FVector Local=SurveySystem::LocalCm(BodyFrame,Ship->GetActorLocation(),GetWorld());
            const double Height=Local.Size()*.01-SurveyAtmosphere::GetPlanet(int32(BodyFrame)).RadiusKm*1000.;
            OutsidePa=WeatherGlobes[int32(BodyFrame)].ReadAtAltitude(Local.GetSafeNormal(),Height).PressurePa;
        }
    }
    if(Ship && (!bFlying || Station.Attached()) && !SystemFlight.InTransfer())
    {
        const auto* Scene=GetWorld()->GetSubsystem<USurveyScene>();
        const FVector Hull=Ship->GetActorLocation()*.01;
        const FVector Physical=Scene->UnprojectM(Hull);
        const double Sun=SurveyEphemeris::Flux(Physical)*SurveyEphemeris::SunFraction(Physical,Scene->Seconds);
        SurveyWeather::FReading Ambient;
        if(!Station.Attached() && SurveySystem::IsPlanet(BodyFrame))
        {
            const FVector Radius=Hull-SurveySystem::StageCentreM(BodyFrame,GetWorld());
            Ambient=WeatherGlobes[int32(BodyFrame)].ReadAtAltitude(Radius.GetSafeNormal(),Radius.Size()-SurveySystem::RadiusM(BodyFrame));
        }
        Ship->Airframe.Step(Ambient.DensityKgM3,Ambient.AirK,Ambient.Wind.Size(),Sun,Ambient.GravityMS2,Dt);
    }
    Crew.CabinPa=SurveyAtmosphere::CrewCabinPressurePa(Crew.CabinPa,OutsidePa,Crew.Hatch,Dt);
    const double Epoch=USurveyScene::Time(GetWorld());
    const FVector FerrumSite=SurveySystem::DefaultLandingDirection(ESurveyBody::Ferrum);
    const FVector East=FVector::CrossProduct(FVector::ZAxisVector,FerrumSite).GetSafeNormal();
    const FVector North=FVector::CrossProduct(FerrumSite,East);
    const double NorthWind=WeatherGlobes[int32(ESurveyBody::Ferrum)].Read(FerrumSite).Wind.Dot(North);
    MineDust.Step(Dt,WeatherElapsed,NorthWind);
    WeatherElapsed+=Dt; ClimateRemainder+=Dt;
    if (ClimateRemainder>=ClimateStep)
    {
        ClimateRemainder-=ClimateStep;
        const double Middle=Epoch-ClimateRemainder-.5*ClimateStep;
        for (int B=0;B<SurveyWeather::GlobeCount;++B)
        {
            const auto Id=ESurveyBody(B);
            const auto State=SurveyEphemeris::Planet(Id,Middle);
            const FVector Sun=SurveyEphemeris::BodyRotation(Id,Middle).UnrotateVector(-State.PositionM.GetSafeNormal());
            const double Flux=SurveyEphemeris::Flux(State.PositionM)*(1.-SurveyEphemeris::Body(Id).Albedo)
                *SurveyEphemeris::SunFraction(State.PositionM,Middle);
            WeatherGlobes[B].Step(ClimateStep,Sun,Flux);
        }
    }
    if(!UpdateDisplay) return;
    auto* PC=Cast<APlayerController>(GetController());
    if (PC && PC->IsInputKeyDown(EKeys::V) && !bFlying && BodyFrame==ESurveyBody::Ferrum) bReadVisibility=true;
    if (WeatherElapsed<NextWeatherDisplay) return;
    NextWeatherDisplay=WeatherElapsed+.5;
    if (BodyFrame==ESurveyBody::DeepSpace) return;
    const int Body=int32(BodyFrame);
    const auto Reading=WeatherHere();
    for (TActorIterator<ASurveyPlanet> Planet(GetWorld());Planet;++Planet)
    {
        if (Planet->BodyId==BodyFrame)
        {
            Planet->SetWeatherDust(Reading.DustDepth);
            Planet->LightOrbitalSurface(SurveyEphemeris::BodyRotation(BodyFrame,Epoch).UnrotateVector(-SurveyEphemeris::Planet(BodyFrame,Epoch).PositionM.GetSafeNormal()));
        }
    }
    if (BodyFrame==ESurveyBody::Ferrum && !MineDustMaterial)
        if (auto* Site=CurrentDistrict()) Site->DisplayDust(MineDust);
}

void ASurveyPawn::UpdateDustView()
{
    if (!MineDustMaterial) return;
    auto* PC=Cast<APlayerController>(GetController());
    UCameraComponent* Lens=Camera;
    if(PC && FlightOps && PC->GetViewTarget()==FlightOps)
        if(auto* Other=FlightOps->FindComponentByClass<UCameraComponent>())Lens=Other;
    auto* Site=BodyFrame==ESurveyBody::Ferrum?CurrentDistrict():nullptr;
    const FVector Eye=Site?Site->GetActorTransform().InverseTransformPosition(Lens->GetComponentLocation())*.01:FVector::ZeroVector;
    const bool Nearby=Site && FMath::Abs(Eye.X-105.)<175. && FMath::Abs(Eye.Y-14.)<150. && FMath::Abs(Eye.Z)<115.;
    if (!Nearby)
    {
        if(DustView)
        {
            Camera->RemoveBlendable(DustView.Get());
            if(Lens!=Camera.Get())Lens->RemoveBlendable(DustView.Get());
            DustView=nullptr;
        }
        return;
    }
    if (!DustView)
    {
        DustView=UMaterialInstanceDynamic::Create(MineDustMaterial,this);
        Camera->AddOrUpdateBlendable(DustView.Get(),1.f);
        const FVector Ground=Site->DustGroundPlane();
        DustView->SetVectorParameterValue(TEXT("Ground"),FLinearColor(Ground.X,Ground.Y,Ground.Z,0.));
    }
    if(Lens!=Camera.Get())Lens->AddOrUpdateBlendable(DustView.Get(),1.f);
    const float Light=PC && PC->PlayerCameraManager?1.f-FMath::Clamp(PC->PlayerCameraManager->FadeAmount,0.f,1.f):1.f;
    DustView->SetVectorParameterValue(TEXT("Haze"),FLinearColor(.70f*Light,.56f*Light,.43f*Light,1.f));
    const FTransform& Frame=Site->GetActorTransform();
    auto Vector=[&](FName Param,const FVector& V,double Last)
    {
        DustView->SetVectorParameterValue(Param,FLinearColor(V.X,V.Y,V.Z,Last));
    };
    int W=0,H=0;
    if (PC) PC->GetViewportSize(W,H);
    const double Tan=FMath::Tan(FMath::DegreesToRadians(.5*Lens->FieldOfView));
    Vector(TEXT("Eye"),Eye,0.);
    Vector(TEXT("Front"),Frame.InverseTransformVectorNoScale(Lens->GetForwardVector()),0.);
    Vector(TEXT("Right"),Frame.InverseTransformVectorNoScale(Lens->GetRightVector()),Tan);
    Vector(TEXT("Up"),Frame.InverseTransformVectorNoScale(Lens->GetUpVector()),Tan*(W>0?double(H)/W:.5625));
    static const FName Keys[]={TEXT("Dust0"),TEXT("Dust1"),TEXT("Dust2"),TEXT("Dust3"),TEXT("Dust4"),TEXT("Dust5")};
    for (int I=0;I<6;++I)
        DustView->SetVectorParameterValue(Keys[I],FLinearColor(MineDust.BandMass(4*I),MineDust.BandMass(4*I+1),
            MineDust.BandMass(4*I+2),MineDust.BandMass(4*I+3)));
}

SurveyWeather::FReading ASurveyPawn::WeatherHere() const
{
    return WeatherAt(BodyFrame,GetActorLocation());
}

SurveyWeather::FReading ASurveyPawn::WeatherAt(ESurveyBody Body,const FVector& WorldCm) const
{
    if (!SurveySystem::IsLandable(Body)) return {};
    const FVector Position=SurveySystem::LocalCm(Body,WorldCm,GetWorld()),Normal=Position.GetSafeNormal();
    const auto& Planet=SurveyAtmosphere::GetPlanet(int32(Body));
    const double Altitude=Position.Size()*.01-Planet.RadiusKm*1000.;
    auto Reading=WeatherGlobes[int32(Body)].ReadAtAltitude(Normal,Altitude);
    if (Body==ESurveyBody::Ferrum && Body==BodyFrame)
        if (auto* Site=CurrentDistrict())
        {
            const FVector P=Site->RoadPosition(WorldCm);
            const double Edge=FMath::Min(FMath::Min(P.X-60.,151.-P.X),FMath::Min(P.Y+6.,47.-P.Y));
            const double Blend=FMath::Clamp(Edge/7.,0.,1.)*FMath::Clamp((16.-P.Z)/9.,0.,1.);
            if (Blend>0.)
            {
                const FVector East=SurveyWeather::EastAt(Normal);
                const FVector North=FVector::CrossProduct(Normal,East);
                const double Old=Reading.Wind.Dot(North);
                const double Local=MineDust.CrosswindMS(WeatherElapsed,Old)*(MineDust.InGallery(P.X,P.Y,P.Z)?.12:1.);
                Reading.Wind+=Blend*(Local-Old)*North;
            }
        }
    return Reading;
}

double ASurveyPawn::VisibilityM() const
{
    if (!SurveySystem::IsLandable(BodyFrame)) return 0.;
    const FVector P=SurveySystem::LocalCm(BodyFrame,GetActorLocation(),GetWorld());
    const auto& Planet=SurveyAtmosphere::GetPlanet(int32(BodyFrame));
    const double Lat=FMath::Asin(FMath::Clamp(P.GetSafeNormal().Z,-1.,1.));
    const auto Surface=SurveyAtmosphere::Sample(Planet,0.,Lat);
    const double Altitude=P.Size()*.01-Planet.RadiusKm*1000.;
    const auto Reading=WeatherHere();
    const double DustH=.12*Surface.ScaleHeightM;
    const double Dust=Reading.DustDepth/DustH*FMath::Exp(-FMath::Clamp(Altitude/DustH,-1.,60.));
    const auto& G=Planet.Gas;
    const double Sigma=1.e-31*(5.6*G.Nitrogen+4.93*G.Oxygen+14.1*G.CarbonDioxide+4.82*G.Argon);
    const double Gas=Reading.AirK>0.?Reading.PressurePa/(1.380649e-23*Reading.AirK)*Sigma:0.;
    double Local=0.;
    if (BodyFrame==ESurveyBody::Ferrum)
        if (auto* Site=CurrentDistrict())
        {
            const FVector Road=Site->RoadPosition(GetActorLocation());
            Local=MineDust.Extinction(Road.X,Road.Y,Road.Z);
        }
    return 3.912023/FMath::Max(1.e-12,Gas+Dust+Local);
}

FString ASurveyPawn::RoadAdvisory() const
{
    if (bFlying || BodyFrame!=ESurveyBody::Ferrum || Station.Attached()) return {};
    auto* Site=CurrentDistrict();
    if (!Site) return {};
    const FVector Road=Site->RoadPosition(GetActorLocation());
    if (Road.X<54. || Road.X>145. || Road.Y< -3. || Road.Y>24. || Road.Z>5.) return {};
    if (MineDust.InGallery(Road.X,Road.Y,Road.Z)) return {};
    if (MineDust.Extinction(105.,14.,1.75)>.065) return WeatherText(TEXT("Weather.Advisory")).ToString();
    if (!bReadVisibility) return WeatherText(TEXT("Weather.InstrumentHint")).ToString();
    return {};
}
