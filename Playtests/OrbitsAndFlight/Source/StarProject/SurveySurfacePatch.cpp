#include "SurveyWorld.h"
#include "SurveyTerrain.h"
#include "ProceduralMeshComponent.h"

namespace
{
void BuildSurfaceTile(UProceduralMeshComponent& Mesh,ESurveyBody Body,const FIntVector& Key,UMaterialInterface* Ground)
{
    constexpr int32 Size=SurveyTerrain::DetailTileCells,Stride=Size+1,BorderStride=Size+3;
    const int32 X0=Key.Y*Size,Y0=Key.Z*Size;
    TArray<FVector> Samples;
    Samples.Reserve(BorderStride*BorderStride);
    for(int32 J=-1; J<=Size+1; ++J)
        for(int32 I=-1; I<=Size+1; ++I) Samples.Add(SurveyTerrain::DetailVertex(Body,Key.X,X0+I,Y0+J));
    auto At=[&](int32 I,int32 J)->const FVector& {return Samples[(J+1)*BorderStride+I+1];};
    const FVector Origin=At(Size/2,Size/2),OriginM=Origin*.01;
    const FVector PhaseM(FMath::Fmod(OriginM.X,1024.),FMath::Fmod(OriginM.Y,1024.),FMath::Fmod(OriginM.Z,1024.));
    const double DatumCm=SurveySystem::RadiusM(Body)*100.;
    TArray<FVector> Vertices,Normals;
    TArray<FLinearColor> Colors;
    TArray<FVector2D> XY,Z,RadialXY,RadialZ;
    TArray<int32> Indices;
    TBitArray<> NaturalGround;
    NaturalGround.Reserve(Stride*Stride);
    Vertices.Reserve(Stride*Stride); Normals.Reserve(Stride*Stride);
    for(int32 J=0; J<=Size; ++J)
        for(int32 I=0; I<=Size; ++I)
        {
            const FVector& P=At(I,J);
            const FVector Local=P-Origin,UV=Local*.01+PhaseM;
            const FVector Normal=FVector::CrossProduct(At(I+1,J)-At(I-1,J),At(I,J+1)-At(I,J-1)).GetSafeNormal();
            Vertices.Add(Local); Normals.Add(Normal); XY.Emplace(UV.X,UV.Y); Z.Emplace(UV.Z,0.);
            const FVector Radial=P.GetSafeNormal();
            RadialXY.Emplace(Radial.X,Radial.Y); RadialZ.Emplace(Radial.Z,1.);
            Colors.Add(SurveyTerrain::Albedo(Body,Radial,Normal,P.Size()-DatumCm));
            NaturalGround.Add(Body!=ESurveyBody::Meridian || !SurveyTerrain::IsGradedMeridianGround(P));
        }
    for(int32 J=0; J<Size; ++J)
        for(int32 I=0; I<Size; ++I)
        {
            const int32 A=J*Stride+I,B=A+1,C=A+Stride;
            if(NaturalGround[A] || NaturalGround[B] || NaturalGround[C]) Indices.Append({A,C,B});
            if(NaturalGround[B] || NaturalGround[C] || NaturalGround[C+1]) Indices.Append({B,C,C+1});
        }
    Mesh.SetRelativeLocation(Origin);
    Mesh.SetMaterial(0,Ground);
    Mesh.CreateMeshSection_LinearColor(0,Vertices,Indices,Normals,XY,Z,RadialXY,RadialZ,Colors,{},true);
    // The skirts close the view to the distant sphere. Only the shared top triangles support the player.
    TArray<int32,TInlineAllocator<4*Size>> Rim;
    for(int32 I=0; I<Size; ++I) Rim.Add(I);
    for(int32 J=0; J<Size; ++J) Rim.Add(J*Stride+Size);
    for(int32 I=Size; I>0; --I) Rim.Add(Size*Stride+I);
    for(int32 J=Size; J>0; --J) Rim.Add(J*Stride);
    TArray<FVector> WallVertices,WallNormals,ContactRim;
    TArray<FVector2D> WallXY,WallZ,WallRadialXY,WallRadialZ;
    TArray<FLinearColor> WallColors;
    TArray<int32> WallIndices;
    for(int32 K=0; K<Rim.Num(); ++K)
    {
        const int32 Top=Rim[K],A=2*K,B=2*((K+1)%Rim.Num());
        const FVector Lower=Vertices[Top]-(Origin+Vertices[Top]).GetSafeNormal()*1600.;
        WallVertices.Append({Vertices[Top],Lower}); WallNormals.Append({Normals[Top],Normals[Top]});
        WallRadialXY.Append({RadialXY[Top],RadialXY[Top]}); WallRadialZ.Append({RadialZ[Top],RadialZ[Top]});
        WallXY.Append({XY[Top],XY[Top]}); WallZ.Append({Z[Top],Z[Top]}); WallColors.Append({Colors[Top],Colors[Top]});
        if(NaturalGround[Top] || NaturalGround[Rim[(K+1)%Rim.Num()]]) WallIndices.Append({A,B,A+1,B,B+1,A+1});
        // Neighboring Chaos meshes cook their local vertices separately. A short strip spans their shared edge
        // so a ray falling exactly on a distant face boundary still hits a triangle interior.
        const int32 I=Top%Stride,J=Top/Stride;
        const FVector& P=At(I,J);
        FVector Outside=FVector::ZeroVector;
        if(I==0) Outside+=P-At(1,J);
        if(I==Size) Outside+=P-At(Size-1,J);
        if(J==0) Outside+=P-At(I,1);
        if(J==Size) Outside+=P-At(I,Size-1);
        const FVector Offset=FVector::VectorPlaneProject(Outside,P.GetSafeNormal()).GetSafeNormal()*15.;
        for(const double Sign:{-1.,1.})
        {
            const FVector Direction=(P+Sign*Offset).GetSafeNormal();
            ContactRim.Add(Direction*SurveyTerrain::GroundRadius(Direction,Body)-Origin);
        }
    }
    Mesh.SetMaterial(1,Ground);
    Mesh.CreateMeshSection_LinearColor(1,WallVertices,WallIndices,WallNormals,WallXY,WallZ,WallRadialXY,WallRadialZ,WallColors,{},false);
    Mesh.CreateMeshSection_LinearColor(2,ContactRim,WallIndices,{},{},{},{},true);
    Mesh.SetMeshSectionVisible(2,false);
}
}

void ASurveyPlanet::PrepareSurfaceAt(const FVector& Viewer,bool bComplete)
{
    TArray<FIntVector> Wanted;
    const FVector Local=Viewer-GetActorLocation();
    if (!Local.IsNearlyZero() && Local.Size()-SurveySystem::RadiusM(BodyId)*100.<750000.)
        SurveyTerrain::NearbyDetailTiles(BodyId,Local,Wanted);

    for(auto It=SurfacePatchSlots.CreateIterator(); It; ++It)
    {
        if(Wanted.Contains(It.Key())) continue;
        UProceduralMeshComponent* Mesh=SurfacePatches[It.Value()];
        Mesh->SetVisibility(false);
        Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        It.RemoveCurrent();
    }
    int32 Built=0;
    for(const FIntVector& Key:Wanted)
    {
        if(SurfacePatchSlots.Contains(Key)) continue;
        int32 Slot=0;
        while(SurfacePatchSlots.FindKey(Slot)) ++Slot;
        if(Slot==SurfacePatches.Num())
        {
            const FName Name(*FString::Printf(TEXT("LocalTerrain_%02d"),Slot));
            auto* NewPatch=NewObject<UProceduralMeshComponent>(this,Name);
            NewPatch->SetupAttachment(GetRootComponent());
            NewPatch->SetCollisionProfileName(TEXT("BlockAll"));
            NewPatch->SetCollisionResponseToChannel(ECC_GameTraceChannel1,ECR_Ignore);
            NewPatch->RegisterComponent();
            SurfacePatches.Add(NewPatch);
        }
        UProceduralMeshComponent* Mesh=SurfacePatches[Slot];
        BuildSurfaceTile(*Mesh,BodyId,Key,GroundMaterial());
        Mesh->SetVisibility(true);
        Mesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
        SurfacePatchSlots.Add(Key,Slot);
        if(!bComplete && ++Built>=2) break;
    }
}
