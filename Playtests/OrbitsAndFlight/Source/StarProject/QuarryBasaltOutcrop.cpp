#include "QuarryBasaltOutcrop.h"
#include "Components/SpotLightComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "HAL/FileManager.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "ProceduralMeshComponent.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
// The Blender exporter writes only local metre-space vertices and triangulated faces.
bool LoadOutcrop(const FString& Path, TArray<FVector>& Vertices, TArray<int32>& Indices)
{
    const int64 Bytes = IFileManager::Get().FileSize(*Path);
    FString Source;
    if (Bytes <= 0 || Bytes > 4 * 1024 * 1024 || !FFileHelper::LoadFileToString(Source, *Path))
        return false;

    TArray<FString> Lines, Fields;
    Source.ParseIntoArrayLines(Lines);
    for (FString& Line : Lines)
    {
        Line.TrimStartAndEndInline();
        if (Line.IsEmpty() || Line.StartsWith(TEXT("#"))) continue;
        Line.ParseIntoArrayWS(Fields);
        if (Fields.Num() != 4) return false;
        if (Fields[0] == TEXT("v"))
        {
            if (Vertices.Num() >= 16384) return false;
            FVector P;
            if (!LexTryParseString(P.X, *Fields[1]) || !LexTryParseString(P.Y, *Fields[2])
                || !LexTryParseString(P.Z, *Fields[3]) || P.ContainsNaN() || P.SizeSquared() > 625.)
                return false;
            // Reflect Blender's right-handed coordinates into Unreal's left-handed centimetres.
            Vertices.Emplace(P.X * 100., -P.Y * 100., P.Z * 100.);
        }
        else if (Fields[0] == TEXT("f"))
        {
            if (Indices.Num() >= 32768 * 3) return false;
            for (int32 Corner = 1; Corner <= 3; ++Corner)
            {
                int32 Index;
                if (!LexTryParseString(Index, *Fields[Corner]) || Index < 1 || Index > Vertices.Num())
                    return false;
                Indices.Add(Index - 1);
            }
        }
        else return false;
    }
    return !Indices.IsEmpty();
}
}

AQuarryBasaltOutcrop::AQuarryBasaltOutcrop()
{
    Rock = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("BasaltExposure"));
    SetRootComponent(Rock);
    Rock->SetCollisionProfileName(TEXT("BlockAll"));
    Rock->SetCollisionResponseToChannel(ECC_GameTraceChannel1, ECR_Block);
    Rock->SetCanEverAffectNavigation(false);
    auto* Surface = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("QuarryRockFace"));
    Surface->SetupAttachment(Rock);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Basalt(TEXT("/Game/Survey/Geology/Quarry04/QuarryBasalt"));
    Surface->SetStaticMesh(Basalt.Object);
    Surface->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Surface->SetCanEverAffectNavigation(false);
    // The co-registered OBJ owns survey traces and foot contact.
    Rock->SetVisibility(false, false);
    Rock->SetCastShadow(false);

    // The portable sampling lamp rakes across the western faces at walking height.
    const FVector Lamp(-365., -192., 214.);
    const FVector Beam = (FVector(-23., 8., 127.) - Lamp).GetSafeNormal();
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Alloy(TEXT("/Game/Survey/Port/M_Alloy"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Lens(TEXT("/Game/Survey/Port/M_IceLight"));
    auto Fixture = [&](FName Name, FVector Centre, FVector Size, FRotator Rotation, UMaterialInterface* Material)
    {
        auto* Part = CreateDefaultSubobject<UStaticMeshComponent>(Name);
        Part->SetupAttachment(Rock);
        Part->SetStaticMesh(Cube.Object);
        Part->SetMaterial(0, Material);
        Part->SetRelativeTransform(FTransform(Rotation, Centre, Size * .01));
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->SetCanEverAffectNavigation(false);
        Part->SetCastShadow(false);
        Part->SetCullDistance(4000.f);
    };
    Fixture(TEXT("LampFoot"), FVector(Lamp.X, Lamp.Y, 5.), {36., 32., 6.}, FRotator::ZeroRotator, Alloy.Object);
    Fixture(TEXT("LampPost"), FVector(Lamp.X, Lamp.Y, 108.), {5., 5., 212.}, FRotator::ZeroRotator, Alloy.Object);
    Fixture(TEXT("LampBrace"), FVector(Lamp.X, Lamp.Y, 118.), {7., 7., 8.}, FRotator::ZeroRotator, Alloy.Object);
    Fixture(TEXT("LampHeel"), FVector(Lamp.X, Lamp.Y, 6.), {37., 34., 12.}, FRotator::ZeroRotator, Alloy.Object);
    Fixture(TEXT("LampHousing"), Lamp, {18., 26., 17.}, Beam.Rotation(), Alloy.Object);
    Fixture(TEXT("LampFace"), Lamp + Beam * 9.2, {1., 21., 12.}, Beam.Rotation(), Lens.Object);
    auto* Light = CreateDefaultSubobject<USpotLightComponent>(TEXT("SamplingLight"));
    Light->SetupAttachment(Rock);
    Light->SetRelativeLocationAndRotation(Lamp + Beam * 10., Beam.Rotation());
    Light->SetMobility(EComponentMobility::Movable);
    Light->SetIntensityUnits(ELightUnits::Lumens);
    Light->SetIntensity(82.f);
    Light->SetLightColor(FLinearColor(1.f, .842f, .68f));
    Light->SetInnerConeAngle(28.f);
    Light->SetOuterConeAngle(49.f);
    Light->SetAttenuationRadius(620.f);
    Light->SetSourceRadius(8.f);
    Light->SetVolumetricScatteringIntensity(0.f);
    Light->SetCastShadows(true);
    Light->SetMaxDrawDistance(4000.f);
    Light->MaxDistanceFadeRange = 1000.f;
    auto* Return = CreateDefaultSubobject<UPointLightComponent>(TEXT("BoreBounce"));
    Return->SetupAttachment(Rock);
    Return->SetMobility(EComponentMobility::Movable);
    Return->SetRelativeLocation(FVector(4.,-27.,215.));
    Return->SetIntensityUnits(ELightUnits::Lumens);
    Return->SetLightColor(FLinearColor(1.,.86,.69));
    Return->SetIntensity(14.f);
    Return->SetAttenuationRadius(208.f);
    Return->SetSourceRadius(19.f);
    Return->SetCastShadows(false);
    Return->SetSpecularScale(.31f);
    Return->SetMaxDrawDistance(1800.f);
    Return->MaxDistanceFadeRange=600.f;
}

bool AQuarryBasaltOutcrop::HasGeometry() const
{
    return Rock->GetNumSections() > 0;
}

void AQuarryBasaltOutcrop::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    SurveyGeologyMesh::LoadSection(*Rock, TEXT("QuarryBasalt.obj"), true);
}

void SurveyGeologyMesh::LoadSection(UProceduralMeshComponent& Mesh, const TCHAR* Filename, bool bCreateCollision)
{
    if (Mesh.GetNumSections() > 0) return;
    TArray<FVector> Source;
    TArray<int32> Faces;
    const FString Path = FPaths::ProjectContentDir() / TEXT("SurveyData") / Filename;
    if (!LoadOutcrop(Path, Source, Faces))
    {
        UE_LOG(LogTemp, Error, TEXT("Missing or invalid geology mesh: %s"), *Path);
        return;
    }

    // Split normals at the joints so the planar fracture faces stay sharp.
    TArray<FVector> Vertices, Normals;
    TArray<int32> Indices;
    Vertices.Reserve(Faces.Num());
    Normals.Reserve(Faces.Num());
    Indices.Reserve(Faces.Num());
    for (int32 I = 0; I < Faces.Num(); I += 3)
    {
        const FVector& A = Source[Faces[I]];
        const FVector& B = Source[Faces[I+1]];
        const FVector& C = Source[Faces[I+2]];
        const FVector Normal = FVector::CrossProduct(C-A, B-A).GetSafeNormal();
        if (Normal.IsNearlyZero()) continue;
        for (int32 Corner = 0; Corner < 3; ++Corner)
        {
            Indices.Add(Vertices.Add(Source[Faces[I+Corner]]));
            Normals.Add(Normal);
        }
    }
    if (!Indices.IsEmpty())
        Mesh.CreateMeshSection_LinearColor(0, Vertices, Indices, Normals, {}, {}, {}, bCreateCollision);
}
