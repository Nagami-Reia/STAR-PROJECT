#include "SurveyOrbitSystem.h"
#include "SurveyAtmosphereModel.h"
#include "SurveyTerrain.h"
#include "SurveyWorld.h"
#include "SurveyMode.h"
#include "Components/SceneComponent.h"
#include "Dom/JsonObject.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/FileHelper.h"
#include "ProceduralMeshComponent.h"
#include "Serialization/JsonSerializer.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
int NumberAfter(FString Name,const FString& Prefix)
{
    Name=Name.TrimStartAndEnd().ToLower();
    if(!Name.RemoveFromStart(Prefix))return 0;
    Name=Name.TrimStartAndEnd();
    if(Name.StartsWith(TEXT("#"))||Name.StartsWith(TEXT("-")))Name.RightChopInline(1);
    Name=Name.TrimStartAndEnd();
    if(Name.IsEmpty())return Prefix==TEXT("comms array")?1:0;
    return Name.IsNumeric()?FMath::Max(0,FCString::Atoi(*Name)):0;
}
bool ReadOrbit(const FJsonObject& Row,FAtlasOrbit& B)
{
    FString Kind;
    if(!Row.TryGetStringField(TEXT("id"),B.Id)||!Row.TryGetStringField(TEXT("name"),B.Name)||
       !Row.TryGetStringField(TEXT("parent"),B.Parent)||!Row.TryGetStringField(TEXT("kind"),Kind))return false;
    if(Kind==TEXT("planet")&&B.Parent==TEXT("star"))B.Kind=EAtlasBody::Planet;
    else if(Kind==TEXT("station")&&(B.Number=NumberAfter(B.Name,TEXT("om")))>0)B.Kind=EAtlasBody::OrbitMark;
    else if(Kind==TEXT("station")&&B.Parent==TEXT("meridian")&&(B.Number=NumberAfter(B.Name,TEXT("comms array")))>0)B.Kind=EAtlasBody::Array;
    else return false;
    double Phase,Peri,Tilt=0.,Node=0.;
    auto Angle=[&](const TCHAR* Key,double Max,double& Value){
        return !Row.HasField(Key)||(Row.TryGetNumberField(Key,Value)&&Value>=0.&&Value<=Max);
    };
    if(!Row.TryGetNumberField(TEXT("radius"),B.RadiusKm)||!Row.TryGetNumberField(TEXT("a"),B.AxisKm)||
       !Row.TryGetNumberField(TEXT("e"),B.Eccentricity)||!Row.TryGetNumberField(TEXT("phase"),Phase)||
       !Row.TryGetNumberField(TEXT("peri"),Peri)||!Angle(TEXT("inclination"),180.,Tilt)||!Angle(TEXT("ascendingNode"),360.,Node)||
       !(B.AxisKm>0.)||!(B.Eccentricity>=0.&&B.Eccentricity<=.95)||B.RadiusKm<0.||
       (B.Kind==EAtlasBody::Planet&&B.RadiusKm<=0.))return false;
    const double V=FMath::DegreesToRadians(Phase),E=B.Eccentricity;
    const double E0=FMath::Atan2(FMath::Sqrt(1.-E*E)*FMath::Sin(V),E+FMath::Cos(V));
    B.EpochAnomaly=E0-E*FMath::Sin(E0);
    B.Frame=FQuat(FVector::ZAxisVector,FMath::DegreesToRadians(Node))*FQuat(FVector::XAxisVector,FMath::DegreesToRadians(Tilt))*
            FQuat(FVector::ZAxisVector,FMath::DegreesToRadians(Peri));
    for(int I=0;I<SurveyAtmosphere::PlanetCount;++I)if(B.Id.Equals(SurveyAtmosphere::GetPlanet(I).Name,ESearchCase::IgnoreCase))B.Profile=I;
    return true;
}
}
FVector FAtlasOrbit::RelativeKm(double Seconds) const
{
    const double M=FMath::UnwindRadians(EpochAnomaly+FMath::Fmod(Seconds*Rate,2.*UE_DOUBLE_PI));
    double E=Eccentricity<.8?M:FMath::CopySign(UE_DOUBLE_PI,M);
    for(int I=0;I<16;++I){
        const double D=(E-Eccentricity*FMath::Sin(E)-M)/(1.-Eccentricity*FMath::Cos(E));
        E-=D;if(FMath::Abs(D)<1.e-13)break;
    }
    return Frame.RotateVector(FVector(AxisKm*(FMath::Cos(E)-Eccentricity),
        AxisKm*FMath::Sqrt(1.-Eccentricity*Eccentricity)*FMath::Sin(E),0.));
}
ASurveyOrbitSystem::ASurveyOrbitSystem()
{
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("ChartOrigin")));
    PrimaryActorTick.bCanEverTick=true;PrimaryActorTick.TickGroup=TG_PrePhysics;
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Material(TEXT("/Game/Survey/Geology/Scans/M_OrbitalGeology"));
    Geology=Material.Object;
}
int ASurveyOrbitSystem::Find(const FString& Id) const
{
    return Bodies.IndexOfByPredicate([&](const FAtlasOrbit& B){return B.Id==Id;});
}
bool ASurveyOrbitSystem::LoadAtlas()
{
    if(Home!=INDEX_NONE)return true;
    FString Text;TSharedPtr<FJsonObject> Json;const TArray<TSharedPtr<FJsonValue>>* Rows=nullptr;
    if(!FFileHelper::LoadFileToString(Text,*(FPaths::ProjectDir()/TEXT("StarChart/orbit editor/farstar-atlas.json")))||
        !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),Json)||!Json.IsValid()||!Json->TryGetArrayField(TEXT("bodies"),Rows))return false;
    Bodies.Reset();
    for(const auto& Value:*Rows){
        const TSharedPtr<FJsonObject>* Row=nullptr;FAtlasOrbit B;
        if(Value->TryGetObject(Row)&&ReadOrbit(**Row,B)&&Find(B.Id)==INDEX_NONE)Bodies.Add(MoveTemp(B));
    }
    Home=Find(TEXT("meridian"));if(Home==INDEX_NONE||Bodies[Home].Kind!=EAtlasBody::Planet){Home=INDEX_NONE;return false;}
    MarkLimits.Init(0.,Bodies.Num());Globes.SetNum(Bodies.Num());Surfaces.SetNum(Bodies.Num());
    for(int I=0;I<Bodies.Num();++I){
        auto& B=Bodies[I];
        double Mu=1.2e10; // km^3/s^2, stellar catalogue in Tools/Ephemeris/system_model.py
        if(B.Kind!=EAtlasBody::Planet){
            B.Primary=Find(B.Parent);
            if(B.Primary==INDEX_NONE||Bodies[B.Primary].Kind!=EAtlasBody::Planet)continue;
            const auto& P=Bodies[B.Primary];
            const auto& Profile=SurveyAtmosphere::GetPlanet(P.Profile);
            Mu=SurveyAtmosphere::GravityAtAltitude(Profile,0.)*.001*FMath::Square(P.RadiusKm);
            if(B.Kind==EAtlasBody::OrbitMark){
                MarkLimits[B.Primary]=FMath::Max(MarkLimits[B.Primary],B.AxisKm*(1.+B.Eccentricity)*1.e5);continue;
            }
        }
        B.Rate=FMath::Sqrt(Mu/FMath::Pow(B.AxisKm,3.));
    }
    // Register the chart's inertial axes to the authored local sky at the port's epoch.
    SystemFrame=FQuat::FindBetweenNormals(-Bodies[Home].RelativeKm(0.).GetSafeNormal(),ASurveyStar::InitialPosition().GetSafeNormal());
    for(int I=0;I<Bodies.Num();++I)if(Bodies[I].Kind==EAtlasBody::Planet&&I!=Home)BuildGlobe(I);
    if(TActorIterator<ASurveyStar> It(GetWorld());It)Star=*It;
    if(TActorIterator<ASurveyPlanet> It(GetWorld());It)MeridianTerrain=*It;
    GetWorld()->GetWorldSettings()->bEnableWorldBoundsChecks=false;
    UpdateScene();return true;
}
FVector ASurveyOrbitSystem::Position(int Index,double Time) const
{
    if(Index==Home||!Bodies.IsValidIndex(Index))return FVector::ZeroVector;
    const auto& B=Bodies[Index];
    if(B.Kind==EAtlasBody::Planet){
        if(Time==CenterTime)return Centers[Index];
        return SystemFrame.RotateVector(B.RelativeKm(Time)-Bodies[Home].RelativeKm(Time))*1.e5;
    }
    return Position(B.Primary,Time)+B.RelativeKm(B.Kind==EAtlasBody::OrbitMark?0.:Time)*1.e5;
}
FVector ASurveyOrbitSystem::StarPosition(double Time) const{return SystemFrame.RotateVector(-Bodies[Home].RelativeKm(Time))*1.e5;}
FVector ASurveyOrbitSystem::PrimaryFix(int Index,double Time) const
{
    const FVector Center=Position(Index,Time);
    const FVector Out=((StarPosition(Time)-Center).GetSafeNormal()+North()*.75).GetSafeNormal();
    const double Radius=Index==Home?SurveyTerrain::GroundRadius(Out):Bodies[Index].RadiusKm*1.e5;
    return Center+Out*(Radius+ArrivalKm*1.e5);
}
int ASurveyOrbitSystem::NearestPlanet(FVector Point) const
{
    double Distance=DBL_MAX;int Index=Home;
    for(int I=0;I<Bodies.Num();++I)if(Bodies[I].Kind==EAtlasBody::Planet){
        const double R=FVector::DistSquared(Point,Position(I,Elapsed));
        if(R<Distance){Distance=R;Index=I;}
    }
    return Index;
}
double ASurveyOrbitSystem::LocalLimitCm(int Planet) const{return MarkLimits.IsValidIndex(Planet)?MarkLimits[Planet]*1.05:0.;}
double ASurveyOrbitSystem::HeightCm(FVector Point,int Planet) const
{
    const FVector Offset=Point-Position(Planet,Elapsed);
    return Offset.Size()-(Planet==Home?SurveyTerrain::GroundRadius(Offset):Bodies[Planet].RadiusKm*1.e5);
}
double ASurveyOrbitSystem::LightAt(FVector Point) const
{
    const double Km=FMath::Max(StarRadiusKm,FVector::Distance(Point,StarPosition(Elapsed))*1.e-5);
    return ReferenceLight*FMath::Square(ReferenceKm/Km);
}
double ASurveyOrbitSystem::VisiblePhotosphere(FVector Eye,FVector ToStar) const
{
    const double StarDistance=ToStar.Size();
    if(StarDistance<=StarRadiusKm*1.e5)return 1.;
    const FVector Sun=ToStar/StarDistance;
    const double StarAngle=FMath::Asin(StarRadiusKm*1.e5/StarDistance);
    double Visible=1.;
    for(int I=0;I<Bodies.Num();++I){
        if(Bodies[I].Kind!=EAtlasBody::Planet)continue;
        const FVector Ray=Centers[I]-Eye;
        const double Distance=Ray.Size(),Along=Ray.Dot(Sun);
        if(Distance>=StarDistance||Along<=0.)continue;
        const double Separation=FMath::Atan2(Sun.Cross(Ray).Size(),Along);
        // A conservative solid radius lets terrain and the atmosphere resolve the local horizon.
        const double RadiusKm=I==Home?SurveyTerrain::MeanRadius*1.e-5-2.:Bodies[I].RadiusKm;
        const double BodyAngle=FMath::Asin(FMath::Min(1.,RadiusKm*1.e5/Distance));
        if(Separation>=StarAngle+BodyAngle)continue;
        if(Separation+StarAngle<=BodyAngle)return 0.;
        double Covered=FMath::Square(BodyAngle/StarAngle);
        if(Separation+BodyAngle>StarAngle){
            // Area of the two circular segments in the apparent discs' intersection.
            const double X=(FMath::Square(Separation)+FMath::Square(StarAngle)-FMath::Square(BodyAngle))/(2.*Separation);
            const double H=FMath::Sqrt(FMath::Max(0.,FMath::Square(StarAngle)-X*X));
            const double Area=FMath::Square(StarAngle)*FMath::Acos(FMath::Clamp(X/StarAngle,-1.,1.))
                +FMath::Square(BodyAngle)*FMath::Acos(FMath::Clamp((Separation-X)/BodyAngle,-1.,1.))-Separation*H;
            Covered=Area/(UE_DOUBLE_PI*FMath::Square(StarAngle));
        }
        Visible=FMath::Min(Visible,1.-FMath::Clamp(Covered,0.,1.));
    }
    return Visible;
}
const UProceduralMeshComponent* ASurveyOrbitSystem::Globe(int I) const{return Globes.IsValidIndex(I)?Globes[I].Get():nullptr;}
void ASurveyOrbitSystem::BuildGlobe(int I)
{
    const auto& B=Bodies[I];auto* Mesh=NewObject<UProceduralMeshComponent>(this,FName(*B.Id));Globes[I]=Mesh;
    Mesh->SetupAttachment(RootComponent);Mesh->SetMobility(EComponentMobility::Movable);
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);Mesh->SetCastShadow(false);Mesh->RegisterComponent();
    // Unit geometry keeps vertex buffers precise. The normal doubles as the texture's geographic direction.
    TArray<FVector> V,N;TArray<FVector2D> UV2,UV3;TArray<int32> Tris;TArray<FLinearColor> Paint;
    const FLinearColor Colours[]={FLinearColor(.17f,.13f,.09f),FLinearColor(.20f,.085f,.042f),FLinearColor(.32f,.42f,.47f),FLinearColor(.066f,.052f,.046f)};
    constexpr int Rings=96,Slices=192;
    for(int J=0;J<=Rings;++J)for(int K=0;K<=Slices;++K){
        const double Lat=UE_DOUBLE_PI*(double(J)/Rings-.5),Lon=2.*UE_DOUBLE_PI*K/Slices;
        const FVector D(FMath::Cos(Lat)*FMath::Cos(Lon),FMath::Cos(Lat)*FMath::Sin(Lon),FMath::Sin(Lat));
        V.Add(D*100.);N.Add(D);UV2.Add({D.X,D.Y});UV3.Add({D.Z,0.});Paint.Add(Colours[B.Profile]);
        if(J<Rings&&K<Slices){const int A=J*(Slices+1)+K,C=A+Slices+1;
            if(J>0)Tris.Append({A,C,A+1});if(J<Rings-1)Tris.Append({A+1,C,C+1});}
    }
    Mesh->CreateMeshSection_LinearColor(0,V,Tris,N,{}, {},UV2,UV3,Paint,{},false);
    Mesh->SetWorldScale3D(FVector(B.RadiusKm*1000.));
    auto* Surface=UMaterialInstanceDynamic::Create(Geology,this);Surfaces[I]=Surface;
    if(Surface){Surface->SetScalarParameterValue(TEXT("SurfaceFacies"),B.Profile);Mesh->SetMaterial(0,Surface);}
}
void ASurveyOrbitSystem::UpdateScene()
{
    if(Home==INDEX_NONE)return;
    if(CenterTime!=Elapsed){
        Centers.SetNum(Bodies.Num());
        for(int I=0;I<Bodies.Num();++I)if(Bodies[I].Kind==EAtlasBody::Planet)Centers[I]=Position(I,Elapsed);
        CenterTime=Elapsed;
    }
    const FVector Sun=StarPosition(Elapsed);
    FVector Eye=FVector::ZeroVector;FRotator Rotation;
    if(auto* PC=GetWorld()->GetFirstPlayerController())PC->GetPlayerViewPoint(Eye,Rotation);
    if(Star)Star->PlaceInSystem(Sun,Eye,LightAt(Eye),StarRadiusKm*1.e5,VisiblePhotosphere(Eye,Sun-Eye));
    if(MeridianTerrain)MeridianTerrain->SetStarlight(Sun.GetSafeNormal(),ASurveyStar::LightTint()*LightAt(FVector::ZeroVector),
        Star ? Star->GetSurfaceCloudShadowStrength() : 0.f);
    for(int I=0;I<Globes.Num();++I)if(Globes[I]){
        const FVector Center=Position(I,Elapsed);Globes[I]->SetWorldLocation(Center);
        const FVector Ray=(Sun-Center).GetSafeNormal();
        if(auto* M=Surfaces[I].Get()){
            M->SetVectorParameterValue(TEXT("DirectionToStar"),FLinearColor(Ray.X,Ray.Y,Ray.Z));
            M->SetVectorParameterValue(TEXT("Starlight"),ASurveyStar::LightTint()*(LightAt(Center)/PI));
        }
    }
}
void ASurveyOrbitSystem::SetSeconds(double Time){Elapsed=FMath::Max(0.,Time);UpdateScene();}
void ASurveyOrbitSystem::Tick(float Dt)
{
    Super::Tick(Dt);
    if(Home==INDEX_NONE)return;
    const double Before=Elapsed;Elapsed+=Dt;UpdateScene();
    if(auto* PC=GetWorld()->GetFirstPlayerController())
        if(auto* Pilot=Cast<ASurveyPawn>(PC->GetPawn()))Pilot->CarryOrbitFrame(Before,Elapsed);
}
