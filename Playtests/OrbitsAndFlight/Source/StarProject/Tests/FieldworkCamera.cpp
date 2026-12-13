// Optional calibrated camera and telemetry for the packaged Development game.
// The moving play tests drive input separately. This rig samples exactly the same
// poses on both builds, with real actor assemblies, LOD, streaming and weather.
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "../SurveyMode.h"
#include "../SurveyFieldDistrict.h"
#include "../SurveyOrbitalStation.h"
#include "../SurveyPort.h"
#include "../PortFlightOperations.h"
#include "../SurveyRegolith.h"
#include "../SurveyScene.h"
#include "../SurveySettlement.h"
#include "../SurveyShip.h"
#include "../SurveySuit.h"
#include "../SurveyTerrain.h"
#include "../SurveyWorld.h"
#include "../SurveyArt.h"
#include "../QuarryBasaltOutcrop.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "ContentStreaming.h"
#include "DynamicRHI.h"
#include "Engine/Engine.h"
#include "Engine/EngineTypes.h"
#include "Engine/GameViewportClient.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "EngineUtils.h"
#include "GameFramework/HUD.h"
#include "HAL/PlatformProcess.h"
#include "ImageCore.h"
#include "ImageUtils.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "RHIStats.h"
#include "Scalability.h"
#include "UnrealClient.h"

namespace
{
struct FFieldworkClip
{
    FProcHandle Process;
    void* In=nullptr;
    int32 Count=0;

    bool Begin(const FString& Encoder,const FString& File,int32 Width,int32 Height)
    {
        void* ChildIn=nullptr;
        if(!FPlatformProcess::CreatePipe(ChildIn,In,true))return false;
        const FString Args=FString::Printf(TEXT("-nostdin -hide_banner -loglevel error -y -f rawvideo -pixel_format bgra -video_size %dx%d -framerate 24 -i pipe:0 -an -vcodec libx264 -threads 3 -preset veryfast -crf 16 -pix_fmt yuv420p -movflags +faststart \"%s\""),Width,Height,*File);
        Process=FPlatformProcess::CreateProc(*Encoder,*Args,false,true,true,nullptr,0,nullptr,nullptr,ChildIn);
        FPlatformProcess::ClosePipe(ChildIn,nullptr);
        Count=0;
        return Process.IsValid();
    }
    bool Push(const TArray<FColor>& Image)
    {
        int32 Progress=0,Bytes=Image.Num()*sizeof(FColor);
        while(Progress<Bytes)
        {
            int32 Written=0;
            if(!FPlatformProcess::WritePipe(In,reinterpret_cast<const uint8*>(Image.GetData())+Progress,Bytes-Progress,&Written) || Written<=0)return false;
            Progress+=Written;
        }
        ++Count;
        return true;
    }
    bool Finish()
    {
        if(In){ FPlatformProcess::ClosePipe(nullptr,In);In=nullptr; }
        if(!Process.IsValid())return false;
        FPlatformProcess::WaitForProc(Process);
        int32 Code=-1;
        FPlatformProcess::GetProcReturnCode(Process,&Code);
        FPlatformProcess::CloseProc(Process);
        return Code==0;
    }
    ~FFieldworkClip(){if(In)Finish();}
};

struct FFieldworkMark
{
    int32 Route=0;
    FString Name;
    TFunction<void(double)> Pose;
    int32 Frames=48;
    FString Pass;
};

float ReadFloat(const TCHAR* Name)
{
    auto* V=IConsoleManager::Get().FindConsoleVariable(Name);
    return V?V->GetFloat():-1.f;
}
}

class FFieldworkCamera final : public IAutomationLatentCommand
{
    FAutomationTestBase& Test;
    ASurveyPawn* P;
    APlayerController* PC;
    UWorld* World;
    USurveyScene* Scene;
    ASurveyPort* Port;
    ASurveyShip* Ship;
    ASurveyStar* Star;
    USkyLightComponent* Sky=nullptr;
    APortFlightOperations* Equipment=nullptr;
    ACameraActor* Camera=nullptr;
    UCameraComponent* Lens=nullptr;
    UGameViewportClient* View=nullptr;
    FTransform Apron,Parked,Home;
    FEngineShowFlags OriginalFlags;
    TArray<FFieldworkMark> Marks;
    TArray<TWeakObjectPtr<UStaticMeshComponent>> Exhibits;
    TArray<TWeakObjectPtr<UTexture2D>> InspectionMaps;
    int32 Shot=0,Frame=0,Preroll=0,Index=0;
    int32 FirstRoute=1,LastRoute=18,Timings=144,StillCount=0;
    double LastTime=0.;
    FString Dir,Mode,Encoder,Subset,Set,Data,Trace,Views,Bindings,CurrentStill;
    double Epoch=0.,PressureTravel=0.;
    float Sharpen=-1.f;
    bool WasHUD=false,bWaiting=false,bFilm=false,bTime=false,bPass=false,bQuick=false;
    FDelegateHandle ShotHandle;
    FFieldworkClip Record;
    TMap<UMeshComponent*,TArray<UMaterialInterface*>> SavedSurfaces;
    TMap<ULightComponent*,FLinearColor> LampColors;
    FFieldworkMark& Active(){return Marks[Shot];}
    void Add(int32 Route,const TCHAR* Tag,TFunction<void(double)> Func,int32 Frames=48,const FString& Pass=FString())
    {
        if(Route<FirstRoute || Route>LastRoute)return;
        FString Name=FString::Printf(TEXT("%02d-%s"),Route,Tag);
        if(!Pass.IsEmpty())Name+=TEXT("-")+Pass;
        if(!Subset.IsEmpty() && !Name.Contains(Subset))return;
        Marks.Add({Route,Name,MoveTemp(Func),Frames,Pass});
    }
    void Plan();
    void StageFleet(bool ActiveNow);
    void ResetExperiment();
    void Experiment(const FString& Pass);
    void Sample(double T);
    void Picture(int32 W,int32 H,const TArray<FColor>& Image);
    void Bind(AActor* Owner);
    void End();
    void Save(const FString& File,const FString& Text)
    {
        if(!FFileHelper::SaveStringToFile(Text,*(Dir/File),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
            Test.AddError(TEXT("Could not write ")+File);
    }
    void Switch(ESurveyBody Body)
    {
        if(P->Station.Attached())P->Station=FStationVisit{};
        P->ApplyReference(Body);
        P->bFlying=false;
        Scene->Seconds=Epoch;
    }
    double Grade(const FTransform& Site,double X,double Y) const
    {
        const FVector Hint=Site.TransformPosition(FVector(X,Y,0.)*100.);
        const FVector Up=SurveySystem::LocalCm(P->BodyFrame,Hint,World).GetSafeNormal();
        return Site.InverseTransformPosition(SurveySystem::WorldCm(P->BodyFrame,
            Up*SurveyTerrain::GroundRadius(Up,P->BodyFrame),World)).Z*.01;
    }
    void Look(const FTransform& Site,FVector Eye,FVector Aim,double Fov,bool bGrade=false)
    {
        if(bGrade)
        {
            Eye.Z+=Grade(Site,Eye.X,Eye.Y);
            Aim.Z+=Grade(Site,Aim.X,Aim.Y);
        }
        const FVector Forward=(Aim-Eye).GetSafeNormal();
        const FVector Up=FMath::Abs(Forward.Z)>.998?FVector::XAxisVector:FVector::ZAxisVector;
        const FVector At=Site.TransformPosition(Eye*100.);
        Camera->SetActorLocationAndRotation(At,Site.GetRotation()*FRotationMatrix::MakeFromXZ(Forward,Up).ToQuat());
        Lens->SetFieldOfView(Fov);
        if(!P->bFlying && !P->Station.Attached())P->SetActorLocation(At);
    }
    void Air(FVector Local,double Speed,double Yaw,double Bank,double Turn,double Pitch,bool Chase);
public:
    FFieldworkCamera(FAutomationTestBase& Check,ASurveyPawn* Pilot,FString Path):
        Test(Check),P(Pilot),PC(CastChecked<APlayerController>(Pilot->GetController())),World(Pilot->GetWorld()),
        Scene(World->GetSubsystem<USurveyScene>()),Port(P->Port),Ship(P->Ship),Star(P->SourceStar),
        OriginalFlags(GEngine->GameViewport->EngineShowFlags),Dir(MoveTemp(Path)){}
    bool Start();
    virtual bool Update() override;
};

void FFieldworkCamera::Bind(AActor* Owner)
{
    TInlineComponentArray<UStaticMeshComponent*> Parts(Owner);
    for(auto* Part:Parts)
    {
        UStaticMesh* Mesh=Part->GetStaticMesh();
        if(!Mesh)continue;
        for(int32 I=0;I<Part->GetNumMaterials();++I)
        {
            UMaterialInterface* M=Part->GetMaterial(I);
            TArray<UTexture*> Textures;
            if(M)M->GetUsedTextures(Textures);
            FString Used;
            for(auto* Texture:Textures)if(auto* T=Cast<UTexture2D>(Texture))
            {
                if(!Used.IsEmpty())Used+=TEXT("|");
                Used+=T->GetName();
                if(T->GetName().StartsWith(TEXT("T_FS_")) || T->GetName().StartsWith(TEXT("T_FW_")))
                    InspectionMaps.AddUnique(T);
            }
            Bindings+=FString::Printf(TEXT("%s,%s,%d,%d,%s,%d,%s,%s,%s,%s\n"),*Owner->GetName(),*Part->GetName(),
                int32(Part->IsVisible() && !Part->bHiddenInGame),int32(Part->GetCollisionEnabled()),*Mesh->GetPathName(),I,
                Mesh->GetStaticMaterials().IsValidIndex(I)?*Mesh->GetStaticMaterials()[I].MaterialSlotName.ToString():TEXT(""),
                *GetPathNameSafe(Mesh->GetMaterial(I)),*GetPathNameSafe(M),*Used);
        }
    }
}

bool FFieldworkCamera::Start()
{
    const TCHAR* Args=FCommandLine::Get();
    FParse::Value(Args,TEXT("FieldMode="),Mode);
    FParse::Value(Args,TEXT("FieldEncoder="),Encoder);
    FParse::Value(Args,TEXT("FieldMatch="),Subset);
    FParse::Value(Args,TEXT("FieldStart="),FirstRoute);
    FParse::Value(Args,TEXT("FieldEnd="),LastRoute);
    FParse::Value(Args,TEXT("FieldFrames="),Timings);
    bFilm=Mode==TEXT("Film");
    bTime=Mode==TEXT("Time");
    bPass=Mode==TEXT("Pass");
    bQuick=Mode==TEXT("Scout");
    if(bFilm && !FPaths::FileExists(Encoder)){Test.AddError(TEXT("Supply -FieldEncoder with the local ffmpeg path"));return false;}
    View=GEngine->GameViewport;
    Camera=World->SpawnActor<ACameraActor>();
    Lens=Camera->GetCameraComponent();
    Lens->SetConstraintAspectRatio(false);
    Sky=Star->FindComponentByClass<USkyLightComponent>();
    if(!Test.TestNotNull(TEXT("Skylight available"),Sky))return false;
    auto* Hull=Cast<UStaticMeshComponent>(Ship->GetDefaultSubobjectByName(TEXT("ArticulatedFuselage")));
    if(!Test.TestTrue(TEXT("Visible player ship uses the crew fuselage"),
       Hull && Hull->GetStaticMesh() && Hull->GetStaticMesh()->GetFName()==TEXT("CrewFuselage") && Hull->IsVisible() && !Hull->bHiddenInGame))return false;
    IFileManager::Get().MakeDirectory(*Dir,true);
    Apron=Port->GetActorTransform();Parked=Ship->GetActorTransform();Home=P->GetActorTransform();
    WasHUD=PC->GetHUD() && PC->GetHUD()->bShowHUD;
    if(PC->GetHUD())PC->GetHUD()->bShowHUD=false;
    P->bCheckpointEnabled=false;
    P->SetActorTickEnabled(false);Ship->SetActorTickEnabled(false);Star->SetActorTickEnabled(false);
    P->Ship->StopFlightBody();P->Ship->StopWalking();
    P->SetActorHiddenInGame(true);
    P->RestoreWeather(FWeatherLog{});
    Scene->Seconds=0.;
    PC->SetViewTarget(Camera);
    const auto& Q=Scalability::GetQualityLevels();
    const auto Size=View->Viewport->GetSizeXY();
    Set=FString::Printf(TEXT("map=%s\nmode=%s\nrhi=%s\ngpu=%s\nsize=%dx%d\nscreen_pcnt=%.1f\nvsync=%.0f\ncap=%.0f\nvsm=%.0f\nvsm_pages=%.0f\nview=%d\naa=%d\nshadows=%d\ngi=%d\nreflections=%d\npost=%d\ntextures=%d\neffects=%d\nfoliage=%d\nshading=%d\npool_mib=%.0f\n"),
        *World->GetMapName(),*Mode,GDynamicRHI->GetName(),*GRHIAdapterName,Size.X,Size.Y,ReadFloat(TEXT("r.ScreenPercentage")),
        ReadFloat(TEXT("r.VSync")),ReadFloat(TEXT("t.MaxFPS")),ReadFloat(TEXT("r.Shadow.Virtual.Enable")),
        ReadFloat(TEXT("r.Shadow.Virtual.MaxPhysicalPages")),Q.ViewDistanceQuality,Q.AntiAliasingQuality,Q.ShadowQuality,Q.GlobalIlluminationQuality,Q.ReflectionQuality,
        Q.PostProcessQuality,Q.TextureQuality,Q.EffectsQuality,Q.FoliageQuality,Q.ShadingQuality,ReadFloat(TEXT("r.Streaming.PoolSize")));
    Bindings=TEXT("actor,component,visible,collision,mesh,slot,name,imported,effective,textures\n");
    Bind(Ship);Bind(Port);Bind(P->Exchange);Bind(P->StationActor);
    for(auto D:P->FieldDistricts)Bind(D);
    Save(TEXT("bindings.csv"),Bindings);
    Data=TEXT("route,view,phase,frame,ms,vram_mib,budget_mib,streaming_mib,non_streaming_mib,wanted,draws,triangles\n");
    Views=TEXT("route,view,t,world_x_cm,world_y_cm,world_z_cm,pitch,yaw,roll,hfov,epoch_s,planet,sun_x,sun_y,sun_z,visible_sun,key,sky,bounce,ev_bias,white_k,bloom,pressure_pa,air_k,dust_depth,wind_x,wind_y,wind_z,ship_x_cm,ship_y_cm,ship_z_cm,gear,stair,hatch,main,lift,suit_lod,probe_mm\n");
    Trace=TEXT("view,t,texture,resident,total\n");
    Sharpen=ReadFloat(TEXT("r.Tonemapper.Sharpen"));
    Set+=FString::Printf(TEXT("sharpen=%.4f\n"),Sharpen);
    Save(TEXT("settings.txt"),Set);
    Plan();
    if(Marks.IsEmpty()){Test.AddError(TEXT("No camera marks match this request"));End();return false;}
    if(!bTime)ShotHandle=UGameViewportClient::OnScreenshotCaptured().AddRaw(this,&FFieldworkCamera::Picture);
    return true;
}

void FFieldworkCamera::Picture(int32 W,int32 H,const TArray<FColor>& Image)
{
    if(!bWaiting)return;
    bWaiting=false;
    if(!CurrentStill.IsEmpty())
    {
        TArray64<uint8> Bytes;
        FImageView Pixels(Image.GetData(),W,H);
        if(!FImageUtils::CompressImage(Bytes,TEXT("jpg"),Pixels,97) || !FFileHelper::SaveArrayToFile(Bytes,*(Dir/CurrentStill)))
            Test.AddError(TEXT("Unable to store photograph ")+CurrentStill);
        ++StillCount;
        CurrentStill.Reset();
    }
    if(bFilm)
    {
        if(!Record.In && !Record.Begin(Encoder,Dir/(Active().Name+TEXT(".mp4")),W,H))
        {Test.AddError(TEXT("Encoder start failed"));return;}
        if(!Record.Push(Image))Test.AddError(TEXT("Encoder pipe failed"));
    }
}

void FFieldworkCamera::Air(FVector Local,double Speed,double Yaw,double Bank,double Turn,double Pitch,bool Chase)
{
    const FVector Location=Apron.TransformPosition(Local*100.);
    const FVector Up=SurveySystem::LocalCm(P->BodyFrame,Location,World).GetSafeNormal();
    const FVector Heading=Apron.TransformVectorNoScale(FRotator(0.,Yaw,0.).Vector());
    const FQuat Q=FRotationMatrix::MakeFromZX(Up,Heading).ToQuat()*FRotator(0.,0.,Bank).Quaternion();
    P->bFlying=true;
    P->SetActorLocationAndRotation(Location,Q);
    Ship->SetActorLocationAndRotation(Location,Q);
    if(!Ship->Hardware.PilotAboard())Ship->SetPilotAboard(true);
    Ship->Hardware.Restore(0.,0.,false,false);
    Ship->Hardware.SetPower(.59,0.,P->WeatherAt(P->BodyFrame,Location).PressurePa);
    P->Crew.Hatch=0.;Ship->SetHatch(0.);
    P->SystemFlight.VelocityMS=Q.GetForwardVector()*Speed;
    P->PilotLog.bChase=Chase;
    P->PilotLog.Throttle=.59;
    P->FreeLook=FVector2D(Turn,Pitch);
    P->UpdatePilotView(Frame==0?5.:1./24.);
    Camera->SetActorLocationAndRotation(P->Camera->GetComponentLocation(),P->Camera->GetComponentQuat());
    Lens->SetFieldOfView(P->Camera->FieldOfView);
}

void FFieldworkCamera::ResetExperiment()
{
    View->EngineShowFlags=OriginalFlags;
    if(bPass)if(auto* C=IConsoleManager::Get().FindConsoleVariable(TEXT("r.Tonemapper.Sharpen")))C->Set(Sharpen,ECVF_SetByCode);
    for(auto& Pair:SavedSurfaces)
        for(int32 I=0;I<Pair.Value.Num();++I)Pair.Key->SetMaterial(I,Pair.Value[I]);
    SavedSurfaces.Reset();
    for(auto& Pair:LampColors)Pair.Key->SetLightColor(Pair.Value);
    LampColors.Reset();
    Star->Planetshine->SetVisibility(true);
}

void FFieldworkCamera::Experiment(const FString& Pass)
{
    auto& Flags=View->EngineShowFlags;
    if(Pass==TEXT("Light"))Flags.SetLightingOnlyOverride(true);
    else if(Pass==TEXT("Mirror"))Flags.SetReflectionOverride(true);
    else if(Pass==TEXT("NoSpecular"))Flags.SetSpecular(false);
    else if(Pass==TEXT("NoSky"))Flags.SetSkyLighting(false);
    else if(Pass==TEXT("NoDirect"))Flags.SetDirectLighting(false);
    else if(Pass==TEXT("NoBounce"))Star->Planetshine->SetVisibility(false);
    else if(Pass==TEXT("NoBloom"))Flags.SetBloom(false);
    else if(Pass==TEXT("NoSharpen"))
    {
        if(auto* C=IConsoleManager::Get().FindConsoleVariable(TEXT("r.Tonemapper.Sharpen")))C->Set(0.f,ECVF_SetByCode);
    }
    else if(Pass==TEXT("NoGrade"))Flags.SetColorGrading(false);
    else if(Pass==TEXT("NoLocal"))Flags.SetLocalExposure(false);
    else if(Pass==TEXT("Unlit"))Flags.SetLighting(false);
    else if(Pass==TEXT("EVminus1"))Lens->PostProcessSettings.AutoExposureBias-=1.f;
    else if(Pass==TEXT("Daylight"))Lens->PostProcessSettings.WhiteTemp=6500.f;
    else if(Pass==TEXT("Filter"))
    {
        if(LampColors.IsEmpty())
        {
            TInlineComponentArray<USpotLightComponent*> Lamps(P->Exchange.Get());
            for(auto* Lamp:Lamps)
            {
                LampColors.Add(Lamp,Lamp->GetLightColor());
                Lamp->SetLightColor(FLinearColor(1.f,.44f,.14f));
            }
        }
    }
    else if(Pass==TEXT("Slot"))
    {
        if(SavedSurfaces.IsEmpty())
        {
            UMaterialInterface* Neutral=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Survey/SettlementArt/Finishes/MI_BrushedNickel.MI_BrushedNickel"));
            TInlineComponentArray<UStaticMeshComponent*> Meshes(P->Exchange.Get());
            for(auto* C:Meshes)if(C->GetNumMaterials()>0 && C->GetMaterial(0) && C->GetMaterial(0)->GetName()==TEXT("M_Alloy") && Neutral)
            {
                SavedSurfaces.Add(C,C->GetMaterials());
                C->SetMaterial(0,Neutral);
            }
        }
    }
    else if(!Pass.IsEmpty() && Pass!=TEXT("Final"))
    {
        const FString Path=FString::Printf(TEXT("/Engine/BufferVisualization/%s.%s"),*Pass,*Pass);
        UMaterialInterface* M=LoadObject<UMaterialInterface>(nullptr,*Path);
        if(M)
        {
            Flags.SetColorGrading(false);
            Flags.SetLocalExposure(false);
            Flags.SetBloom(false);
            Lens->PostProcessSettings.WhiteTemp=6500.f;
            Lens->PostProcessSettings.AutoExposureBias=0.f;
            Lens->AddOrUpdateBlendable(M);
        }
        else if(Frame==0)Test.AddError(TEXT("Missing pass ")+Path);
    }
}

void FFieldworkCamera::Sample(double T)
{
    const FVector Eye=Camera->GetActorLocation(),Centre=Ship->GetActorLocation();
    const FRotator Rotation=Camera->GetActorRotation();
    const FVector Sun=-Star->Sunlight->GetForwardVector();
    const auto AirData=P->WeatherAt(P->BodyFrame,Eye);
    const auto& S=Lens->PostProcessSettings;
    const auto& H=Ship->Hardware;
    Views+=FString::Printf(TEXT("%d,%s,%.6f,%.5f,%.5f,%.5f,%.6f,%.6f,%.6f,%.3f,%.6f,%d,%.6f,%.6f,%.6f,%.6f,%.4f,%.4f,%.4f,%.4f,%.1f,%.3f,%.5f,%.4f,%.5f,%.5f,%.5f,%.5f,%.5f,%.5f,%.5f,%.6f,%.6f,%.6f,%.6f,%.6f,%d,%.5f\n"),
        Active().Route,*Active().Name,T,Eye.X,Eye.Y,Eye.Z,Rotation.Pitch,Rotation.Yaw,Rotation.Roll,
        Lens->FieldOfView,Scene->Seconds,int32(P->BodyFrame),Sun.X,Sun.Y,Sun.Z,Star->VisibleSun,
        Star->Sunlight->Intensity,Sky->Intensity,Star->Planetshine->Intensity,S.AutoExposureBias,S.WhiteTemp,S.BloomIntensity,
        AirData.PressurePa,AirData.AirK,AirData.DustDepth,AirData.Wind.X,AirData.Wind.Y,AirData.Wind.Z,
        Centre.X,Centre.Y,Centre.Z,H.Gear,H.Stair,P->Crew.Hatch,H.Exhaust,H.LiftExhaust,P->Suit->GetPredictedLODLevel(),PressureTravel*1000.);
    if(Index==0 || Index==(bTime?Timings:Active().Frames)/2 || Index==(bTime?Timings:Active().Frames)-1)
        for(auto Weak:InspectionMaps)if(auto* Tex=Weak.Get())
            Trace+=FString::Printf(TEXT("%s,%.5f,%s,%d,%d\n"),*Active().Name,T,*Tex->GetName(),Tex->GetNumResidentMips(),Tex->GetNumMips());
}

void FFieldworkCamera::End()
{
    if(ShotHandle.IsValid())UGameViewportClient::OnScreenshotCaptured().Remove(ShotHandle);
    ResetExperiment();
    Save(TEXT("poses.csv"),Views);Save(TEXT("mips.csv"),Trace);
    if(bTime)Save(TEXT("frames.csv"),Data);
    if(!bTime)Test.TestEqual(TEXT("One still per camera path"),StillCount,Marks.Num());
    for(auto Weak:Exhibits)if(auto* C=Weak.Get())C->DestroyComponent();
    if(Equipment)Equipment->Destroy();
    Switch(ESurveyBody::Meridian);
    Port->RestoreService(true,0.);
    Ship->SetActorTransform(Parked);
    Ship->SetPilotAboard(false);Ship->Hardware.SetPower(0.,0.);Ship->Hardware.Restore(1.,1.,true,false);
    P->Crew.Hatch=0.;Ship->SetHatch(0.);
    P->SetActorTransform(Home);P->SetActorHiddenInGame(false);
    P->SetActorTickEnabled(true);Ship->SetActorTickEnabled(true);Star->SetActorTickEnabled(true);
    if(PC->GetHUD())PC->GetHUD()->bShowHUD=WasHUD;
    PC->SetViewTarget(P);Camera->Destroy();
}

bool FFieldworkCamera::Update()
{
    if(bWaiting)
    {
        if(FPlatformTime::Seconds()-LastTime>12.)
        {
            Test.AddError(TEXT("Viewport capture timed out at ")+Active().Name);
            End();return true;
        }
        return false;
    }
    const double Now=FPlatformTime::Seconds();
    if(Frame>0 && bTime)
    {
        FRHIMemoryStats Memory;
        RHIGetMemoryStats(Memory);
        FTextureMemoryStats Texture;
        RHIGetTextureMemoryStats(Texture);
        const int32 Ordinal=Frame-1-Preroll;
        Data+=FString::Printf(TEXT("%d,%s,%s,%d,%.4f,%.3f,%.3f,%.3f,%.3f,%d,%d,%d\n"),
            Active().Route,*Active().Name,Ordinal<0?TEXT("cut"):TEXT("move"),Ordinal,(Now-LastTime)*1000.,
            Memory.UsedLocal/1048576.,Memory.BudgetLocal/1048576.,Texture.StreamingMemorySize/1048576.,Texture.NonStreamingMemorySize/1048576.,
            IStreamingManager::Get().GetNumWantingResources(),GNumDrawCallsRHI[0],GNumPrimitivesDrawnRHI[0]);
    }
    if(Frame>0 && Frame>=Preroll+(bTime?Timings:bFilm?(Active().Frames|1):1))
    {
        if(bFilm)
        {
            Test.TestEqual(TEXT("Frame count for ")+Active().Name,Record.Count,Active().Frames|1);
            Test.TestTrue(TEXT("Encoder for ")+Active().Name,Record.Finish());
        }
        ResetExperiment();
        ++Shot; Frame=0;
        if(Shot==Marks.Num()){End();return true;}
    }
    LastTime=FPlatformTime::Seconds();
    if(!Frame)
    {
        UE_LOG(LogTemp,Display,TEXT("ArtRec %d/%d %s"),Shot+1,Marks.Num(),*Active().Name);
        if(Equipment){Equipment->SetActorHiddenInGame(true);Equipment->SetActorEnableCollision(false);}
        Preroll=bQuick?8:bPass?25:bTime?48:40;
        PC->PlayerCameraManager->SetGameCameraCutThisFrame();
        P->SetActorHiddenInGame(true);
        P->Suit->ResetContacts();
        if(Active().Route!=11 && Active().Route!=12 && Active().Route!=13)Switch(ESurveyBody::Meridian);
        Ship->SetActorTransform(Parked);Ship->SetPilotAboard(false);
        Ship->SetChaseView(false);
        P->Crew.Hatch=0.;Ship->SetHatch(0.);
        Ship->Hardware.SetPower(0.,0.);Ship->Hardware.Restore(1.,1.,true,false);
        Epoch=0.;PressureTravel=0.;
        StageFleet(Active().Route==7);
    }
    Scene->Seconds=Epoch;
    Index=FMath::Max(0,Frame-Preroll);
    const int32 Duration=bTime?Timings:bFilm?(Active().Frames|1):1;
    const double T=Duration>1?double(Index)/(Duration-1):.5;
    Ship->Hardware.Advance(1./24.);
    Active().Pose(T);
    const FVector Eye=Camera->GetActorLocation();
    Star->IlluminateAt(Eye);
    if(!P->bFlying)P->Camera->SetWorldLocationAndRotation(Eye,Camera->GetActorQuat());
    if(!Frame){P->NextWeatherDisplay=0.;P->TickWeather(0.);}
    P->UpdateDustView();P->UpdateSurveyLamp();
    Lens->PostProcessSettings=P->Camera->PostProcessSettings;
    if(bPass)Experiment(Active().Pass);
    if(!Frame)
    {
        Sky->SetWorldLocation(Eye+SurveySystem::LocalCm(P->BodyFrame,Eye,World).GetSafeNormal()*420.);
        Sky->RecaptureSky();
    }
    if(Frame>=Preroll)
    {
        Sample(T);
        if(!bTime)
        {
            bWaiting=true;
            if(Index==Duration/2)CurrentStill=Active().Name+TEXT(".jpg");
            FScreenshotRequest::RequestScreenshot(false);
        }
    }
    ++Frame;
    return false;
}


void FFieldworkCamera::StageFleet(bool ActiveNow)
{
    const FVector Tern(-18.,-9.,2.11),Wisp(39.,8.,1.15),Bale(-32.,-35.,34.60);
    if(ActiveNow && Exhibits.IsEmpty())
    {
        auto Part=[this](FString Family,FString Piece,FVector At)
        {
            if(auto* Mesh=SurveyArt::Attach(*Port,*(TEXT("Fleet/")+Family),*(Family+TEXT("_")+Piece),At*100.))
                Exhibits.Add(Mesh);
            else Test.AddError(TEXT("Fleet piece missing ")+Family+Piece);
        };
        Part(TEXT("Tern"),TEXT("Hull"),Tern);
        Part(TEXT("Tern"),TEXT("Cockpit"),Tern);
        Part(TEXT("Tern"),TEXT("Canopy"),Tern+FVector(.25,0.,.70));
        Part(TEXT("Tern"),TEXT("GearNose"),Tern+FVector(4.86,0.,-.2));
        for(const double S:{-1.,1.})
        {
            const FString Side=S<0.?TEXT("Port"):TEXT("Starboard");
            Part(TEXT("Tern"),TEXT("Gear")+Side,Tern+FVector(-2.01,S*1.9733,-.24));
            Part(TEXT("Tern"),TEXT("Elevon")+Side,Tern+FVector(-2.38,S*3.15,.14));
            Part(TEXT("Tern"),TEXT("Bay")+Side,Tern+FVector(-.21,S*.77,-.39));
        }
        Part(TEXT("Wisp"),TEXT("Hull"),Wisp);
        Part(TEXT("Bale"),TEXT("Hull"),Bale);
    }
    for(auto Weak:Exhibits)if(auto* C=Weak.Get())C->SetVisibility(ActiveNow);
}

void FFieldworkCamera::Plan()
{
    auto Wing=[this](double T){Air({11850.+180.*T,-1250.,1475.},90.,0.,0.,-12.+24.*T,-12.,true);};
    auto City=[this](double T){Look(Apron,{9700.+2400.*T,-4400.+800.*T,3340.-520.*T},{15100.,0.,40.},78.);};
    auto Stand=[this](double T){Look(Parked,{13.8-2.8*T,-10.-2.*T,-.45},{0.,0.,-.13},79.);};
    auto Seat=[this](double T){Air({13550.+210.*T,-1600.,945.},105.,0.,0.,-21.+42.*T,-15.,false);};
    auto Desk=[this](double T){Look(P->Exchange->GetActorTransform(),{2.19-1.34*T,-3.84,1.67},{.35,2.18,1.38},64.);};
    auto East=[this](double T)
    {
        for(auto D:P->FieldDistricts)if(D->Planet()==ESurveyBody::Ferrum)
        {
            Switch(ESurveyBody::Ferrum);
            Look(D->GetActorTransform(),{174.87-1.24*T,21.,1.66},{173.,26.,1.13},62.,true);
        }
    };
    if(bPass)
    {
        for(const TCHAR* Pass:{TEXT("Final"),TEXT("BaseColor"),TEXT("WorldNormal"),TEXT("Roughness"),TEXT("Metallic"),TEXT("Light"),TEXT("Mirror"),TEXT("NoSpecular"),TEXT("NoSky"),TEXT("NoDirect"),TEXT("NoBounce"),TEXT("EVminus1"),TEXT("NoBloom")})
        {
            Add(1,TEXT("wing"),Wing,1,Pass);
            Add(2,TEXT("city"),City,1,Pass);
            Add(3,TEXT("stand"),Stand,1,Pass);
            Add(6,TEXT("seat"),Seat,1,Pass);
            Add(9,TEXT("desk"),Desk,1,Pass);
        }
        for(const TCHAR* Pass:{TEXT("NoGrade"),TEXT("NoLocal"),TEXT("Unlit"),TEXT("NoSharpen")})
        {
            Add(1,TEXT("wing"),Wing,1,Pass);
            Add(9,TEXT("desk"),Desk,1,Pass);
        }
        for(const TCHAR* Pass:{TEXT("Filter"),TEXT("Slot"),TEXT("Daylight")})Add(9,TEXT("desk"),Desk,1,Pass);
        for(const TCHAR* Pass:{TEXT("Final"),TEXT("BaseColor"),TEXT("WorldNormal"),TEXT("SceneDepth"),TEXT("NoDirect")})
            Add(11,TEXT("east"),East,1,Pass);
        Marks.StableSort([](const auto& A,const auto& B){return A.Route<B.Route;});
        return;
    }
    Add(1,TEXT("wing"),Wing,65);
    Add(1,TEXT("below"),[this](double T){Air({13350.+180.*T,-1800.,816.},90.,0.,0.,21.-42.*T,35.,true);},49);
    for(int I=0;I<3;++I)
        Add(1,I==0?TEXT("open"):I==1?TEXT("bay"):TEXT("orbit"),[this,I](double T){
            const FVector At=I==0?FVector(7.75,0.,2.53):I==1?FVector(-37.,-42.,2.53):FVector(0.,0.,350000.);
            Ship->SetActorLocation(Apron.TransformPosition(At*100.));
            Ship->Hardware.Restore(0.,0.,false,I==2);
            Look(Ship->GetActorTransform(),{2.-3.*T,-9.,4.1},{-1.2,-4.7,1.6},62.);
        });
    Add(1,TEXT("bank"),[this](double T){Air({12500.+180.*T,-950.,1360.},90.,0.,22.*FMath::Sin(2.*PI*T),0.,0.,true);},73);
    Add(1,TEXT("reciprocal"),[this](double T){Air({15100.-200.*T,-200.,1240.},100.,180.,0.,14.-28.*T,-17.,true);},49);
    Add(2,TEXT("core"),City,73);
    Add(2,TEXT("plan"),[this](double T){Look(Apron,{13900.,-2550.+500.*T,8680.},{14500.,0.,50.},85.);});
    Add(2,TEXT("west"),[this](double T){Look(Apron,{15700.-2900.*T,1400.,1240.-440.*T},{9150.,-550.,70.},80.);},73);
    Add(2,TEXT("roof"),[this](double T){Look(Apron,{13600.+1100.*T,-820.,595.},{15100.,450.,105.},76.);});
    Add(3,TEXT("eye"),Stand);
    Add(3,TEXT("stand"),[this](double T){Look(Apron,{89.,-86.+61.*T,99.},{-6.,0.,.3},83.);});
    Add(3,TEXT("cart"),[this](double T){Look(Apron,{-15.+7.*T,15.,2.04},{-8.,22.,1.75},75.);});
    Add(3,TEXT("handoff"),[this](double T){Look(Apron,{18.4-2.*T,-12.,1.79},{14.,-9.,1.01},68.);});
    Add(3,TEXT("return"),[this](double T){Look(Apron,{-47.,-22.+18.*T,2.03},{7.75,1.,2.6},65.);});
    Add(3,TEXT("round"),[this](double T){
        // Follow the pedestrian space between the port courier's wing and the sample trolley.
        const double A=2.*PI*T-.76;
        const double Aisle=FMath::SmoothStep(.40,.96,-FMath::Sin(A));
        Look(Parked,{17.6*FMath::Cos(A),(17.6-6.6*Aisle)*FMath::Sin(A),-.45},{.4,0.,.05},85.+14.*Aisle);
    },145);
    Add(3,TEXT("service"),[this](double T){Look(Apron,{-25.-13.*T,-15.-7.*T,2.06},{-65.,-42.,5.2},75.);});
    Add(4,TEXT("latch"),[this](double T){
        P->Crew.Hatch=1.-FMath::Abs(2.*T-1.);Ship->SetHatch(P->Crew.Hatch);
        Look(Parked,{3.54,4.08,-.27},{.91,1.45,.24},66.);
    },81);
    Add(4,TEXT("stairs"),[this](double T){
        Ship->SetHatch(1.);P->Crew.Hatch=1.;
        Look(Parked,{.89,5.55-5.05*T,-.45+2.01*FMath::SmoothStep(.18,.83,T)},{.84,-1.4,1.14},86.);
    },73);
    Add(4,TEXT("landings"),[this](double T){Look(Parked,{3.2,6.-3.*T,-1.53},{.84,3.65,-1.62},64.);});
    for(int I=0;I<2;++I)Add(5,I?TEXT("descent"):TEXT("departure"),[this,I](double T)
    {
        const double U=I?1.-T:T,H=9.*U*U;
        Ship->SetActorLocation(Parked.TransformPosition({0.,0.,100.*H}));
        if(!Ship->Hardware.PilotAboard())Ship->SetPilotAboard(true);
        Ship->Hardware.Restore(1.-FMath::SmoothStep(.42,.93,U),1.-FMath::SmoothStep(0.,.42,U),U<.6,false);
        Ship->Hardware.SetPower(.05+.85*U,.8*FMath::SmoothStep(0.,.3,U),101000.);
        Look(Parked,{I?14.:-14.,I?-7.5:6.3,-.54+H*.64},{-.6,0.,H-.81},76.);
    },81);
    Add(5,TEXT("engine"),[this](double T){Look(Parked,{-11.,-4.+3.*T,1.8},{-6.65,0.,.69},55.);});
    Add(6,TEXT("seat"),Seat,61);
    Add(6,TEXT("sunward"),[this](double T){Air({14550.-210.*T,-1400.,980.},105.,180.,0.,21.-42.*T,-10.,false);},61);
    Add(6,TEXT("cargo"),[this](double T){Look(Parked,{1.31-T,.92,1.0},{.66,-.99,.82},76.);});
    Add(6,TEXT("column"),[this](double T){
        Ship->SetPilotControls(T,.45*FMath::Sin(2.*PI*T),T-.5,T-.5,1./24.);
        Look(Parked,{4.09,-.37+.21*T,1.21},{4.46,0.,.98},57.);
    });
    Add(6,TEXT("pedals"),[this](double T){Look(Parked,{3.97,-.17+.3*T,1.09},{4.66,0.,.38},83.);});
    const FVector Fleet[]={{-18.,-9.,2.11},{39.,8.,1.15},{-32.,-35.,34.60}};
    const TCHAR* Labels[]={TEXT("tern"),TEXT("wisp"),TEXT("bale")};
    for(int I=0;I<3;++I)Add(7,Labels[I],[this,Centre=Fleet[I]](double T)
    {
        Look(Apron,Centre+FVector(14.+3.*T,-18.+3.*T,7.8),Centre,65.);
    });
    auto Train=[this](double Fraction,bool CityBound){
        Port->RestoreService(CityBound,Fraction);
        Look(Port->CarFrame(),{2.60,0.,3.04},{3.79,4.,2.66},83.);
    };
    Add(8,TEXT("platform"),[this](double T){auto R=ASurveyPort::RailPoint(0);Look(Apron,R+FVector(-6.+6.*T,5.2,1.75),R+FVector(4.,0.,2.84),76.);});
    Add(8,TEXT("threshold"),[this](double T){
        Port->RestoreService(true,1.);
        const auto Site=Port->CarFrame();
        Look(Site,{3.-4.*T,3.39,3.42},{0.,1.31,2.21},84.);
    });
    Add(8,TEXT("depart"),[Train](double T){Train(.002+.012*T,true);});
    Add(8,TEXT("viaduct"),[Train](double T){Train(.63+.018*T,true);});
    Add(8,TEXT("arrival"),[Train](double T){Train(.983+.016*T,true);});
    Add(8,TEXT("inbound"),[Train](double T){Train(.138+.022*T,false);});
    Add(8,TEXT("car"),[this](double T){Port->RestoreService(true,.853+.008*T);Look(Port->CarFrame(),{3.74-1.5*T,-.34,3.1},{-4.1,.32,2.58},81.);});
    Add(9,TEXT("entry"),[this](double T){Look(P->Exchange->GetActorTransform(),{.1,-9.4+5.4*T,1.7},{.34,2.37,1.39},79.);},73);
    Add(9,TEXT("desk"),Desk);
    Add(9,TEXT("side"),[this](double T){Look(P->Exchange->GetActorTransform(),{-3.7+1.2*T,-.4,1.6},{.54,1.81,1.21},69.);});
    Add(9,TEXT("dial"),[this](double T){Look(P->Exchange->GetActorTransform(),{1.96-.74*T,.23,1.65},{1.39,1.69,1.37},53.);});
    TActorIterator<AQuarryBasaltOutcrop> Rocks(World);
    if(Test.TestTrue(TEXT("Quarry installed"),bool(Rocks)))
    {
        FTransform Site=Rocks->GetActorTransform();
        Add(10,TEXT("columns"),[this,Site](double T){Look(Site,{-4.33,-2.1+1.06*T,1.32},{-.29,.03,1.18},61.);});
        Add(10,TEXT("reverse"),[this,Site](double T){Look(Site,{3.6,2.4-T,2.07},{.12,.05,1.1},61.);});
        Add(10,TEXT("bore"),[this,Site](double T){Look(Site,{.09+.114*T,-.311,2.13},{.312,-.094,1.10},53.);});
    }

    auto Field=[this](ESurveyBody Body,FVector From,FVector To,FVector At,double Fov,bool Dust=false)
    {
        return [=,this](double T)
        {
            Switch(Body);
            for(auto D:P->FieldDistricts)if(D->Planet()==Body)
            {
                if(Dust && Frame==0)
                {
                    P->MineDust.Reset();
                    for(int I=0;I<230;++I)P->MineDust.Step(.1,.1*I,0.);
                    D->DisplayDust(P->MineDust);
                }
                Look(D->GetActorTransform(),FMath::Lerp(From,To,T),At,Fov,true);
            }
        };
    };
    constexpr auto Iron=ESurveyBody::Ferrum,Ice=ESurveyBody::Rime,Lava=ESurveyBody::Cinder;
    Add(11,TEXT("west"),Field(Iron,{148.,19.,1.83},{153.,20.,1.83},{152.,26.6,1.33},66.));
    Add(11,TEXT("east"),East,49);
    Add(11,TEXT("haul"),Field(Iron,{127.,-6.,8.8},{133.,1.,5.5},{121.,12.,1.1},81.));
    Add(11,TEXT("shelter"),Field(Iron,{86.,10.,1.72},{92.,1.8,1.72},{109.,2.,1.62},78.,true),73);
    Add(12,TEXT("settlement"),Field(Ice,{-36.,-23.,45.},{18.,-13.,14.},{58.,3.,3.},74.),73);
    Add(12,TEXT("frost"),Field(Ice,{150.2,19.,1.76},{152.,24.12,1.7},{152.,26.6,.77},69.),65);
    Add(12,TEXT("sediment"),Field(Ice,{169.9,20.,1.75},{168.,24.2,1.73},{168.,26.6,.83},64.),65);
    Add(12,TEXT("coldstore"),Field(Ice,{50.,4.8,1.91},{55.,2.5,1.91},{62.67,-2.47,2.32},78.));
    Add(12,TEXT("operator"),Field(Ice,{63.6,-.84,1.69},{65.7,-.45,1.7},{67.39,0.,1.59},59.));
    Add(13,TEXT("overlap"),Field(Lava,{157.,20.,1.74},{162.,21.,1.74},{160.,26.6,.88},66.),65);
    Add(13,TEXT("strength"),Field(Lava,{162.3,22.3,1.86},{160.4,24.,1.81},{161.,26.2,.3},57.));
    Add(13,TEXT("refinery"),Field(Lava,{34.,-29.,17.},{43.,-23.,12.},{74.,7.,3.33},75.));
    auto Yard=[this](ESurveyBody Body)
    {
        Switch(Body);
        for(auto D:P->FieldDistricts)if(D->Planet()==Body)
        {
            auto FrameAt=FTransform(D->GetActorQuat(),D->PadPoint()+D->GetActorTransform().TransformVectorNoScale(FVector(400.,-1850.,0.)));
            if(!Equipment)Equipment=World->SpawnActor<APortFlightOperations>(FrameAt.GetLocation(),FrameAt.Rotator());
            if(Frame==0)
            {
                Equipment->SetActorHiddenInGame(false);
                Equipment->SetApron(FrameAt,Body,0);
            }
            return FrameAt;
        }
        Test.AddError(TEXT("Missing field base"));
        return FTransform::Identity;
    };
    Add(12,TEXT("carrier"),[this,Yard](double T){
        auto Site=Yard(ESurveyBody::Rime);
        Look(Site,{43.2-T,11.8,1.58},{40.9,12.95,.73},64.,true);
    });
    Add(13,TEXT("skip"),[this,Yard](double T){
        auto Site=Yard(ESurveyBody::Cinder);
        Look(Site,{48.-3.*T,14.85,1.29},{44.,18.,.78},66.,true);
    });
    for(int I=0;I<3;++I)Add(13,I==0?TEXT("insert"):I==1?TEXT("west"):TEXT("east"),[this,Yard,I](double T)
    {
        auto Site=Yard(ESurveyBody::Cinder);
        FPortFlightLog Duty;
        Duty.Start(EPortContract::ShelfSurvey,ESurveyBody::Cinder,false);
        for(int J=0;J<105 && Duty.Leg<I;++J)Duty.AdvanceField(.1,true,true,0);
        const double Seconds=4.45*FMath::SmoothStep(.07,.85,T);
        for(double S=0.;S<Seconds;S+=.1)Duty.AdvanceField(FMath::Min(.1,Seconds-S),true,true,0);
        Equipment->PoseFieldInstruments(Duty);
        PressureTravel=Duty.Samples.PenetrationM;
        auto Pt=PortFlight::GateM(EPortContract::ShelfSurvey,I,1)+FVector(1.27,-1.1,0.);
        Pt.Z=Equipment->GroundZ(Pt.X,Pt.Y);
        Look(Site,Pt+FVector(.95-.6*T,-1.4+.65*T,.52-.29*T),Pt+FVector(0.,0.,.19-.12*T),60.);
    },73);
    auto Dock=[this](FVector From,FVector To,FVector At,double Fov,bool Dark=false)
    {
        return [=,this](double T){
            Epoch=Dark?3454.77:200.;
            Scene->Seconds=Epoch;
            P->Station.Access=EStationAccess::Interior;
            P->Station.PhaseRad=SurveyOrbit::StepPhase(.18,Epoch);
            P->Station.WalkerM=FMath::Lerp(From,To,T);
            P->Station.RelativeMS=FVector::ZeroVector;
            P->Station.ShipM=FVector::ZeroVector;
            P->ApplyStationPose();
            Look(P->StationActor->GetActorTransform(),P->Station.WalkerM,At,Fov);
        };
    };
    auto Approach=[this](double T)
    {
        P->bFlying=true;
        P->Station.Access=EStationAccess::Approach;
        P->Station.ShipM=FVector(-88.+78.*T,1.2*(1.-T),.48*(1.-T));
        P->Station.PhaseRad=.18;
        P->Station.ViewYaw=P->Station.ViewPitch=0.;
        P->Station.RelativeMS=FVector(1.,0.,0.);
        P->ApplyStationPose();
        P->PilotLog.bChase=false;
        P->FreeLook=FVector2D::ZeroVector;
        P->UpdatePilotView(1./24.);
        Camera->SetActorLocationAndRotation(P->Camera->GetComponentLocation(),P->Camera->GetComponentQuat());
        Lens->SetFieldOfView(P->Camera->FieldOfView);
    };
    Add(14,TEXT("sun"),Dock({-63.,-74.,29.},{-33.,-49.,21.},{3.,-1.,.36},68.),73);
    Add(14,TEXT("umbra"),Dock({-63.,-74.,29.},{-33.,-49.,21.},{3.,-1.,.36},68.,true),73);
    Add(14,TEXT("arrays"),Dock({-17.,-9.,4.},{-12.,-6.,4.8},{-8.09,-19.1,1.73},78.));
    Add(14,TEXT("approach"),Approach,97);
    Add(15,TEXT("lock"),Dock({7.,-.21,-.11},{16.,-.16,-.11},{19.81,1.13,-.41},76.),81);
    Add(15,TEXT("well"),Dock({19.9,1.43,-.16},{20.4,6.5,-.16},{21.89,9.31,-.18},78.),65);
    Add(15,TEXT("archive"),Dock({21.4,8.87,-.32},{20.35,9.92,-.32},{19.9,11.49,-.33},68.));
    Add(15,TEXT("night"),Dock({16.,-.16,-.11},{7.,-.21,-.11},{2.,.25,-.48},76.,true),81);
    Add(16,TEXT("receive"),Dock({21.04,9.95,-.25},{21.24,10.25,-.25},{22.43,10.50,-.54},53.),73);
    for(int I=0;I<3;++I)
        Add(16,I==0?TEXT("turn"):I==1?TEXT("boots"):TEXT("walk"),[this,I](double T)
        {
            const FVector Foot(-4.+(I?3.5*T:0.),3.5,.33);
            const FVector Glass=Foot+(I==1?FVector(.67,-1.5,.47):I==2?FVector(1.8,2.5,1.38):FVector(1.6,-.57,1.48));
            Look(Apron,Glass,Foot+FVector(0.,0.,I==1?.32:I==2?.94:1.46),I==2?72.:55.);
            P->SetActorHiddenInGame(false);
            FCrewPose Pose;
            Pose.Feet=Apron.TransformPosition(Foot*100.);
            Pose.Facing=Apron.GetRotation()*FRotator(0.,I?0.:64.*T-40.,0.).Quaternion();
            Pose.LookYaw=30.*FMath::Sin(2.*PI*T);
            Pose.Dt=1./24.;Pose.MetalDeck=true;
            if(I && Frame>Preroll)Pose.Velocity=Apron.GetUnitAxis(EAxis::X)*350.*24./((bTime?Timings:Active().Frames)-1.);
            Pose.DesiredVelocity=Pose.Velocity;
            Pose.SuitControl=!I;
            Pose.Reach=I?0.:FMath::Square(FMath::Sin(PI*T));
            P->Suit->Pose(Pose);
        },73);
    for(int I=0;I<2;++I)Add(17,I?TEXT("in"):TEXT("out"),[this,I](double T)
    {
        const double H=3.5*FMath::Exp((I?1.-T:T)*FMath::Loge(100000.));
        const double Angle=FMath::Lerp(.06,1.04,FMath::SmoothStep(150.,108000.,H));
        const FVector Here(0.,-65.,H);
        Look(Apron,Here,Here+FVector(FMath::Cos(Angle),0.,-FMath::Sin(Angle)),77.);
    },121);
    Add(18,TEXT("stand"),Stand);
    Add(18,TEXT("express"),[Train](double T){Train(.795+.021*T,true);});
    Add(18,TEXT("dust"),Field(Iron,{88.,8.,1.72},{106.,2.,1.72},{114.,2.,1.62},78.,true));
    Add(18,TEXT("capture"),Approach);
    Marks.StableSort([](const auto& A,const auto& B){return A.Route<B.Route;});
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFieldworkReview,"StarProject.Art.Fieldwork",
    EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)

bool FFieldworkReview::RunTest(const FString&)
{
    FString Folder;
    if(!FParse::Value(FCommandLine::Get(),TEXT("FieldDir="),Folder))return true;
    auto* View=GEngine->GameViewport.Get();
    auto* PC=View?View->GetWorld()->GetFirstPlayerController():nullptr;
    auto* Pawn=PC?Cast<ASurveyPawn>(PC->GetPawn()):nullptr;
    if(!TestNotNull(TEXT("Player available"),Pawn))return false;
    auto Rig=MakeShared<FFieldworkCamera>(*this,Pawn,FPaths::ConvertRelativePathToFull(Folder));
    if(!Rig->Start())return false;
    FAutomationTestFramework::Get().EnqueueLatentCommand(Rig);
    return true;
}
#endif
