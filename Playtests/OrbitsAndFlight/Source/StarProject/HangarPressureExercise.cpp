#include "HangarPressureExercise.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "CollisionQueryParams.h"
#include "DrawDebugHelpers.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Physics/PressurePulse.h"

DEFINE_LOG_CATEGORY_STATIC(LogHangarPressure, Log, All);

namespace
{
constexpr double ReachM = 10.;
constexpr double SpeedMS = 8.;
constexpr double PeakImpulseNS = 180.;

CommonApp::Vector MetresFrom(const FVector& Point, const FVector& Origin)
{
    const FVector Offset = (Point-Origin)*.01;
    return {Offset.X,Offset.Y,Offset.Z};
}

#if !UE_BUILD_SHIPPING
void RunHangarPulse(const TArray<FString>& Args, UWorld* World)
{
    if (!World || !World->IsGameWorld() || World->GetNetMode()!=NM_Standalone) return;
    const bool bInAir = Args.IsEmpty() || (Args.Num()==1 && Args[0].Equals(TEXT("Air"),ESearchCase::IgnoreCase));
    if (!bInAir && !(Args.Num()==1 && Args[0].Equals(TEXT("Vacuum"),ESearchCase::IgnoreCase)))
    {
        UE_LOG(LogHangarPressure, Warning, TEXT("Use StarProject.HangarPulse Air or Vacuum"));
        return;
    }
    const APlayerController* Player = World->GetFirstPlayerController();
    const APawn* Pawn = Player ? Player->GetPawn() : nullptr;
    if (!Pawn) return;
    const FVector Up = Pawn->GetActorUpVector();
    const FVector Forward = FVector::VectorPlaneProject(Player->GetControlRotation().Vector(),Up).GetSafeNormal();
    if (Forward.IsNearlyZero()) return;

    for (AHangarPressureExercise* Previous : TActorRange<AHangarPressureExercise>(World))
        Previous->Destroy();
    const FVector Origin=Pawn->GetActorLocation()+Forward*700.+Up*220.;
    FActorSpawnParameters Spawn;
    Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* Trial=World->SpawnActor<AHangarPressureExercise>(Origin,FRotationMatrix::MakeFromXZ(Forward,Up).Rotator(),Spawn);
    if (Trial && !Trial->Start(bInAir))
    {
        UE_LOG(LogHangarPressure, Warning, TEXT("Could not start the pressure exercise"));
        Trial->Destroy();
    }
}

FAutoConsoleCommandWithWorldAndArgs HangarPulseCommand(TEXT("StarProject.HangarPulse"),
    TEXT("Run the local pressure exercise ahead of the player. Usage: StarProject.HangarPulse Air|Vacuum"),
    FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&RunHangarPulse));
#endif
}

AHangarPressureExercise::AHangarPressureExercise()
{
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Origin")));
    PrimaryActorTick.bCanEverTick=true;
    PrimaryActorTick.bStartWithTickEnabled=false;
    PrimaryActorTick.TickGroup=TG_PrePhysics;
}

AActor* AHangarPressureExercise::SpawnBox(UStaticMesh* Cube, const FVector& Offset, const FVector& Scale, double MassKg)
{
    FActorSpawnParameters Spawn;
    Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    const FTransform Pose=GetActorTransform();
    auto* Box=GetWorld()->SpawnActor<AStaticMeshActor>(Pose.TransformPosition(Offset),Pose.Rotator(),Spawn);
    if (!Box) return nullptr;
    Props.Add(Box);
    auto* Mesh=Box->GetStaticMeshComponent();
    Mesh->SetMobility(EComponentMobility::Movable);
    Box->SetActorScale3D(Scale);
    Mesh->SetStaticMesh(Cube);
    Mesh->SetCollisionProfileName(MassKg>0.?TEXT("PhysicsActor"):TEXT("BlockAll"));
    Mesh->SetCollisionResponseToChannel(ECC_Visibility,ECR_Block);
    if (MassKg>0.)
    {
        Mesh->SetEnableGravity(false);
        Mesh->SetLinearDamping(0.);
        Mesh->SetAngularDamping(0.);
        Mesh->SetMassOverrideInKg(NAME_None,float(MassKg),true);
        Mesh->SetSimulatePhysics(true);
    }
    return Box;
}

FVector AHangarPressureExercise::SamplePoint(const UStaticMeshComponent& Mesh) const
{
    return Mesh.GetComponentLocation()+GetActorUpVector()*22.;
}

bool AHangarPressureExercise::AddCrate(UStaticMesh* Cube, const TCHAR* Label, const FVector& Offset, double MassKg)
{
    auto* Box=Cast<AStaticMeshActor>(SpawnBox(Cube,Offset,FVector(.6),MassKg));
    if (!Box) return false;
    auto* Mesh=Box->GetStaticMeshComponent();
    if (!Mesh->IsSimulatingPhysics()) return false;
    Targets.Add({Mesh,Label,SamplePoint(*Mesh),Mesh->GetCenterOfMass(),false});
    return true;
}

bool AHangarPressureExercise::Start(bool bInAir)
{
    auto* Cube=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"));
    if (!Cube || !Targets.IsEmpty()) return false;
    bAtmosphere=bInAir;
    if (!AddCrate(Cube,TEXT("near-light"),{310.,-130.,0.},15.) ||
        !AddCrate(Cube,TEXT("near-heavy"),{310.,130.,0.},45.) ||
        !AddCrate(Cube,TEXT("far"),{680.,-210.,0.},15.) ||
        !AddCrate(Cube,TEXT("shielded"),{580.,270.,0.},15.) ||
        !SpawnBox(Cube,{430.,205.,0.},{.18,.85,1.30},0.))
        return false;
    SetActorTickEnabled(true);
    SetLifeSpan(22.f);
    UE_LOG(LogHangarPressure, Display, TEXT("Hangar pressure exercise %s"), bAtmosphere?TEXT("AIR"):TEXT("VACUUM"));
    return true;
}

void AHangarPressureExercise::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (DeltaSeconds<=0.f) return;
    const double NextS=ElapsedS+DeltaSeconds;
    const FVector Origin=GetActorLocation();
    if (bAtmosphere)
        DrawDebugSphere(GetWorld(),Origin,100.*FMath::Min(ReachM,NextS*SpeedMS),24,FColor::Cyan,false,-1.f,0,1.5f);
    const CommonApp::PressurePulse Pulse{{0.,0.,0.},0.,ReachM,SpeedMS,PeakImpulseNS,bAtmosphere};
    for (FTarget& Target : Targets)
    {
        UStaticMeshComponent* Mesh=Target.Mesh.Get();
        if (!Mesh || Target.bReached) continue;
        const FVector Point=SamplePoint(*Mesh),Centre=Mesh->GetCenterOfMass();
        const auto Contact=CommonApp::SamplePressurePulse(Pulse,ElapsedS,NextS,
            MetresFrom(Target.PreviousPoint,Origin),MetresFrom(Point,Origin),
            MetresFrom(Target.PreviousCentre,Origin),MetresFrom(Centre,Origin));
        Target.PreviousPoint=Point;
        Target.PreviousCentre=Centre;
        if (!Contact) continue;
        Target.bReached=true;
        const auto& P=Contact->PointM;
        const FVector SampledPoint=Origin+100.*FVector(P[0],P[1],P[2]);
        FCollisionQueryParams Query(SCENE_QUERY_STAT(HangarPressureCover),false,Mesh->GetOwner());
        FHitResult Cover;
        const bool bCovered=GetWorld()->LineTraceSingleByChannel(Cover,Origin,SampledPoint,ECC_Visibility,Query);
        const auto& J=Contact->ImpulseNS;
        const FVector Impulse=FVector(J[0],J[1],J[2]);
        if (!bCovered) Mesh->AddImpulseAtLocation(Impulse*100.,Point);
        UE_LOG(LogHangarPressure, Display, TEXT("%s reached at %.4f s, impulse %.2f N s%s"),
            *Target.Label,Contact->ElapsedS,bCovered?0.:Impulse.Size(),bCovered?TEXT(" (shielded)"):TEXT(""));
    }
    ElapsedS=NextS;
    if (ElapsedS>=ReachM/SpeedMS)
    {
        SetActorTickEnabled(false);
        UE_LOG(LogHangarPressure, Display, TEXT("Hangar pressure exercise complete"));
    }
}

void AHangarPressureExercise::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    for (AActor* Prop : Props)
        if (IsValid(Prop)) Prop->Destroy();
    Super::EndPlay(EndPlayReason);
}
