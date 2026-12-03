#include "FleetOrthographic.h"
#if !UE_BUILD_SHIPPING
#include "PortFlightOperations.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/TextureRenderTarget2D.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "ImageUtils.h"
#include "Materials/Material.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "RenderingThread.h"
#include "UnrealClient.h"

namespace
{
constexpr int Pixels=1280;
struct FPlateCamera { const TCHAR* Name; FVector Forward,Up; };

bool WritePNG(const FString& Path,const TArray<FColor>& Image)
{
    if(Image.Num()!=Pixels*Pixels)return false;
    TArray64<uint8> Compressed;
    FImageUtils::PNGCompressImageArray(Pixels,Pixels,Image,Compressed);
    return !Compressed.IsEmpty() && FFileHelper::SaveArrayToFile(Compressed,*Path);
}

void CaptureInstalled(APortFlightOperations& Flight,USceneComponent& Rig,const FString& Type,
    const TArray<UStaticMeshComponent*>& Parts,const FMinimalViewInfo& PilotView)
{
    const FTransform Frame=Rig.GetComponentTransform();
    const double WidthCm=(Type==TEXT("Tern")?1200.:Type==TEXT("Wisp")?860.:2000.)*1.10;
    const FString Folder=FPaths::ProjectSavedDir()/TEXT("Inspection")/TEXT("FleetPlates")/Type;
    IFileManager::Get().MakeDirectory(*Folder,true);
    auto* Camera=NewObject<USceneCaptureComponent2D>(&Flight);
    Camera->bCaptureEveryFrame=false;
    Camera->bCaptureOnMovement=false;
    Camera->ProjectionType=ECameraProjectionMode::Orthographic;
    Camera->OrthoWidth=WidthCm;
    Camera->bUpdateOrthoPlanes=false;
    Camera->PrimitiveRenderMode=ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
    Camera->ShowFlags.SetAtmosphere(false);
    Camera->ShowFlags.SetFog(false);
    Camera->ShowFlags.SetMotionBlur(false);
    Camera->ShowFlags.SetTemporalAA(false);
    Camera->PostProcessSettings=PilotView.PostProcessSettings;
    Camera->PostProcessBlendWeight=PilotView.PostProcessBlendWeight;
    Camera->RegisterComponent();

    auto* Painted=NewObject<UTextureRenderTarget2D>(Camera);
    Painted->ClearColor=FLinearColor::Black;
    Painted->InitCustomFormat(Pixels,Pixels,PF_B8G8R8A8,false);
    Painted->UpdateResourceImmediate(true);
    auto* Geometry=NewObject<UTextureRenderTarget2D>(Camera);
    Geometry->ClearColor=FLinearColor::Black;
    Geometry->InitCustomFormat(Pixels,Pixels,PF_FloatRGBA,true);
    Geometry->UpdateResourceImmediate(true);

    struct FGlassSlot { UStaticMeshComponent* Part; int Index; UMaterialInterface* Original; };
    TArray<FGlassSlot> Glass;
    FString Receipt=FString::Printf(TEXT("rig,%s\nwidth_cm,%.8f\npixels,%d\nengine_frame,%llu\ngear,%.8f\n"),
        *Type,WidthCm,Pixels,static_cast<unsigned long long>(GFrameCounter),Flight.GearTravel());
    for(auto* Mesh:Parts)
    {
        if(!Mesh->IsVisible() || Mesh->bHiddenInGame)continue;
        Camera->ShowOnlyComponent(Mesh);
        Receipt+=FString::Printf(TEXT("part,%s,%s\n"),*Mesh->GetStaticMesh()->GetName(),*Mesh->GetRelativeTransform().ToString());
        for(int I=0;I<Mesh->GetNumMaterials();++I)
        {
            auto* Material=Mesh->GetMaterial(I);
            if(Material && Material->GetBlendMode()==BLEND_Translucent)Glass.Add({Mesh,I,Material});
        }
    }
    const FPlateCamera Views[]={
        {TEXT("top"),-FVector::ZAxisVector,FVector::YAxisVector},
        {TEXT("side"),FVector::YAxisVector,FVector::ZAxisVector},
        {TEXT("front"),-FVector::XAxisVector,FVector::ZAxisVector}};
    bool Complete=true;
    const double EyeDistanceCm=WidthCm*3.;
    for(const auto& View:Views)
    {
        const FVector Forward=Frame.TransformVectorNoScale(View.Forward);
        const FVector Up=Frame.TransformVectorNoScale(View.Up);
        Camera->SetWorldLocationAndRotation(Frame.GetLocation()-Forward*EyeDistanceCm,
            FRotationMatrix::MakeFromXZ(Forward,Up).ToQuat());
        const FString Base=Folder/View.Name;
        Camera->TextureTarget=Painted;
        Camera->CaptureSource=SCS_FinalColorLDR;
        Camera->CaptureScene();
        TArray<FColor> Colours;
        if(Painted->GameThread_GetRenderTargetResource()->ReadPixels(Colours))
        {
            for(auto& C:Colours)C.A=255;
            Complete=WritePNG(Base+TEXT("-paint.png"),Colours) && Complete;
        }
        else Complete=false;

        // Glass has an outline in the drawing. For the geometry exposure only, make it depth-writing.
        for(const auto& Slot:Glass)Slot.Part->SetMaterial(Slot.Index,UMaterial::GetDefaultMaterial(MD_Surface));
        Camera->TextureTarget=Geometry;
        Camera->CaptureSource=SCS_SceneDepth;
        Camera->CaptureScene();
        TArray<FFloat16Color> Depth;
        const bool Read=Geometry->GameThread_GetRenderTargetResource()->ReadFloat16Pixels(Depth,FReadSurfaceDataFlags(RCM_MinMax));
        for(const auto& Slot:Glass)Slot.Part->SetMaterial(Slot.Index,Slot.Original);
        if(!Read || Depth.Num()!=Pixels*Pixels){Complete=false;continue;}
        TArray<FColor> Mask;Mask.Reserve(Depth.Num());
        int32 Count=0;
        for(const auto& D:Depth)
        {
            const float Z=D.R.GetFloat();
            const bool OnRig=Z>1. && Z<EyeDistanceCm+2.*WidthCm;
            Mask.Add(OnRig?FColor::White:FColor::Black);
            Count+=int32(OnRig);
        }
        Complete=WritePNG(Base+TEXT("-depth.png"),Mask) && Complete && Count>500 && Count<Depth.Num()*.9;
        Receipt+=FString::Printf(TEXT("view,%s,%d,%s,%s\n"),View.Name,Count,
            *Camera->GetComponentLocation().ToCompactString(),*Camera->GetComponentRotation().ToCompactString());
    }
    Camera->TextureTarget=nullptr;
    Camera->DestroyComponent();
    FFileHelper::SaveStringToFile(Receipt,*(Folder/TEXT("camera.csv")));
    FFileHelper::SaveStringToFile(Complete?TEXT("complete"):TEXT("depth or colour exposure failed"),
        *(Folder/(Complete?TEXT("complete.txt"):TEXT("failed.txt"))));
}
}

void FleetOrthographic::Capture(APlayerController& PC)
{
    for(TActorIterator<APortFlightOperations> It(PC.GetWorld());It;++It)
    {
        if(It->IsHidden() || !PC.PlayerCameraManager)continue;
        TInlineComponentArray<UStaticMeshComponent*> All;It->GetComponents(All);
        TArray<UStaticMeshComponent*> Parts;
        USceneComponent* Rig=nullptr;
        FString Type;
        for(auto* Mesh:All)
        {
            if(!Mesh->GetStaticMesh() || !Mesh->GetAttachParent() || Mesh->GetAttachParent()->GetFName()!=TEXT("DutyShip"))continue;
            FString Prefix,Suffix;
            if(Mesh->GetStaticMesh()->GetName().Split(TEXT("_"),&Prefix,&Suffix) && Suffix==TEXT("Hull"))
            {Type=Prefix;Rig=Mesh->GetAttachParent();}
            Parts.Add(Mesh);
        }
        if(Rig && !Type.IsEmpty())
        {
            CaptureInstalled(**It,*Rig,Type,Parts,PC.PlayerCameraManager->GetCameraCacheView());
            return;
        }
    }
}
#endif
