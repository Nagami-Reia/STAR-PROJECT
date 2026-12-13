#include "SurveyOrbitalStation.h"
#include "SurveyScene.h"
#include "BerthGangway.h"
#include "SurveyArt.h"
#include "CivilArchitecture.h"
#include "FieldPersonnel.h"
#include "CollisionQueryParams.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/RectLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
enum EKit { Frame, Deck, Shell, Glazing, Radiator, SignPlate, Warm, Cold, KitCount };
const TCHAR* KitNames[] = {TEXT("Frames"),TEXT("DeckPlates"),TEXT("PressureHull"),TEXT("GalleryWindows"),
    TEXT("ThermalPanels"),TEXT("SignBackings"),TEXT("BerthBeacons"),TEXT("InteriorStrips")};
const TCHAR* Finish[] = {TEXT("Alloy"),TEXT("Asphalt"),TEXT("Shell"),TEXT("Glass"),TEXT("Bronze"),TEXT("Asphalt"),TEXT("AmberLight"),TEXT("IceLight")};
static_assert(UE_ARRAY_COUNT(KitNames)==KitCount && UE_ARRAY_COUNT(Finish)==KitCount);
const FVector CeilingFixtures[]={{6.6,0.,1.46},{10.4,0.,1.46},{14.4,0.,1.46},{18.1,0.,1.46},
    {20.7,2.8,1.46},{20.7,6.7,1.46},{20.7,10.6,1.46}};
}

FText ASurveyOrbitalStation::Text(FName Key)
{
    return FText::FromStringTable(TEXT("OrbitalStation"),Key.ToString());
}

ASurveyOrbitalStation::ASurveyOrbitalStation()
{
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("BerthFrame")));
    RootComponent->SetMobility(EComponentMobility::Movable);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube"));
    FerryLamp=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FerryBerthReturnLamp"));
    FerryLamp->SetupAttachment(RootComponent);FerryLamp->SetMobility(EComponentMobility::Movable);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Lens(TEXT("/Engine/BasicShapes/Sphere"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Lamp(TEXT("/Game/Survey/Port/M_IceLight"));
    FerryLamp->SetStaticMesh(Lens.Object);FerryLamp->SetMaterial(0,Lamp.Object);
    FerryLamp->SetRelativeLocation(FVector(2105.,1034.,118.));FerryLamp->SetRelativeScale3D(FVector(.12,.16,.13));
    FerryLamp->SetCollisionEnabled(ECollisionEnabled::NoCollision);FerryLamp->SetVisibility(false);
    for(int32 I=0; I<KitCount; ++I)
    {
        auto* Parts=CreateDefaultSubobject<UInstancedStaticMeshComponent>(KitNames[I]);
        Parts->SetupAttachment(RootComponent);
        Parts->SetMobility(EComponentMobility::Movable);
        Parts->SetStaticMesh(Cube.Object);
        const FString Path=FString::Printf(TEXT("/Game/Survey/Port/M_%s"),Finish[I]);
        ConstructorHelpers::FObjectFinder<UMaterialInterface> Material(*Path);
        Parts->SetMaterial(0,Material.Object);
        Parts->SetCollisionProfileName(TEXT("BlockAllDynamic"));
        Parts->SetCollisionResponseToChannel(ECC_GameTraceChannel1,ECR_Block);
        Parts->SetCollisionEnabled(I>=Warm?ECollisionEnabled::NoCollision:ECollisionEnabled::QueryOnly);
        Parts->SetCanEverAffectNavigation(false);
        Kits.Add(Parts);
    }
    auto Hatch=[&](const TCHAR* Name,double X)
    {
        auto* Door=CreateDefaultSubobject<UStaticMeshComponent>(Name);
        Door->SetupAttachment(RootComponent);
        Door->SetMobility(EComponentMobility::Movable);
        Door->SetStaticMesh(Cube.Object);
        Door->SetMaterial(0,Kits[Shell]->GetMaterial(0));
        Door->SetRelativeLocation(FVector(X,0.,-.56)*100.);
        Door->SetRelativeScale3D(FVector(.16,2.05,2.78));
        Door->SetCollisionProfileName(TEXT("BlockAllDynamic"));
        Door->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
        Door->SetCollisionResponseToChannel(ECC_GameTraceChannel1,ECR_Block);
        Door->SetCanEverAffectNavigation(false);
        return Door;
    };
    OuterHatch=Hatch(TEXT("ShipSideDoor"),4.45);
    InnerHatch=Hatch(TEXT("StationSideDoor"),9.6);
    for(const TCHAR* Name : {TEXT("StationFascia"),TEXT("BerthNumber"),TEXT("LockPlate"),TEXT("ArchiveTurn"),
        TEXT("ArchiveFascia"),TEXT("ReturnTurn")})
    {
        auto* Sign=CreateDefaultSubobject<UTextRenderComponent>(Name);
        Sign->SetupAttachment(RootComponent);
        Sign->SetMobility(EComponentMobility::Movable);
        Sign->SetHorizontalAlignment(EHTA_Center);
        Sign->SetVerticalAlignment(EVRTA_TextCenter);
        Sign->SetTextRenderColor(FColor(218,237,231));
        Sign->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Signs.Add(Sign);
    }
    const FVector LightPlaces[]={{7.,0.,.7},{15.,0.,.85},{20.7,8.5,.85},{1.,-5.,2.5},
        {-13.73,-18.46,3.62},{-3.17,-17.84,3.31},{19.63,1.18,.43}};
    const TCHAR* LightNames[]={TEXT("LockLight"),TEXT("CorridorLight"),TEXT("ArchiveWorkLight"),TEXT("ExternalWorkLight"),
        TEXT("PortLocatorWash"),TEXT("StarboardLocatorWash"),TEXT("ArchiveCornerReturn")};
    static_assert(UE_ARRAY_COUNT(LightNames)==UE_ARRAY_COUNT(LightPlaces));
    for(int32 I=0; I<UE_ARRAY_COUNT(LightPlaces); ++I)
    {
        auto* Light=CreateDefaultSubobject<UPointLightComponent>(LightNames[I]);
        Light->SetupAttachment(RootComponent);
        Light->SetMobility(EComponentMobility::Movable);
        Light->SetRelativeLocation(LightPlaces[I]*100.);
        Light->SetIntensityUnits(ELightUnits::Lumens);
        const bool Beacon=I==4 || I==5;
        Light->SetIntensity(Beacon?116.f:I==3?75.f:I==2?29.f:I==6?31.f:30.f);
        Light->SetLightColor(I==0 || I==5?FLinearColor(.95f,.77f,.57f):
            I==4?FLinearColor(.52f,.81f,1.f):FLinearColor(.91f,.95f,1.f));
        Light->SetSpecularScale(.36f);
        Light->SetAttenuationRadius(Beacon?570.f:I==3?1500.f:I==6?400.f:890.f);
        Light->SetMaxDrawDistance(Beacon?17000.f:7300.f);
        Light->MaxDistanceFadeRange=1400.f;
        Light->SetSourceRadius(I==3?18.f:24.f);
        Light->SetCastShadows(false);
    }
    for(int32 I=0;I<UE_ARRAY_COUNT(CeilingFixtures);++I)
    {
        const FName Name(*FString::Printf(TEXT("GalleryDiffuser%d"),I));
        auto* Light=CreateDefaultSubobject<URectLightComponent>(Name);
        Light->SetupAttachment(RootComponent);Light->SetMobility(EComponentMobility::Movable);
        Light->SetRelativeLocationAndRotation(CeilingFixtures[I]*100.,FRotator(-90.,I>=4?90.:0.,0.));
        Light->SetIntensityUnits(ELightUnits::Lumens);
        constexpr float Flux[]={90.f,73.f,82.f,95.f,76.f,86.f,59.f};
        static_assert(UE_ARRAY_COUNT(Flux)==UE_ARRAY_COUNT(CeilingFixtures));
        Light->SetIntensity(Flux[I]);
        Light->SetLightColor(I<2?FLinearColor(1.f,.86f,.68f):FLinearColor(1.f,.955f,.872f));
        Light->SetSourceWidth(143.f);Light->SetSourceHeight(52.f);
        Light->SetSpecularScale(.72f);
        Light->SetAttenuationRadius(515.f);Light->SetCastShadows(true);
        Light->SetMaxDrawDistance(6500.f);
    }
}

void ASurveyOrbitalStation::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    TArray<FTransform> Instances[KitCount];
    auto Box=[&](EKit Kit,double X,double Y,double Z,double Length,double Width,double Height)
    {
        Instances[Kit].Emplace(FQuat::Identity,FVector(X,Y,Z)*100.,FVector(Length,Width,Height));
    };
    auto Strut=[&](FVector A,FVector B,double Thickness)
    {
        Instances[Frame].Emplace((B-A).Rotation(),(A+B)*50.,FVector((B-A).Size(),Thickness,Thickness));
    };
    // A pair of radiator wings and a raised, offset service mast are visible outside the open berth.
    for(double Side : {-1.,1.})
    {
        Strut(FVector(18.,Side*2.,-2.8),FVector(18.,Side*39.,-2.8),.90);
        Strut(FVector(13.,Side*4.,-3.),FVector(18.,Side*22.,-2.8),.48);
        for(int32 I=0; I<4; ++I)
        {
            const double Y=Side*(16.+6.*I);
            const FQuat Hinge=FRotator(19.,0.,0.).Quaternion();
            const FVector Centre(19.,Y,-2.45);
            Instances[Radiator].Emplace(Hinge,Centre*100.,FVector(13.5,5.5,.25));
            Instances[Frame].Emplace(Hinge,(Centre+Hinge.RotateVector(FVector(0.,0.,.18)))*100.,FVector(13.4,.09,.10));
            Instances[Frame].Emplace(Hinge,(Centre+Hinge.RotateVector(FVector(0.,-2.7,.18)))*100.,FVector(13.5,.12,.15));
        }
    }
    Box(Shell,19.,-5.,1.0,16.,5.,6.4);
    Box(Frame,23.,-5.,9.,1.1,1.1,14.);
    Strut(FVector(16.,-6.,3.8),FVector(23.,-5.,13.5),.55);
    Box(Radiator,23.,-5.,15.2,3.8,2.1,.65);
    Box(Warm,23.,-5.,15.75,.38,.38,.38);
    Box(Deck,-4.5,0.,-2.4,17.,12.,.42);
    for(double Side : {-1.,1.})
    {
        Box(Frame,-4.,Side*5.5,-1.86,18.,.40,.60);
        for(double X : {-12.,-8.,-4.,0.,3.})
            Box(X<0.?Cold:Warm,X,Side*5.5,-1.50,.68,.31,.13);
        Strut(FVector(3.7,Side*5.2,-2.2),FVector(4.,Side*4.1,4.3),.57);
        Box(Shell,4.55,Side*3.20,-.05,.74,4.34,4.0);
    }
    Box(Shell,4.55,0.,2.97,.82,10.3,3.65);
    Box(Frame,4.05,0.,4.85,1.45,12.7,.48);
    Box(Warm,4.10,0.,4.40,.13,9.3,.10);
    for(int32 I=0;I<UE_ARRAY_COUNT(CeilingFixtures);++I)
    {
        const FVector F=CeilingFixtures[I];
        const double X=I<4?.41:1.49,Y=I<4?1.49:.41;
        Box(Frame,F.X,F.Y,F.Z+.061,X,Y,.062);
        Box(Cold,F.X,F.Y,F.Z+.023,X-.091,Y-.091,.027);
    }
    // The eye is 1.75 m above the continuous deck. Every wall has a matching physical collision surface.
    Box(Deck,13.75,0.,-2.08,19.1,4.6,.26);
    Box(Shell,13.75,0.,1.65,19.1,4.9,.24);
    Box(Shell,13.75,-2.30,-.14,19.1,.24,3.64);
    Box(Shell,11.05,2.30,-.14,13.70,.24,3.64);
    Box(Shell,23.15,0.,-.14,.26,4.65,3.64);
    Box(Deck,20.57,7.14,-2.08,5.44,10.2,.26);
    Box(Shell,20.57,7.14,1.65,5.54,10.2,.24);
    for(double X : {17.94,23.18})
    {
        Box(Shell,X,7.14,-1.35,.20,10.2,1.2);
        Box(Glazing,X,7.14,.02,.20,10.2,1.54);
        Box(Shell,X,7.14,1.21,.20,10.2,.84);
    }
    Box(Shell,20.55,12.2,-.14,5.45,.24,3.66);
    Box(Frame,20.6,11.40,-1.36,3.85,.88,1.18);
    Box(Deck,20.6,11.40,-.72,4.05,1.06,.12);
    Box(Cold,20.6,11.63,-.60,1.55,.15,.055);
    for(double X : {4.45,9.6})
    {
        Box(Frame,X,-1.67,-.23,.30,1.24,3.47);
        Box(Frame,X,1.67,-.23,.30,1.24,3.47);
        Box(Frame,X,0.,1.25,.30,2.13,.87);
    }
    Box(Warm,8.63,1.99,-.50,.55,.09,.25);
    Box(Cold,14.7,-2.10,.91,7.4,.07,.08);
    Box(Cold,20.6,7.1,1.48,.08,7.6,.05);
    // A bent stripe on the deck continues around the archive turn.
    Box(Cold,14.65,-.71,-1.94,10.6,.075,.012);
    Box(Cold,19.91,4.8,-1.94,.075,11.0,.012);
    Box(SignPlate,4.05,0.,2.93,.11,10.2,2.58);
    Box(SignPlate,9.39,0.,1.13,.08,2.07,.56);
    Box(SignPlate,22.98,.15,.55,.08,3.55,.7);
    Box(SignPlate,20.57,12.04,.59,3.85,.08,.72);
    Box(SignPlate,13.88,-2.14,.50,3.26,.07,.62);
    for(int32 I=0; I<KitCount; ++I)
    {
        Kits[I]->ClearInstances();
        Kits[I]->AddInstances(Instances[I],false);
    }
    auto Sign=[this](int32 Index,const TCHAR* Key,FVector Point,double Yaw,float Height)
    {
        Signs[Index]->SetText(Text(Key));
        Signs[Index]->SetRelativeLocationAndRotation(Point*100.,FRotator(0.,Yaw,0.));
        Signs[Index]->SetWorldSize(Height);
    };
    Sign(0,TEXT("Station.Name"),FVector(3.98,0.,3.48),180.,62.f);
    Sign(1,TEXT("Station.Berth"),FVector(3.98,0.,2.18),180.,42.f);
    Sign(2,TEXT("Station.Lock"),FVector(9.34,0.,1.10),180.,18.f);
    Sign(3,TEXT("Station.Archive"),FVector(22.92,.15,.55),180.,25.f);
    Sign(4,TEXT("Station.Archive"),FVector(20.57,11.98,.59),-90.,26.f);
    Sign(5,TEXT("Station.Lock"),FVector(13.88,-2.09,.50),90.,20.f);
}

void ASurveyOrbitalStation::BeginPlay()
{
    Super::BeginPlay();
    BerthGangway::Install(*this,Collar);
    BerthGangway::SetCollar(Collar,CollarTravel,false);
    CivilArchitecture::Place(*this,TEXT("ArchivePressureNode"),FVector(25.9,-8.6,-.26));
    if(auto* Rack=CivilArchitecture::Place(*this,TEXT("ArchiveReturnRack"),FVector(20.60,11.81,-.655)))
        Rack->SetRelativeScale3D(FVector(1.,1.,.79));
    CivilArchitecture::TaskLight(*this,FVector(20.6,11.83,.77),FVector(0.,-.33,-1.),39.f,3.5f,58.f);
    for(int I=0;I<4;++I)
        SurveyArt::PlaceSiteDetail(*this,TEXT("ArchiveBay"),FVector(995.+I*290.,0.,0.),0.f,false);
    SurveyArt::PlaceSiteDetail(*this,TEXT("SpecimenCabinet"),FVector(2250.,760.,-184.),-90.f,false);
    SurveyArt::PlaceSiteDetail(*this,TEXT("BerthServices"),FVector(560.,0.,0.),0.f,false);
    auto* Berth=SurveyArt::Attach(*this,TEXT("StationArt"),TEXT("StationBerth"));
    if(Berth)
    {
        const int Index=Berth->GetMaterialIndex(TEXT("CeramicRadiator"));
        auto* OSR=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Survey/Architecture/FieldInstruments/M_SecondSurfaceRadiator"));
        if(Index!=INDEX_NONE && OSR)Berth->SetMaterial(Index,OSR);
    }
    auto* Interior=SurveyArt::Attach(*this,TEXT("StationArt"),TEXT("StationLockGallery"));
    SurveyArt::Attach(*this,TEXT("StationArt"),TEXT("GalleryRibs"));
    auto* Counter=SurveyArt::Attach(*this,TEXT("StationArt"),TEXT("ArchiveCounter"));
    FieldPersonnel::PlaceArchivist(*this);
    if(Berth && Interior && Counter)
        for(int I=Frame;I<=Radiator;++I)
        {
            Kits[I]->SetVisibility(false);
            Kits[I]->SetCastShadow(false);
        }
    auto Leaf=[](UStaticMeshComponent& Door,const TCHAR* Name)
    {
        const FString Path=FString::Printf(TEXT("/Game/Survey/StationArt/%s.%s"),Name,Name);
        if(auto* Mesh=LoadObject<UStaticMesh>(nullptr,*Path))
        {
            Door.SetStaticMesh(Mesh);
            Door.SetMaterial(0,nullptr);
            Door.SetRelativeScale3D(FVector::OneVector);
        }
    };
    Leaf(*OuterHatch,TEXT("OuterHatch"));
    Leaf(*InnerHatch,TEXT("InnerHatch"));
}

void ASurveyOrbitalStation::SetDoor(UStaticMeshComponent& Door,bool bOpen) const
{
    if (Door.IsVisible() != bOpen) return;
    Door.SetVisibility(!bOpen);
    Door.SetCollisionEnabled(bOpen?ECollisionEnabled::NoCollision:ECollisionEnabled::QueryOnly);
}

void ASurveyOrbitalStation::SetFerryReady(bool Ready)
{
    if(FerryLamp->IsVisible()!=Ready)FerryLamp->SetVisibility(Ready);
}

void ASurveyOrbitalStation::PositionFor(const FStationVisit& Visit,const FVector& ViewerM,bool bSnap)
{
    const FTransform Frame=SurveyOrbit::FrameM(Visit.PhaseRad,GetWorld());
    const auto* Scene=GetWorld()->GetSubsystem<USurveyScene>();
    const bool Near=Visit.Attached() || (Scene && Scene->Resident==ESurveyBody::Meridian &&
        FVector::DistSquared(ViewerM,Frame.GetLocation())<FMath::Square(72000.));
    if (IsHidden()==Near) { SetActorHiddenInGame(!Near); SetActorEnableCollision(Near); bSnap=true; }
    if (!Near) { LastAccess=0xFF; return; }
    SetActorLocationAndRotation(Frame.GetLocation()*100.,Frame.GetRotation(),false,nullptr,ETeleportType::TeleportPhysics);
    SetDoor(*InnerHatch,Visit.Access==EStationAccess::Interior);
    SetDoor(*OuterHatch,Visit.Access==EStationAccess::Berthed || Visit.Access==EStationAccess::OuterLock || Visit.Access==EStationAccess::ReturnLock);
    // The collar seals against the hull only while the clamps hold the ship. It telescopes when the
    // clamps capture or release; restored checkpoints and other state changes place it directly.
    const bool Sealed=Visit.Attached() && Visit.Access!=EStationAccess::Approach;
    const uint8 Access=uint8(Visit.Access);
    const bool Clamping=(LastAccess==uint8(EStationAccess::Approach) && Visit.Access==EStationAccess::Berthed) ||
        (LastAccess==uint8(EStationAccess::Berthed) && Visit.Access==EStationAccess::Approach);
    if(LastAccess!=Access && !Clamping) bSnap=true;
    LastAccess=Access;
    const double Goal=Sealed?1.:0.;
    const double Before=CollarTravel;
    CollarTravel=bSnap?Goal:FMath::FInterpConstantTo(CollarTravel,Goal,FMath::Clamp(double(GetWorld()->GetDeltaSeconds()),0.,.1),1./1.4);
    if(CollarTravel!=Before || bSnap) BerthGangway::SetCollar(Collar,CollarTravel,Sealed && CollarTravel>=1.);
}

FVector ASurveyOrbitalStation::SweepLocal(const FVector& FromM,const FVector& ToM,const FQuat& LocalAttitude,
    const FCollisionShape& Shape,const FVector& OffsetM,FVector& Velocity) const
{
    if (FromM.Equals(ToM,.000001)) return FromM;
    const FTransform Frame=GetActorTransform();
    const FVector A=Frame.TransformPosition((FromM+OffsetM)*100.),B=Frame.TransformPosition((ToM+OffsetM)*100.);
    FHitResult Hit;
    const FQuat Rot=Frame.GetRotation()*LocalAttitude;
    if (!GetWorld()->SweepSingleByChannel(Hit,A,B,Rot,ECC_GameTraceChannel1,Shape)) return ToM;
    const FVector N=Frame.InverseTransformVectorNoScale(Hit.Normal).GetSafeNormal();
    Velocity-=N*FMath::Min(0.,FVector::DotProduct(Velocity,N));
    if (Hit.bStartPenetrating) return FromM+N*(double(Hit.PenetrationDepth)*.01+.004);
    const FVector Contact=FMath::Lerp(FromM,ToM,FMath::Max(0.,double(Hit.Time)-.002));
    const FVector Rest=ToM-Contact,Slide=Rest-N*FMath::Min(0.,FVector::DotProduct(Rest,N));
    const FVector Start=Frame.TransformPosition((Contact+OffsetM)*100.);
    FHitResult Wall;
    if (!Slide.IsNearlyZero() && !GetWorld()->SweepSingleByChannel(Wall,Start,Start+Frame.TransformVectorNoScale(Slide*100.),Rot,ECC_GameTraceChannel1,Shape))
        return Contact+Slide;
    return Contact;
}

FVector ASurveyOrbitalStation::MoveInside(const FVector& FromM,const FVector& ToM) const
{
    FVector V=ToM-FromM;
    return SweepLocal(FromM,ToM,FQuat::Identity,FCollisionShape::MakeCapsule(31.f,77.f),FVector(0.,0.,-.73),V);
}

FVector ASurveyOrbitalStation::MoveShip(const FVector& FromM,const FVector& ToM,const FQuat& LocalAttitude,FVector& Velocity,double GearExtension) const
{
    // The pilot's error coordinates are berth-relative. Sweep in station coordinates and return to them.
    const FTransform& Berth=SurveyOrbit::BerthM();
    const FQuat Attitude=Berth.GetRotation()*LocalAttitude;
    const FVector From=Berth.TransformPosition(FromM);
    FVector End=Berth.TransformPosition(ToM);
    FVector StationVelocity=Berth.TransformVectorNoScale(Velocity);
    TArray<FBox> Envelope;
    SurveyOrbit::HullEnvelopeM(Envelope,GearExtension);
    for(const FBox& Part:Envelope)
        End=SweepLocal(From,End,Attitude,FCollisionShape::MakeBox(Part.GetExtent()*100.),
            Attitude.RotateVector(Part.GetCenter()),StationVelocity);
    Velocity=Berth.InverseTransformVectorNoScale(StationVelocity);
    return Berth.InverseTransformPosition(End);
}

bool ASurveyOrbitalStation::ShipObstructed(const FVector& ShipM,const FQuat& LocalAttitude,double GearExtension) const
{
    const FTransform& Berth=SurveyOrbit::BerthM();
    const FTransform Frame=GetActorTransform();
    const FQuat Attitude=Berth.GetRotation()*LocalAttitude;
    const FVector Datum=Berth.TransformPosition(ShipM);
    TArray<FBox> Envelope;
    SurveyOrbit::HullEnvelopeM(Envelope,GearExtension);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(BerthEnvelope),false);
    for(TActorIterator<AActor> It(GetWorld());It;++It)
        if(*It!=this && !It->IsA<ASurveyOrbitalStation>()) Query.AddIgnoredActor(*It);
    for(const FBox& Part:Envelope)
    {
        TArray<FOverlapResult> Hits;
        if(GetWorld()->OverlapMultiByChannel(Hits,Frame.TransformPosition((Datum+Attitude.RotateVector(Part.GetCenter()))*100.),
            Frame.GetRotation()*Attitude,ECC_GameTraceChannel1,FCollisionShape::MakeBox(Part.GetExtent()*100.),Query))
        {
            for(const auto& Hit:Hits) if(Hit.bBlockingHit)
                UE_LOG(LogTemp,Verbose,TEXT("Berth clearance: hull section %s, gear %.2f, station %s instance %d"),
                    *Part.GetCenter().ToCompactString(),GearExtension,*GetNameSafe(Hit.GetComponent()),Hit.GetItemIndex());
            return true;
        }
    }
    return false;
}

void ASurveyOrbitalStation::DeckSurfaces(TArray<FTransform>& Out) const
{
    // The crew solver needs the authored structural surfaces even while another camera
    // is outside the station streaming radius. Lights and signs have no load-bearing faces.
    for(int32 Index=0;Index<Warm;++Index)
    {
        const auto& Kit=Kits[Index];
        for(int I=0; I<Kit->GetInstanceCount(); ++I)
        {
            FTransform Local;
            if(Kit->GetInstanceTransform(I,Local,false)) Out.Add(Local);
        }
    }
    for(const auto* Door:{OuterHatch.Get(),InnerHatch.Get()})
        if(Door && Door->GetCollisionEnabled()!=ECollisionEnabled::NoCollision)
        {
            const FBox Bounds=Door->GetStaticMesh()->GetBoundingBox();
            const FTransform T=Door->GetRelativeTransform();
            Out.Emplace(T.GetRotation(),T.TransformPosition(Bounds.GetCenter()),T.GetScale3D()*Bounds.GetSize()*.01);
        }
}
