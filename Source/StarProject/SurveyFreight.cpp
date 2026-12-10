#include "SurveyFreight.h"
#include "SurveySettlement.h"
#include "SurveyTerrain.h"
#include "EngineUtils.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/DecalComponent.h"
#include "Engine/World.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

ASurveyFreight::ASurveyFreight()
{
    for(const TCHAR* Name:{TEXT("Cube"),TEXT("Cylinder"),TEXT("FieldCabin"),TEXT("ISOBox"),TEXT("Drill"),TEXT("Silo"),TEXT("Belt"),TEXT("Gantry"),TEXT("ServiceRoad"),TEXT("ServicePod"),TEXT("Manifold"),TEXT("GrateRun"),TEXT("BerthPanels"),TEXT("ApronPlates"),TEXT("OpsPylon"),TEXT("RefineryGate"),TEXT("TransferHall"),TEXT("BasaltBlock"),TEXT("BrokenSlab"),TEXT("Talus")})
    {
        const FString N=Name;
        const FString Path=N==TEXT("Cube") || N==TEXT("Cylinder")?TEXT("/Engine/BasicShapes/")+N:
            N==TEXT("BasaltBlock") || N==TEXT("BrokenSlab") || N==TEXT("Talus")?TEXT("/Game/Survey/Geology/")+N:TEXT("/Game/Survey/Freight/SM_")+N;
        ConstructorHelpers::FObjectFinder<UStaticMesh> Asset(*Path);
        Meshes.Add(Name,Asset.Object);
    }
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Center(TEXT("/Game/Survey/Freight/Center/SM_LogisticsCenter.SM_LogisticsCenter"));
    Meshes.Add(TEXT("LogisticsCenter"),Center.Object);
    for(const TCHAR* Name : {TEXT("Workroom"),TEXT("PodRoom"),TEXT("ControlRoom"),TEXT("PressureLeaf"),
        TEXT("ISOBlue"),TEXT("PumpHeader"),TEXT("YardLight")})
    {
        ConstructorHelpers::FObjectFinder<UStaticMesh> Asset(*(FString(TEXT("/Game/Survey/Freight/SM_"))+Name));
        Meshes.Add(Name,Asset.Object);
    }
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Glass(TEXT("/Game/Survey/Port/M_ArcadeGlass"));
    Finishes.Add(TEXT("Window"),Glass.Object);
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Contact(TEXT("/Game/Survey/Freight/M_FreightContact"));
    Finishes.Add(TEXT("Contact"),Contact.Object);
    for(const TCHAR* Name:{TEXT("Asphalt"),TEXT("Alloy"),TEXT("IceLight"),TEXT("AmberLight"),TEXT("Paint"),TEXT("ZincCladding"),TEXT("SolarRibbon"),TEXT("Bronze"),TEXT("Steel"),TEXT("Oxide")})
    {
        const FString N=Name,Prefix=N==TEXT("Oxide")?TEXT("/Game/Survey/Freight/M_"):TEXT("/Game/Survey/Port/M_");
        ConstructorHelpers::FObjectFinder<UMaterialInterface> Asset(*(Prefix+N));
        Finishes.Add(Name,Asset.Object);
    }
}
void ASurveyFreight::Initialize()
{
    if(!Catalog.IsEmpty())return;
    FFreightGround Ground; Ground.Read(GetWorld());
    Catalog=FreightCatalog::Generate(FFreightSettings::Read(),Ground);
    // Keep the existing open counter and its quest interaction accessible.
    for(TActorIterator<ASurveySettlement> Site(GetWorld());Site;++Site)
    {
        const bool Quarry=Site->IsQuarry();
        const FVector Entry=Site->GetActorTransform().TransformPosition(FVector(Quarry?-840.:1340.,-435.,22.));
        const FQuat Facing=Site->GetActorQuat()*FRotator(0.,90.,0.).Quaternion();
        AddInterior(INDEX_NONE,**Site,FTransform(Facing,Entry),EStationRoom::Control,
            Quarry ? TEXT("QUARRY 04  /  CORE LAB") : TEXT("EXCHANGE  /  RECORDS"));
    }
}

void ASurveyFreight::AddInterior(int Index, AActor& Building, const FTransform& Frame, EStationRoom Kind, const FString& Label)
{
    FStationRoom& Room=Interiors.FindOrAdd(Index).AddDefaulted_GetRef();
    Room.Frame=Frame;
    Room.Kind=Kind;
    Room.Label=Label;
    Room.Install(Building,Meshes.FindChecked(Room.Lining()),Meshes.FindChecked(TEXT("PressureLeaf")),
        Meshes.FindChecked(TEXT("Cube")),Finishes.FindChecked(TEXT("Window")));
}

const TArray<FStationRoom>& ASurveyFreight::StationRooms(int Index) const
{
    static const TArray<FStationRoom> Empty;
    const auto* Group=Interiors.Find(Index);
    return Group ? *Group : Empty;
}

void ASurveyFreight::AdvanceAirlocks(FVector Eye, float Seconds)
{
    for(auto& Group:Interiors)
        for(auto& Room:Group.Value) Room.Advance(Eye,Seconds);
}

bool ASurveyFreight::UseAirlock(FVector Eye, bool Vent)
{
    for(auto& Group:Interiors)
        for(auto& Room:Group.Value) if(Room.Use(Eye,Vent)) return true;
    return false;
}

void ASurveyFreight::RestoreAirlock(FVector Eye)
{
    for(auto& Group:Interiors)
        for(auto& Room:Group.Value) Room.RestoreThreshold(Eye);
}

FString ASurveyFreight::AirlockHint(FVector Eye) const
{
    for(const auto& Group:Interiors)
        for(const auto& Room:Group.Value)
        {
            const FString Hint=Room.Hint(Eye);
            if(!Hint.IsEmpty()) return Hint;
        }
    return {};
}
int ASurveyFreight::RegionHub(int Region) const {return Catalog.IndexOfByPredicate([Region](const auto& S){return S.Hub() && S.Region==Region;});}
int ASurveyFreight::ByCode(const FString& Code) const {return Catalog.IndexOfByPredicate([&](const auto& S){return S.Code==Code;});}
int ASurveyFreight::LoadedTier(int Index) const {return Tiers.FindRef(Index);}
int ASurveyFreight::TerminalAt(FVector P) const
{
    for(const auto& Pair:Tiers) if(Pair.Value==3 && FVector::DistSquared(P,Catalog[Pair.Key].Desk())<FMath::Square(350.))return Pair.Key;
    return INDEX_NONE;
}
void ASurveyFreight::Stream(FVector P,FVector Vessel)
{
    if(P.Equals(PreviousPilot,1000.) && Vessel.Equals(PreviousVessel,1000.))return;
    PreviousPilot=P; PreviousVessel=Vessel;
    for(int I=0;I<Catalog.Num();++I)
    {
        const auto& S=Catalog[I]; const FVector C=S.Frame.GetLocation();
        const double Distance=.01*FMath::Sqrt(FMath::Min(FVector::DistSquared(C,P),FVector::DistSquared(C,Vessel)));
        const int Old=LoadedTier(I);
        const double Radius=S.Hub()?2020.:S.HalfExtent().Size();
        auto Within=[&](double Range,int Tier){return Distance<Radius+Range*(Old>=Tier?1.15:1.);};
        const int Tier=Within(600.,3)?3:Within(S.Hub()?6100.:2600.,2)?2:Within(S.Hub()?23500.:9000.,1)?1:0;
        if(Tier!=Old){
            if(AActor* A=Loaded.FindRef(I)){Interiors.Remove(I);A->Destroy();Loaded.Remove(I);Tiers.Remove(I);LocalCollision.Remove(I);}
            if(Tier){Build(I,Tier);Tiers.Add(I,Tier);}
        }
        if(auto* Zones=LocalCollision.Find(I)){
            for(const auto& Entry:*Zones)if(auto* Layer=Entry.Get()){
                const FBox Box=Layer->Bounds.GetBox();
                const bool Near=FMath::Min(Box.ComputeSquaredDistanceToPoint(P),Box.ComputeSquaredDistanceToPoint(Vessel))<FMath::Square(48000.);
                const auto Mode=Near?ECollisionEnabled::QueryOnly:ECollisionEnabled::NoCollision;
                if(Layer->GetCollisionEnabled()!=Mode) Layer->SetCollisionEnabled(Mode);
            }
        }
    }
    for(auto& Group:Interiors)
        for(auto& Room:Group.Value)
        {
            const FVector Entry=Room.Frame.GetLocation();
            const double Range=FMath::Min(FVector::DistSquared(Entry,P),FVector::DistSquared(Entry,Vessel));
            Room.SetNear(Range<FMath::Square(Room.IsNear()?18000.:15000.));
        }
}
void ASurveyFreight::Build(int Index,int Tier)
{
    const auto& S=Catalog[Index];
    auto* A=GetWorld()->SpawnActor<AActor>();
    A->Tags.Add(FName(*S.Code));
    auto* Root=NewObject<USceneComponent>(A); A->SetRootComponent(Root);Root->SetMobility(EComponentMobility::Movable);
    Root->RegisterComponent();A->SetActorTransform(S.Frame); Loaded.Add(Index,A);
    struct FBatch {FName Mesh,Finish;bool Solid;TArray<FTransform> Transforms;};
    TMap<FString,FBatch> Batches;
    auto Instance=[&](FName Mesh,FName Finish,FVector World,FQuat Rotation,FVector Size,bool Solid){
        FString Key=Mesh.ToString()+TEXT("_")+Finish.ToString()+(Solid?TEXT("_solid"):TEXT("_trim"));
        const FVector Local=S.Frame.InverseTransformPosition(World);
        if(S.Hub() && Tier==3 && Solid)
            Key+=FString::Printf(TEXT("_%d_%d"),FMath::FloorToInt(Local.X/40000.),FMath::FloorToInt(Local.Y/40000.));
        auto& Batch=Batches.FindOrAdd(Key);
        Batch.Mesh=Mesh;Batch.Finish=Finish;Batch.Solid=Solid;
        Batch.Transforms.Add(FTransform(S.Frame.GetRotation().Inverse()*Rotation,Local,Size));
    };
    const FVector XAxis=S.Frame.GetUnitAxis(EAxis::X);
    auto Form=[&](const TCHAR* Mesh,const TCHAR* Finish,double X,double Y,double Height,FVector Size,double Yaw=0.,bool Solid=true){
        const FVector P=S.At(X,Y,Height),U=P.GetSafeNormal();
        const FQuat Rot=FRotationMatrix::MakeFromZX(U,XAxis.RotateAngleAxis(Yaw,U)).ToQuat();
        Instance(Mesh,Finish,P,Rot,Size,Solid);
    };
    // Fit long paving and foundations to the triangulated ground at each module, including crossfall.
    auto Slab=[&](const TCHAR* Mat,double X,double Y,double W,double D,double H,double Lift=0.,bool Solid=true){
        const FVector Origin=S.At(X,Y);
        const FVector Along=(S.At(X+W*.5,Y)-S.At(X-W*.5,Y)).GetSafeNormal();
        const FVector Across=(S.At(X,Y+D*.5)-S.At(X,Y-D*.5)).GetSafeNormal();
        const FQuat Rot=FRotationMatrix::MakeFromXY(Along,Across).ToQuat();
        Instance(TEXT("Cube"),Mat,Origin+Origin.GetSafeNormal()*(Lift+H*.5)*100.,Rot,{W,D,H},Solid);
        if(!S.Hub() && Tier>=2 && FCString::Strcmp(Mat,TEXT("Asphalt"))==0)
        {
            const int Columns=FMath::Max(1,FMath::RoundToInt(W/12.)),Rows=FMath::Max(1,FMath::RoundToInt(D/12.));
            const FVector Tile(W/Columns/12.,D/Rows/12.,1.);
            for(int Col=0;Col<Columns;++Col)for(int Row=0;Row<Rows;++Row)
            {
                const FVector Local((Col+.5)*W/Columns-W*.5,(Row+.5)*D/Rows-D*.5,H+.008);
                Instance(TEXT("ApronPlates"),NAME_None,Origin+Origin.GetSafeNormal()*Lift*100.+Rot.RotateVector(Local*100.),Rot,Tile,false);
            }
        }
    };
    auto Kit=[&](const TCHAR* Mesh,double X,double Y,double Z=0.,double Yaw=0.,FVector Scale=FVector::OneVector){
        Form(Mesh,TEXT(""),X,Y,Z,Scale,Yaw);
    };
    // The lower corner fittings sit 2 cm above the FBX origin. Adjacent
    // containers meet at the castings, independently of the corrugated roof.
    const double StackHeight=Meshes.FindChecked(TEXT("ISOBox"))->GetBounds().BoxExtent.Z*.02;
    auto Contact=[&](double X,double Y,double Along,double Across,double Yaw=0.){
        if(Tier!=3)return;
        const FVector Ground=S.At(X,Y),Up=Ground.GetSafeNormal();
        auto* Stain=NewObject<UDecalComponent>(A);
        Stain->SetupAttachment(Root);
        Stain->SetDecalMaterial(Finishes.FindChecked(TEXT("Contact")));
        Stain->DecalSize=FVector(65.,Across*50.,Along*50.);
        Stain->SetFadeScreenSize(.007f);
        Stain->RegisterComponent();
        Stain->SetWorldLocationAndRotation(Ground,
            FRotationMatrix::MakeFromXZ(-Up,XAxis.RotateAngleAxis(Yaw,Up)).ToQuat());
    };
    auto RoomAt=[&](FVector Origin,double Yaw,FVector Offset,EStationRoom Kind,const TCHAR* RoomName,FVector Scale=FVector::OneVector)
    {
        const FVector Up=Origin.GetSafeNormal();
        const FQuat Q=FRotationMatrix::MakeFromZX(Up,XAxis.RotateAngleAxis(Yaw,Up)).ToQuat();
        FVector Sill=Origin+Q.RotateVector(Offset*Scale*100.);
        if(Kind==EStationRoom::Control)
            Sill=Sill.GetSafeNormal()*(SurveyTerrain::GroundRadius(Sill)+23.);
        if(Tier==3)
            AddInterior(Index,*A,FTransform(Q,Sill,Scale),Kind,S.Code+TEXT("  /  ")+RoomName);
        else
        {
            // From a distance, cover the opening with a single recessed facade.
            const bool Large=Kind==EStationRoom::Control;
            const FVector Size=Large?FVector(.48,6.49,5.5):FVector(.13,1.86,2.37);
            Instance(TEXT("Cube"),TEXT("Steel"),Sill+Q.GetUpVector()*(Large?178.:116.*Scale.Z),Q,Scale*Size,false);
        }
    };
    auto ServicePod=[&](double X,double Y)
    {
        Kit(TEXT("ServicePod"),X,Y,0.,90.);
        Contact(X,Y,10.1,5.9,90.);
        RoomAt(S.At(X,Y),90.,{-3.445,0.,.525},EStationRoom::Pod,TEXT("SERVICE"));
    };
    auto StaffCabin=[&](double X,double Y,double Yaw,FVector Scale=FVector::OneVector){
        const FVector2D Along=FVector2D(1.,0.).GetRotated(Yaw),Across(-Along.Y,Along.X);
        const FVector Base=S.At(X,Y),Up=Base.GetSafeNormal();
        auto Foot=[&](double A,double B){return FVector2D(X,Y)+Along*(A*Scale.X)+Across*(B*Scale.Y);};
        const FVector2D Toe=Foot(-11.91,0.);
        const double Lift=FMath::Max(.035,(S.At(Toe.X,Toe.Y,.19)-Base).Dot(Up)*.01);
        Kit(TEXT("FieldCabin"),X,Y,Lift,Yaw,Scale);
        RoomAt(S.At(X,Y,Lift),Yaw,{-5.74,0.,1.745},EStationRoom::Workroom,
            Scale.X>1. ? TEXT("MAINTENANCE") : S.Hub()?TEXT("CREW") : TEXT("FIELD OPS"),Scale);
        if(Tier<2)return;
        // Concrete shoes support level jacks on crossfall. Set the entrance
        // from the height at the actual first tread, where the grating meets it.
        auto Footing=[&](double A,double B,double Width,double Depth){
            const FVector2D F=Foot(A,B);
            const double H=Lift+(Base-S.At(F.X,F.Y)).Dot(Up)*.01;
            if(H>.008)Form(TEXT("Cube"),TEXT("Steel"),F.X,F.Y,H*.5,{Width*Scale.X,Depth*Scale.Y,H},Yaw);
        };
        for(double A:{-4.4,.15,4.4})for(double B:{-2.35,2.35})Footing(A,B,1.31,1.15);
        // FBX's lateral axis is reversed by the Unreal import.
        Footing(-4.3,-3.52,.94,1.01);
        Contact(X,Y,16.9*Scale.X,10.*Scale.Y,Yaw);
        const auto Landing=Foot(-8.88,0.);
        Contact(Landing.X,Landing.Y,10.*Scale.X,5.9*Scale.Y,Yaw);
        for(double AlongFoot:{-4.4,.15,4.4})for(double AcrossFoot:{-2.35,2.35}){
            const auto F=Foot(AlongFoot,AcrossFoot);
            Contact(F.X,F.Y,2.82*Scale.X,2.41*Scale.Y,Yaw);
        }
        if(Tier==3){
            FRandomStream Dust(9365+Index*17+FMath::RoundToInt(X*10.));
            for(int J=0;J<42;++J){
                const double AlongFoot=Dust.FRandRange(-11.8f,5.89f);
                const double Row=(AlongFoot<-5.6?1.98:3.10)+Dust.FRandRange(.0f,1.88f);
                const auto F=Foot(AlongFoot,J%2?Row:-Row);
                const double Size=Dust.FRandRange(.035f,.182f);
                Form(TEXT("Talus"),TEXT(""),F.X,F.Y,-Size*.13,{Size,Size*.83,Size*.69},J*137.,false);
            }
        }
    };
    auto Downlight=[&](FVector P,FVector Aim,FLinearColor Color,float Lumens,float Radius){
        if(Tier!=3)return;
        auto* Light=NewObject<USpotLightComponent>(A);
        Light->SetupAttachment(Root);Light->RegisterComponent();
        Light->SetWorldLocationAndRotation(P,(Aim-P).Rotation());
        Light->SetIntensityUnits(ELightUnits::Lumens);Light->SetIntensity(Lumens);
        Light->SetLightColor(Color);Light->SetInnerConeAngle(22.f);Light->SetOuterConeAngle(45.f);
        Light->SetAttenuationRadius(Radius*100.f);Light->SetSourceRadius(31.f);
        Light->SetSpecularScale(.22f);Light->SetCastShadows(false);Light->MaxDrawDistance=22000.f;
    };
    auto Mast=[&](double X,double Y,double H){
        Form(TEXT("Cylinder"),TEXT("Steel"),X,Y,H*.5,{H*.058,H*.058,H});
        Form(TEXT("Cube"),TEXT("Oxide"),X,Y,H*.82,{H*.11,H*.10,H*.22});
        Form(TEXT("Cube"),TEXT("IceLight"),X,Y,H,{H*.13,H*.13,H*.045},0,false);
    };
    if(S.Hub())
    {
        for(double Y:{-810.,0.,810.})
        {
            for(double X:{-1100.,1100.})
            {
                // Warehouses and portal cranes identify the berth groups from orbit.
                for(int Bay=-2;Bay<=2;++Bay)
                {
                    Kit(TEXT("TransferHall"),X+Bay*78.,Y+270.,0.,90.,{1.84,1.047,1.14});
                    RoomAt(S.At(X+Bay*78.,Y+270.),90.,{-42.42*1.84,-12.*1.047,0.},
                        EStationRoom::Control,TEXT("RECEIVING"));
                }
                Kit(TEXT("Gantry"),X,Y+105.,0,0,FVector(2.4,2.4,2.1));

            }
        }
        for(double X:{-1440.,1440.})for(double Y:{-1290.,1290.})Mast(X,Y,83.);
        // The interchange fits between the main berth and the southern cargo bank.
        const FVector2D Center=FreightCatalog::InterchangeOffset;
        Kit(TEXT("LogisticsCenter"),Center.X,Center.Y);
        RoomAt(S.At(Center.X,Center.Y),180.,{-84.24,8.,0.},EStationRoom::Control,TEXT("LOGISTICS"));
        if(Tier==3){
            const FVector Anchor=S.At(Center.X,Center.Y);
            const FQuat Basis=FRotationMatrix::MakeFromZX(Anchor.GetSafeNormal(),XAxis).ToQuat();
            auto Flood=[&](FVector Mount,FVector Aim,FLinearColor Color,float Lumens,float Range){
                auto* Light=NewObject<USpotLightComponent>(A);
                Light->SetupAttachment(Root);Light->RegisterComponent();
                Light->SetWorldLocationAndRotation(Anchor+Basis.RotateVector(Mount*100.),Basis*(Aim-Mount).Rotation().Quaternion());
                Light->SetIntensityUnits(ELightUnits::Lumens);Light->SetIntensity(Lumens);Light->SetLightColor(Color);
                Light->SetInnerConeAngle(22.f);Light->SetOuterConeAngle(48.f);Light->SetAttenuationRadius(Range*100.f);
                Light->SetCastShadows(false);Light->SetSourceRadius(65.f);Light->SetSpecularScale(.12f);Light->MaxDrawDistance=85000.f;
            };
            for(double Side:{-1.,1.}){
                Flood({43.5,-1.45+Side*4.7,63.2},{43.5,-1.45+Side*2.2,50.},FLinearColor(1.f,.80f,.53f),6700.f,32.f);
                Flood({-7.,Side*19.,23.},{-17.,Side*31.,7.},FLinearColor(1.f,.82f,.60f),4600.f,42.f);
                Flood({-34.,Side*54.,13.},{-17.,Side*65.,5.},FLinearColor(.64f,.80f,1.f),3600.f,36.f);
            }
        }
        Kit(TEXT("RefineryGate"),0.,92.,0.,90.);
        for(double Sign:{-1.,1.})Contact(Sign*26.,77.,31.,18.);
        RoomAt(S.At(0.,92.),90.,{-16.19,-24.,0.},EStationRoom::Control,TEXT("REFINERY"));
        RoomAt(S.At(0.,92.),90.,{-19.55,26.30,0.},EStationRoom::Control,TEXT("SECURITY"));
        StaffCabin(53.,49.,90.);
        if(Tier>=2){
            for(double Side:{-1.,1.}){
                Downlight(S.At(Side*14.85,59.25,10.12),S.At(Side*10.9,63.,.2),{1.f,.86f,.70f},5700.f,19.f);
                Downlight(S.At(Side*12.46,79.,6.29),S.At(Side*10.72,76.5,.25),{.73f,.84f,1.f},3650.f,12.f);
            }
            Slab(TEXT("Asphalt"),0.,66.,34.,72.,.18);
            for(int Segment=0;Segment<6;++Segment){
                const double Y=36.+Segment*12.;
                const FVector Along=(S.At(0,Y+6.)-S.At(0,Y-6.)).GetSafeNormal();
                const FVector Across=(S.At(-8.,Y)-S.At(8.,Y)).GetSafeNormal();
                Instance(TEXT("ServiceRoad"),NAME_None,S.At(0,Y,.22),
                    FRotationMatrix::MakeFromXY(Along,Across).ToQuat(),{1.,1.97,1.},false);
            }
        }
        if(Tier>=2)
        {
            for(double Y:{-810.,0.,810.}){
                for(int I=-5;I<=5;++I)Slab(TEXT("Asphalt"),I*251.,Y+62.,251.1,67.,.14);
                for(double X:{-960.,960.}){
                    Slab(TEXT("Asphalt"),X,Y+126.,360.,142.,.12);
                    for(double DX:{-137.,137.})Mast(X+DX,Y+82.,21.);
                }
            }
            for(int I=-5;I<=5;++I){
                for(double Y:{-1140.,-250.,530.,1150.})Slab(TEXT("Asphalt"),I*260.,Y,260.1,24.,.15);
                for(double X:{-620.,620.})Slab(TEXT("Asphalt"),X,I*238.,24.,238.1,.15);
            }
            for(int Row=-1;Row<=1;++Row)for(int Bank:{-1,1})
            {
                const double X=Bank*350.,Y=Row*810.+180.;
                Slab(TEXT("Asphalt"),X,Y,411.,235.,.18);
                for(int Lane=0;Lane<5;++Lane)for(int Stack=0;Stack<12;++Stack)
                {
                    const double CX=X-180.+Stack*31.,CY=Y-80.+Lane*36.;
                    if(Tier==3){
                        for(int File=0;File<3;++File)for(int L=0;L<2+(Stack+Lane+File+S.Variant)%3;++L)
                            Kit((Lane+Stack*3+File+L+S.Variant)%5==0?TEXT("ISOBlue"):TEXT("ISOBox"),
                                CX+File*6.5,CY+(Stack%2)*2.8,.16+L*StackHeight);
                    }else Form(TEXT("Cube"),TEXT("ZincCladding"),CX,CY,4.,{6.1,2.5,8.});
                }
                Kit(TEXT("Gantry"),X-220.,Y,0,90.,FVector(1.65));
            }
        }
    }
    else
    {
        const bool M=S.Scale==EFreightScale::Medium;
        const double F=S.FaceX(),Side=S.Variant%2?1.:-1.;
        const bool Rubble=S.Commodity.Contains(TEXT("aggregate")),Slabs=S.Commodity.Contains(TEXT("slab")) || S.Commodity.Contains(TEXT("ejecta"));
        const double CabinX=M?-15.:-7., CabinY=M?42.:31.;
        StaffCabin(CabinX,CabinY,90.);
        ServicePod(CabinX+8.9,CabinY+1.2);
        if(M){
            StaffCabin(6.,47.,180.);
            ServicePod(21.,48.);
        }
        Kit(TEXT("YardLight"),M?16.:13.,M?39.:29.,0.,90.);
        Kit(Rubble || Slabs?TEXT("Belt"):TEXT("Drill"),F-6.,-3.,0,Slabs?25.:0.);
        if(M){
            for(int I=0;I<2+S.Variant%2;++I)Kit(TEXT("Silo"),42.+I*10.,28.);
            Kit(TEXT("Gantry"),-42.,-41.,0,0,FVector(.8));
            StaffCabin(-66.,-61.,0,{1.65,1.4,1.3});
        }
        if(Tier>=2)
        {
            // Short grating modules follow the actual ground from the ramp to the drill side.
            auto Walkway=[&](FVector2D From,FVector2D To,double Lift){
                const FVector2D Delta=To-From;
                const double Length=Delta.Size();
                const int Count=FMath::Max(1,FMath::RoundToInt(Length/4.));
                const double Yaw=FMath::RadiansToDegrees(FMath::Atan2(Delta.Y,Delta.X));
                for(int J=0;J<Count;++J){
                    const FVector2D Where=From+Delta*((J+.5)/Count);
                    Kit(TEXT("GrateRun"),Where.X,Where.Y,Lift,Yaw,{Length/(4.*Count),1.,1.});
                }
            };
            const double SpineY=M?27.:16.6;
            Walkway({CabinX,CabinY-12.},{CabinX,SpineY},.19);
            Walkway({CabinX,SpineY},{CabinX,M?18.:14.5},.19);
            Walkway({CabinX,SpineY},{F-8.,SpineY},.19);
            Walkway({F-8.,SpineY},{F-8.,4.},.18);
            if(M){
                Walkway({18.,SpineY},{18.,47.},.19);
                // The orange cabin court and the pump rows share a continuous
                // grating loop, as seen from the air in the outpost reference.
                Walkway({24.5,SpineY},{24.5,54.},.19);
                Walkway({24.5,54.},{F-8.,54.},.19);
                Walkway({F-8.,54.},{F-8.,SpineY},.19);
            }
            for(int J=0;J<(M?6:3);++J)
                Kit(TEXT("Manifold"),F-14.+(J%3)*7.3,SpineY+5.4+(J/3)*7.2,0.,45.+S.Variant*15.);
            if(M){
                for(int Row=0;Row<2;++Row)for(int Col=0;Col<3;++Col)
                    Kit(TEXT("Manifold"),42.+Col*8.,43.+Row*6.,0.,45.+Row*90.);
                Kit(TEXT("PumpHeader"),31.,34.);
                Kit(TEXT("PumpHeader"),31.,49.,0.,180.);
                Kit(TEXT("PumpHeader"),48.,59.,0.,180.);
                Kit(TEXT("YardLight"),25.6,56.1,0.,-90.);
                Kit(TEXT("YardLight"),68.2,55.8,0.,-90.);
                // The secondary service deck, pedestrian link and cargo court
                // sit outside the registered berth and the ship's glide corridor.
                const FVector Base=S.At(18.,-47.);
                const FQuat Slope=FRotationMatrix::MakeFromXY(S.At(35.,-47.)-S.At(1.,-47.),
                    S.At(18.,-35.)-S.At(18.,-59.)).ToQuat();
                const FVector Normal=Slope.GetUpVector();
                Instance(TEXT("Cube"),TEXT("Asphalt"),Base+Normal*8.,Slope,{34.,24.,.16},true);
                Instance(TEXT("BerthPanels"),NAME_None,Base+Normal*18.,Slope,{34./36.,24./26.,1.},false);
                Walkway({18.,-18.},{18.,-35.},.16);
                Walkway({18.,-26.},{46.,-26.},.16);
                Walkway({46.,-26.},{46.,-7.},.16);
                Kit(TEXT("YardLight"),41.,-34.,0.,180.);
                Kit(TEXT("PumpHeader"),33.,-20.,0.,180.);
                Slab(TEXT("Asphalt"),-44.,48.,38.,25.,.13);
                Walkway({-44.,35.5},{-44.,SpineY},.16);
                Walkway({-44.,SpineY},{CabinX,SpineY},.16);
                for(int Row=0;Row<3;++Row)for(int File=0;File<4;++File){
                    const double TX=-58.+File*9.,TY=39.+Row*7.3;
                    const int Pattern=(Row*4+File+S.Variant)%5;
                    if(Pattern==0 && Row==2)continue;
                    Kit(Pattern==1?TEXT("ISOBlue"):TEXT("ISOBox"),TX,TY,.14);
                    Kit(Pattern==2?TEXT("ISOBlue"):TEXT("ISOBox"),TX,TY+2.67,.14);
                    if(Pattern>=2)Kit(Pattern==4?TEXT("ISOBox"):TEXT("ISOBlue"),TX,TY,.14+StackHeight);
                    Contact(TX,TY+1.34,8.64,6.96);
                }
            }else{
                Kit(TEXT("PumpHeader"),26.,23.,0.,180.);
                Kit(TEXT("ISOBox"),-19.,35.7);
                Kit(TEXT("ISOBlue"),-19.,35.7,StackHeight);
                Kit(TEXT("ISOBox"),-26.,35.7);
                Contact(-22.5,35.7,18.,5.25);
                Kit(TEXT("YardLight"),-27.6,32.,0.,180.);
            }
            Slab(TEXT("Asphalt"),M?44.:30.,-3.,M?63.:29.,10.,.15);
            Slab(TEXT("Steel"),M?35.:24.,M?5.:-9.,3.8,M?49.:18.,.12);
            Slab(TEXT("Asphalt"),M?-14.:4.,M?30.:21.,M?60.:19.,M?23.:16.,.12);
            Slab(TEXT("Alloy"),2.,M?23.:16.,2.8,M?23.:9.,.18);
            // Low retaining benches flank the extraction cut. The open end feeds the belt.
            for(int I=-3;I<=3;++I){
                const double Angle=I*.43;
                Form(TEXT("Cube"),TEXT("Bronze"),F+11.*FMath::Cos(Angle),11.*FMath::Sin(Angle),.45,{.95,5.2,.9},FMath::RadiansToDegrees(Angle));
                Form(TEXT("Cube"),TEXT("Alloy"),F+13.*FMath::Cos(Angle),13.*FMath::Sin(Angle),1.,{.6,5.8,2.},FMath::RadiansToDegrees(Angle));
            }
            Slab(TEXT("Asphalt"),M?-39.:24.,M?-40.:-16.,M?73.:31.,M?32.:15.,.13);
            const int Layout=S.Variant%3;
            const double StoreX=M?-66.:22.,StoreY=M?-50.:-20.;
            if(Layout!=0)Slab(TEXT("Asphalt"),StoreX+(M?22.:5.),StoreY-(M?8.:5.),M?42.:16.,M?15.:8.,.14);
            Kit(TEXT("Belt"),F-20.,-5.,0,180.);
            if(Slabs){
                // A horizontal rail carriage drives a vertical cutting wheel into the slab.
                for(double Y:{2.5,5.5})Slab(TEXT("Steel"),F,Y,10.,.3,.25);
                Form(TEXT("Cube"),TEXT("Oxide"),F,4.,1.8,{4.5,3.6,3.1});
                const FVector Saw=S.At(F+2.6,2.,2.);
                Instance(TEXT("Cylinder"),TEXT("Alloy"),Saw,S.Frame.GetRotation()*FQuat(FVector::XAxisVector,PI/2),{4.,4.,.38},true);
            }else if(Rubble){
                Slab(TEXT("Oxide"),F-5.,0.,6.,6.,2.);
                for(int J=-3;J<=3;++J)Slab(TEXT("Steel"),F-5.+J*.7,0.,.26,6.2,.46,2.);
            }
            if(M)Kit(TEXT("Belt"),49.,8.,0,63.,{1.35,1.,1.3});
            const int Columns=M?7:2;
            for(int I=0;I<(M?14:4)+Layout;++I){
                const int Row=I/Columns,Col=I%Columns;
                const double Offset=Layout==1?Row*2.:0.;
                const double X=StoreX+Col*8.+Offset;
                const double Y=StoreY+Row*(M?6.:4.)-(Layout==2 && Col<Columns/2?5.:0.);
                Kit((Col+2*Row+S.Variant)%4==0?TEXT("ISOBlue"):TEXT("ISOBox"),X,Y,.16);
                if(Layout && (Col+Row+S.Variant)%3==0)Kit(TEXT("ISOBlue"),X,Y,.16+StackHeight);
                Contact(X,Y,9.42,4.41);
            }
            for(int I=0;I<(M?14:8);++I){
                const double Angle=I*2.399+S.Variant;
                Kit(Slabs?TEXT("BrokenSlab"):Rubble?TEXT("Talus"):TEXT("BasaltBlock"),
                    F+FMath::Cos(Angle)*(4.+I*.56),FMath::Sin(Angle)*(4.+I*.42),-.2,I*47.,FVector(1.25+I%4*.4));
            }
            for(int I=0;I<3;++I)
            {
                Form(TEXT("Cylinder"),TEXT("Steel"),-18.+I*4.,Side*(M?57.:29.),.98,{.55,.55,1.96});
                Form(TEXT("Cube"),TEXT("SolarRibbon"),-18.+I*4.,Side*(M?57.:29.),2.,{3.6,4.8,.3},0);
            }
            Kit(TEXT("ISOBox"),-22.,Side*(M?57.:29.),0.,90.,{.78,.85,.94});
            if(Tier==3)for(int I=0;I<8;++I)
                Slab(TEXT("Steel"),F-27.-I*2.1,-5.+Side*.8,1.4,.48,.035,.10,false);
        }
    }
    // Level primary deck carries both skid probes, stairs and the terminal aisle.
    int Berth=0;
    for(FVector2D C:S.Berths())
    {
        const FVector P=S.Pad(Berth++),U=P.GetSafeNormal();
        const FQuat Q=FRotationMatrix::MakeFromZX(U,XAxis).ToQuat();
        const FVector2D Half=S.BerthHalfExtent();
        const double W=2.*Half.X,D=2.*Half.Y;
        auto OnDeck=[&](const TCHAR* Mat,FVector Local,FVector Size,bool Solid){
            Instance(TEXT("Cube"),Mat,P+Q.RotateVector(Local*100.),Q,Size,Solid);
        };
        OnDeck(TEXT("Asphalt"),{0,0,-1.},{W,D,2.},true);
        if(Tier>=2)Instance(TEXT("BerthPanels"),NAME_None,P+U*.8,Q,{W/36.,D/26.,1.},false);
        const TCHAR* Stripe=S.District%3==1?TEXT("Oxide"):S.District%3==2?TEXT("Bronze"):TEXT("Paint");
        OnDeck(Stripe,{W*.5-1.,0,.026},{.5,D-3.,.05},false);
        if(Tier>=2)for(double Side:{-1.,1.})
        {
            OnDeck(TEXT("Paint"),{0,Side*(D*.5-1.2),.025},{W-2.,.28,.05},false);
            for(int I=-2;I<=2;++I)OnDeck(TEXT("IceLight"),{W*.21*I,Side*(D*.5-.45),.075},{1.3,.35,.15},false);
            for(int I=1;I<=4;++I)
                Form(TEXT("Cube"),TEXT("AmberLight"),C.X-W*.5-I*8.,C.Y+Side*(D*.5-1.),.24,{1.5,.48,.48},0,false);
        }
        if(Tier!=3)continue;
        for(int I=-2;I<=2;++I)OnDeck(TEXT("Alloy"),{I*2.85,0,.012},{1.5,.22,.025},false);
        if(Berth!=1)continue;
        const double Y=S.Hub()?24.:10.;
        OnDeck(TEXT("Steel"),{2.2,Y+1.25,.68},{1.9,.55,1.36},true);
        OnDeck(TEXT("SolarRibbon"),{2.2,Y+.94,1.18},{1.7,.06,.75},false);
        OnDeck(TEXT("AmberLight"),{2.2,Y+.90,1.49},{1.5,.05,.055},false);
        auto Sign=[&](FString Value,FVector World,double Size,double Yaw){
            auto* T=NewObject<UTextRenderComponent>(A);T->SetupAttachment(Root);T->RegisterComponent();
            T->SetWorldLocationAndRotation(World,Q*FRotator(0,Yaw,0).Quaternion());
            T->SetText(FText::FromString(Value));T->SetHorizontalAlignment(EHTA_Center);
            T->SetTextMaterial(LoadObject<UMaterialInterface>(nullptr,TEXT("/Engine/EngineMaterials/UnlitText")));
            T->SetWorldSize(Size);T->SetTextRenderColor(FColor(255,215,147));T->SetCullDistance(50000.);
        };
        Sign(S.Code+TEXT("  /  ")+(S.Hub()?TEXT("DISPATCH"):TEXT("ASSAY")),P+Q.RotateVector(FVector(220,(Y+.90)*100.,134.)),18.,-90.);
        const double SX=S.Hub()?19.:10.5,SY=S.Hub()?43.:S.Scale==EFreightScale::Medium?22.:19.;
        Kit(TEXT("OpsPylon"),SX,SY,0.,90.);
        Sign(S.Code+TEXT("\n")+S.Commodity,S.At(SX,SY-.34,2.55),18.,-90.);
        auto* L=NewObject<UPointLightComponent>(A);L->SetupAttachment(Root);L->RegisterComponent();
        L->SetWorldLocation(S.At(2.,Y+1.,4.));L->SetIntensity(2400.);L->SetAttenuationRadius(2300.);L->SetCastShadows(false);
    }
    for(auto& Pair:Batches){
        auto& B=Pair.Value;
        auto* Layer=NewObject<UInstancedStaticMeshComponent>(A);Layer->SetupAttachment(Root);
        Layer->SetStaticMesh(Meshes.FindRef(B.Mesh));
        if(!B.Finish.IsNone())Layer->SetMaterial(0,Finishes.FindRef(B.Finish));
        Layer->SetCollisionProfileName(TEXT("BlockAll"));Layer->SetCollisionResponseToChannel(ECC_GameTraceChannel1,ECR_Block);
        Layer->SetCollisionEnabled(Tier==3 && B.Solid && !S.Hub()?ECollisionEnabled::QueryOnly:ECollisionEnabled::NoCollision);
        Layer->SetCanEverAffectNavigation(false);Layer->AddInstances(B.Transforms,false,false,false);Layer->RegisterComponent();
        if(Tier==3 && B.Solid && S.Hub())LocalCollision.FindOrAdd(Index).Add(Layer);
    }
}
