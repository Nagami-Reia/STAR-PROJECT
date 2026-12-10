#include "SurveyOrbitalStation.h"
#include "MeridianStationMesh.h"
#include "MeridianHabitat.h"
#include "HabitatRotorMesh.h"
#include "StationResidence.h"
#include "StationCity.h"
#include "SurveyAtmosphereModel.h"
#include "SurveyPort.h"
#include "SurveyTerrain.h"
#include "ProceduralMeshComponent.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/LocalPlayer.h"
#include "Components/SpotLightComponent.h"
#include "Components/RectLightComponent.h"
#include "UObject/ConstructorHelpers.h"

ASurveyOrbitalStation::ASurveyOrbitalStation()
{
    PrimaryActorTick.bCanEverTick=true;
    PrimaryActorTick.TickGroup=TG_PrePhysics;
    Hull=CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("StationShell"));
    SetRootComponent(Hull);
    Hull->SetMobility(EComponentMobility::Movable);
    Hull->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    Hull->SetCollisionResponseToAllChannels(ECR_Block);
    Rotor=CreateDefaultSubobject<UHabitatRotorMesh>(TEXT("GravityRotor"));
    Rotor->SetupAttachment(Hull);
    Glazing=CreateDefaultSubobject<UHabitatRotorMesh>(TEXT("ObservationPressureGlass"));
    Glazing->SetupAttachment(Rotor);
    LiftCar=CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("TransferLiftCar"));
    LiftCar->SetupAttachment(Hull);
    for(auto* Part : {Rotor.Get(),Glazing.Get(),LiftCar.Get()}) {
        Part->SetMobility(EComponentMobility::Movable);
        Part->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
        Part->SetCollisionResponseToAllChannels(ECR_Block);
    }
    Glazing->SetCollisionResponseToChannel(ECC_Visibility,ECR_Ignore);
    Glazing->SetCastShadow(false);
    ConstructorHelpers::FObjectFinder<UMaterialInterface> Glass(TEXT("/Game/Survey/Vessel/M_PressureGlass"));
    Glazing->SetMaterial(0,Glass.Object);
    ConstructorHelpers::FObjectFinder<UMaterialInterface> Detail(TEXT("/Game/Survey/OrbitalStation/M_StationDetail"));
    DetailMaterial=Detail.Object;
    const TCHAR* Names[]={TEXT("OrbitalStation/M_StationPlate"),TEXT("OrbitalStation/M_StationPlate"),
        TEXT("Port/M_IceLight"),TEXT("OrbitalStation/M_DockSign"),TEXT("OrbitalStation/M_DockService"),
        TEXT("OrbitalStation/M_DockWayfinding"),TEXT("OrbitalStation/M_ReceivingSigns"),TEXT("Port/M_AmberLight"),
        TEXT("OrbitalStation/M_HabitatFabric")};
    static_assert(UE_ARRAY_COUNT(Names)==MeridianStation::FirstDetailSection);
    for (int I=0; I<UE_ARRAY_COUNT(Names); ++I) {
        ConstructorHelpers::FObjectFinder<UMaterialInterface> Mat(*FString::Printf(TEXT("/Game/Survey/%s"),Names[I]));
        Hull->SetMaterial(I,Mat.Object);
        Rotor->SetMaterial(I,Mat.Object);
        LiftCar->SetMaterial(I,Mat.Object);
    }
    // The task light sits under the right-hand lintel, grazing the enamel and
    // the physical bevel without spilling into the pilot's approach.
    auto* TaskLight=CreateDefaultSubobject<USpotLightComponent>(TEXT("DockInspectionLight"));
    TaskLight->SetupAttachment(Hull);
    TaskLight->SetRelativeLocation(FVector(420.99,165.99,92.73)*100.);
    TaskLight->SetRelativeRotation(FVector(-1.34,-.67,-1.25).Rotation());
    TaskLight->SetIntensityUnits(ELightUnits::Candelas);
    TaskLight->SetIntensity(28.);
    TaskLight->SetAttenuationRadius(540.);
    TaskLight->SetInnerConeAngle(24.); TaskLight->SetOuterConeAngle(52.);
    TaskLight->SetLightColor(FLinearColor(1.,.84,.65));
    TaskLight->SetCastShadows(false);

    using namespace MeridianStation;
    auto CeilingLight=[this](FName Name,double X,double Y,double Height,double Width,float Lumens,FLinearColor Tint,bool Shadows=false) {
        auto* Light=CreateDefaultSubobject<URectLightComponent>(Name);
        Light->SetupAttachment(Hull);
        Light->SetMobility(EComponentMobility::Movable);
        Light->SetRelativeLocation(FVector(PadCenterX+X,Y,DeckZ+Height)*100.);
        Light->SetRelativeRotation(FRotationMatrix::MakeFromXY(-FVector::ZAxisVector,FVector::XAxisVector).Rotator());
        Light->SetIntensityUnits(ELightUnits::Lumens);
        Light->SetIntensity(Lumens);
        Light->SetSourceWidth(Width*100.);
        Light->SetSourceHeight(19.f);
        Light->SetLightColor(Tint);
        Light->SetAttenuationRadius(1120.f);
        Light->SetSpecularScale(.045f);
        Light->SetCastShadows(Shadows);
        Light->MaxDrawDistance=8400.f;
        Light->MaxDistanceFadeRange=1600.f;
    };
    for(int I=0;I<GalleryBays;++I)
        CeilingLight(*FString::Printf(TEXT("TransferBayLight%d"),I),0,GalleryBayCenter(I),3.77,3.36,360.f,{.80f,.93f,1.f});
    for(int Row=0;Row<3;++Row) for(int Side : {-1,1})
        CeilingLight(*FString::Printf(TEXT("ReceivingLight%d_%d"),Row,Side),Side*3.65,38.3+Row*6.5,4.35,3.27,
            Row==0?340.f:295.f,Row==0?FLinearColor(1.f,.82f,.60f):FLinearColor(.91f,.97f,1.f),Row==0);
    InstallHabitatSystems();
    InstallBerths();
    Residence=CreateDefaultSubobject<UStationResidence>(TEXT("ResidentialFittings"));
    City=CreateDefaultSubobject<UStationCity>(TEXT("MeridianCity"));
}

void ASurveyOrbitalStation::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    MeridianStation::BuildHull(*Hull,*Rotor,*Glazing);
    MeridianStation::BuildLiftCar(*LiftCar);
    for(auto& Leaf:LiftLeaves) MeridianStation::BuildLiftLeaf(*Leaf);
    ConstructBerths();
    HullCollapse.Init(-1.f,Hull->GetNumSections());
    RotorCollapse.Init(-1.f,Rotor->GetNumSections());
    for(auto* Part : {Hull.Get(),Rotor.Get()})
        for(int I=MeridianStation::FirstDetailSection; I<Part->GetNumSections(); ++I)
            if(Part->GetProcMeshSection(I)->ProcVertexBuffer.Num()) Part->CreateDynamicMaterialInstance(I,DetailMaterial);
    PlaceLift();
}

void ASurveyOrbitalStation::InitializeOrbit(const ASurveyPort& Port)
{
    const FVector Up=Port.StationExit(true).GetSafeNormal();
    Datum=Up*(SurveyTerrain::GroundRadius(Up)+DatumClearanceCm);
    East=(FVector::ZAxisVector ^ Up).GetSafeNormal();
    const double HeightM=(Datum.Size()-SurveyTerrain::MeanRadius)*.01;
    const double Gravity=SurveyAtmosphere::GravityAtAltitude(SurveyAtmosphere::GetPlanet(0),HeightM);
    AngularSpeed=FMath::Sqrt(Gravity/(Datum.Size()*.01));
    SetActorTransform(FrameAtPhase(0.));
}

FTransform ASurveyOrbitalStation::FrameAtPhase(double Radians) const
{
    const FVector Up=Datum.GetSafeNormal();
    const double C=FMath::Cos(Radians), S=FMath::Sin(Radians);
    const FVector Radial=Up*C+East*S;
    return FTransform(FRotationMatrix::MakeFromZX(Radial,East*C-Up*S).ToQuat(),Radial*Datum.Size());
}

FMeridianDockCue ASurveyOrbitalStation::DockCue(const FVector& ShipPosition) const
{
    using namespace MeridianStation;
    const FTransform& Frame=GetActorTransform();
    const FVector Local=Frame.InverseTransformPosition(ShipPosition)*.01;
    const FVector Pad(PadCenterX,PadCenterY,DeckZ);
    const double Range=FVector::Distance(Local,Pad);
    EMeridianDockLeg Leg=EMeridianDockLeg::Berth;
    FVector Target=Pad;
    // The Q2 release is on the planetary side of the station. Bring the
    // pilot past the outer face of the ring before crossing deck elevation.
    if(Local.Z < -2300. || (Local.Z<0. && Local.X<550.)) {
        Leg=EMeridianDockLeg::ClearRing; Target={860,1200,-2200};
    } else if(Local.Z<DeckZ-12. || (Local.X>670. && Local.Y>720. && Local.Z<350.)) {
        Leg=EMeridianDockLeg::Entry; Target={820,1050,410};
    } else if(Range>200. && (Local.Y<195. || Local.Y>820. || FMath::Abs(Local.X-Pad.X)>220.)) {
        Leg=EMeridianDockLeg::Final; Target={PadCenterX,780,222};
    }
    return {Leg,Frame.TransformPosition(Target*100.),Range,Local.X-Pad.X,Local.Z-DeckZ};
}

void ASurveyOrbitalStation::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    // The cached camera and this wheel pose both describe the previous frame.
    UpdateViewDetail(DeltaSeconds);
    City->Advance(DeltaSeconds);
    WheelAngle=FMath::Fmod(WheelAngle-MeridianHabitat::Rate()*DeltaSeconds,2.*UE_DOUBLE_PI);
    Rotor->SetRelativeRotation(FQuat(FVector::XAxisVector,WheelAngle));
    AdvanceLift(DeltaSeconds);
    AdvanceBerths(DeltaSeconds);
}

USceneComponent* ASurveyOrbitalStation::ResidenceParent(int Zone) const {return Zone==0?Hull.Get():Rotor.Get();}
USceneComponent* ASurveyOrbitalStation::LiftParent() const {return LiftCar.Get();}

void ASurveyOrbitalStation::UpdateViewDetail(double Delta)
{
    TArray<FVector,TInlineAllocator<2>> Eyes;
    for(auto It=GetWorld()->GetPlayerControllerIterator(); It; ++It) {
        auto* PC=It->Get();
        if(PC && PC->IsLocalController() && PC->PlayerCameraManager)
            Eyes.Add(PC->PlayerCameraManager->GetCameraLocation());
    }
    if(Eyes.IsEmpty()) return;
    if(Residence->Ready()) Residence->Advance(Delta,Eyes[0]);
    const FVector LocalEye=WheelFrame().InverseTransformPosition(Eyes[0]);
    const FVector Anchor=LocalEye.SizeSquared()<FMath::Square(240000.)?LocalEye:FVector::ZeroVector;
    CastChecked<UHabitatRotorMesh>(Rotor)->LocalViewAnchor=Anchor;
    CastChecked<UHabitatRotorMesh>(Glazing)->LocalViewAnchor=Anchor;
    City->SetViewAnchor(Eyes[0]);
    UpdatePromenadeLights(Eyes[0]);
    for(auto* Part : {Hull.Get(),Rotor.Get()}) {
      auto& LastCollapse=Part==Hull?HullCollapse:RotorCollapse;
      for(int I=MeridianStation::FirstDetailSection; I<LastCollapse.Num(); ++I) {
        auto* Section=Part->GetProcMeshSection(I);
        if(Section->ProcVertexBuffer.IsEmpty()) continue;
        const double End=MeridianStation::DetailRangeM(I);
        // Distance to the box protects parts at either end of a long batch.
        double D2=DBL_MAX;
        for(const FVector& Eye:Eyes) D2=FMath::Min(D2,Section->SectionLocalBox.ComputeSquaredDistanceToPoint(Part->GetComponentTransform().InverseTransformPosition(Eye)));
        const double D=FMath::Sqrt(D2)*.01;
        const float Fade=FMath::SmoothStep(End*.65,End,D);
        if(Fade!=LastCollapse[I]) {
            if(auto* MID=Cast<UMaterialInstanceDynamic>(Part->GetMaterial(I)))
                MID->SetScalarParameterValue(TEXT("Collapse"),Fade);
            LastCollapse[I]=Fade;
        }
        // Both thresholds are beyond complete collapse. Reversing near either
        // threshold cannot flash the full mesh or repeatedly queue visibility.
        if(Section->bSectionVisible && D>End*1.08) Part->SetMeshSectionVisible(I,false);
        else if(!Section->bSectionVisible && D<End*1.02) Part->SetMeshSectionVisible(I,true);
      }
    }
}
