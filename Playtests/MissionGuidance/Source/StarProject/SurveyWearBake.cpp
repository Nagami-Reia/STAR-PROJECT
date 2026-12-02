#if WITH_EDITOR
#include "AssetCompilingManager.h"
#include "Components/SkyLightComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "MaterialShaderPrecompileMode.h"
#include "RenderingThread.h"
#include "HAL/IConsoleManager.h"
#include "MeshDescription.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "StaticMeshAttributes.h"

static void PrepareSurveyStudio(UWorld* World)
{
    if (!World) return;
    World->SendAllEndOfFrameUpdates();
    UMaterialInterface::SubmitRemainingJobsForWorld(World,EMaterialShaderPrecompileMode::Synchronous);
    FAssetCompilingManager::Get().FinishAllCompilation();
    USkyLightComponent::UpdateSkyCaptureContents(World);
    FlushRenderingCommands();
}
static FAutoConsoleCommandWithWorld SurveyStudioCommand(
    TEXT("survey.PrepareStudio"),TEXT("Finish loading the studio scene for a render"),
    FConsoleCommandWithWorldDelegate::CreateStatic(&PrepareSurveyStudio));

// Apply Blender's metre-scale contact bake without replacing collision, slots, LODs or original UVs.
static void ApplySurveyWearBake(const TArray<FString>& Args)
{
    if (Args.Num() != 2) return;
    UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr,*Args[0]);
    TArray<uint8> Bytes;
    if (!Mesh || !FFileHelper::LoadFileToArray(Bytes,*Args[1]) || Bytes.IsEmpty() || Bytes.Num()%14) return;
    FAssetCompilingManager::Get().FinishAllCompilation();
    FMeshDescription* Description = Mesh->GetMeshDescription(0);
    if (!Description) return;
    TMap<FIntVector,FVector2f> Samples;
    for (int32 Offset=0; Offset<Bytes.Num(); Offset+=14)
    {
        int32 Pos[3];
        FMemory::Memcpy(Pos,Bytes.GetData()+Offset,sizeof(Pos));
        Samples.Add(FIntVector(Pos[0],Pos[1],Pos[2]),FVector2f(Bytes[Offset+12]/255.f,Bytes[Offset+13]/255.f));
    }
    FStaticMeshAttributes Attr(*Description);
    const auto Positions = Attr.GetVertexPositions();
    auto UV = Attr.GetVertexInstanceUVs();
    TMap<FVertexID,FVector2f> Mask;
    for (FVertexID Id : Description->Vertices().GetElementIDs())
    {
        const FVector3f P=Positions[Id]*10.f;
        const FIntVector Key(FMath::RoundToInt(P.X),FMath::RoundToInt(P.Y),FMath::RoundToInt(P.Z));
        const FVector2f* S=Samples.Find(Key);
        if (!S)
        {
            float Best=5.f;
            for(int32 X=-1;X<=1;++X) for(int32 Y=-1;Y<=1;++Y) for(int32 Z=-1;Z<=1;++Z)
            {
                const FIntVector N=Key+FIntVector(X,Y,Z);
                if(const auto* Candidate=Samples.Find(N))
                {
                    const float D=(P-FVector3f(N)).SizeSquared();
                    if(D<Best){ Best=D; S=Candidate; }
                }
            }
        }
        if (!S)
        {
            UE_LOG(LogTemp,Error,TEXT("Wear bake failed on %s at %s cm"),*Mesh->GetName(),*FVector(Positions[Id]).ToString());
            return;
        }
        Mask.Add(Id,*S);
    }
    Mesh->Modify();
    UV.SetNumChannels(FMath::Max(3,UV.GetNumChannels()));
    for (FVertexInstanceID Id : Description->VertexInstances().GetElementIDs())
        UV.Set(Id,2,Mask[Description->GetVertexInstanceVertex(Id)]);
    Mesh->CommitMeshDescription(0);
    Mesh->Build(false);
    FAssetCompilingManager::Get().FinishAllCompilation();
    Mesh->MarkPackageDirty();
    UE_LOG(LogTemp,Display,TEXT("Survey wear UVs applied: %s (%d vertices)"),*Mesh->GetName(),Mask.Num());
}
static FAutoConsoleCommand SurveyWearBakeCommand(
    TEXT("survey.ApplyWearBake"),TEXT("Apply a Blender mask to a survey mesh"),
    FConsoleCommandWithArgsDelegate::CreateStatic(&ApplySurveyWearBake));
#endif
