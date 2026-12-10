#include "SurveyPort.h"
#include "CivicJoinery.h"
#include "CivicInterchange.h"
#include "SurveyTerrain.h"
#include "Components/TextRenderComponent.h"
#include "Components/PointLightComponent.h"
#include "ProceduralMeshComponent.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"

namespace
{
constexpr double CityStationEast=ASurveyPort::CityStation;
double Grade(double X,double Y)
{
    const FVector N=FVector(SurveyTerrain::MeanRadius,X*100,Y*100).GetSafeNormal();
    return (N.X*SurveyTerrain::GroundRadius(N)-SurveyTerrain::MeanRadius)*.01;
}
// The drawing's horizontal axis points to starboard on approach; its vertical axis points inland.
FVector CityPoint(FVector P)
{
    return {CityStationEast+P.Y-78.,78.+(P.X-CityStationEast),P.Z};
}
double PlanGrade(double X,double Y)
{
    const FVector P=CityPoint({X,Y,0});
    return Grade(P.X,P.Y);
}
// Metres in the city drawing, relative to the main trading floor. The street
// turns out from each ramp before cutting diagonally between the two squares.
const FVector StreetStart(-105.,-1216.,0.), StreetEnd(921.,-405.,0.);
const FVector ExhibitSquare=StreetStart-FVector(0,95.,0);
const FVector AssemblySquare=StreetEnd+FVector(95.,0,0);
double DeckDatum()
{
    static const double Datum=[] {
        double Z=Grade(CityStationEast,78.)+48.;
        for(double X=CityStationEast-1700.;X<=CityStationEast+1100.;X+=50.)
            for(double Y=-400.;Y<=1030.;Y+=50.)Z=FMath::Max(Z,PlanGrade(X,Y)+3.);
        return Z+ASurveyPort::PodiumRise;
    }();
    return Datum;
}
struct FStreetSection
{
    FVector Centre, Edge; // Edge is the vector from the centre to the left kerb.
};
TArray<FStreetSection> MarketStreet()
{
    const FVector Origin(CityStationEast+580.,78.,0.);
    const FVector Diagonal=(AssemblySquare-ExhibitSquare).GetSafeNormal();
    const TArray<FVector> Knots={StreetStart,StreetStart-FVector(0,14.,0),ExhibitSquare,
        ExhibitSquare+Diagonal*60.,ExhibitSquare+Diagonal*85.,AssemblySquare-Diagonal*85.,
        AssemblySquare-Diagonal*60.,AssemblySquare,StreetEnd+FVector(14.,0,0),StreetEnd};
    const double Widths[]={5.,16.,18.,16.,6.,6.,16.,18.,16.,5.};
    TArray<FStreetSection> Result;
    for(int K=0;K<Knots.Num();++K){
        const FVector Prev=(Knots[K]-Knots[FMath::Max(0,K-1)]).GetSafeNormal();
        const FVector Next=(Knots[FMath::Min(K+1,Knots.Num()-1)]-Knots[K]).GetSafeNormal();
        const FVector Normal=FVector::CrossProduct(FVector::UpVector,(Prev+Next).GetSafeNormal());
        const FVector Edge=Normal*Widths[K]/FMath::Abs(Normal.Cross(Next.IsZero()?Prev:Next).Z);
        FVector P=Origin+Knots[K];
        auto Surface=[](FVector Point,FVector Side){
            return FMath::Max3(PlanGrade(Point.X,Point.Y),PlanGrade(Point.X+Side.X,Point.Y+Side.Y),
                PlanGrade(Point.X-Side.X,Point.Y-Side.Y))+.45;
        };
        P.Z=(K==0 || K==Knots.Num()-1)?PlanGrade(P.X,P.Y)+.05:Surface(P,Edge);
        if(K>0){
            const FStreetSection Start=Result.Last();
            const int Count=FMath::CeilToInt(FVector::Dist2D(Start.Centre,P)/12.);
            for(int J=1;J<Count;++J){
                const double Alpha=double(J)/Count;
                FVector Mid=FMath::Lerp(Start.Centre,P,Alpha);
                const FVector Side=FMath::Lerp(Start.Edge,Edge,Alpha);
                if(K>1 && K<Knots.Num()-1)Mid.Z=Surface(Mid,Side);
                Result.Add({Mid,Side});
            }
        }
        Result.Add({P,Edge});
    }
    return Result;
}
bool HasShopBay(const TArray<FStreetSection>& Street,int I)
{
    if(I%6!=0 || I<1 || I>=Street.Num())return false;
    const FVector P=Street[I-1].Centre-FVector(CityStationEast+580.,78.,0);
    // Keep the two turning plazas and their return legs free of shop footprints.
    const double Along=(P-ExhibitSquare).Dot((AssemblySquare-ExhibitSquare).GetSafeNormal());
    return Along>110. && Along<FVector::Dist2D(ExhibitSquare,AssemblySquare)-110.;
}
struct FSkin
{
    bool bCity=false;
    bool Detailed=false,TwoSided=false;
    TArray<FVector> V;
    TArray<int32> T;
    TArray<FVector> Normals;
    TArray<FVector2D> UV;
    void Quad(FVector A,FVector B,FVector C1,FVector D)
    {
        if(bCity){A=CityPoint(A);B=CityPoint(B);C1=CityPoint(C1);D=CityPoint(D);Swap(B,D);}
        const FVector N=((B-A).Cross(C1-A)+(C1-A).Cross(D-A)).GetSafeNormal();
        const bool First=(B-A).Cross(C1-A).SizeSquared()>1.e-12,Second=(C1-A).Cross(D-A).SizeSquared()>1.e-12;
        const FVector U=FMath::Abs(N.Z)>.9?FVector::ForwardVector:FVector::UpVector.Cross(N).GetSafeNormal();
        const FVector W=N.Cross(U).GetSafeNormal();
        for(int Side=0;Side<=(TwoSided?1:0);++Side){
            const int I=V.Num();
            for(FVector P:{A,B,C1,D}){
                V.Add(P*100.);Normals.Add(Side?-N:N);
                if(Detailed)UV.Emplace(P.Dot(U),P.Dot(W));
            }
            if(First){T.Add(I);T.Add(I+(Side?1:2));T.Add(I+(Side?2:1));}
            if(Second){T.Add(I);T.Add(I+(Side?2:3));T.Add(I+(Side?3:2));}
        }
    }
    void Apply(UProceduralMeshComponent* Mesh,const TCHAR* Material,int Section=0,bool Collision=true)
    {
        if(Section==0)Mesh->ClearAllMeshSections();
        Mesh->CreateMeshSection_LinearColor(Section,V,T,Normals,UV,{}, {},Collision);
        Mesh->SetMaterial(Section,LoadObject<UMaterialInterface>(nullptr,Material));
    }
};
}
FVector ASurveyPort::TradeHallLocal() const
{
    return CityPoint({CityStationEast+580.,78.,DeckDatum()});
}
TArray<FVector> ASurveyPort::PromenadeRoute() const
{
    TArray<FVector> Route;
    for(const FStreetSection& Section:MarketStreet())Route.Add(CityPoint(Section.Centre));
    return Route;
}
FTransform ASurveyPort::ExchangeFrame() const
{
    // Face the skywalk, off the main aisle and inside the ring of market stalls.
    return FTransform(GetActorQuat(),GetActorTransform().TransformPosition((TradeHallLocal()+FVector(22.,-38.,0))*100.));
}
int ASurveyPort::NearbyInteriorStop(FVector World) const
{
    const FVector P=GetActorTransform().InverseTransformPosition(World)/100.;
    double Best=7.*7.;int Result=INDEX_NONE;
    for(int I=0;I<InteriorStops.Num();++I){
        const FVector D=P-InteriorStops[I].Local;
        if(FMath::Abs(D.Z-1.75)<1.5 && D.SizeSquared2D()<Best){Best=D.SizeSquared2D();Result=I;}
    }
    return Result;
}
int ASurveyPort::ClosestTerminal(FVector World,double& Metres) const
{
    const FVector P=GetActorTransform().InverseTransformPosition(World)/100.;
    double Best=FMath::Square(330.);int Result=INDEX_NONE;
    for(int I=0;I<InteriorStops.Num();++I){
        const FVector D=InteriorStops[I].Local+FVector(0,0,1.75)-P;
        if(FMath::Abs(D.Z)<4. && D.SizeSquared()<Best){Result=I;Best=D.SizeSquared();}
    }
    Metres=FMath::Sqrt(Best);return Result;
}
FVector ASurveyPort::StopEye(int Index) const
{
    return GetActorTransform().TransformPosition((InteriorStops[Index].Local+FVector(0,0,1.75))*100.);
}
static TArray<FVector> Alignment(FVector A,FVector B)
{
    bool Reverse=FMath::Abs(A.X-CityStationEast)>FMath::Abs(B.X-CityStationEast);
    if(Reverse)Swap(A,B);
    const double Side=FMath::Sign(B.X-A.X);
    TArray<FVector> Path={A,A+FVector(55.*Side,0,0)};
    const bool WestLocal=FMath::Abs(B.X-CityStationEast)<2500.;
    // Customs lines fan out clear of the central campus before entering the outer districts.
    const FVector EndLead=B-FVector(60.*Side,0,0);
    const FVector Start=Path.Last();
    for(int I=1;I<41;++I){
        double t=I/41.;
        const double k=FMath::SmoothStep(WestLocal?0.:.44,1.,t);
        FVector P=FMath::Lerp(Start,EndLead,t);
        P.Y=FMath::Lerp(Start.Y,EndLead.Y,k);
        // Ease both vertical tangents into the flat station throats. The fourth-power
        // arch also keeps the bogies clear where the enclosure meets the platform.
        P.Z=FMath::Lerp(Start.Z,EndLead.Z,FMath::SmoothStep(0.,1.,t));
        if(!WestLocal)P.Z+=465.*FMath::Square(FMath::Square(FMath::Sin(PI*t)));
        Path.Add(P);
    }
    Path.Add(EndLead);Path.Add(B);
    if(Reverse)Algo::Reverse(Path);
    return Path;
}
TArray<FVector> ASurveyPort::MetroPath(int From,int To) const
{
    const FVector PlatformOffset(4.,0,0);
    auto Path=Alignment(CityPoint(InteriorStops[From].Local-PlatformOffset),CityPoint(InteriorStops[To].Local-PlatformOffset));
    for(auto& P:Path)P=CityPoint(P);
    return Path;
}
double ASurveyPort::MetroRoofLimit(double East,double North)
{
    static const TArray<TArray<FVector>> Routes=[]{
        TArray<TArray<FVector>> Result;
        const double Main=DeckDatum(),Pitch=(Grade(CityStationEast,78.)+HubRoof-Main)/9.;
        for(int Line=0;Line<5;++Line){
            const int S=Line<=2?-1:1;
            const double X=CityStationEast+S*3920.,Y=(Line==1 || Line==3)?2050.:-2050.;
            FVector End=Line==0?FVector(CityStationEast-1500.,260.,Main-24.):FVector(X,Y,PlanGrade(X,Y)+1.5);
            Result.Add(Alignment({CityStationEast+S*31.,78.,Main+Pitch*(Line+1)},End));
        }
        return Result;
    }();
    const FVector P=CityPoint({East,North,0});
    double Limit=TNumericLimits<double>::Max();
    for(const auto& R:Routes)for(int I=1;I<R.Num();++I){
        FVector A=R[I-1],B=R[I];
        const double SafeRoof=FMath::Min(A.Z,B.Z)-12.;
        A.Z=B.Z=0.;
        if(FMath::PointDistToSegmentSquared(P,A,B)<FMath::Square(145.))
            Limit=FMath::Min(Limit,SafeRoof);
    }
    return Limit;
}
bool ASurveyPort::InteriorParcel(double East,double North)
{
    const FVector Plan=CityPoint({East,North,0});
    const double X=Plan.X-CityStationEast,Y=Plan.Y;
    // Expand occupied footprints and outdoor ramp landings by the parcel half-width.
    auto Overlaps=[&](double L,double R,double B,double T){
        return X+100.>=L && X-100.<=R && Y+100.>=B && Y-100.<=T;
    };
    if(Overlaps(-1630.,-1370.,-15.,630.) || Overlaps(-1390.,-845.,410.,1010.) ||
       Overlaps(0.,795.,-140.,298.) || Overlaps(374.,791.,-430.,-125.) ||
       Overlaps(458.,492.,-1172.,-410.) || Overlaps(770.,1530.,-345.,-309.))return true;
    const FVector Parcel(X-580.,Y-78.,0);
    if(FMath::PointDistToSegmentSquared(Parcel,ExhibitSquare,AssemblySquare)<FMath::Square(175.) ||
       FMath::PointDistToSegmentSquared(Parcel,StreetStart,ExhibitSquare)<FMath::Square(165.) ||
       FMath::PointDistToSegmentSquared(Parcel,StreetEnd,AssemblySquare)<FMath::Square(165.))return true;
    for(int Side:{-1,1})for(double N:{-2050.,2050.})
        if(Overlaps(Side*3920.-95.,Side*3920.+95.,N-38.,N+38.))return true;
    return false;
}
namespace
{
// Physical port coordinates in metres. Front and back share an opaque, trimmed panel.
struct FArrivalPanel
{
    FVector Floor;
    double Yaw, CentreHeight, Width, Letter;
    const TCHAR *Front, *FrontDetail, *Back, *BackDetail;
};
TArray<FArrivalPanel> ArrivalPanels(const ASurveyPort& Port)
{
    const FVector Platform=Port.RailPoint(Port.Spans)-FVector(0,0,.30);
    const FVector Hall=Port.TradeHallLocal(),Lift=Hall-FVector(0,580.,0);
    return {
        {Platform+FVector(9.,5.4,0),180.,3.25,5.8,.40,TEXT("Central Hub  >"),TEXT("Civic station / lobby lift"),TEXT("<  Central Hub"),TEXT("Civic station / lobby lift")},
        {Lift+FVector(0,-12.,0),90.,3.12,6.6,.42,TEXT("Trade skywalk"),TEXT("Turn around   /   Geological Exchange"),TEXT("Trade skywalk"),TEXT("Ahead   /   Geological Exchange")},
        {Lift+FVector(0,18.,0),-90.,3.65,7.4,.46,TEXT("Trade skywalk"),TEXT("Ahead   /   Geological Exchange"),TEXT("Civic station / lobby"),TEXT("Lift straight ahead")},
        {Hall+FVector(0,-216.,0),-90.,3.86,6.5,.42,TEXT("Geological Exchange"),TEXT("Market Hall   /   follow the brass inlay"),TEXT("Trade skywalk"),TEXT("Civic station / lobby   via lift")}
    };
}
}
void ASurveyPort::LabelInteriorStops()
{
    auto* Ink=LoadObject<UMaterialInterface>(nullptr,TEXT("/Engine/EngineMaterials/UnlitText"));
    auto Sign=[&](const FString& Name,FVector Position,double Size,double Yaw,FColor Color=FColor::White){
        auto* T=NewObject<UTextRenderComponent>(this);
        T->SetupAttachment(GetRootComponent());T->SetRelativeLocation(Position*100.);
        T->SetRelativeRotation(FRotator(0,Yaw,0));T->SetWorldSize(Size);
        T->SetHorizontalAlignment(EHTA_Center);T->SetTextMaterial(Ink);
        T->SetTextRenderColor(Color);T->SetText(FText::FromString(Name));T->SetCullDistance(22000.f);T->RegisterComponent();return T;
    };
    auto EntranceLamp=[&](FVector Position,FLinearColor Tint,float Lumens=360.f){
        auto* Light=NewObject<UPointLightComponent>(this);
        Light->SetMobility(EComponentMobility::Movable);Light->SetupAttachment(GetRootComponent());
        Light->SetRelativeLocation(Position*100.);
        Light->SetIntensityUnits(ELightUnits::Lumens);Light->SetIntensity(Lumens);
        Light->SetAttenuationRadius(1000.);Light->SetSourceRadius(18.);
        Light->SetLightColor(Tint);Light->SetCastShadows(false);Light->SetSpecularScale(.035f);Light->MaxDrawDistance=8500.;
        Light->RegisterComponent();
    };
    for(const FArrivalPanel& Panel:ArrivalPanels(*this)){
        const FVector Normal=FRotator(0,Panel.Yaw,0).Vector();
        for(int Side:{-1,1}){
            const FVector Face=Panel.Floor+FVector(0,0,Panel.CentreHeight)+Normal*(Side*.162);
            const double Facing=Panel.Yaw+(Side<0?180.:0.);
            Sign(Side>0?Panel.Front:Panel.Back,Face+FVector(0,0,.18),Panel.Letter*100.,Facing)
                ->SetVerticalAlignment(EVRTA_TextCenter);
            Sign(Side>0?Panel.FrontDetail:Panel.BackDetail,Face-FVector(0,0,.27),Panel.Letter*57.,Facing,FColor(142,220,216))
                ->SetVerticalAlignment(EVRTA_TextCenter);
        }
    }
    for(const auto& Panel:CivicSigns){
        auto* Face=Sign(Panel.Caption,Panel.Local,Panel.Size,Panel.Yaw,Panel.Colour);
        Face->SetVerticalAlignment(EVRTA_TextCenter);
        Face->SetCastShadow(false);
        if(Panel.Size>=150.f)Face->SetCullDistance(72000.f);
        if(Panel.Platform!=INDEX_NONE)PlatformBoards.Add({Panel.Platform,Face,true});
    }
    const FColor Colors[]={FColor(93,247,186),FColor(255,186,86),FColor(255,151,129),FColor(130,207,255),FColor(210,174,255)};
    for(auto& S:InteriorStops){
        if(S.Network=="AirWest" || S.Network=="AirEast" || MeridianCivic::IsBank(S.Network))continue;
        if(S.Network.ToString().StartsWith(TEXT("Metro")))continue;
        if(S.Label==TEXT("Civic station / lobby") || S.Label==TEXT("Trade skywalk"))continue;
        Sign(StopTitle(S),S.Local+FVector(-2.6,-1.65,2.15),30.,90.);
    }
    for(auto& S:InteriorStops){
        if(S.Label==TEXT("Trade skywalk")){
            const FVector E=S.Local+FVector(0,580.,0);
            auto PanelText=[&](const TCHAR* Title,FVector Position,double Size,double Yaw){
                auto* Face=Sign(Title,Position,Size,Yaw);
                Face->SetVerticalAlignment(EVRTA_TextCenter);
                return Face;
            };
            PanelText(TEXT("MARKET HALL"),E+FVector(0,-236.20,4.15),52.,-90.);
            PanelText(TEXT("CIVIC CENTRAL"),E+FVector(0,-235.80,4.15),46.,90.);
            PanelText(TEXT("GEOLOGICAL EXCHANGE"),E+FVector(22.,-38.41,7.30),172.,-90.)->SetCullDistance(48000.);
            PanelText(TEXT("CIVIC CENTRAL  /  SKYWALK"),E+FVector(0,-209.42,6.9),119.,90.);
            PanelText(TEXT("01   EXHIBITIONS"),E+FVector(-208.6,-105.,7.38),150.,0.)->SetCullDistance(45000.);
            PanelText(TEXT("02   ASSEMBLY"),E+FVector(-208.6,105.,7.38),150.,0.)->SetCullDistance(45000.);
            PanelText(TEXT("01  /  02   FORUMS  >"),E+FVector(22.,-38.42,5.67),81.,-90.);
            EntranceLamp(E+FVector(23.,-36.,4.15),FLinearColor(.80,1.,.92));
            const FVector Gateway=E+FVector(10.,-193.,0);
            PanelText(TEXT("MARKET HALL"),Gateway+FVector(0,-.32,3.52),79.,-90.);
            PanelText(TEXT("Geological Exchange  /  brass inlay"),Gateway+FVector(0,-.32,2.65),45.,-90.);
            PanelText(TEXT("FORUMS   /   RIGHT"),Gateway+FVector(0,-.32,1.96),46.,-90.);
            const FVector Fork=E+FVector(-18.,0,0);
            PanelText(TEXT("<  02  ASSEMBLY     |     01  EXHIBITIONS  >"),Fork+FVector(.32,0,3.40),68.,0.);
            PanelText(TEXT("CIVIC CENTRAL   /   SKYWALK  >"),Fork+FVector(.32,0,2.72),50.,0.);
            const auto Street=MarketStreet();
            for(bool First:{true,false}){
                const auto& Plaza=First?Street[2]:Street[Street.Num()-3];
                const FVector Board=CityPoint(Plaza.Centre-Plaza.Edge*.50);
                const double Facing=First?0.: -90.;
                const FVector Front=FRotator(0,Facing,0).Vector()*.19;
                PanelText(First?TEXT("EXHIBITION SQUARE"):TEXT("ASSEMBLY GARDEN"),Board+Front+FVector(0,0,3.05),56.,Facing);
                PanelText(First?TEXT("02  /  FOLLOW THE GREEN KERB"):TEXT("01  /  FOLLOW THE GREEN KERB"),Board+Front+FVector(0,0,2.20),29.,Facing);
                PanelText(First?TEXT("FORUM 01  /  RAMP"):TEXT("FORUM 02  /  RAMP"),Board-Front+FVector(0,0,2.93),49.,Facing+180.);
            }
            for(int I=6;I<Street.Num();I+=6){
                if(!HasShopBay(Street,I))continue;
                const auto& A=Street[I-1];
                const FVector Road=(Street[I].Centre-A.Centre).GetSafeNormal2D();
                const int Side=I%12==0?1:-1;
                const FVector Front=A.Centre+Side*A.Edge;
                const FVector Inside=Side*FVector::CrossProduct(FVector::UpVector,Road);
                const TCHAR* Shops[]={TEXT("ATLAS  /  MAPS"),TEXT("FIELD SUPPLY"),TEXT("TEA ROOM"),TEXT("MINERAL WORKS")};
                PanelText(Shops[(I/6)%4],CityPoint(Front-Inside*.24)+FVector(0,0,3.43),41.,FVector(-Inside.Y,-Inside.X,0).Rotation().Yaw);
            }
            Sign(TEXT("FORUM 01   |   EXHIBITIONS"),E+FVector(-320.,-105.,7.),102.,0.);
            Sign(TEXT("FORUM 02   |   ASSEMBLY"),E+FVector(-316.,105.,7.),102.,0.);
        }
        if(S.Label==TEXT("West district / neighbourhood station")){
            EntranceLamp(S.Local+FVector(-36.,2.,4.),FLinearColor(.72,.98,.89));
            EntranceLamp(S.Local+FVector(-161.,2.,4.),FLinearColor(1.,.89,.76));
            Sign(TEXT("MEDICAL SERVICES"),S.Local+FVector(-158.68,0,6.78),78.,0.);
            Sign(TEXT("EXIT  /  WEST STATION"),S.Local+FVector(-159.12,0,6.78),65.,180.,Colors[0]);
            for(double D:{-67.,-117.})
                Sign(TEXT("MEDICAL  +"),S.Local+FVector(D+.13,3.35,3.67),34.,0.,Colors[0]);
            Sign(TEXT("CLINIC  /  STRAIGHT AHEAD"),S.Local+FVector(-33.7,0,4.7),40.,0.,Colors[0]);
            Sign(TEXT("W1  /  TRAINS TO CIVIC CENTRAL"),S.Local+FVector(-34.3,0,4.7),36.,180.,Colors[0]);
            Sign(TEXT("MARKET   /   RESIDENTIAL LIFTS"),S.Local+FVector(183.,0,6.),107.,180.);
        }
    }
    for(int I=0;I<HangarCount;++I){
        FVector P=GetActorTransform().InverseTransformPosition(PadPosition(I))/100.;
        const int Side=(I%6)<3?-1:1;
        Sign(FString::Printf(TEXT("HANGAR %02d"),I+1),{P.X,196.+Side*11.55,P.Z+6.5},120.,-90.*Side);
        const FString Number=FString::Printf(TEXT("%02d"),I+1);
        for(int Direction:{-1,1})
            Sign(Number,P+FVector(0,Direction*47.82,107.),940.,-90.*Direction)->SetCullDistance(80000.);
        Sign(TEXT("PASSENGER HALL"),{P.X,196.+Side*12.55,P.Z+8.45},106.,90.*Side);
        Sign(Number,P+FVector(0,Side*50.62,77.),1150.,90.*Side)->SetCullDistance(100000.);
    }
}
void ASurveyPort::BuildInteriors()
{
    InteriorStops.Reset();CivicLamps.Reset();HousingArea=0.;CivicEnvelopeArea=CivicPanelArea=0.;
    TMap<FName,TArray<FTransform>> Batches;
    FSkin Glass,Deck,Canopy,ArcadeFloor,Pearl,Fascia,Runner,PassageFloor;
    Pearl.Detailed=Pearl.TwoSided=Fascia.Detailed=Fascia.TwoSided=true;
    Runner.Detailed=true;
    bool Refit=true;
    ArcadeFloor.bCity=true;
    Canopy.bCity=true;
    auto CityMode=[&](bool Enabled){Glass.bCity=Deck.bCity=Pearl.bCity=Fascia.bCity=Runner.bCity=PassageFloor.bCity=Enabled;};
    auto Position=[&](FVector P){return Glass.bCity?CityPoint(P):P;};
    auto Ground=[&](double X,double Y){return Glass.bCity?PlanGrade(X,Y):Grade(X,Y);};
    CityMode(true);
    auto Box=[&](FName Layer,FVector Center,FVector Size){
        if(Refit && Layer=="Terrazzo")Layer="CivicDeck";
        if(Glass.bCity)Swap(Size.X,Size.Y);
        Batches.FindOrAdd(Layer).Emplace(FQuat::Identity,Position(Center)*100.,Size);
    };
    auto Girder=[&](FName Layer,FVector A,FVector B,double W,double H){
        A=Position(A);B=Position(B);
        Batches.FindOrAdd(Layer).Emplace((B-A).Rotation(),(A+B)*50.,FVector((B-A).Size(),W,H));
    };
    auto Envelope=[&](FSkin& Skin,FVector A,FVector B,FVector C,FVector D){
        const double Area=((B-A).Cross(C-A).Size()+(C-A).Cross(D-A).Size())*.5;
        CivicEnvelopeArea+=Area;
        if(&Skin==&Pearl || &Skin==&Fascia)CivicPanelArea+=Area;
        Skin.Quad(A,B,C,D);
    };
    // Front points out of a seat bay. The ceiling cassette's long axis follows
    // the same frontage, including where the city drawing exchanges east and north.
    auto Fixture=[&](FVector Floor,FVector Front,double Mount,bool Seat,bool Home,bool Warm){
        const FVector Out=(Position(Floor+Front)-Position(Floor)).GetSafeNormal2D();
        const FQuat Facing=FRotationMatrix::MakeFromYZ(-Out,FVector::UpVector).ToQuat();
        const FVector Base=Position(Floor);
        const FVector Anchor=Seat?Base:Base+FVector(0,0,Mount);
        Batches.FindOrAdd(Seat?"CivicSeatBays":"CivicCassettes").Emplace(Facing,Anchor*100.,FVector::OneVector);
        FCivicLamp Lamp;
        Lamp.Local=Seat?Base+Out*.34+FVector(0,0,3.10):Anchor-FVector(0,0,.32);
        Lamp.Floor=Base.Z;Lamp.Home=Home;Lamp.Warm=Warm;
        CivicLamps.Add(Lamp);
    };
    auto GalleryRib=[&](FVector P,FVector Along){
        const FVector Axis=(Position(P+Along)-Position(P)).GetSafeNormal2D();
        Batches.FindOrAdd("CivicGalleryRibs").Emplace(FRotationMatrix::MakeFromYZ(Axis,FVector::UpVector).ToQuat(),
            Position(P)*100.,FVector::OneVector);
    };
    auto Walkway=[&](FVector A,FVector B,double Width,FName Colour){
        const FVector Side=FVector::UpVector.Cross(B-A).GetSafeNormal()*Width*.5;
        const FVector Lift(0,0,.018);
        Runner.Quad(A-Side+Lift,B-Side+Lift,B+Side+Lift,A+Side+Lift);
        for(int S:{-1,1}){
            const FVector Edge=Side*S+FVector(0,0,.035);
            Girder(Colour,A+Edge,B+Edge,.064,.026);
        }
    };
    auto Stop=[&](FString Name,FName Net,FVector P){
        FInteriorStop S;S.Label=MoveTemp(Name);S.Network=Net;S.Local=Position(P);
        const int I=InteriorStops.Add(S);
        if(S.Label==TEXT("Civic station / lobby"))return I;
        const double Kiosk=Net.ToString().StartsWith(TEXT("Metro"))?3.2:-2.6;
        Box("AmberLight",P+FVector(-1.3,Kiosk,.02),{.16,2.6,.035});
        Box("Steel",P+FVector(-1.55,Kiosk,.70),{.25,.75,1.4});
        Box("IceLight",P+FVector(-1.39,Kiosk,1.12),{.075,.49,.28});
        return I;
    };
    // Wall faces with a centred full-height passage at floor level.
    auto Wall=[&](FVector A,FVector B,double H,double Door,bool Finish=true){
        const FVector Axis=(B-A).GetSafeNormal(),Mid=(A+B)*.5,Up(0,0,1);
        auto Panel=[&](FVector L,FVector R,double Bottom,double Top){
            if((R-L).SizeSquared()<.0001 || Top<=Bottom)return;
            if(!Refit || !Finish){
                Glass.Quad(L+Up*Bottom,R+Up*Bottom,R+Up*Top,L+Up*Top);
                return;
            }
            // Project the same sill/head grid through door headers. Floor-level and
            // clerestory windows stay continuous between ceramic and graphite courses.
            const double Pitch=H/FMath::Max(1,FMath::RoundToInt(H/6.));
            auto Band=[&](FSkin& Skin,double Low,double High){
                Low=FMath::Max(Bottom,Low);High=FMath::Min(Top,High);
                if(High>Low+.00001)Envelope(Skin,L+Up*Low,R+Up*Low,R+Up*High,L+Up*High);
            };
            for(int I=FMath::FloorToInt(Bottom/Pitch);I*Pitch<Top-.00001;++I){
                const double Z=I*Pitch;
                Band(Pearl,Z,Z+.13*Pitch);Band(Glass,Z+.13*Pitch,Z+.72*Pitch);
                Band(Fascia,Z+.72*Pitch,Z+.82*Pitch);Band(Glass,Z+.82*Pitch,Z+.91*Pitch);
                Band(Pearl,Z+.91*Pitch,Z+Pitch);
            }
        };
        if(Door>0.){
            const FVector Gap=Axis*Door*.5;
            Panel(A,Mid-Gap,0,H);Panel(Mid+Gap,B,0,H);Panel(Mid-Gap,Mid+Gap,5.,H);
            Girder("Steel",Mid-Gap+Up*5.1,Mid+Gap+Up*5.1,.20,.2);
        }else Panel(A,B,0,H);
        Girder("Steel",A+Up*(H-.12),B+Up*(H-.12),.24,.24);
    };
    // Door mask is west/east/south/north.
    auto Shell=[&](FVector P,double W,double D,double H,int Mask,bool Roof,bool Slab=true){
        const FVector X(W*.5,0,0),Y(0,D*.5,0);
        Wall(P-X-Y,P-X+Y,H,(Mask&1)?10.:0.);Wall(P+X-Y,P+X+Y,H,(Mask&2)?10.:0.);
        if(Mask&16){
            Wall(P-X-Y,P-Y,H,10.);Wall(P-Y,P+X-Y,H,10.);
        }else Wall(P-X-Y,P+X-Y,H,(Mask&4)?10.:0.);
        Wall(P-X+Y,P+X+Y,H,(Mask&8)?10.:0.);
        if(Slab)Box("Terrazzo",P-FVector(0,0,.25),{W,D,.5});
        // Extend exterior skirts into the terrain beneath elevated pedestrian decks.
        const double Base=Ground(P.X,P.Y);
        if(H>90. && P.Z>Base+2. && P.X!=CityStationEast){
            double Bottom=Base;
            for(int SX:{-1,1})for(int SY:{-1,1})Bottom=FMath::Min(Bottom,Ground(P.X+SX*W*.5,P.Y+SY*D*.5));
            const double Depth=P.Z-Bottom+2.;
            const FVector Down(0,0,Depth);
            Wall(P-X-Y-Down,P-X+Y-Down,Depth,0,false);Wall(P+X-Y-Down,P+X+Y-Down,Depth,0,false);
            Wall(P-X-Y-Down,P+X-Y-Down,Depth,0,false);Wall(P-X+Y-Down,P+X+Y-Down,Depth,0,false);
        }
        if(Glass.bCity && H>=100.){
            // Recessed glazing between alloy spandrels, with open eye-level sight lines.
            for(int Side:{-1,1}){
                // Use the city's blue facade finish on solid piers between clear windows.
                for(double U=-W*.5+9.;U<W*.5;U+=24.)
                    if(FMath::Abs(U)>8.)Box("Glass",P+Side*Y+FVector(U,0,H*.5),{3.2,.7,H});
                for(double V=-D*.5+9.;V<D*.5;V+=24.)
                    if(FMath::Abs(V)>8.)Box("Glass",P+Side*X+FVector(0,V,H*.5),{.7,3.2,H});
            }
            for(double Z=12.;Z<H;Z+=12.)for(int Side:{-1,1}){
                Box("Alloy",P+Side*X+FVector(0,0,Z-.45),{.64,D,.9});
                Box("Alloy",P+Side*Y+FVector(0,0,Z-.45),{W,.64,.9});
            }
        }
        if(Roof)Box("Shell",P+FVector(0,0,H+.12),{W,D,.24});
        for(int SX:{-1,1})for(int SY:{-1,1})Box("Steel",P+SX*X+SY*Y+FVector(0,0,H*.5),{.45,.45,H});
    };
    // A folded rosette of tapered leaflets around each arched frond.
    auto Planter=[&](FVector P,double Height,double Phase){
        const double Radius=Height*.36;
        Box("PorcelainRing",P+FVector(0,0,.35),{2.*Radius,2.*Radius,.70});
        Box("PalmBark",P+FVector(0,0,.74),{1.87*Radius,1.87*Radius,.12});
        Box("PalmBark",P+FVector(0,0,.8+Height*.29),{.09*Height,.09*Height,Height*.58});
        const FVector Crown=P+FVector(0,0,.8+Height*.58);
        for(int Leaf=0;Leaf<15;++Leaf){
            const double Angle=Phase+Leaf*2.39996;
            const FVector Radial(FMath::Cos(Angle),FMath::Sin(Angle),0),Lateral(-Radial.Y,Radial.X,0);
            const double Span=(.29+.11*(Leaf%3))*Height;
            auto Spine=[&](double T){return Crown+Radial*(T*Span)+FVector(0,0,Height*(.65*T-.72*T*T+.055*(Leaf%3)*T));};
            for(int J=0;J<5;++J){
                const double T=(J+.5)/5.;
                const FVector Mid=Spine(T);
                Girder("LeafVein",Spine(J/5.),Spine((J+1.)/5.),Height*.014,Height*.015);
                for(int Side:{-1,1}){
                    const FVector Tip=Mid+Radial*(Height*.13)+Lateral*(Side*Height*.115*FMath::Sin(PI*T))-FVector(0,0,Height*.095);
                    Girder(Leaf%3==0?"LeafVein":"LeafBlade",Mid,Tip,Height*.052,Height*.018);
                }
            }
        }
    };
    auto Bridge=[&](FVector A,FVector B,double Width=10.,bool ClearCrown=false){
        const FVector Right=FVector::CrossProduct(FVector::UpVector,B-A).GetSafeNormal()*(Width*.5);
        if(Glass.bCity && Width>=9. && FMath::Abs(A.Z-B.Z)<.01 && FVector::Dist(A,B)>17.){
            const FVector Axis=(B-A).GetSafeNormal(),Up(0,0,1);
            const double Length=FVector::Dist(A,B);
            const int Bays=FMath::CeilToInt(Length/12.);
            auto Arch=[&](FVector P,int K){
                const double Angle=PI*K/12.;
                return P+Right*FMath::Cos(Angle)+Up*(1.15+4.25*FMath::Sin(Angle));
            };
            ArcadeFloor.Quad(A-Right,B-Right,B+Right,A+Right);
            Walkway(A,B,3.35,"CivicLine");
            for(int J=0;J<=Bays;++J){
                const FVector P=FMath::Lerp(A,B,double(J)/Bays);
                for(int K=0;K<12;++K){
                    const FVector L=Arch(P,K),R=Arch(P,K+1);
                    Girder("Ceramic",L,R,.42,.34);
                    if(K==2 || K==9)Girder("IceLight",L-Up*.12,R-Up*.12,.18,.14);
                    if(J<Bays){
                        const FVector Advance=Axis*(Length/Bays);
                        const bool Liner=ClearCrown?(K==4 || K==7):(K==5 || K==6);
                        FSkin& Skin=Liner?Fascia:((J%2==0 && (K==3 || K==8))?Pearl:Canopy);
                        Envelope(Skin,L,L+Advance,R+Advance,R);
                    }
                }
                for(int Side:{-1,1}){
                    const FVector Foot=P+Side*Right;
                    Box("Ceramic",Foot+Up*.58,{.4,.4,1.16});
                    if(J<Bays){
                        const FVector End=Foot+Axis*(Length/Bays);
                        Envelope(Pearl,Foot,End,End+Up*.70,Foot+Up*.70);
                        Envelope(Canopy,Foot+Up*.70,End+Up*.70,End+Up*1.15,Foot+Up*1.15);
                        Girder("Steel",Foot+Up*.96,End+Up*.96,.12,.13);
                    }
                }
                if(J==0 || J==Bays){
                    // A deep double collar seals the end of the glass barrel to the building.
                    // The dark gasket and the projecting white cover share the arch's spring line.
                    const FVector Inside=Axis*(J==0?1.:-1.);
                    for(int K=0;K<12;++K){
                        const FVector L=Arch(P,K),R=Arch(P,K+1);
                        Girder("Steel",L+Inside*.34,R+Inside*.34,.56,.47);
                        Girder("Ceramic",L+Inside*.71,R+Inside*.71,.30,.52);
                    }
                    for(int Side:{-1,1}){
                        const FVector Foot=P+Side*Right;
                        Girder("Steel",Foot+Up*.23,Foot+Inside*1.6+Up*.23,.55,.46);
                        Girder("Bronze",Foot+Up*1.02,Foot+Inside*2.4+Up*1.02,.17,.12);
                    }
                }
                if(J<Bays){
                    const FVector Mid=P+Axis*(Length/(2*Bays));
                    if(ClearCrown){
                        // The elevated medical cross is visible through the roof on the
                        // approach from West. Mount its lights on the two shoulders.
                        Fixture(Mid+Right*(J%2==0?.50:-.50),Right,1.15+4.25*FMath::Sqrt(.75),false,false,false);
                    }else Fixture(Mid,Right,5.38,false,false,false);
                    // Matte tread cassettes keep the reflected skyline off the walking surface.
                    for(int T=-1;T<=1;++T){
                        const FVector Centre=Mid+Axis*(T*Length/(3.*Bays));
                        Girder("Rubber",Centre-Axis*1.22+Up*.013,Centre+Axis*1.22+Up*.013,2.1,.026);
                        Girder("Steel",Centre-Axis*1.34+Up*.012,Centre-Axis*1.23+Up*.012,2.12,.024);
                    }
                    if(J%5==2)Planter(Mid+Right*.79,1.75,J);
                }
            }
            return;
        }
        const FVector Cap(0,0,5.);
        (Refit?PassageFloor:Deck).Quad(A-Right,B-Right,B+Right,A+Right);
        if(Refit){
            for(int S:{-1,1}){
                const FVector L=A+S*Right,R=B+S*Right;
                Envelope(Pearl,L,R,R+Cap*.16,L+Cap*.16);
                Envelope(Glass,L+Cap*.16,R+Cap*.16,R+Cap*.85,L+Cap*.85);
                Envelope(Fascia,L+Cap*.85,R+Cap*.85,R+Cap,L+Cap);
                Envelope(Glass,L+Cap,R+Cap,B+Right*(S*.28)+Cap,A+Right*(S*.28)+Cap);
            }
            Envelope(Fascia,A-Right*.28+Cap,B-Right*.28+Cap,B+Right*.28+Cap,A+Right*.28+Cap);
            Walkway(A,B,Width*.45,"CivicLine");
            const int Count=FMath::Max(1,FMath::CeilToInt(FVector::Distance(A,B)/13.));
            for(int I=0;I<Count;++I)Fixture(FMath::Lerp(A,B,(I+.5)/Count),Right,5.,false,false,false);
        }else{
            Glass.Quad(A-Right,B-Right,B-Right+Cap,A-Right+Cap);
            Glass.Quad(B+Right,A+Right,A+Right+Cap,B+Right+Cap);
            Glass.Quad(A-Right+Cap,B-Right+Cap,B+Right+Cap,A+Right+Cap);
        }
        for(int S:{-1,1}){
            Girder("Steel",A+S*Right+Cap,B+S*Right+Cap,.19,.22);
            Girder("IceLight",A+S*Right*.94+FVector(0,0,.035),B+S*Right*.94+FVector(0,0,.035),.10,.06);
        }
    };
    auto Tube=[&](const TArray<FVector>& Path,double R,bool EndCaps){
        constexpr int Seg=16;
        TArray<FVector> Prev;
        for(int I=0;I<Path.Num();++I){
            const FVector Dir=Path[FMath::Min(I+1,Path.Num()-1)]-Path[FMath::Max(0,I-1)];
            const FVector Side=FVector::CrossProduct(FVector::UpVector,Dir).GetSafeNormal();
            TArray<FVector> Ring;
            for(int K=0;K<=Seg;++K){
                const double Angle=PI*K/Seg;
                Ring.Add(Path[I]+Side*(R*FMath::Cos(Angle))+FVector(0,0,R*FMath::Sin(Angle)));
            }
            if(I){
                for(int K=0;K<Seg;++K)Glass.Quad(Prev[K],Ring[K],Ring[K+1],Prev[K+1]);
                Deck.Quad(Prev.Last(),Ring.Last(),Ring[0],Prev[0]);
                Girder("Steel",Prev[0],Ring[0],.28,.35);
                Girder("Steel",Prev.Last(),Ring.Last(),.28,.35);
            }
            if(EndCaps && (I==0 || I==Path.Num()-1))
                for(int K=0;K<Seg;++K)Glass.Quad(Path[I],Ring[K],Ring[K+1],Path[I]);
            Prev=MoveTemp(Ring);
        }
    };
    const FVector Airport=RailPoint(0),City=RailPoint(Spans);
    const double G=Grade(CityStationEast,78.);
    const double Main=DeckDatum();
    const double LobbyPitch=(G+HubRoof-Main)/9.;
    const FVector Hub(CityStationEast,78.,Main);
    const FVector East(1,0,0),North(0,1,0);
    // The observation roof supports the beacon above all occupied floors.
    const double HubHeight=G+HubRoof-Main;
    // Five rectangles tile a full storey around the two vertical car envelopes.
    // Work in port coordinates here. The tower's plan swaps its horizontal axes.
    auto StationSlab=[&](double Z){
        using namespace MeridianCivic;
        auto Tile=[&](double X0,double X1,double Y0,double Y1){
            Batches.FindOrAdd("CivicDeck").Emplace(FQuat::Identity,
                FVector(CityStationEast+(X0+X1)*.5,(Y0+Y1)*.5,Z-.25)*100.,FVector(X1-X0,Y1-Y0,.5));
        };
        Tile(-58.,58.,8.,WellFront);Tile(-58.,58.,WellBack,148.);
        Tile(-58.,-CoreX-HalfWell,WellFront,WellBack);
        Tile(-CoreX+HalfWell,CoreX-HalfWell,WellFront,WellBack);
        Tile(CoreX+HalfWell,58.,WellFront,WellBack);
    };
    const FVector Low(CityStationEast,78.,City.Z+23.);
    Shell(Low,140.,116.,Main-Low.Z,0,false,false);
    StationSlab(Low.Z);
    const FVector HX(70,0,0),HY(0,58,0);
    for(int SX:{-1,1})for(int SY:{-1,1}){
        FVector Toe=Low+SX*HX*.88+SY*HY*.88;
        const double Bottom=PlanGrade(Toe.X,Toe.Y)-2.;
        Box("Concrete",{Toe.X,Toe.Y,(Low.Z+Bottom)*.5},{12.,12.,Low.Z-Bottom});
    }
    // Set back the three beacon terraces to give the tower a legible crown on approach.
    const FVector Roof=Hub+FVector(0,0,HubHeight);
    // Tapered armour frames the vertical glazing of the headquarters on both city approaches.
    for(int Front:{-1,1}){
        const double Face=Front*59.3;
        for(int Hand:{-1,1}){
            const FVector Foot=Hub+FVector(Hand*58.,Face,24.);
            const FVector Head=Hub+FVector(Hand*31.,Face,HubHeight-12.);
            Girder("Ceramic",Foot,Head,7.0,13.);
            Girder("Solar",Foot+FVector(-Hand*6.1,Front*.6,0),Head+FVector(-Hand*6.1,Front*.6,0),7.3,1.8);
        }
        Box("Ceramic",Hub+FVector(0,Face,HubHeight-16.),{73.,8.,15.});
    }
    Box("Glass",Roof+FVector(0,0,8.),{96.,76.,16.});
    Box("Shell",Roof+FVector(0,0,16.5),{97.,77.,1.});
    Box("Alloy",Roof+FVector(0,0,24.),{58.,44.,15.});
    Box("Glass",Roof+FVector(0,0,37.),{23.,18.,12.});
    Box("IceLight",Roof+FVector(0,0,43.2),{24.,19.,.4});
    StationSlab(Main);
    Box("Shell",Hub+FVector(0,0,HubHeight+.12),{140.,116.,.24});
    Wall(Hub-HX-HY,Hub+HX-HY,HubHeight,0);Wall(Hub-HX+HY,Hub+HX+HY,HubHeight,0);
    for(double Z=12.;Z<HubHeight;Z+=12.){
        for(int Side:{-1,1})
            Box("Alloy",Hub+Side*HY+FVector(0,0,Z),{140.,.55,.85});
    }
    for(int Side:{-1,1})for(int Face:{-1,1}){
        const FVector Corner=Hub+Side*HX+Face*HY;
        Box("CivicBeacon",Corner+FVector(Side*2.5,Face*2.5,HubHeight*.61),{3.2,3.2,HubHeight*.76});
        Box("Glass",Corner+FVector(0,0,HubHeight*.5),{5.,5.,HubHeight});
        Box("Bronze",Corner+FVector(Side*2.55,0,HubHeight*.5),{.45,1.4,HubHeight});
    }
    // Blue ceramic fins outline the tower at flight distance. Keep the axial
    // rail portals, passenger aisles and the central lift free on every floor.
    for(int Side:{-1,1}){
        for(double U:{-54.,-36.,-18.,18.,36.,54.})
            Box("Glass",Hub+Side*HY+FVector(U,0,HubHeight*.5),{8.,2.4,HubHeight});
        for(double V:{-45.,-28.,-14.,14.,28.,45.})
            Box("Glass",Hub+Side*HX+FVector(0,V,HubHeight*.5),{2.4,6.,HubHeight});
        for(int F=1;F<=8;++F){
            const double Z=F*LobbyPitch-3.5;
            Box("Shell",Hub+Side*HY+FVector(0,0,Z),{139.,1.2,6.});
            Box("Shell",Hub+Side*HX+FVector(0,0,Z),{1.2,115.,6.});
        }
    }
    // Rectangular openings fit the glazed rail portals. The unused space above each
    // arch is sealed with glass by the track builder.
    for(int S:{-1,1}){
        FVector A=Hub+S*HX-HY,B=Hub+S*HX+HY;
        for(int F=0;F<9;++F){
            const bool Track=S<0?(F>=1 && F<=3):(F==4 || F==5);
            Wall(A+FVector(0,0,F*LobbyPitch),B+FVector(0,0,F*LobbyPitch),LobbyPitch,Track || (S>0 && F==0)?10.:0.);
        }
    }
    // Street portal below the express mezzanine. Its public lift remains
    // accessible independently of the two district passenger banks.
    CityMode(false);
    const double Arrival=City.Z-.30;
    const double Street=Grade(CityStationEast,117.)+.6;
    Shell({CityStationEast,117.,Street},18.,14.,9.,8,true);
    Fixture({CityStationEast-5.,117.,Street},East,0.,true,false,false);
    Bridge({CityStationEast,124.,Street},{CityStationEast,133.,Grade(CityStationEast,133.)+.05},6.);
    Stop(TEXT("Civic street entrance"),"HubLift",{CityStationEast,117.,Street});
    CityMode(true);
    // Mullions establish floor scale without placing opaque exterior panels on the tower.
    for(int Side:{-1,1}){
        for(int I=-3;I<=3;++I)Box("Steel",Hub+FVector(I*20.,Side*58.12,HubHeight*.5),{.29,.26,HubHeight});
        for(int I=-2;I<=2;++I)Box("Steel",Hub+FVector(Side*70.12,I*22.+11.,HubHeight*.5),{.27,.30,HubHeight});
    }
    const FVector HubGround(CityStationEast,MeridianCivic::DoorY,Arrival);
    CityMode(false);
    Stop(TEXT("Civic station / lobby"),"HubLift",HubGround);
    CityMode(true);
    Stop(TEXT("Trade skywalk"),"HubLift",Hub+FVector(0,0,0));
    for(int F=0;F<=8;++F){
        if(F>=1 && F<=MeridianCivic::RailFloors)continue; // furnished by the line-specific transfer courts
        const FVector Level=Hub+FVector::UpVector*(F*LobbyPitch);
        // The centre remains free for the lift and the transverse rail path. Raised
        // station-side courts have their own flooring inside the boarding gates.
        Walkway(Level+FVector(-61.,18.,0),Level+FVector(61.,18.,0),5.2,"CivicLine");
        for(double X:{-39.,36.})GalleryRib(Level+FVector(X,18.,0),East);
        if(F==0)Walkway(Level+East*5.,Level+East*69.,5.2,"CivicIris");
        for(int Side:{-1,1})for(double X:{-50.,-18.,16.,48.}){
            Fixture(Level+FVector(X,Side*22.,0),-North*Side,0.,true,false,false);
            Fixture(Level+FVector(X,Side*46.,0),-North*Side,0.,true,false,false);
        }
        Fixture(Level+FVector(4.,8.,0),-North,0.,true,false,false);
    }
    for(int F=1;F<=8;++F){
        double H=F*LobbyPitch;
        if(F<=MeridianCivic::RailFloors)StationSlab(Main+H);
        else Box("Terrazzo",Hub+FVector(0,0,H-.25),{139.7,115.7,.5});
        Stop(FString::Printf(TEXT("Central hub / level %02d"),F+1),"HubLift",Hub+FVector(0,0,H));
    }
    BuildAirport(Batches);
    // West station and its two glass pedestrian links.
    const double WestDeck=Main-24.;
    const FVector West(CityStationEast-1500.,260.,WestDeck);
    Shell(West,90.,60.,115.,14,true);
    // Continue around the buffer stop to the clinic bridge, including when the train is away.
    const FVector ClinicPath[]={West+FVector(0,5.55,0),West+FVector(-15.8,5.55,0),
        West+FVector(-15.8,-11.,0),West+FVector(0,-11.,0),West+FVector(0,-29.,0)};
    for(int I=1;I<UE_ARRAY_COUNT(ClinicPath);++I)
        Girder("Enamel",ClinicPath[I-1]+FVector(0,0,.058),ClinicPath[I]+FVector(0,0,.058),.095,.014);
    FVector Shops=West+FVector(0,270.,0),Clinic=West-FVector(0,210.,0);
    Shell(Shops,240.,180.,146.,4|2,true);Shell(Clinic,150.,110.,110.,8,true);
    Walkway(West+FVector(0,13.,0),West+North*30.,4.4,"CivicLine");
    Walkway(Shops-North*89.,Shops+North*38.,5.4,"CivicIris");
    Walkway(Shops+East*4.,Shops+East*119.,5.4,"CivicIris");
    Walkway(Clinic+North*54.,Clinic-North*43.,4.2,"CivicLine");
    for(double Y:{-78.,-52.,-29.,-6.})GalleryRib(Shops+North*Y,North);
    for(double X:{29.,61.,99.})GalleryRib(Shops+East*X,East);
    for(double Y:{-39.,-14.,15.,41.})GalleryRib(Clinic+North*Y,North);
    GalleryRib(West-North*23.,North);
    for(int S:{-1,1}){
        Fixture(West+FVector(S*22.,18.,0),-North,0.,true,false,false);
        Fixture(West+FVector(S*14.,-18.,0),North,0.,true,false,false);
        for(double Y:{-67.,-14.,21.,69.})for(double X:{17.,53.,88.})
            Fixture(Shops+FVector(S*X,Y,0),-East*S,0.,true,false,false);
        for(double X:{11.,38.,61.})for(double Y:{-36.,-9.,38.})
            Fixture(Clinic+FVector(S*X,Y,0),-East*S,0.,true,false,false);
    }
    for(int Side:{-1,1}){
        Planter(Shops+FVector(Side*31.,-25.,0),6.4,Side);
        Planter(Clinic+FVector(Side*17.,12.,0),3.0,Side);
    }
    Bridge(West+FVector(0,30,0),Shops-FVector(0,90,0));
    Bridge(West-FVector(0,30,0),Clinic+FVector(0,55,0),10.,true);
    // Green portal, repeated guide strips and the illuminated clinical cross align along the same sightline.
    for(FVector Door:{West-FVector(0,30,0),Clinic+FVector(0,55,0)}){
        for(int S:{-1,1}){
            Box("Steel",Door+FVector(S*5.32,0,2.5),{.42,.65,5.});
            Box("IceLight",Door+FVector(S*5.06,.36,2.45),{.09,.10,4.9});
            Box("Enamel",Door+FVector(S*5.67,0,2.45),{.42,.7,4.9});
        }
        Box("Enamel",Door+FVector(0,0,5.65),{12.,.66,1.3});
        for(int K=-5;K<=5;++K)Box("Rubber",Door+FVector(0,K*.17,.012),{7.8,.085,.024});
    }
    for(double D:{-63.,-113.}){
        Box("Enamel",West+FVector(3.35,D,3.78),{3.15,.2,.70});
        Box("Steel",West+FVector(4.72,D,4.43),{.14,.17,1.1});
    }
    const FVector Entry=Clinic+FVector(0,55.,0);
    Box("Asphalt",Entry+FVector(0,.10,6.95),{15.,.34,1.48});
    Box("Enamel",Entry+FVector(0,.12,10.2),{5.1,.62,5.1});
    Box("IceLight",Entry+FVector(0,.48,10.2),{1.,.11,3.8});
    Box("IceLight",Entry+FVector(0,.49,10.2),{3.8,.11,1.});
    for(int S:{-1,1}){
        Box("Enamel",West+FVector(S*3.8,-91.,.025),{.18,123.,.045});
        for(int K=-2;K<=2;++K){
            Box("Steel",Entry+FVector(S*(9.+K*2.),-.20,3.1),{.10,.16,6.2});
            if(K!=0)Box("Steel",West+FVector(S*44.85,K*5.,3.1),{.17,.12,6.2});
        }
        Box("Bronze",Entry+FVector(S*10.,-.23,1.05),{7.,.12,.12});
        Box("Enamel",Entry+FVector(S*8.,-9.,.55),{3.4,1.,1.1});
        Box("Shell",Entry+FVector(S*8.,-9.,1.14),{3.65,1.15,.11});
    }
    for(int I=-3;I<=3;++I){
        for(int S:{-1,1}){
            Box("CivicPearl",Shops+FVector(I*30.+(I>=0?13.:-13.),S*48.,1.6),{19.,13.,3.2});
            Box("CivicIris",Shops+FVector(I*30.+(I>=0?13.:-13.),S*41.4,2.8),{16.,.16,.16});
            Box("CivicPearl",Clinic+FVector(I*16.+(I>=0?6.:-6.),S*26.,.65),{4.,7.,1.3});
        }
    }
    for(int I=-3;I<=3;++I)for(int S:{-1,1}){
        const double E=I*30.+(I>=0?13.:-13.);
        Box("Steel",Shops+FVector(E,S*48.,4.25),{21.,14.5,.35});
        Fixture(Shops+FVector(E,S*42.8,0),North*S,4.075,false,false,true);
        for(int Post:{-1,1})Box("Steel",Shops+FVector(E+Post*9.,S*53.,2.35),{.19,.2,4.6});
        Box("IceLight",Shops+FVector(E,S*40.8,4.22),{19.,.18,.12});
        const double Bed=I*16.+(I>=0?6.:-6.);
        Box("CivicSeatPad",Clinic+FVector(Bed,S*28.7,1.54),{3.3,1.35,.48});
        Box("Steel",Clinic+FVector(Bed+2.5,S*26.,1.55),{.16,.22,3.1});
        Box("IceLight",Clinic+FVector(Bed+2.5,S*26.,2.95),{1.,.19,.52});
    }
    Stop(TEXT("Life services / shopping gallery"),"Residence",Shops);
    // Two 432 m residences. Each occupied deck has a continuous six-metre axial
    // gallery and lateral access into every apartment bay. Bound the net area
    // conservatively by deducting an entire strip for partitions and furniture.
    constexpr int Floors=72;
    constexpr double W=170.,D=520.,Pitch=6.;
    const FVector MarketDoor=Shops+FVector(120.,0,0);
    const FVector Turn=MarketDoor+FVector(24.,0,0),Elbow=Turn-FVector(0,105.,0);
    const FVector DX(5.,0,0),DY(0,5.,0);
    Shell(Turn,10.,10.,5.,1|4,true);
    Shell(Elbow,10.,10.,5.,8|2,true);
    for(FVector P:{Turn,Elbow})Fixture(P,East,5.,false,false,true);
    Bridge(MarketDoor,Turn-DX);Bridge(Turn-DY,Elbow+DY);
    FVector Previous=Elbow;
    for(int Tower=0;Tower<2;++Tower){
        FVector P(CityStationEast-1170.+Tower*230.,740.,WestDeck);
        Shell(P,W,D,Floors*Pitch,4,true);
        const FVector Crown=P+FVector(0,0,Floors*Pitch+2.);
        for(int Side:{-1,1}){
            Box("HomeBeacon",Crown+FVector(Side*(W-5.)*.5,0,0),{5.,D,4.});
            Box("HomeBeacon",Crown+FVector(0,Side*(D-5.)*.5,0),{W-10.,5.,4.});
        }
        const FVector Junction(P.X,Elbow.Y,WestDeck);
        Shell(Junction,10.,10.,5.,1|8|(Tower==0?2:0),true);
        Fixture(Junction,East,5.,false,false,true);
        Bridge(Previous+DX,Junction-DX);
        Bridge(Junction+DY,P-FVector(0,D*.5,0));
        Previous=Junction;
        for(int F=0;F<Floors;++F){
            const FVector Level=P+FVector(0,0,F*Pitch);
            if(F)Box("Terrazzo",Level-FVector(0,0,.25),{W-.2,D-.2,.5});
            Stop(FString::Printf(TEXT("Residence %c / floor %02d"),Tower?'B':'A',F+1),"Residence",Level);
            const double Ceiling=F+1==Floors?Pitch:Pitch-.5;
            Walkway(Level-North*258.,Level+North*258.,5.6,"CivicWarm");
            for(int J=-8;J<=8;++J)GalleryRib(Level+North*(12.+J*30.),North);
            for(int J=-12;J<=12;++J)Fixture(Level+North*(J*21.),East,Ceiling,false,true,true);
            for(int S:{-1,1}){
                Box("Steel",Level+FVector(S*W*.48,0,5.7),{.4,D,.36});
                for(int N=-5;N<=5;++N)
                    Box("Steel",Level+FVector(S*84.65,N*48.,3.),{.33,.32,6.});
                for(double Along:{-200.,-100.,0.,100.,200.}){
                    const FVector Foot=Level+FVector(S*6.8,Along,0);
                    Box("Ceramic",Foot+FVector(0,0,2.15),{.30,.70,4.3});
                    Girder("Ceramic",Foot+FVector(0,0,4.25),Foot+FVector(-S*1.65,0,5.68),.68,.29);
                }
                Box("CivicWarm",Level+FVector(S*6.1,0,Ceiling-.12),{.13,503.,.095});
                for(int Bay=-4;Bay<=4;++Bay){
                    Box("CivicPearl",Level+FVector(S*47.,Bay*50.,2.4),{70.,.24,4.8});
                    const double N=Bay*50.;
                    Box("CivicGraphite",Level+FVector(S*47.,N,.47),{69.7,.31,.80});
                    // Recessed entries and transverse privacy partitions form apartment bays.
                    Box("CivicGraphite",Level+FVector(S*12.3,N+2.5,2.55),{.26,5.,5.1});
                    Box("CivicPearl",Level+FVector(S*12.3,N+15.,2.55),{.26,10.,5.1});
                    Box("CivicPearl",Level+FVector(S*12.3,N+7.5,4.89),{.64,5.7,.45});
                    Box("CivicLine",Level+FVector(S*11.96,N+7.5,4.84),{.08,4.7,.12});
                    for(double Offset:{-26.,0.,26.}){
                        const double E=S*(48.+Offset);
                        Box("CivicGraphite",Level+FVector(E,N+10.,.31),{3.55,2.15,.62});
                        Box("CivicSeatPad",Level+FVector(E,N+10.,.72),{3.48,2.10,.20});
                        Box("Shell",Level+FVector(E+1.12,N+10.,.89),{.60,1.65,.16});
                        Box("Alloy",Level+FVector(E,N+14.,.47),{3.15,.88,.94});
                        for(double Depth:{13.,36.})Fixture(Level+FVector(E,N+Depth,0),East,Ceiling,false,true,true);
                    }
                    Box("Bronze",Level+FVector(S*32.,N+5.,1.12),{7.,.78,.20});
                    Box("Enamel",Level+FVector(S*32.,N+5.,.50),{6.8,.66,1.});
                    Box("IceLight",Level+FVector(S*42.,N+5.,5.72),{30.,.11,.10});
                }
            }
            HousingArea+=(W-15.)*(D-12.);
        }
    }
    // Glass domes above square podiums. A perimeter spandrel closes the
    // corners between the circular spring line and the square entrance hall.
    auto Dome=[&](FVector P,double R,double H,int Doors){
        constexpr int Slices=48,Bands=12;
        double Base=PlanGrade(P.X,P.Y);
        for(int X:{-1,1})for(int Y:{-1,1})Base=FMath::Min(Base,PlanGrade(P.X+X*R,P.Y+Y*R));
        const double Depth=P.Z-Base+2.;
        Box("Concrete",P-FVector(0,0,Depth*.5+.5),{2*R-.6,2*R-.6,Depth});
        for(double Drop=4.;Drop<Depth;Drop+=12.)
            Box("Alloy",P-FVector(0,0,Drop),{2*R+.4,2*R+.4,.6});
        Shell(P,2*R,2*R,9.,Doors,false);
        auto Pt=[&](int Slice,int Band){
            if(Band==Bands)return P+FVector(0,0,H);
            double A=2.*UE_DOUBLE_PI*(Slice%Slices)/Slices,B=UE_DOUBLE_PI*.5*Band/Bands;
            return P+FVector(R*FMath::Cos(A)*FMath::Cos(B),R*FMath::Sin(A)*FMath::Cos(B),9.+(H-9.)*FMath::Sin(B));
        };
        for(int S=0;S<Slices;++S){
            FVector A=Pt(S,0),B=Pt(S+1,0);
            auto Corner=[&](FVector Q){FVector V=Q-P;const double K=R/FMath::Max(FMath::Abs(V.X),FMath::Abs(V.Y));return P+FVector(V.X*K,V.Y*K,9.);};
            Envelope(Pearl,Corner(A),Corner(B),B,A);
            for(double Rise:{.35,1.65})
                Girder("Ceramic",A+FVector(0,0,Rise),B+FVector(0,0,Rise),2.0,.75);
            // Closed structural ring at the foot of the glazing. Each main rib
            // transfers to a floor pier, or to a pair of jambs beside a passage.
            Girder("Alloy",A,B,.80,.72);
            // A continuous compression ring frames the oculus at the top of the nave.
            Girder("Ceramic",Pt(S,Bands-1),Pt(S+1,Bands-1),2.7,1.2);
            Girder("MarketBeacon",Pt(S,2),Pt(S+1,2),2.4,2.1);
            if(S%4==0){
                const FVector Foot(A.X,A.Y,P.Z);
                const bool ForumAisle=(Doors&16) && (S==2*Slices/3 || S==5*Slices/6);
                const bool Portal=ForumAisle || (S==0 && (Doors&2)) || (S==Slices/4 && (Doors&8)) ||
                    (S==Slices/2 && (Doors&1)) || (S==3*Slices/4 && (Doors&4));
                if(Portal){
                    const FVector Jamb=FVector::CrossProduct(FVector::UpVector,(A-P).GetSafeNormal2D())*(ForumAisle?7.2:5.85);
                    for(int Side:{-1,1})Girder("Steel",Foot+Side*Jamb,A+Side*Jamb,1.15,1.15);
                    Girder("Alloy",A-Jamb,A+Jamb,1.50,.95);
                }else{
                    Girder("Steel",Foot,A,1.25,1.25);
                    Box("Concrete",Foot+FVector(0,0,.20),{2.,2.,.40});
                }
                if(FVector::DistSquared(A,Corner(A))>1.)
                    Girder("Steel",A,Corner(A),.62,.58);
            }
            for(int J=0;J<Bands;++J){
                // Alternating solid blade and shadow reveal between ribs. The horizon
                // belt and the central oculus remain glazed on all three domes.
                FSkin& Skin=(J>0 && J<Bands-2 && S%8==0)?Pearl:
                    (J>0 && J<Bands-2 && S%8==7)?Fascia:Canopy;
                Envelope(Skin,Pt(S,J),Pt(S+1,J),Pt(S+1,J+1),Pt(S,J+1));
                // Each diagonal spans two latitude bands. Its ends bear on hoop beams.
                if(J%2==0 && J<10 && S%2==0){
                    const int Hand=(J%4==0)?2:-2;
                    Girder("Ceramic",Pt(S,J),Pt((S+Slices+Hand)%Slices,J+2),.68,.63);
                }
                if(J>0 && J%2==0)
                    Girder("Alloy",Pt(S,J),Pt(S+1,J),.70,.56);
                if(S%4==0)Girder("Ceramic",Pt(S,J),Pt(S,J+1),2.25,1.6);

            }
        }
    };
    const FVector Trade=CityPoint(TradeHallLocal());
    Dome(Trade,210.,165.,1|16);
    Bridge(Hub+FVector(70.,0,0),Trade-FVector(210.,0,0));
    const FVector Event1=Trade+FVector(-105.,-405.,0),Event2=Trade+FVector(105.,-405.,0);
    Dome(Event1,91.,118.,8|4);Dome(Event2,96.,124.,8|2);
    for(int S:{-1,1}){
        Walkway(Trade+FVector(S*105.,-208.,0),Trade+FVector(S*105.,-33.,0),5.2,"CivicIris");
        for(double Y:{-177.,-117.,-49.})GalleryRib(Trade+FVector(S*105.,Y,0),North);
        for(double Y:{-185.,-146.,-105.,-62.,-25.,33.,74.,147.})
            Fixture(Trade+FVector(S*115.,Y,0),-East*S,0.,true,false,false);
        for(double X:{-192.,-172.,-110.,-77.,-46.,-16.,20.,60.,101.,151.,190.}){
            // Leave the cross aisle in front of the geological counter clear.
            const double BayX=(S>0 && X==-46.)?-59.:X;
            Fixture(Trade+FVector(BayX,S*12.,0),-North*S,0.,true,false,false);
        }
    }
    Walkway(Trade-East*208.,Trade-East*43.,5.7,"CivicIris");
    for(FVector P:{Event1,Event2}){
        Walkway(P+North*88.,P+North*2.,5.4,"CivicIris");
        for(double Y:{38.,70.})GalleryRib(P+North*Y,North);
        const FVector Out=P.Equals(Event1)?-North:East;
        Walkway(P+Out*4.,P+Out*89.,5.4,"CivicLine");
        // Both the assembly's east exit and the exhibition's south exit use the
        // central cross aisle. Keep each four-metre bench fully outside its width.
        for(int S:{-1,1})for(double Y:{-69.,-42.,12.,34.,71.})
            for(double X:{11.,48.})Fixture(P+FVector(S*X,Y,0),-East*S,0.,true,false,false);
    }
    Bridge(Trade+FVector(-105.,-210.,0),Event1+FVector(0,91.,0));
    Bridge(Trade+FVector(105.,-210.,0),Event2+FVector(0,96.,0));
    const FVector Lintel=Trade-FVector(236.,0,0);
    Box("Solar",Lintel+FVector(0,0,4.15),{.36,5.4,1.12});
    for(int S:{-1,1})Box("Ceramic",Lintel+FVector(0,S*2.35,4.82),{.28,.18,.75});
    Box("IceLight",Lintel+FVector(0,0,3.61),{.38,4.95,.06});
    // Inlaid arrival paving and open-front galleries at human scale.
    Box("Steel",Trade+FVector(-126.,0,.012),{167.,6.2,.024});
    for(int Side:{-1,1}){
        Box("IceLight",Trade+FVector(-126.,Side*3.05,.031),{167.,.075,.025});
        const FVector Pavilion=Trade+FVector(-152.,Side*43.,0);
        Box("PorcelainRing",Pavilion+FVector(0,0,.18),{47.,18.,.36});
        Box("Solar",Pavilion+FVector(0,Side*3.,3.6),{36.,5.,6.5});
        for(int End:{-1,1}){
            Box("Ceramic",Pavilion+FVector(End*18.5,0,3.6),{2.4,8.,6.5});
            Box("PalmBark",Pavilion+FVector(End*16.,-Side*5.,3.25),{.38,.38,5.8});
        }
        Box("PorcelainRing",Pavilion+FVector(0,0,6.64),{49.,20.,1.2});
        Box("Solar",Pavilion+FVector(0,Side*.5,7.62),{38.,11.,.8});
        Box("PorcelainRing",Pavilion+FVector(0,Side*.5,8.25),{44.,15.,.58});
        Box("IceLight",Pavilion+FVector(0,-Side*8.05,6.0),{25.,.18,.13});
        for(int Counter:{-1,1})
            Box("Ceramic",Pavilion+FVector(Counter*7.,-Side*3.,.98),{8.,1.85,1.24});
    }
    // The atrium gardens flank the arrival axis; maintain the view to the exchange.
    for(int Side:{-1,1}){
        // Low counters in the arrivals court. Their rounded wings frame the view
        // of the crystal and leave the original axial and transverse aisles open.
        for(FVector Offset:{FVector(-162.,Side*20.5,0),FVector(-126.,Side*35.,0)}){
            const FVector Island=CityPoint(Trade+Offset);
            Batches.FindOrAdd("GalleryIsland").Emplace(FRotator(0,Side*90.,0),Island*100.,FVector::OneVector);
        }
        for(int Bay=0;Bay<3;++Bay){
            const FVector Garden=Trade+FVector(-149.+28.*Bay,Side*(22.+2.*Bay),0.);
            Planter(Garden,7.+Bay*1.4,Side+Bay);
            Box("PorcelainRing",Garden+FVector(0,0,.26),{8.2,8.2,.52});
            const FVector Bench=Garden+FVector(4.,0,0);
            Box("Ceramic",Bench+FVector(0,0,.3),{1.15,5.,.60});
            Box("Solar",Bench+FVector(0,0,.64),{1.2,5.1,.09});
        }
    }
    // Three trading courts frame the open centre: small dealers, sample tables and a freight gallery.
    for(int Court=0;Court<3;++Court){
        const FVector Origin=Trade+(Court==0?FVector(-128.,72.,0):Court==1?FVector(44.,108.,0):FVector(142.,-59.,0));
        const double Width=9.+6.*Court,Depth=6.+2.*Court;
        for(int Stall=-1;Stall<=1;++Stall){
            const FVector K=Origin+FVector(Stall*(Width+5.),0,0);
            Box("Enamel",K+FVector(0,0,.5),{Width,Depth,1.});
            Box("Steel",K+FVector(0,0,1.07),{Width+.3,Depth+.3,.14});
            for(int Side:{-1,1})Box("Bronze",K+FVector(Side*(Width*.5-.3),Depth*.4,2.6),{.35,.35,5.2});
            Box("PorcelainRing",K+FVector(0,0,5.25),{Width*1.42,Depth*1.52,.65});
            Box("Solar",K+FVector(0,Depth*.35,3.1),{Width,.36,2.8});
            Fixture(K-North*(Depth*.45),North,4.925,false,false,true);
            Box("IceLight",K+FVector(0,Depth*.35-.21,4.35),{Width-.6,.05,.09});
            Box("MarketBeacon",K+FVector(0,-Depth*.5-.55,5.17),{Width,.15,.14});
        }
    }
    // The skywalk opens into a furnished arrival court, with a clear axial view and guide map.
    for(int Side:{-1,1}){
        for(double X:{-192.,-180.,-168.}){
            const FVector Seat=Trade+FVector(X,Side*13.,0);
            Box("Concrete",Seat+FVector(0,0,.25),{5.4,1.3,.5});
            Box("Bronze",Seat+FVector(0,0,.56),{5.6,1.42,.12});
        }
    }
    const FVector MapBoard=Trade+FVector(-193.,10.,0);
    Box("Asphalt",MapBoard+FVector(0,0,2.2),{.6,8.8,4.4});
    Box("MarketBeacon",MapBoard+FVector(-.32,0,4.18),{.06,8.6,.12});
    const FVector ForumBoard=Trade+FVector(0,-18.,0);
    Box("Asphalt",ForumBoard+FVector(0,0,2.15),{18.,.6,4.3});
    Box("MarketBeacon",ForumBoard+FVector(0,.32,4.1),{17.7,.06,.14});
    // An outlined crystal above the geological counter reads from the skywalk.
    Box("Steel",Trade+FVector(-210.,0,6.52),{.8,24.,2.7});
    const FVector Desk=Trade+FVector(-38.,22.,0.),SignBase=Desk+FVector(0,0,4.9);
    Box("Steel",SignBase+FVector(0,0,1.55),{.75,24.,3.1});
    const FVector CrystalTip=SignBase+FVector(0,0,13.);
    for(int Side:{-1,1}){
        const FVector Shoulder=SignBase+FVector(0,Side*4.4,8.);
        Girder("MarketBeacon",CrystalTip,Shoulder,.48,.48);
        Girder("MarketBeacon",Shoulder,SignBase+FVector(0,0,3.3),.48,.48);
        Girder("MarketBeacon",Shoulder,SignBase+FVector(0,0,9.2),.26,.26);
    }
    Girder("MarketBeacon",CrystalTip,SignBase+FVector(0,0,3.3),.30,.30);
    for(double X=-202.;X<-89.;X+=8.){
        Box("Bronze",Trade+FVector(X,3.6,.014),{6.8,.40,.028});
    }
    const FVector GuideStart=Trade+FVector(-86.,3.6,.014),GuideEnd=Desk+FVector(-9.,2.5,.014);
    for(int Mark=0;Mark<6;++Mark)
        Girder("Bronze",FMath::Lerp(GuideStart,GuideEnd,Mark/6.),FMath::Lerp(GuideStart,GuideEnd,(Mark+.84)/6.),.4,.028);
    for(int Side:{-1,1}){
        const FVector Portal=Trade+FVector(Side*105.,-209.,0);
        Box("Steel",Portal+FVector(0,0,6.65),{23.,.7,2.8});
        Box("MarketBeacon",Portal+FVector(0,.42,7.92),{22.,.12,.12});
    }
    for(auto P:{Event1,Event2}){
        Box("Terrazzo",P+FVector(47.,26.,.35),{36.,18.,.7});
        for(int I=0;I<5;++I)for(int S:{-1,1})Box("CivicSeatPad",P+FVector(S*16.,-I*4.-6.,.3),{22.,1.,.60});
        const FVector Out=P.Equals(Event1)?FVector(0,-1,0):FVector(1,0,0);
        FVector A=P+Out*(P.Equals(Event1)?91.:96.),B=A+Out*720.;B.Z=PlanGrade(B.X,B.Y)+.05;
        Girder("Terrazzo",A-FVector(0,0,.15),B-FVector(0,0,.15),10.,.3);
    }
    const auto StreetSections=MarketStreet();
    for(int I=1;I<StreetSections.Num();++I){
        const auto& A=StreetSections[I-1];
        const auto& B=StreetSections[I];
        Deck.Quad(A.Centre+A.Edge,A.Centre,B.Centre,B.Centre+B.Edge);
        Deck.Quad(A.Centre,A.Centre-A.Edge,B.Centre-B.Edge,B.Centre);
        const FVector Forward=(B.Centre-A.Centre).GetSafeNormal2D();
        const FVector Side=FVector::CrossProduct(FVector::UpVector,Forward);
        for(int S:{-1,1}){
            FVector L=A.Centre+S*A.Edge,R=B.Centre+S*B.Edge;
            Deck.Quad(L,R,R-FVector(0,0,3.),L-FVector(0,0,3.));
            Girder("MarketBeacon",L+FVector(0,0,.016),R+FVector(0,0,.016),.12,.035);
        }
        if(HasShopBay(StreetSections,I)){
            // Open shop bays face the footway. Their front edge shares the kerb elevation.
            const int S=(I%12==0)?1:-1;
            const FVector Door=A.Centre+S*A.Edge;
            const FVector Back=Door+Side*S*5.;
            // Inhabited frontage backs directly onto the arcade and stays under the rail envelope.
            const FVector Block=Back+Side*S*5.7;
            const FVector Survey=CityPoint(Block);
            const double Height=FMath::Min(22.+(I%5)*5.,MetroRoofLimit(Survey.X,Survey.Y)-Block.Z-1.);
            if(Height>5.){
                const double Base=FMath::Min(Block.Z-1.,PlanGrade(Block.X,Block.Y)-2.);
                const FVector Axis=Forward*10.;
                const FVector Mid(Block.X,Block.Y,(Block.Z+Height+Base)*.5);
                Girder("Glass",Mid-Axis,Mid+Axis,11.,Block.Z+Height-Base);
                for(double Z=4.1;Z<Height;Z+=5.4){
                    const FVector Level=Block+FVector(0,0,Z);
                    Girder("Alloy",Level-Axis,Level+Axis,11.3,.32);
                }
                Girder("Shell",Block-Axis+FVector(0,0,Height),Block+Axis+FVector(0,0,Height),11.4,.50);
            }
            Girder("Terrazzo",Door-FVector(0,0,.13),Back-FVector(0,0,.13),10.,.26);
            Girder("Enamel",Back-Forward*5.+FVector(0,0,1.7),Back+Forward*5.+FVector(0,0,1.7),.35,3.4);
            for(int J:{-1,1}){
                const FVector Foot=Door+Forward*(J*4.8)+Side*S*.4;
                Box("Steel",Foot+FVector(0,0,1.75),{.26,.26,3.5});
            }
            Girder("Enamel",Door-Forward*5.+FVector(0,0,3.30),Door+Forward*5.+FVector(0,0,3.30),.40,.58);
            Girder("Shell",Door+FVector(0,0,3.58),Back+FVector(0,0,3.58),10.4,.3);
            Fixture((Door+Back)*.5,-Side*S,3.43,false,false,true);
            Girder("Bronze",Back-Side*S*1.6-Forward*3.+FVector(0,0,.48),Back-Side*S*1.6+Forward*3.+FVector(0,0,.48),1.,.96);
        }
    }
    for(bool Exhibit:{true,false}){
        const auto& Plaza=Exhibit?StreetSections[2]:StreetSections[StreetSections.Num()-3];
        const FVector Board=Plaza.Centre-Plaza.Edge*.50;
        const FVector PanelSize=Exhibit?FVector(7.,.34,1.55):FVector(.34,7.,1.55);
        Box("Steel",Board+FVector(0,0,1.),{.48,.48,2.});
        Box("Enamel",Board+FVector(0,0,2.56),PanelSize);
        for(int S:{-1,1}){
            const FVector P=Plaza.Centre+Plaza.Edge*.68*S;
            Box("Concrete",P+FVector(0,0,.24),{4.,1.4,.48});
            if(Exhibit){
                Box("Bronze",P+FVector(0,0,1.25),{.4,.36,2.});
                Girder("Enamel",P+FVector(-1.,0,1.7),P+FVector(1.,0,3.6),1.2,.72);
            }else{
                Box("Bronze",P+FVector(0,0,.53),{4.2,1.5,.10});
                Box("Steel",P+FVector(0,.65,.78),{4.1,.14,.5});
            }
        }
    }
    CityMode(false);
    Refit=false;
    // Cover all express spans. Station vestibules join the arched route at both ends.
    TArray<FVector> Express;
    for(int I=0;I<=Spans;++I)Express.Add(RailPoint(I)-FVector(0,0,.08));
    // Replace the last 24 m of tube with enclosed passenger chambers. At their
    // throats the glass end wall follows the exact semicircle, leaving the track open.
    Express[0]=FMath::Lerp(Express[0],Express[1],24./(Express[1].X-Express[0].X));
    Express.Last()=FMath::Lerp(Express.Last(),Express[Spans-1],24./(Express.Last().X-Express[Spans-1].X));
    Tube(Express,6.1,false);
    for(bool IsCity:{false,true}){
        const FVector Rail=IsCity?City:Airport;
        const FVector P=Rail-FVector(0,0,.30);
        const int S=IsCity?-1:1;
        const FVector Near=(IsCity?Express.Last():Express[0]);
        const FVector XAxis(24.,0,0),YMin(0,-6.8,0),YMax(0,13.5,0),Up(0,0,1.);
        Wall(P-S*XAxis+YMin,P-S*XAxis+YMax,7.2,0);
        Wall(P-XAxis+YMin,P+XAxis+YMin,7.2,0);
        Wall(P-XAxis+YMax,P+XAxis+YMax,7.2,10.);
        FVector End=P+S*XAxis;
        Wall(End+YMin,End+FVector(0,-6.1,0),7.2,0);
        Wall(End+FVector(0,6.1,0),End+YMax,7.2,0);
        for(int K=0;K<16;++K){
            auto Arc=[&](int J){double A=PI*J/16.;return Near+FVector(0,6.1*FMath::Cos(A),6.1*FMath::Sin(A));};
            const FVector A=Arc(K),B=Arc(K+1);
            Glass.Quad(A,B,{B.X,B.Y,P.Z+7.2},{A.X,A.Y,P.Z+7.2});
        }
        Box("Terrazzo",P+FVector(0,-2.15,-.27),{48.,9.3,.50});
        Box("Shell",P+FVector(0,3.35,7.30),{48.,20.3,.2});
    }
    CityMode(true);
    Refit=true;
    // Five district services with a physically traced glazed alignment.
    for(int Line=0;Line<5;++Line){
        bool Westbound=(Line<=2);
        const int S=Westbound?-1:1;
        const FName Network(*FString::Printf(TEXT("Metro%d"),Line));
        const double LevelZ=Main+LobbyPitch*(Line+1);
        FVector A(CityStationEast+S*31.,78.,LevelZ);
        Stop(FString::Printf(TEXT("City rail interchange / %d"),Line+1),"HubLift",A+FVector(0,13,0));
        Stop(TEXT("Civic Central"),Network,A+FVector(0,4,0));
        FVector B;
        FString Label;
        if(Line==0){B=West;Label=TEXT("West district / neighbourhood station");}
        else{
            double E=CityStationEast+S*3920.,N=(Line==1 || Line==3)?2050.:-2050.;
            B=FVector(E,N,PlanGrade(E,N)+1.5);
            Shell(B,72.,54.,103.,3,true);
            Walkway(B+FVector(-32.,15.,0),B+FVector(32.,15.,0),4.4,"CivicLine");
            for(double X:{-15.,15.})GalleryRib(B+FVector(X,15.,0),East);
            for(int Side:{-1,1})for(double X:{-24.,0.,24.})
                Fixture(B+FVector(X,Side*20.,0),-North*Side,0.,true,false,false);
            const FVector Door=B+FVector(S*36.,0,0);
            FVector Landing=Door+FVector(S*26.,0,0);Landing.Z=PlanGrade(Landing.X,Landing.Y)+.05;
            Girder("Terrazzo",Door-FVector(0,0,.14),Landing-FVector(0,0,.14),10.,.28);
            Label=FString::Printf(TEXT("%s %s customs"),S<0?TEXT("West"):TEXT("East"),N>0?TEXT("city"):TEXT("outer"));
        }
        Stop(Label,Network,B+FVector(0,4,0));
        TArray<FVector> Route=Alignment(A,B);
        for(FVector& P:Route)P.Z-=.08;
        // Terminate the enclosure at the building facade. Cars cover the final
        // metres inside the station so passengers discharge onto clear floors.
        Route[0].X=CityStationEast+S*70.;
        Route.Last().X=B.X-S*(Line==0?45.:36.);
        Tube(Route,5.,false);
        for(FVector Tip:{Route[0],Route.Last()}){
            for(int K=0;K<16;++K){
                double a=PI*K/16.,b=PI*(K+1)/16.;
                FVector L=Tip+FVector(0,5.*FMath::Cos(a),5.*FMath::Sin(a));
                FVector R=Tip+FVector(0,5.*FMath::Cos(b),5.*FMath::Sin(b));
                Glass.Quad(L,R,{R.X,R.Y,Tip.Z+5.08},{L.X,L.Y,Tip.Z+5.08});
            }
        }
    }
    CityMode(false);
    BuildCivicInterchange(Batches,Main,LobbyPitch,Street);
    for(const FArrivalPanel& Panel:ArrivalPanels(*this)){
        const FVector Normal=FRotator(0,Panel.Yaw,0).Vector();
        const FVector Side=FVector::CrossProduct(FVector::UpVector,Normal);
        const FVector Mid=Panel.Floor+FVector(0,0,Panel.CentreHeight);
        const FVector Edge=Side*(Panel.Width*.5);
        Girder("Asphalt",Mid-Edge,Mid+Edge,.30,1.10);
        for(int S:{-1,1}){
            const FVector End=Mid+S*Edge;
            Girder("Steel",End-FVector(0,0,.56),End+FVector(0,0,.56),.34,.09);
            // Keep the middle clear below overhead signs; narrow uprights stand at their edges.
            Girder("Steel",End-FVector(0,0,Panel.CentreHeight),End-FVector(0,0,.55),.12,.12);
        }
        Girder("Bronze",Mid-Edge-FVector(0,0,.57),Mid+Edge-FVector(0,0,.57),.34,.08);
    }
    // Gold continues from the trade landing into the market skywalk.
    const FVector Upper=TradeHallLocal()-FVector(0,580.,0);
    Girder("Bronze",Upper+FVector(1.45,3.,.011),Upper+FVector(1.45,69.,.011),.24,.020);
    for(const auto& Spec:CivicJoinery::Layers){
        auto* Layer=CastChecked<UHierarchicalInstancedStaticMeshComponent>(GetDefaultSubobjectByName(Spec.Name));
        Layer->ClearInstances();
        if(Spec.Asset)Layer->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,*FString::Printf(TEXT("/Game/Survey/Port/Transit/%s"),Spec.Asset)));
        if(Spec.Finish)Layer->SetMaterial(0,LoadObject<UMaterialInterface>(nullptr,*FString::Printf(TEXT("/Game/Survey/Port/Transit/%s"),Spec.Finish)));
    }
    for(auto& Pair:Batches){
        auto* Layer=CastChecked<UHierarchicalInstancedStaticMeshComponent>(GetDefaultSubobjectByName(Pair.Key));
        Layer->AddInstances(Pair.Value,false,false,false);
    }
    Glass.Apply(Glazing,TEXT("/Game/Survey/Port/M_CurtainGlass"));
    Canopy.Apply(Glazing,TEXT("/Game/Survey/Port/M_ArcadeGlass"),1);
    Pearl.Apply(Glazing,TEXT("/Game/Survey/Port/Transit/M_Porcelain"),2);
    Fascia.Apply(Glazing,TEXT("/Game/Survey/Port/Transit/M_Graphite"),3);
    Deck.Apply(GlazedFloor,TEXT("/Game/Survey/Port/M_Terrazzo"));
    ArcadeFloor.Apply(GlazedFloor,TEXT("/Game/Survey/Port/Transit/MI_CivicDeck"),1);
    Runner.Apply(GlazedFloor,TEXT("/Game/Survey/Port/Transit/M_Graphite"),2,false);
    PassageFloor.Apply(GlazedFloor,TEXT("/Game/Survey/Port/Transit/MI_CivicDeck"),3);
}
