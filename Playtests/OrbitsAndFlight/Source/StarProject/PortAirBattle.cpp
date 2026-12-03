#include "PortFlightOperations.h"
#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"
#include "Sound/SoundBase.h"
#include "SurveyAtmosphereModel.h"

namespace
{
const FLinearColor Flash(1.f,.62f,.17f,.98f),Hot(1.f,.29f,.045f,.98f),White(.90f,.92f,.89f,.96f);
FVector Rack(int32 Index)
{
    return FVector(.05,(Index%2?1.:-1.)*(1.62+.68*(Index/2)),-.50-.04*(Index/2));
}
}

FVector APortFlightOperations::AirContact(const FPortFlightLog& F,double T) const
{
    const double Break=F.Air.BreakAway;
    return Destinations[F.Leg]+FAirCover::Course(T+2.8,F.Leg)+FVector(37.,-10.,7.)+
        FVector(-7.,24.,18.)*Break;
}

void APortFlightOperations::PrepareAirArt()
{
    auto Make=[&](auto* Component,USceneComponent* Parent)
    {
        Component->SetupAttachment(Parent);Component->SetMobility(EComponentMobility::Movable);
        AddInstanceComponent(Component);Component->RegisterComponent();
    };
    if(Opponents.IsEmpty())
    {
        const int32 Rigs[]={1,2,0};
        for(int32 Rig:Rigs)
        {
            auto* Rival=NewObject<USceneComponent>(this);Make(Rival,RootComponent);Fit(*Rival,Rig);
            Opponents.Add(Rival);
        }
    }
    auto FitStore=[&](USceneComponent* Parent,int32 Side)
    {
        auto* Store=NewObject<UStaticMeshComponent>(this);
        const TCHAR* Name=Side?TEXT("InfraredStore"):TEXT("RadarStore");
        const FString Path=FString::Printf(TEXT("/Game/Survey/Fleet/AirCover/%s.%s"),Name,Name);
        Store->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,*Path));
        Store->SetCollisionEnabled(ECollisionEnabled::NoCollision);Store->SetCanEverAffectNavigation(false);
        Make(Store,Parent);return Store;
    };
    if(WingStores.IsEmpty())for(int32 I=0;I<6;++I)
    {
        auto* Store=FitStore(PlayerRig,I%2);Store->SetRelativeLocation(Rack(I)*100.);WingStores.Add(Store);
    }
    if(AirborneStores.IsEmpty())for(int32 I=0;I<6;++I)
    {
        auto* Store=FitStore(RootComponent,I%2);Store->SetVisibility(false);AirborneStores.Add(Store);
    }
    if(!GunCowl)
    {
        GunCowl=NewObject<UProceduralMeshComponent>(this);GunCowl->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        GunCowl->SetCanEverAffectNavigation(false);Make(GunCowl.Get(),PlayerRig);
        TArray<FVector> V,N;TArray<int32> Faces;TArray<FVector2D> UV;
        constexpr double X[]={288.,420.,486.,506.,504.},R[]={9.,26.,18.,15.,8.};
        for(int32 J=0;J<5;++J)for(int32 I=0;I<16;++I)
        {
            const double Angle=2.*UE_PI*I/16.;
            const FVector Normal(0.,FMath::Cos(Angle),FMath::Sin(Angle));
            V.Add(FVector(X[J],-100.,19.)+Normal*R[J]);N.Add(Normal);UV.Add(FVector2D(J*.25,I/16.));
            if(J<4){const int32 A=J*16+I,B=J*16+(I+1)%16;Faces.Append({A,A+16,B,B,A+16,B+16});}
        }
        GunCowl->CreateMeshSection(0,V,Faces,N,UV,{},{},false);GunCowl->SetMaterial(0,SignalFinish(TEXT("Belly")));
    }
    GunCowl->SetVisibility(true);
    if(!AirEffects)
    {
        AirEffects=NewObject<UProceduralMeshComponent>(this);AirEffects->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        AirEffects->SetCanEverAffectNavigation(false);AirEffects->SetCastShadow(false);Make(AirEffects.Get(),RootComponent);
        AirEffects->SetMaterial(0,LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Survey/Fleet/AirCover/M_AirWake.M_AirWake")));
        AirEffects->SetMaterial(1,SignalFinish(TEXT("Chrome")));
        AirEffects->SetMaterial(2,LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Survey/Fleet/AirCover/M_AirGlow.M_AirGlow")));
    }
    AirEffects->SetVisibility(true);
}

void APortFlightOperations::HideAirArt()
{
    if(GunCowl)GunCowl->SetVisibility(false);
    for(auto& Rival:Opponents)Rival->SetVisibility(false,true);
    for(auto& Store:WingStores)Store->SetVisibility(false);
    for(auto& Store:AirborneStores)Store->SetVisibility(false);
    if(AirEffects){AirEffects->ClearAllMeshSections();AirEffects->SetVisibility(false);}
    AirParticles.Reset();Departures.Reset();
}

void APortFlightOperations::AdvanceDepartures(double Dt)
{
    for(auto& Ship:Departures)
    {
        Ship.Age=FMath::Min(Ship.Age+Dt,180.);
        const double T=Ship.Age;
        const FVector Forward=Ship.Attitude.Vector();
        const FVector Side=FVector::CrossProduct(FVector::UpVector,Forward).GetSafeNormal();
        const FVector Drift=Side*(Ship.Index%2?17.:-17.)+FVector::UpVector*14.;
        const double Settle=1.-FMath::Exp(-T/2.);
        const FVector Position=Ship.FromM+Forward*(35.*T)+Drift*(T-2.*Settle);
        FRotator Orientation=(Forward*35.+Drift*Settle).Rotation();
        Orientation.Roll=FMath::Lerp(Ship.Attitude.Roll,0.,Settle);
        Opponents[Ship.Index]->SetRelativeLocationAndRotation(Position*100.,Orientation);
    }
}

void APortFlightOperations::AirSound(const TCHAR* Name,const FPortFlightLog& F) const
{
    const FString Path=FString::Printf(TEXT("/Game/Survey/Fleet/AirCover/Air%s.Air%s"),Name,Name);
    if(auto* Cue=LoadObject<USoundBase>(nullptr,*Path))
    {
        float Gain=.83f;
        if(F.bChase && FCString::Strcmp(Name,TEXT("Warning"))!=0)
        {
            const auto& Planet=SurveyAtmosphere::GetPlanet(uint8(F.Body));
            const auto Air=SurveyAtmosphere::Sample(Planet,FMath::Max(0.,F.PositionM.Z-GroundZ(F.PositionM.X,F.PositionM.Y)));
            Gain=float(FMath::Min(1.,SurveyAtmosphere::SoundPressureGain(Air.DensityKgM3,
                SurveyAtmosphere::SoundSpeedMS(Planet,Air.TemperatureK))))*.85f;
        }
        UGameplayStatics::PlaySound2D(this,Cue,Gain,F.bChase?1.f:.89f);
    }
}

void APortFlightOperations::EmitAir(EAirEffect Type,FVector From,FVector Travel,FLinearColor Colour,double Size,double Life)
{
    AirParticles.Add({Type,From,Travel,Colour,Size,Life,0.,EffectsRandom.FRand()*2.*UE_PI});
}

void APortFlightOperations::UpdateAirBattle(FPortFlightLog& F,APlayerController& PC,double Dt)
{
    auto& Air=F.Air;
    const auto Press=[&](FKey K){return PC.WasInputKeyJustPressed(K);};
    const FTransform Pose=PlayerRig->GetRelativeTransform();
    const FVector Fore=Pose.GetRotation().GetForwardVector(),Side=Pose.GetRotation().GetRightVector();
    ContactM=AirContact(F,F.LegSeconds);
    const FVector Travel=AirContact(F,F.LegSeconds+.1)-ContactM;
    FRotator Heading=Travel.Rotation();
    Heading.Roll=31.*FMath::Sin(F.LegSeconds*.15+.3*F.Leg)+Air.BreakAway*41.;
    Opponents[F.Leg]->SetRelativeLocationAndRotation(ContactM*100.,Heading);
    RangeM=FVector::Dist(F.PositionM,ContactM);
    const bool Flying=F.PositionM.Z-GroundZ(F.PositionM.X,F.PositionM.Y)>22.;
    // The head and chase cameras can move independently of the Tern's game sight.
    const FVector DisplayDirection=Pose.InverseTransformVectorNoScale(ContactM-F.PositionM).GetSafeNormal();
    bContactInFrame=Flying && RangeM<760. && DisplayDirection.X>.64;
    bSight=bContactInFrame && DisplayDirection.X>.974;
    Air.Sighted=bSight;Air.InFrame=bContactInFrame;
    if(Press(EKeys::One))Air.Selected=EAirStore::ActiveRadar;
    if(Press(EKeys::Two))Air.Selected=EAirStore::Infrared;
    const int32 PreviousCondition=Air.Condition;
    const double PreviousHull=F.Integrity;
    const EAirWarning OldWarning=Air.Warning;
    if(PC.IsInputKeyDown(EKeys::LeftMouseButton) && Air.Gun(bSight))
    {
        const FVector Muzzle=Pose.TransformPosition(FVector(523.,-100.,19.))*.01;
        const FVector End=bSight?ContactM:F.PositionM+Fore*140.;
        EmitAir(EAirEffect::Light,Muzzle,Fore*5.,Flash,1.08,.095);
        EmitAir(EAirEffect::Streak,Muzzle,Fore*7.5,Flash,.22,.09);
        EmitAir(EAirEffect::Streak,Muzzle,End-Muzzle,Hot,.095,.17);
        AirSound(TEXT("Gun"),F);
    }
    if(Press(EKeys::RightMouseButton))
    {
        const bool Radar=Air.Selected==EAirStore::ActiveRadar;
        const int32 Stock=Radar?Air.Stores.Radar:Air.Stores.Infrared;
        const FVector From=Pose.TransformPosition(Rack(FMath::Clamp(Stock-1,0,2)*2+int32(!Radar))*100.)*.01;
        const bool Marked=Air.Ready(bContactInFrame,bSight);
        const FVector End=Marked?AirContact(F,F.LegSeconds+(Radar?1.65:1.05)):From+Fore*180.+Side*7.;
        if(Air.Launch(Marked,From,End))
        {
            EmitAir(EAirEffect::Light,From,-Fore,Flash,1.2,.15);
            AirSound(Radar?TEXT("Radar"):TEXT("Infrared"),F);
        }
    }
    for(EAirStore Type:{EAirStore::Chaff,EAirStore::Flare})
    {
        const bool Foil=Type==EAirStore::Chaff;
        if(!Press(Foil?EKeys::V:EKeys::H) || !Air.Dispense(Type))continue;
        const FVector Tail=Pose.TransformPosition(FVector(-310.,Foil?-85.:85.,-22.))*.01;
        const int32 Count=Foil?37:4;
        for(int32 I=0;I<Count;++I)
        {
            const double Across=Foil?EffectsRandom.FRandRange(-19.,19.):(I%2?1.:-1.)*(9.+I*2.);
            const FVector Delta=-Fore*EffectsRandom.FRandRange(14.,30.)+Side*Across+
                FVector::UpVector*EffectsRandom.FRandRange(-9.,4.)+F.VelocityMS*.25;
            EmitAir(Foil?EAirEffect::Foil:EAirEffect::Light,Tail,Delta,Foil?White:Hot,Foil?.13:.65,Foil?2.45:2.15);

        }
        AirSound(Foil?TEXT("Chaff"):TEXT("Flare"),F);
    }
    const int32 PreviousPass=F.Leg;
    F.AdvanceAirCover(Dt,Flying,bContactInFrame);
    if(F.Leg!=PreviousPass || F.Phase==EPortFlightPhase::Safe)
        Departures.Add({PreviousPass,ContactM,Heading,0.});
    if(Air.Warning!=EAirWarning::Clear && Air.Warning!=OldWarning)
    {
        ThreatStartM=ContactM;AirSound(TEXT("Warning"),F);
    }
    if(Air.Condition<PreviousCondition || F.Integrity<PreviousHull)
    {
        const bool OnPlayer=F.Integrity<PreviousHull;
        const FVector At=OnPlayer?F.PositionM:ContactM;
        for(int32 I=0;I<12;++I)EmitAir(EAirEffect::Light,At,EffectsRandom.VRand()*EffectsRandom.FRandRange(2.,12.),
            I%2?Hot:Flash,.27,.24+I*.035);
        if(OnPlayer || Air.Condition==0)AirSound(TEXT("Hit"),F);
        HitFlash=.33;
    }
    for(int32 I=0;I<WingStores.Num();++I)
        WingStores[I]->SetVisibility(I/2<(I%2?Air.Stores.Infrared:Air.Stores.Radar));
    PaintAir(F,Dt);
}
