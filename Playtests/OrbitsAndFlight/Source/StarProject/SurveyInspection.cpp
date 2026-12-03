#include "SurveyInspection.h"
#include "SurveySuit.h"
#include "FleetOrthographic.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace
{
#if !UE_BUILD_SHIPPING
TAutoConsoleVariable<int32> Enabled(TEXT("survey.Inspect"),0,TEXT("F6 starts or stops a production inspection in a frame-traced client."));
TAutoConsoleVariable<FString> Requested(TEXT("survey.InspectMeshes"),TEXT("All"),TEXT("Mesh names joined by +. All surveys the nearest instance of each visible authored mesh."));
TAutoConsoleVariable<float> Seconds(TEXT("survey.InspectPeriod"),4.f,TEXT("Seconds per continuous circuit of a target."));
TAutoConsoleVariable<int32> Plates(TEXT("survey.InspectPlate"),0,TEXT("Expose the installed duty ship from three calibrated orthographic cameras."));
TAutoConsoleVariable<float> Follow(TEXT("survey.InspectFollow"),-1.f,TEXT("A fixed bearing from the walking crew; leave negative for object circuits."));
void Append(FArchive& Target,const FString& Text)
{
    FTCHARToUTF8 Data(*Text);
    Target.Serialize((void*)Data.Get(),Data.Length());
}
#endif
}

void USurveyInspection::Install(APlayerController& PC)
{
#if !UE_BUILD_SHIPPING
    if(Enabled.GetValueOnGameThread() && FParse::Param(FCommandLine::Get(),TEXT("SurveyFrameTrace")) && PC.PlayerCameraManager)
        PC.PlayerCameraManager->AddNewCameraModifier(StaticClass());
#endif
}

bool USurveyInspection::FrameFor(const FSurveyInspectionTarget& Target,FTransform& Frame) const
{
    const auto* Component=Target.Component.Get();
    if(!Component) return false;
    if(const auto* Batch=Cast<UInstancedStaticMeshComponent>(Component))
        return Batch->GetInstanceTransform(Target.Instance,Frame,true);
    Frame=Component->GetComponentTransform();
    return true;
}

void USurveyInspection::Start(APlayerController& PC,FVector Eye)
{
#if !UE_BUILD_SHIPPING
    Targets.Reset();Pass=0;TargetIndex=0;Angle=0.;LastSector=INDEX_NONE;
    TArray<FString> Names;
    Requested.GetValueOnGameThread().ParseIntoArray(Names,TEXT("+"),true);
    const bool All=Names.Contains(TEXT("All"));
    TMap<FString,FSurveyInspectionTarget> Nearest;
    for(TActorIterator<AActor> Actor(PC.GetWorld());Actor;++Actor)
    {
        if(Actor->IsHidden()) continue;
        TInlineComponentArray<UStaticMeshComponent*> Components;Actor->GetComponents(Components);
        for(auto* Mesh:Components)
        {
            const UStaticMesh* Asset=Mesh->GetStaticMesh();
            if(!Asset || !Mesh->IsVisible() || Mesh->bHiddenInGame || !Asset->GetPathName().StartsWith(TEXT("/Game/Survey/"))) continue;
            const FString Name=Asset->GetName();
            if(!All && !Names.Contains(Name)) continue;
            if(Mesh->Bounds.GetBox().ComputeSquaredDistanceToPoint(Eye)>FMath::Square(220000.)) continue;
            auto* Batch=Cast<UInstancedStaticMeshComponent>(Mesh);
            const int32 Count=Batch?Batch->GetInstanceCount():1;
            FSurveyInspectionTarget Entry{Mesh,Name,Asset->GetBounds(),INDEX_NONE,0.};
            for(int32 Instance=0;Instance<Count;++Instance)
            {
                Entry.Instance=Batch?Instance:INDEX_NONE;
                FTransform Frame;
                if(!FrameFor(Entry,Frame))continue;
                const FBoxSphereBounds Bounds=Entry.LocalBounds.TransformBy(Frame);
                Entry.DistanceSq=FVector::DistSquared(Eye,Bounds.Origin);
                if(Bounds.SphereRadius<2. || Bounds.SphereRadius>29000. || Entry.DistanceSq>FMath::Square(220000.)) continue;
                const auto* Previous=Nearest.Find(Name);
                if(!Previous || Entry.DistanceSq<Previous->DistanceSq) Nearest.Add(Name,Entry);
            }
        }
    }
    if(APawn* P=PC.GetPawn())
        if(auto* Suit=P->FindComponentByClass<USurveySuit>();Suit && (All || Names.Contains(TEXT("Crew"))))
            Nearest.Add(TEXT("Crew"),{Suit,TEXT("Crew"),FBoxSphereBounds(FVector::ZeroVector,FVector(38.,35.,88.),98.),INDEX_NONE,0.});
    if(All)
    {
        Nearest.GenerateValueArray(Targets);
        Targets.Sort([](const auto& A,const auto& B){return A.Name<B.Name;});
    }
    else for(const FString& Name:Names) if(const auto* Entry=Nearest.Find(Name))Targets.Add(*Entry);
    Directory=FPaths::ProjectSavedDir()/TEXT("Inspection")/FDateTime::UtcNow().ToString(TEXT("%Y%m%d-%H%M%S"));
    IFileManager::Get().MakeDirectory(*Directory,true);
    FString Inventory=TEXT("mesh,owner,component,instance,initial_distance_m\n");
    for(const auto& Entry:Targets)
        Inventory+=FString::Printf(TEXT("%s,%s,%s,%d,%.3f\n"),*Entry.Name,*Entry.Component->GetOwner()->GetName(),
            *Entry.Component->GetName(),Entry.Instance,FMath::Sqrt(Entry.DistanceSq)*.01);
    FFileHelper::SaveStringToFile(Inventory,*(Directory/TEXT("inventory.csv")));
    Track.Reset(IFileManager::Get().CreateFileWriter(*(Directory/TEXT("orbits.csv"))));
    if(!Track || Targets.IsEmpty()) {Finish(false);return;}
    Append(*Track,TEXT("engine_frame,mesh,range,height,sector,azimuth_deg,radius_cm,focus_x,focus_y,focus_z,occluder\n"));
    bActive=true;
#endif
}

void USurveyInspection::Finish(bool Complete)
{
    if(Track){Track->Flush();Track.Reset();}
    bActive=false;
    if(!Directory.IsEmpty())
        FFileHelper::SaveStringToFile(Complete?TEXT("complete"):TEXT("stopped"),*(Directory/(Complete?TEXT("complete.txt"):TEXT("stopped.txt"))));
}

bool USurveyInspection::ModifyCamera(float Dt,FMinimalViewInfo& View)
{
#if !UE_BUILD_SHIPPING
    APlayerController* PC=CameraOwner?CameraOwner->GetOwningPlayerController():nullptr;
    if(!PC || !Enabled.GetValueOnGameThread())return false;
    if(PC->WasInputKeyJustPressed(EKeys::F6))
    {
        if(bActive){Finish(false);return false;}
        if(Plates.GetValueOnGameThread()){FleetOrthographic::Capture(*PC);return false;}
        Start(*PC,View.Location);
    }
    if(!bActive)return false;
    if(PC->WasInputKeyJustPressed(EKeys::F3)){++TargetIndex;Pass=0;Angle=0.;LastSector=INDEX_NONE;}
    if(TargetIndex>=Targets.Num()){Finish(true);return false;}
    const auto& Target=Targets[TargetIndex];
    FTransform Frame;
    if(!FrameFor(Target,Frame)){++TargetIndex;Pass=0;Angle=0.;LastSector=INDEX_NONE;return false;}
    FVector Focus=Frame.TransformPosition(Target.LocalBounds.Origin);
    FVector X=Frame.GetUnitAxis(EAxis::X),Up=Frame.GetUnitAxis(EAxis::Z);
    double Size=Target.LocalBounds.TransformBy(Frame).SphereRadius;
    const bool IsCrew=Target.Name==TEXT("Crew");
    if(IsCrew && PC->GetPawn())
    {
        X=PC->GetPawn()->GetActorForwardVector();Up=PC->GetPawn()->GetActorUpVector();
        Focus=PC->GetPawn()->GetActorLocation()-Up*66.;Size=95.;
    }
    const FVector Y=FVector::CrossProduct(Up,X).GetSafeNormal();
    const double Fixed=Follow.GetValueOnGameThread();
    const bool FixedBearing=IsCrew && Fixed>=0.;
    const int32 Height=Pass%3,Range=Pass/3;
    const double Pitch=FMath::DegreesToRadians(FixedBearing?8.:Height==0?-26.:Height==1?6.:43.);
    const double Yaw=FMath::DegreesToRadians(FixedBearing?Fixed:Angle);
    const double Radius=FixedBearing?345.:FMath::Clamp(Size*(Range==0?1.12:Range==1?2.12:3.75),26.,150000.);
    const FVector Out=(X*FMath::Cos(Yaw)+Y*FMath::Sin(Yaw))*FMath::Cos(Pitch)+Up*FMath::Sin(Pitch);
    View.Location=Focus+Out*Radius;
    View.Rotation=FRotationMatrix::MakeFromXZ(-Out,Up).Rotator();
    View.FOV=FixedBearing?53.f:61.f;
    const int32 Sector=FixedBearing?0:FMath::Clamp(FMath::FloorToInt(Angle/15.),0,23);
    if(Sector!=LastSector)
    {
        FCollisionQueryParams Query(SCENE_QUERY_STAT(SurveyInspectionSightline),true);
        FHitResult Hit;FString Obstruction;
        if(PC->GetWorld()->LineTraceSingleByChannel(Hit,View.Location,Focus,ECC_Visibility,Query) &&
           Hit.GetComponent()!=Target.Component.Get() && Hit.GetActor())
            Obstruction=Hit.GetComponent()?Hit.GetComponent()->GetName():Hit.GetActor()->GetName();
        Append(*Track,FString::Printf(TEXT("%llu,%s,%d,%d,%d,%.3f,%.2f,%.2f,%.2f,%.2f,%s\n"),
            static_cast<unsigned long long>(GFrameCounter),*Target.Name,Range,Height,Sector,Angle,Radius,Focus.X,Focus.Y,Focus.Z,*Obstruction));
        LastSector=Sector;
    }
    if(!FixedBearing)
    {
        Angle+=360.*FMath::Min(double(Dt),.15)/FMath::Clamp(double(Seconds.GetValueOnGameThread()),2.5,30.);
        if(Angle>=360.)
        {
            Angle=0.;LastSector=INDEX_NONE;Track->Flush();
            if(++Pass>=9){Pass=0;++TargetIndex;}
        }
    }
    return true;
#else
    return false;
#endif
}
