#include "StationCity.h"
#include "SurveyMode.h"
#include "SurveyOrbitalStation.h"
#include "MeridianStationMesh.h"
#include "HabitatRotorMesh.h"
#include "StationResidence.h"
#include "SurveyOrbitSystem.h"
#include "EngineUtils.h"
#include "Engine/StaticMesh.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/AudioComponent.h"
#include "Sound/SoundWave.h"
#include "Components/RectLightComponent.h"
#include "Components/TextRenderComponent.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"

using namespace MeridianCity;
namespace
{
UTextRenderComponent* Board(AActor* Owner,USceneComponent* Parent,FVector Metres,double Yaw,
                            const FString& Message,float Size,FColor Tint,const TCHAR* Reverse=nullptr)
{
    auto* Material=LoadObject<UMaterialInterface>(nullptr,TEXT("/Engine/EngineMaterials/UnlitText"));
    auto Face=[&](USceneComponent* Mount,FVector Location,double Angle,const FString& Wording) {
        auto* Text=NewObject<UTextRenderComponent>(Owner);
        Text->SetupAttachment(Mount);Text->SetRelativeLocation(Location);Text->SetRelativeRotation(FRotator(0,Angle,0));
        Text->SetHorizontalAlignment(EHTA_Center);Text->SetVerticalAlignment(EVRTA_TextCenter);
        Text->SetWorldSize(Size);Text->SetTextRenderColor(Tint);Text->SetText(FText::FromString(Wording));
        Text->SetTextMaterial(Material);Text->SetCastShadow(false);Text->SetCullDistance(30000.f);Text->RegisterComponent();
        return Text;
    };
    auto* T=Face(Parent,Metres*100.,Yaw,Message);
    if(Reverse)Face(T,{-9.2,0,0},180.,Reverse);
    if(Size>=9.) {
        TArray<FString> Lines;Message.ParseIntoArrayLines(Lines);int Rows=Lines.Num();
        if(Reverse) {
            TArray<FString> BackLines;FString(Reverse).ParseIntoArrayLines(BackLines);
            Rows=FMath::Max(Rows,BackLines.Num());Lines.Append(BackLines);
        }
        int Letters=Message.IsEmpty()?27:0;
        for(const auto& Line:Lines)Letters=FMath::Max(Letters,Line.Len());
        const float W=Size*(.62f*Letters+2.f),H=Size*(1.27f*FMath::Max(1,Rows)+.65f);
        auto* Back=NewObject<UStaticMeshComponent>(Owner);Back->SetupAttachment(T);
        Back->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Game/Survey/OrbitalStation/Residence/SM_SignBoard")));
        Back->SetRelativeLocation({-4.6,0,0});Back->SetRelativeScale3D({1.,W*.01,H*.01});
        Back->SetCollisionEnabled(ECollisionEnabled::NoCollision);Back->SetCastShadow(false);Back->SetCullDistance(18000.);Back->RegisterComponent();
    }
    return T;
}
URectLightComponent* Practical(AActor* Owner,USceneComponent* Parent,FVector At,float Flux,float Radius,FLinearColor Tint,float Width=2.4f)
{
    auto* L=NewObject<URectLightComponent>(Owner);L->SetupAttachment(Parent);L->SetRelativeLocation(At*100.);
    L->SetRelativeRotation(FRotator(-90,0,0));L->SetIntensityUnits(ELightUnits::Lumens);L->SetLightColor(Tint);
    L->SetIntensity(Flux);L->SetAttenuationRadius(Radius*100.);L->SetSourceWidth(Width*100.);L->SetSourceHeight(30.);
    L->SetCastShadows(false);L->SetSpecularScale(.12);L->MaxDrawDistance=14500.;L->MaxDistanceFadeRange=2200.;L->RegisterComponent();
    return L;
}
UAudioComponent* Loop(AActor* Owner,USceneComponent* Parent,FVector At,const TCHAR* Clip,float Radius)
{
    auto* A=NewObject<UAudioComponent>(Owner);A->bAutoActivate=false;A->SetupAttachment(Parent);A->SetRelativeLocation(At*100.);
    A->SetSound(LoadObject<USoundWave>(nullptr,*(FString(TEXT("/Game/Survey/OrbitalStation/City/S_"))+Clip)));
    FSoundAttenuationSettings Shape;Shape.bSpatialize=true;Shape.bAttenuate=true;
    Shape.AttenuationShapeExtents={220.,0,0};Shape.FalloffDistance=Radius*100.;A->AdjustAttenuation(Shape);
    A->RegisterComponent();return A;
}
}
UProceduralMeshComponent* UStationCity::Mount(EModule Type,USceneComponent* Parent,const FTransform& Base)
{
    UProceduralMeshComponent* Part;
    if(Type==EModule::Central)Part=NewObject<UProceduralMeshComponent>(Station);
    else {
        auto* OnWheel=NewObject<UHabitatRotorMesh>(Station);
        DeckMeshes.Add(OnWheel);Part=OnWheel;
    }
    Part->SetupAttachment(Parent);
    Part->SetRelativeTransform(Base);Part->SetMobility(EComponentMobility::Movable);
    Part->SetCollisionEnabled(ECollisionEnabled::QueryOnly);Part->SetCollisionResponseToAllChannels(ECR_Block);
    for(int I=0;I<MeridianStation::FirstDetailSection;++I)Part->SetMaterial(I,Station->RotorMesh()->GetMaterial(I));
    BuildModule(*Part,Type);
    for(int I=MeridianStation::FirstDetailSection;I<Part->GetNumSections();++I)
        Part->SetMaterial(I,Station->RotorMesh()->GetMaterial(0));
    Part->RegisterComponent();
    if(Type==EModule::Platform || Type==EModule::Train || Type==EModule::Yard) {
        auto* G=NewObject<UHabitatRotorMesh>(Station);DeckMeshes.Add(G);G->SetupAttachment(Part);
        G->SetMobility(EComponentMobility::Movable);G->SetMaterial(0,Station->WindowMesh()->GetMaterial(0));
        G->SetCollisionEnabled(ECollisionEnabled::QueryOnly);G->SetCollisionResponseToAllChannels(ECR_Block);
        G->SetCollisionResponseToChannel(ECC_Visibility,ECR_Ignore);G->SetCastShadow(false);
        TArray<FVector> V,N;TArray<FVector2D> UV;TArray<int32> Ids;
        auto Pane=[&](FVector A,FVector B,FVector C,FVector D){
            const int First=V.Num();const auto Normal=((B-A)^(C-A)).GetSafeNormal();
            for(auto Pt:{A,B,C,D}){V.Add(Pt*100.);N.Add(Normal);}
            UV.Append({{0,0},{1,0},{1,1},{0,1}});Ids.Append({First,First+2,First+1,First,First+3,First+2});
        };
        if(Type==EModule::Train) {
            for(double X:{-2.13,2.13})for(auto Y:{FVector2D(-6.78,-1.39),FVector2D(1.39,6.78)})
                Pane({X,Y.X,.75},{X,Y.Y,.75},{X,Y.Y,2.68},{X,Y.X,2.68});
            for(double Y:{-6.75,6.75})Pane({-2.13,Y,1.18},{2.13,Y,1.18},{2.13,Y,2.55},{-2.13,Y,2.55});
        } else if(Type==EModule::Platform){
            for(double Y:{-2.27,2.27})Pane({-11.95,Y,.94},{-2.28,Y,.94},{-2.28,Y,3.60},{-11.95,Y,3.60});
        } else {
            for(double Y:{-2.01,2.01})for(auto X:{FVector2D(104.5,110.4),FVector2D(115.6,173.7)})
                Pane({X.X,Y,.03},{X.Y,Y,.03},{X.Y,Y,4.48},{X.X,Y,4.48});
            for(double X:{110.51,115.49})Pane({X,-30.1,0},{X,-2.1,0},{X,-2.1,4.4},{X,-30.1,4.4});
            Pane({179.96,-1.5,1.08},{179.96,17.4,1.08},{179.96,17.4,4.35},{179.96,-1.5,4.35});
        }
        G->CreateMeshSection_LinearColor(0,V,Ids,N,UV,TArray<FLinearColor>(),TArray<FProcMeshTangent>(),true);G->RegisterComponent();
    }
    return Part;
}
void UStationCity::SetViewAnchor(FVector WorldEye)
{
    if(Station)StreamBuildings();
    for(auto& Mesh:DeckMeshes) {
        const FVector Eye=Mesh->GetComponentTransform().InverseTransformPosition(WorldEye);
        const bool NearbyGuide=Mesh.Get()==Guideway && FMath::Abs(Eye.X)<35000. &&
            FMath::Abs(FVector2D(Eye.Y,Eye.Z).Size()-MeridianHabitat::FloorRadius*100.)<30000.;
        Mesh->LocalViewAnchor=NearbyGuide || Eye.SizeSquared()<FMath::Square(33000.)?Eye:FVector::ZeroVector;
    }
}
void UStationCity::BeginPlay()
{
    Super::BeginPlay();BuildCity();
}
void UStationCity::BuildCity()
{
    if(Ready())return;
    Station=CastChecked<ASurveyOrbitalStation>(GetOwner());
    auto* Fixed=Station->ResidenceParent(0);auto* Wheel=Station->ResidenceParent(1);
    auto* H=Mount(EModule::Central,Fixed,FTransform(FVector(410.,44.2,90.025)*100.));
    const FColor Amber(255,204,123),Mint(164,232,217),White(230,234,212);
    Board(Station,H,{6.46,2.12,3.18},180,TEXT("CENTRAL STATION  >"),15,Amber);
    Board(Station,H,{37.,6.,6.6},180,TEXT("CENTRAL STATION\nA  LANTERN COURT    /    B  KILN MARKET\n<  DOCK 01   &   LIFT 01"),35,Amber);
    Board(Station,H,{13.,2.95,2.68},0,TEXT("LIFT 01  <\nDOCK 01   /   RECEIVING"),20,Mint);
    InstallAtlas(H);
    for(double X:{19.,34.4,49.})Practical(Station,H,{X,6.,8.3},1850,22,{.75,.90,1.},5.);
    auto* C=Mount(EModule::Court,Wheel,MeridianHabitat::DeckFrame(0,0));
    Board(Station,C,{78.23,-5.48,3.30},0,TEXT("LANTERN COURT\n22 EAST  /  TEA & HOMES  ^"),19,Mint,
        TEXT("LANTERN COURT\nLIFT 01  /  DOCK 01  ^"));
    Board(Station,C,{91.3,18.,2.84},-90,TEXT("GLASS GARDEN  ^\nCROSSLINE  A"),13,Mint);
    auto* P=Mount(EModule::Park,Wheel,MeridianHabitat::DeckFrame(0,1.2));
    Board(Station,P,{97.,4.9,2.6},-90,TEXT("GLASS GARDEN\nREADING  /  CROSSLINE  >"),15,Mint);
    auto* M=Mount(EModule::Market,Wheel,MeridianHabitat::DeckFrame(0,183.));
    Board(Station,M,{91.,-26.8,3.50},-90,TEXT("KILN MARKET\nFREIGHT    /    FOOD    /    KEEL YARD  ^"),19,Amber,
        TEXT("KILN MARKET\nCROSSLINE B  /  GLASS GARDEN  ^"));
    auto* Y=Mount(EModule::Yard,Wheel,YardFrame());
    Board(Station,Y,{111.,0.,3.15},180,TEXT("KEEL YARD   /   PUBLIC GALLERY\n<  PANORAMA        FINAL JOIN  >"),18,White);
    Board(Station,Y,{175.,1.75,2.9},0,TEXT("RETURN   /   KILN MARKET  <\nCROSSLINE TO GLASS GARDEN"),16,Mint);
    const TCHAR* Roles[]={TEXT("01   STOCK\nALLOY / PLATE"),TEXT("02   SECTIONS\nPRESSURE FRAMES"),TEXT("03   FINAL JOIN\nLIFT TABLE 04"),TEXT("04   DEPARTURE\nOUTBOUND  >")};
    const double ExhibitX[]={120.,132.,150.,168.};
    for(int I=0;I<4;++I)Board(Station,Y,{ExhibitX[I],-2.06,1.52},90,Roles[I],12,White);
    Board(Station,Y,{110.63,-18.3,1.73},0,TEXT("MYS-04  /  INTERSTELLAR TRANSPORT\nFRAME 06-09   /   OPEN FOR INSTALLATION"),11,Mint);
    Board(Station,Y,{179.78,12.0,1.73},180,TEXT("<   RETURN   /   KILN MARKET"),13,Amber);
    auto* Ship=Mount(EModule::Hull,Wheel,FTransform(FVector(203.,2.,3.)*100.)*YardFrame());
    for(double Yd:{-43.,-9.,18.,43.}){
        auto* Flood=Practical(Station,Ship,{-17.,Yd,18.},5600,55,{.83,.93,1.},5.5);
        Flood->SetRelativeRotation(FVector(1.,.07,-.68).Rotation());
        auto* Fill=Practical(Station,Ship,{-23.,Yd,-1.5},2500,45,{1.,.81,.57},4.4);
        Fill->SetRelativeRotation(FVector(1.,0,.48).Rotation());
    }
    Hoist=Mount(EModule::Hoist,Ship,FTransform(FVector(-10.,10.,20.2)*100.));
    Hoist->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    for(double X:ExhibitX)Practical(Station,Y,{X,0,4.24},300,15,{.83,.94,.95},2.8);
    Guideway=Mount(EModule::Guideway,Wheel,FTransform::Identity);
    Car=Mount(EModule::Train,Wheel,RailFrame(0));
    Board(Station,Car,{1.85,0,1.96},180,TEXT("CROSSLINE\nF   DEPART"),14,Amber);
    Board(Station,Car,{-2.04,2.51,2.67},0,TEXT("EXIT  /  PLATFORM"),12,Mint);
    CabinStatus=Board(Station,Car,{1.99,-3.8,2.46},180,{},12,Mint);
    Practical(Station,Car,{0,0,2.88},240,9,{.86,.97,1.});
    for(const auto& F:LivingLights) {
        auto* Parent=F.Site==EModule::Court?C:F.Site==EModule::Park?P:M;
        const FLinearColor Tint=F.Kind==ELight::Garden?FLinearColor(.81,.95,.82):
            F.Kind==ELight::Stall?FLinearColor(1.,.76,.49):FLinearColor(1.,.84,.61);
        auto* L=Practical(Station,Parent,F.At-FVector(0,0,.04),F.Lumens,F.Radius,Tint,F.Width);
        L->ComponentTags.Add(TEXT("LivingFixture"));L->SetSpecularScale(.035f);
        L->MaxDrawDistance=(F.Radius+37.f)*100.f;L->MaxDistanceFadeRange=1000.f;
        if(F.Kind==ELight::Stall)ShopLights.Add(L);
    }
    Equipment.Add(Loop(Station,P,{95,7.6,1.2},TEXT("GardenAir"),18));
    Equipment.Add(Loop(Station,Car,{.1,-2.,.3},TEXT("CrosslineMotor"),38));
    Equipment.Add(Loop(Station,M,{87.,13.,1.},TEXT("KilnService"),34));
    Equipment.Add(Loop(Station,Y,{179.,8.,6.},TEXT("YardHoist"),90));
    BuildDistricts(Wheel);
    for(int Bank=0;Bank<3;++Bank) {
        auto* Parent=Bank==0?Car.Get():Mount(EModule::Platform,Wheel,RailFrame(Bank-1));
        for(int Side:{-1,1})Doors.Add(Mount(EModule::Leaf,Parent,FTransform::Identity));
        if(Bank) {
            Board(Station,Parent,{-10.92,0,3.27},180,FString(TEXT("CROSSLINE   /   "))+StopName(Bank),16,Amber);
            Board(Station,Parent,{-6.6,1.79,1.76},-90,TEXT("F   CALL TRAIN"),9,Mint);
            PlatformStatus.Add(Board(Station,Parent,{-3.10,0,2.99},180,{},13,White));
            Board(Station,Parent,{-10.75,-1.77,2.35},0,Bank==1?TEXT("LANTERN COURT   /   LIFT 01\nDOCK 01  >"):TEXT("KILN MARKET  >\nKEEL YARD  ^"),13,Mint);
            Practical(Station,Parent,{-6.7,0,3.48},245,13,{1.,.82,.58});
        }
    }
    PlaceDoors();UpdateBoards();
}
FTransform UStationCity::TrainFrame() const {return Car->GetComponentTransform();}
void UStationCity::PlaceDoors()
{
    Car->SetRelativeTransform(RailFrame(Fraction));
    for(int I=0;I<Doors.Num();++I) {
        const int Bank=I/2;
        const double Gap=(Bank==0||Bank==At)?FMath::SmoothStep(0.,1.,Opening)*1.41:0.;
        Doors[I]->SetRelativeLocation(FVector(Bank==0?-2.12:-2.30,(I%2?1.:-1.)*(.70+Gap),0)*100.);
    }
}
void UStationCity::UpdateBoards()
{
    if(CabinStatus)CabinStatus->SetText(FText::FromString(FString::Printf(TEXT("%s\n%s"),
        Phase==ERailPhase::Running?TEXT("NEXT STOP"):Phase==ERailPhase::Closing?TEXT("DOORS CLOSING"):TEXT("PLATFORM"),
        StopName(Destination()))));
    for(int Stop:{1,2})if(PlatformStatus.IsValidIndex(Stop-1)) {
        const FString Status=OpenAt(Stop)?TEXT("BOARD NOW"):Phase==ERailPhase::Running?TEXT("IN SERVICE"):TEXT("CALL / WAIT");
        PlatformStatus[Stop-1]->SetText(FText::FromString(FString::Printf(TEXT("%s   >   %s\n%s"),StopName(Stop),StopName(3-Stop),*Status)));
    }
}
void UStationCity::Call(int Stop)
{
    if(Stop<1||Stop>2)return;
    if(Stop==At && Phase==ERailPhase::Running){ReturnRequested=true;return;}
    if(Stop!=At && Phase==ERailPhase::Opening){ReturnRequested=true;return;}
    if(Stop!=At && Phase==ERailPhase::Open){Depart();return;}
    if(Stop==At && Phase==ERailPhase::Closing){Phase=ERailPhase::Opening;UpdateBoards();}
    if(Stop==At)Time=0.;
}
void UStationCity::Depart() { if(Phase==ERailPhase::Open){Phase=ERailPhase::Closing;Time=0.;UpdateBoards();} }
void UStationCity::Advance(double Dt)
{
    if(!Ready())return;
    HoistTime=FMath::Fmod(HoistTime+Dt,52.);
    Hoist->SetRelativeLocation(FVector(-8.3-4.2*FMath::Cos(HoistTime*(2.*UE_DOUBLE_PI/52.)),10.,20.2)*100.);
    UpdateFacilities();
    ChartDelay-=Dt;if(ChartDelay<=0.){ChartDelay=.45;UpdateAtlas();}
    const auto Previous=Phase;
    if(Phase==ERailPhase::Open) {
        Time+=Dt;if(Time>=DwellSeconds)Depart();
    } else if(Phase==ERailPhase::Closing) {
        const APawn* P=GetWorld()->GetFirstPlayerController()?GetWorld()->GetFirstPlayerController()->GetPawn():nullptr;
        const FVector L=P?TrainFrame().InverseTransformPosition(P->GetActorLocation())*.01:FVector::ZeroVector;
        if(P && FMath::Abs(L.X+2.21)<.55 && FMath::Abs(L.Y)<1.59 && L.Z>.3 && L.Z<2.95) {
            Phase=ERailPhase::Opening;Time=0.;
        } else if((Opening=FMath::Max(0.,Opening-Dt/GateSeconds))==0.) {Phase=ERailPhase::Running;Ride=0.;}
    } else if(Phase==ERailPhase::Running) {
        Ride=FMath::Min(1.,Ride+Dt/RideSeconds);
        const double T=FMath::SmoothStep(0.,1.,Ride);
        Fraction=At==1?T:1.-T;
        if(Ride==1.) {At=3-At;Phase=ERailPhase::Opening;}
    } else if((Opening=FMath::Min(1.,Opening+Dt/GateSeconds))==1.) {
        Phase=ERailPhase::Open;Time=ReturnRequested?DwellSeconds-14.:0.;ReturnRequested=false;
    }
    if(Previous!=ERailPhase::Open || Phase!=Previous)PlaceDoors();
    if(Phase!=Previous)UpdateBoards();
}
void UStationCity::UpdateFacilities()
{
    const auto Shift=Station->Residence->Shift();
    if(PreviousShift!=int(Shift)) {
        int Index=0;
        const float Gain=StationLife::Serving(Shift)?1.f:Shift==StationLife::EShift::Cleaning?1.13f:
            Shift==StationLife::EShift::Quiet?.40f:.69f;
        for(const auto& F:LivingLights)if(F.Kind==ELight::Stall)
            ShopLights[Index++]->SetIntensity(F.Lumens*Gain);
        PreviousShift=int(Shift);
    }
    auto* PC=GetWorld()->GetFirstPlayerController();if(!PC || !PC->GetPawn())return;
    const FVector Listener=PC->GetPawn()->GetActorLocation();
    for(int I=0;I<Equipment.Num();++I) {
        auto* A=Equipment[I].Get();const bool Near=FVector::DistSquared(Listener,A->GetComponentLocation())<FMath::Square(I==3?13000.:6000.);
        if(!Near){if(A->IsPlaying())A->Stop();continue;}
        const float Motor=Phase==ERailPhase::Running?float(FMath::Sin(UE_DOUBLE_PI*.5*Ride)):0.f;
        const float Level=I==0?.34f:I==1?.12f+.62f*Motor:I==2?(StationLife::Serving(Shift)?.64f:.23f):.68f;
        A->SetVolumeMultiplier(Level);
        if(I==1)A->SetPitchMultiplier(.68f+Motor*.72f);
        if(A->Sound && !A->IsPlaying())A->Play(FMath::Fmod(GetWorld()->GetTimeSeconds(),7.98f));
    }
}
void UStationCity::RestoreTrain(FName Id)
{
    BuildCity();
    At=Id==StopId(2)?2:1;Fraction=double(At-1);Opening=1.;Time=0.;ReturnRequested=false;
    Phase=ERailPhase::Open;PlaceDoors();UpdateBoards();
}
bool UStationCity::OnCallButton(int Zone,FVector Eye,FVector Look) const
{
    if(Zone!=1 && Zone!=2)return false;
    const auto Stop=RailFrame(Zone-1);
    const FVector Delta=Stop.TransformPosition(FVector(-6.6,1.79,1.36)*100.)-Eye;
    return Delta.SizeSquared()<FMath::Square(225.) && Delta.GetSafeNormal().Dot(Look)>.68;
}
bool UStationCity::AtCabinButton(FVector Eye,FVector Look) const
{
    const auto Delta=FVector(187.,0.,143.)-Eye;
    return Delta.SizeSquared()<FMath::Square(230.) && Delta.GetSafeNormal().Dot(Look)>.65;
}

void UStationCity::InstallAtlas(USceneComponent* Hall)
{
    Chart=Hall;
    const FColor Ice(155,232,226),Honey(255,199,116);
    auto Dots=[this,Hall](UMaterialInterface* Material) {
        auto* C=NewObject<UInstancedStaticMeshComponent>(Station);C->SetupAttachment(Hall);
        C->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Sphere")));
        C->SetMaterial(0,Material);C->SetCollisionEnabled(ECollisionEnabled::NoCollision);C->SetCastShadow(false);
        C->SetCanEverAffectNavigation(false);C->SetCullDistance(18000.);C->RegisterComponent();return C;
    };
    Worlds=Dots(Station->RotorMesh()->GetMaterial(2));
    Beacons=Dots(Station->RotorMesh()->GetMaterial(7));
    Conics=NewObject<UProceduralMeshComponent>(Station);Conics->SetupAttachment(Hall);
    Conics->SetMaterial(0,Station->RotorMesh()->GetMaterial(2));Conics->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Conics->SetCastShadow(false);Conics->SetCullDistance(15000.);Conics->RegisterComponent();
    ChartLegend=Board(Station,Hall,{30.68,6.,1.58},180,TEXT("SYSTEM EPHEMERIS"),10,Ice);
    Board(Station,Hall,{34.48,6.,4.42},180,TEXT("MERIDIAN  /  SYSTEM EPHEMERIS"),17,Honey);
    Board(Station,Hall,{30.62,6.,.72},180,TEXT("F   NEXT BODY   /   LIVE RANGE FROM MERIDIAN"),6.7,Ice);
    Board(Station,Hall,{23.31,-4.35,2.87},180,TEXT("MERIDIAN STATION    /    PUBLIC ROUTES"),13,Honey);
    const TCHAR* Labels[]={TEXT("DOCK\n01"),TEXT("CENTRAL\nSTATION"),TEXT("LANTERN\nCOURT"),TEXT("GLASS\nGARDEN"),TEXT("CROSS-\nLINE"),TEXT("KILN\nMARKET"),TEXT("KEEL\nYARD")};
    for(int I=0;I<7;++I)Board(Station,Hall,{23.30,-6.84+I*.82,I%2?1.30:2.09},180,Labels[I],6.4,Ice);
    Board(Station,Hall,{23.30,-4.35,.87},180,TEXT("YOU ARE HERE  /  CENTRAL     |     LIFT 01     |     TRAIN A <> B"),6.4,Honey);
    Board(Station,Hall,{16.5,-1.8,2.7},180,TEXT("<  LIFT 01 / A + B     |     STATION PLAN  >"),12,Honey);
}
void UStationCity::UpdateAtlas()
{
    if(!Chart)return;
    auto* PC=GetWorld()->GetFirstPlayerController();
    auto* Pilot=PC?Cast<ASurveyPawn>(PC->GetPawn()):nullptr;
    if(!Pilot)return;
    const FVector Observer=Chart->GetComponentTransform().InverseTransformPosition(Pilot->GetActorLocation())*.01;
    if(AtlasCount && FVector::DistSquared(Observer,{34.5,6,1.5})>FMath::Square(160.))return;
    if(!System){TActorIterator<ASurveyOrbitSystem> It(GetWorld());if(It)System=*It;}
    if(!System || System->Meridian()==INDEX_NONE)return;
    const auto& Bodies=System->Orbits();const double Now=System->Seconds();
    const FVector Star=System->StarPosition(Now);
    const FVector Home=System->Position(System->Meridian(),Now),North=System->North();
    const FVector X=FVector::VectorPlaneProject(FVector::XAxisVector,North).GetSafeNormal(UE_SMALL_NUMBER,FVector::YAxisVector);
    const FVector Y=North^X;
    auto Plot=[&](FVector V,double Radius,FVector Centre){
        const FVector D=V.GetSafeNormal();
        // Tip the table toward arrivals while preserving orbit bearings.
        return Centre+FVector(D.Dot(X)*Radius*.68,D.Dot(Y)*Radius,D.Dot(X)*Radius*.50+D.Dot(North)*Radius*.60);
    };
    auto Dot=[](UInstancedStaticMeshComponent* G,int Slot,FVector M,double DiameterM){
        const FTransform T(FQuat::Identity,M*100.,FVector(DiameterM));
        if(Slot<G->GetInstanceCount())G->UpdateInstanceTransform(Slot,T,false,false,true);else G->AddInstance(T);
    };
    double Outer=1.;TArray<int,TInlineAllocator<24>> Planets;
    for(int I=0;I<Bodies.Num();++I)if(Bodies[I].Kind==EAtlasBody::Planet){
        Planets.Add(I);Outer=FMath::Max(Outer,(System->Position(I,Now)-Star).Size()*.00001);
    }
    if(!Planets.Num())return;
    const FVector Centre(34.5,6.,2.44);
    auto PlanetPoint=[&](FVector V) {
        const double R=2.70*FMath::Loge(1.+V.Size()*.00001/250000.)/FMath::Loge(1.+Outer/250000.);
        return Plot(V,R,Centre);
    };
    if(!Conics->GetNumSections()) {
        TArray<FVector> Points;TArray<int32> Ids;
        for(int Body:Planets)if(Bodies[Body].Rate>0.) {
            const double Period=2.*UE_DOUBLE_PI/Bodies[Body].Rate;
            for(int Segment=0;Segment<72;++Segment) {
                const double T1=Now+Period*Segment/72.,T2=T1+Period*.82/72.;
                const FVector A=PlanetPoint(System->Position(Body,T1)-System->StarPosition(T1));
                const FVector B=PlanetPoint(System->Position(Body,T2)-System->StarPosition(T2));
                const FVector Wing=((B-A)^FVector(-.50,0,.68)).GetSafeNormal()*(Body==System->Meridian()?.012:.007);
                const int K=Points.Num();for(FVector P:{A-Wing,A+Wing,B+Wing,B-Wing})Points.Add(P*100.);
                Ids.Append({K,K+1,K+2,K,K+2,K+3,K+2,K+1,K,K+3,K+2,K});
            }
        }
        Conics->CreateMeshSection_LinearColor(0,Points,Ids,{}, {},{}, {},false);
    }
    Dot(Beacons,0,Centre,.34);
    for(int I=0;I<Planets.Num();++I) {
        const int Body=Planets[I];const FVector V=System->Position(Body,Now)-Star;
        Dot(Worlds,I,PlanetPoint(V),Body==System->Meridian()?.26:.16);
    }
    Worlds->MarkRenderStateDirty();AtlasCount=Planets.Num();
    TArray<int> Signals;Pilot->NavigationSignals(Signals);
    FString Local;
    // A separate planet-centred inset resolves Q1, Q2 and the relay that
    // would coincide with Meridian at stellar scale.
    int Count=1;
    for(int Id:Signals)if(Id==ASurveyPawn::CityBeacon || ASurveyPawn::IsOrbitalBeacon(Id)) {
        const FVector Offset=Pilot->BeaconPosition(Id)-Home;
        const double R=.86*FMath::Clamp(Offset.Size()/4.e7,.15,1.3);
        Dot(Beacons,Count++,Plot(Offset,R,{32.41,7.45,2.12}),.085);
        if(!Local.IsEmpty())Local+=TEXT("  /  ");
        Local+=Pilot->TargetLabel(Id).Left(2);
    }
    while(Beacons->GetInstanceCount()>Count)Beacons->RemoveInstance(Beacons->GetInstanceCount()-1);
    Beacons->MarkRenderStateDirty();SignalCount=Count-1;
    const int Selected=Planets[SelectedBody%Planets.Num()];
    const double Km=FVector::Distance(Home,System->Position(Selected,Now))*.00001;
    ChartLegend->SetText(FText::FromString(FString::Printf(TEXT("YOU ARE HERE   /   %s\n%s     %.0f km\nLOCAL SIGNALS   /   %s"),
        *Bodies[System->Meridian()].Name,*Bodies[Selected].Name,Km,*Local)));
}
bool UStationCity::InspectAtlas(FVector WorldEye,FVector Look)
{
    if(!Chart || !AtlasCount)return false;
    const FVector To=Chart->GetComponentTransform().TransformPosition(FVector(30.64,6.,1.45)*100.)-WorldEye;
    if(To.SizeSquared()>FMath::Square(265.) || To.GetSafeNormal().Dot(Look)<.60)return false;
    SelectedBody=(SelectedBody+1)%AtlasCount;UpdateAtlas();return true;
}
