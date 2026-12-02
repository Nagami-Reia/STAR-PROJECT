#include "SurveyOrbitalStation.h"
#include "MeridianStationMesh.h"
#include "SurveyAtmosphereModel.h"
#include "SurveyPort.h"
#include "SurveyTerrain.h"
#include "ProceduralMeshComponent.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/LocalPlayer.h"
#include "Components/SpotLightComponent.h"
#include "UObject/ConstructorHelpers.h"

ASurveyOrbitalStation::ASurveyOrbitalStation()
{
    PrimaryActorTick.bCanEverTick=true;
    PrimaryActorTick.TickGroup=TG_PostUpdateWork;
    Hull=CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("StationShell"));
    SetRootComponent(Hull);
    Hull->SetMobility(EComponentMobility::Movable);
    Hull->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    Hull->SetCollisionResponseToAllChannels(ECR_Block);
    ConstructorHelpers::FObjectFinder<UMaterialInterface> Detail(TEXT("/Game/Survey/OrbitalStation/M_StationDetail"));
    DetailMaterial=Detail.Object;
    const TCHAR* Names[]={TEXT("OrbitalStation/M_StationPlate"),TEXT("OrbitalStation/M_StationPlate"),
        TEXT("Port/M_IceLight"),TEXT("OrbitalStation/M_DockSign"),TEXT("OrbitalStation/M_DockService"),
        TEXT("OrbitalStation/M_DockWayfinding")};
    for (int I=0; I<UE_ARRAY_COUNT(Names); ++I) {
        ConstructorHelpers::FObjectFinder<UMaterialInterface> Mat(*FString::Printf(TEXT("/Game/Survey/%s"),Names[I]));
        Hull->SetMaterial(I,Mat.Object);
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
}

void ASurveyOrbitalStation::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    MeridianStation::BuildHull(*Hull);
    LastCollapse.Init(-1.f,Hull->GetNumSections());
    for(int I=MeridianStation::FirstDetailSection; I<Hull->GetNumSections(); ++I)
        if(Hull->GetProcMeshSection(I)->ProcVertexBuffer.Num())
            Hull->CreateDynamicMaterialInstance(I,DetailMaterial);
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
    UpdateViewDetail(); // The construction datum remains fixed.
}

void ASurveyOrbitalStation::UpdateViewDetail()
{
    TArray<FVector,TInlineAllocator<2>> Eyes;
    for(auto It=GetWorld()->GetPlayerControllerIterator(); It; ++It) {
        auto* PC=It->Get();
        if(PC && PC->IsLocalController() && PC->PlayerCameraManager)
            Eyes.Add(GetActorTransform().InverseTransformPosition(PC->PlayerCameraManager->GetCameraLocation()));
    }
    if(Eyes.IsEmpty()) return;
    for(int I=MeridianStation::FirstDetailSection; I<LastCollapse.Num(); ++I) {
        auto* Section=Hull->GetProcMeshSection(I);
        if(Section->ProcVertexBuffer.IsEmpty()) continue;
        const double End=MeridianStation::DetailRangeM(I);
        // Distance to the box protects parts at either end of a long batch.
        double D2=DBL_MAX;
        for(const FVector& Eye:Eyes) D2=FMath::Min(D2,Section->SectionLocalBox.ComputeSquaredDistanceToPoint(Eye));
        const double D=FMath::Sqrt(D2)*.01;
        const float Fade=FMath::SmoothStep(End*.65,End,D);
        if(Fade!=LastCollapse[I]) {
            if(auto* MID=Cast<UMaterialInstanceDynamic>(Hull->GetMaterial(I)))
                MID->SetScalarParameterValue(TEXT("Collapse"),Fade);
            LastCollapse[I]=Fade;
        }
        // Both thresholds are beyond complete collapse. Reversing near either
        // threshold cannot flash the full mesh or repeatedly queue visibility.
        if(Section->bSectionVisible && D>End*1.08) Hull->SetMeshSectionVisible(I,false);
        else if(!Section->bSectionVisible && D<End*1.02) Hull->SetMeshSectionVisible(I,true);
    }
}
