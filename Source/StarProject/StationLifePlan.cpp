#include "StationLifePlan.h"
#include "MeridianCity.h"

namespace StationLife
{
namespace
{
constexpr EUse Program[][4]={
#define RESIDENCE_BAY(Index,AW,AE,BW,BE) {EUse::AW,EUse::AE,EUse::BW,EUse::BE},
#include "StationLifeDeck.inl"
#undef RESIDENCE_BAY
};
static_assert(UE_ARRAY_COUNT(Program)==2*MeridianHabitat::LastRoomBay+1);
const FColor White(218,232,222),Mint(150,234,213),Gold(255,195,110),Blue(151,209,245);
}
FTransform FBay::Frame() const {
    return MeridianHabitat::DeckFrame(Side*MeridianHabitat::RoomX,(Stop==1?0.:180.)+Index*3.);
}
FString FBay::Address() const {
    return FString::Printf(TEXT("%c%02d%c"),Stop==1?'A':'B',Index+22,Side>0?'E':'W');
}
FName FBay::Key(const TCHAR* Fitting,int Number) const {
    return *FString::Printf(TEXT("%s/%s%02d"),Stop?*Address():TEXT("D01"),Fitting,Number+1);
}
EUse FBay::Use() const {return Program[Index+21][(Stop-1)*2+(Side>0?1:0)];}
bool FBay::Bunks() const {return Use()==EUse::Long || Use()==EUse::Short;}
bool FBay::Dining() const {return Use()==EUse::Galley || Use()==EUse::Dining || Use()==EUse::Tea;}
bool FBay::HasWC() const {return Index==0 || (Use()!=EUse::Plant && Use()!=EUse::Stores && Use()!=EUse::Tea);}
int FBay::WindowSeats() const {
    if(Index==0 && Side==1) return Stop==1?1:2;
    return ((Index+22+(Side>0?1:0)+Stop)%3); // clear glass / private reading / paired seats
}
const TCHAR* RoleName(EUse U) {
    const TCHAR* Names[]={TEXT("CREW QUARTERS"),TEXT("RELIEF BERTHS"),TEXT("TEA PANTRY"),TEXT("SHIFT GALLEY"),
        TEXT("MESS"),TEXT("COMMON ROOM"),TEXT("EXERCISE"),TEXT("WATER PLANT"),TEXT("MEDICAL"),TEXT("STORES")};
    return Names[int(U)];
}
EShift ShiftAt(double Seconds) {
    const int Minute=FMath::FloorToInt(FMath::Fmod(Seconds,86400.)/60.);
    for(const auto& Meal : {TPair<int,EShift>(360,EShift::Breakfast),{660,EShift::Lunch},{1020,EShift::Supper}}) {
        const int End=Meal.Key+180;
        if(Minute>=Meal.Key && Minute<End) return Meal.Value;
        if(Minute>=End && Minute<End+25) return EShift::Clearing;
        if(Minute>=End+25 && Minute<End+55) return EShift::Cleaning;
    }
    return Minute<360 || Minute>=1320?EShift::Quiet:EShift::Standby;
}
bool Serving(EShift S) {return S==EShift::Breakfast || S==EShift::Lunch || S==EShift::Supper;}
const TCHAR* ShiftName(EShift S) {
    const TCHAR* Names[]={TEXT("BREAKFAST / HOT LINE OPEN"),TEXT("LUNCH / HOT LINE OPEN"),TEXT("SUPPER / HOT LINE OPEN"),
        TEXT("TRAY COLLECTION"),TEXT("WASHDOWN"),TEXT("COLD SERVICE"),TEXT("QUIET HOURS")};return Names[int(S)];
}
namespace
{
// An outward-facing metric kit is mirrored axially on the west gallery. The
// resulting anchors are stored in the wheel, so rotation never changes an address.
struct FFit
{
    FLayout& L;
    FBay Bay;
    FTransform Base;
    FVector P(FVector M) const {
        // The legacy berth modules have their own planar furniture datum. Beyond
        // those modules the service line follows the faceted cylindrical floor.
        if(Bay.Stop && FMath::Abs(M.Y)>18.) {
            const double R=MeridianHabitat::FloorRadius,A=M.Y/R;
            M.Y=(R-M.Z)*FMath::Sin(A);M.Z=R-(R-M.Z)*FMath::Cos(A);
        }
        M.X*=Bay.Side;return Base.TransformPosition(M*100.);
    }
    FVector D(FVector V) const {V.X*=Bay.Side;return Base.TransformVectorNoScale(V).GetSafeNormal();}
    FTransform Pose(FVector M,double Yaw=0.,FVector Scale=FVector::OneVector) const {
        const FVector F=FVector::XAxisVector.RotateAngleAxis(Yaw,FVector::ZAxisVector);
        return {FRotationMatrix::MakeFromXZ(D(F),Base.GetUnitAxis(EAxis::Z)).ToQuat(),P(M),Scale};
    }
    void Prop(const TCHAR* Mesh,FVector At,double Yaw=0.,bool Solid=true,float Range=175.f,FVector Scale=FVector::OneVector) {
        const auto T=Pose(At,Yaw,Scale);L.Props.Add({Mesh,NAME_None,Bay.Stop,T,T,EMotion::None,Solid,Range});
    }
    void Moving(const TCHAR* Mesh,FName Id,FVector At,FVector To,EMotion Mode,bool Solid=false,
                FVector StartScale=FVector::OneVector,FVector EndScale=FVector::OneVector,double Yaw=0.) {
        L.Props.Add({Mesh,Id,Bay.Stop,Pose(At,Yaw,StartScale),Pose(To,Yaw,EndScale),Mode,Solid,120.f});
    }
    FName Device(EAction Action,const TCHAR* Code,FVector Touch,FVector Stand,int N=0,
                 FVector Seat=FVector::ZeroVector,FVector Direction=-FVector::XAxisVector,FName Parent=NAME_None) {
        const FName Id=Bay.Key(Code,N);
        L.Devices.Add({Id,Bay.Stop,Action,P(Touch),P(Stand),P(Seat),D(Direction),Parent});return Id;
    }
    void Sign(FVector At,FString Text,float Size=12.f,double Yaw=0.,FColor Ink=Mint,bool Clock=false) {
        L.Signs.Add({Bay.Stop,Pose(At,Yaw),MoveTemp(Text),Size,Ink,Clock});
    }
    // Extend a narrow bracket from the rear of the last plate to its counter, deck or overhead beam.
    void Support(double AnchorZ) {
        const auto& S=L.Signs.Last();
        const FVector Up=S.Pose.GetUnitAxis(EAxis::Z),Normal=S.Pose.GetUnitAxis(EAxis::X);
        const auto Local=Base.InverseTransformPosition(S.Pose.GetLocation())*.01;
        const double Floor=Bay.Stop?MeridianHabitat::FloorRadius-FMath::Sqrt(FMath::Square(MeridianHabitat::FloorRadius)-FMath::Square(Local.Y)):0.;
        const double Reach=(AnchorZ==0.?Floor-.02:AnchorZ)-Local.Z;
        FTransform Rail=S.Pose;
        Rail.AddToTranslation(-Normal*9.0+Up*(50.*Reach));
        Rail.SetScale3D({.90,.064,FMath::Abs(Reach)+.018});
        L.Props.Add({TEXT("SignBoard"),NAME_None,Bay.Stop,Rail,Rail,EMotion::None,false,77.f});
    }
    FName Counter(const TCHAR* Mesh,EAction Action,const TCHAR* Code,double X,double Y,const TCHAR* Label,int N=0) {
        Prop(Mesh,{X,Y,0});
        const bool Cabinet=Action==EAction::Locker || Action==EAction::Stock || Action==EAction::Linen;
        Sign({X+(Cabinet?.25:.47),Y,1.77},Label,11.f,0.,White);
        if(!Cabinet)Support(.92);
        return Device(Action,Code,{X+.48,Y,1.18},{X+1.52,Y,1.75},N);
    }
    void Washroom();
    void Bedrooms();
    void Kitchen();
    void Medical(double X,double Y);
    void Fit();
};
void FFit::Washroom() {
    // Two independent cubicles. Their sliding leaves park beyond +Y of their own jamb.
    const double X=1.4,Y=-12.;
    for(int I=0;I<2;++I) {
        const double V=Y-I*3.7;
        Prop(TEXT("WetBay"),{X,V,0});
        const FName Door=Device(EAction::Door,TEXT("STALL"),{X+1.28,V-.67,1.12},{X+2.27,V-.63,1.75},I);
        Moving(TEXT("Door"),Door,{X+1.19,V,0},{X+1.19,V+1.94,0},EMotion::Toggle,true);
        Sign({X+1.24,V,2.63},I?TEXT("WC   /   F DOOR"):TEXT("SHOWER   /   F DOOR"),10.f);
        if(I==0) {
            Prop(TEXT("Shower"),{X-1.08,V,0},0.,false);
            const auto Flow=Device(EAction::Shower,TEXT("SHOWER"),{X-.98,V,1.16},{X+.11,V,1.75},0,{},-FVector::XAxisVector,Door);
            Moving(TEXT("WaterJets"),Flow,{X-.73,V,0},{X-.73,V,0},EMotion::Water);
        } else {
            Prop(TEXT("Toilet"),{X-.55,V,0});
            Device(EAction::Toilet,TEXT("WC"),{X-.39,V,.87},{X+.35,V,1.75},0,{X-.47,V,1.36},FVector::XAxisVector,Door);
        }
    }
    Counter(TEXT("Sink"),EAction::Hands,TEXT("BASIN"),1.,-8.9,TEXT("WASH HANDS"));
    Counter(TEXT("Laundry"),EAction::Laundry,TEXT("HAMPER"),1.,-19.,TEXT("USED LINEN"));
    Counter(TEXT("Linen"),EAction::Linen,TEXT("LINEN"),1.,-21.3,TEXT("CLEAN LINEN"));
    Prop(TEXT("Bench"),{4.9,-17.9,0});
    Sign({2.,-11.8,2.88},TEXT("WASHROOM   /   DRY  >  WET"),14.f,0.,Blue);
    Support(3.22);
}
void FFit::Bedrooms() {
    const double Y=MeridianHabitat::BayOffset(Bay.Index);
    for(int I=0;I<2;++I) {
        const double V=Y+(I?.66:-2.22);
        const FName Privacy=Device(EAction::Curtain,TEXT("CURTAIN"),{2.99,V+.72,1.40},{3.95,V+.67,1.75},I);
        Moving(TEXT("Curtain"),Privacy,{2.94,V+.76,0},{2.94,V,0},EMotion::Toggle,false,{1,.15,1});
        const FName Light=Device(EAction::Reading,TEXT("LAMP"),{2.59,V+.48,.75},{3.56,V+.84,1.75},I);
        Sign({2.59,V+.48,.75},TEXT("LIGHT"),3.0f,0.,Gold);
        Moving(TEXT("Indicator"),Light,{.404,V,MeridianHabitat::ReadingLightZ},{.404,V,MeridianHabitat::ReadingLightZ},EMotion::Reading);
        Device(EAction::Rest,TEXT("BED"),{2.40,V,.97},{3.67,V,1.75},I,{1.03,V,1.38},{1.,.08,0});
        const auto Drawer=Device(EAction::Drawer,TEXT("DRAWER"),{2.57,V,.44},{3.66,V,1.75},I);
        Moving(TEXT("Drawer"),Drawer,{2.52,V,.42},{2.86,V,.42},EMotion::Toggle);
        Prop(Bay.Use()==EUse::Short?TEXT("BeddingShort"):(Bay.Index+I+24)%3==0?TEXT("BeddingClean"):TEXT("BeddingLong"),{1.79,V,.951},0.,false,50);
        Sign({.235,V,2.16},FString::Printf(TEXT("%s   /   %02d"),*Bay.Address(),I+1),9.f,0.,White);
    }
    Prop(TEXT("Desk"),{.4,Y+2.13,0});
    const FName Fold=Device(EAction::Fold,TEXT("DESK"),{.72,Y+2.13,.92},{1.68,Y+2.12,1.75});
    Moving(TEXT("Desktop"),Fold,{.46,Y+2.13,.86},{.78,Y+2.13,.86},EMotion::Toggle,false,{.14,1,1});
    const auto Port=Device(EAction::Charge,TEXT("CHARGE"),{.36,Y+2.54,1.16},{1.49,Y+2.49,1.75});
    Moving(TEXT("Indicator"),Port,{.368,Y+2.54,1.23},{.368,Y+2.54,1.23},EMotion::Enabled,false,{.36,.19,.5});
    Prop(TEXT("Screen"),{4.93,Y-3.55,0},30.,true,150);
}
void FFit::Kitchen() {
    const bool Main=Bay.Use()==EUse::Galley;
    const double Y=MeridianHabitat::BayOffset(Bay.Index);
    constexpr double Start=-43.;
    if(Main) {
        Counter(TEXT("Supplies"),EAction::Stock,TEXT("STORES"),1.,Start,TEXT("SERVICE   /   W-17"));
        Counter(TEXT("ColdStore"),EAction::Cold,TEXT("COLD"),1.,Start+2.45,TEXT("01   COLD STORE"));
    }
    Counter(TEXT("Sink"),EAction::Hands,TEXT("GALLEYBASIN"),1.,Start+5.,TEXT("02   WASH HANDS"));
    Counter(TEXT("TrayStack"),EAction::Tray,TEXT("TRAYS"),1.,Start+7.2,TEXT("03   CLEAN TRAYS"));
    const auto Server=Counter(TEXT("HotCounter"),EAction::Serve,TEXT("SERVE"),1.,Start+9.5,Main?TEXT("04   HOT LINE"):TEXT("TEA / LIGHT MEAL"));
    Moving(TEXT("Indicator"),Server,{1.43,Start+9.5,1.49},{1.43,Start+9.5,1.49},EMotion::Service);
    Counter(TEXT("Water"),EAction::Drink,TEXT("GALLEYWATER"),1.,Start+12.,TEXT("05   DRINKS"));
    Sign({1.4,Start+8.,2.55},TEXT("GALLEY"),16.f,0.,Gold,true);
    Support(3.23);
    Sign({.255,Y-1.48,2.52},TEXT("06   TABLES   /   F SIT   E EAT"),9.2f,0.,White);
    for(int I=0;I<2;++I) {
        const double X=I?1.15:4.25;
        Device(EAction::Dine,TEXT("TABLE"),{X,Y,.71},{I?.56:5.45,Y-1.08,1.75},I,{X,Y,1.61},{I?1.:-1.,0,0});
        const auto Place=Bay.Key(TEXT("TABLE"),I);
        Moving(TEXT("Tray"),Place,{I?2.25:3.14,Y,1.00},{I?2.25:3.14,Y,1.00},EMotion::CarriedTray);
    }
    Counter(TEXT("Return"),EAction::Return,TEXT("RETURN"),1.,Y+8.3,TEXT("07   RETURN TRAYS"));
    Counter(TEXT("Cleaner"),EAction::Clean,TEXT("DISHWASH"),1.,Y+10.55,TEXT("08   WAREWASH"));
}
void FFit::Medical(double X,double Y) {
    Prop(TEXT("Screen"),{X+1.2,Y-1.65,0},90.);
    Prop(TEXT("Exam"),{X,Y,0});Prop(TEXT("Supplies"),{X-1.4,Y+1.6,0});Prop(TEXT("Stretcher"),{X-2.2,Y-1.2,0});
    Device(EAction::Exam,TEXT("EXAM"),{X+.4,Y,.99},{X+1.3,Y,1.75},0,{X,Y,.99+ .61},FVector::XAxisVector);
    Sign({X-1.04,Y+1.6,2.15},TEXT("+   MEDICAL   /   EXAM 01"),13.f,0.,Mint);
}
void FFit::Fit() {
    const double Y=MeridianHabitat::BayOffset(Bay.Index);
    Sign({.26,Y+.57,2.96},Bay.Address()+TEXT("   /   ")+RoleName(Bay.Use()),16.f,0.,Gold);
    FBay WC=Bay;
    for(int Dist=1;!WC.HasWC() && Dist<=42;++Dist) for(int Direction:{-1,1}) {
        FBay Nearby{Bay.Stop,Bay.Index+Dist*Direction,Bay.Side};
        if(Nearby.Index>=-21 && Nearby.Index<=21 && Nearby.HasWC()){WC=Nearby;break;}
    }
    const TCHAR* Route=Bay.Index>0?TEXT("DECREASING No."):Bay.Index<0?TEXT("INCREASING No."):Bay.Side<0?TEXT("CROSS TO EAST"):TEXT("RETURN AT 22 EAST");
    for(double Face:{-90.,90.})Sign({6.2,Y+4.8+FMath::Sign(Face)*.07,2.64},FString::Printf(TEXT("%s     WC %s\n%s   /   LIFT 22E TO DOCK"),*Bay.Address(),*WC.Address(),Route),10.5f,Face);
    Support(0.);
    const auto Locker=Counter(TEXT("Locker"),EAction::Locker,TEXT("LOCKER"),1.,-24.6,TEXT("PERSONAL LOCKERS"));
    Moving(TEXT("Drawer"),Locker,{1.16,-24.6,.78},{1.52,-24.6,.78},EMotion::Toggle,false,{1,.7,1},{1,.7,1});
    Counter(TEXT("Water"),EAction::Drink,TEXT("WATER"),1.,-5.65,TEXT("POTABLE   /   W-17"));
    if(Bay.HasWC()) Washroom();
    if(Bay.Bunks()) Bedrooms();
    if(Bay.Dining()) Kitchen();
    if(Bay.Use()==EUse::Fitness) {
        for(int I=0;I<3;++I) {
            const double V=Y+I*2.2;Prop(TEXT("Bike"),{-13.,V,0});
            Device(EAction::Exercise,TEXT("CYCLE"),{-12.5,V,1.16},{-11.65,V,1.75},I,{-13.16,V,1.62},FVector::XAxisVector);
        }
        Prop(TEXT("Locker"),{-7.,Y,0});Prop(TEXT("Screen"),{-8.,Y+2.1,0});
        Sign({-12.8,Y-1.3,2.14},TEXT("CYCLE STUDIO   /   CHANGE"),14.f,0.,Gold);
        Support(0.);
    }
    if(Bay.Use()==EUse::Clinic || (Bay.Index==0 && Bay.Side>0)) Medical(-13.5,15.);
    if(Bay.Use()==EUse::Plant || Bay.Use()==EUse::Stores || Bay.Index==0) {
        Counter(TEXT("Supplies"),EAction::Stock,TEXT("SUPPLY"),-7.,-24.,TEXT("W-17  /  FILTER CARTRIDGES"));
        Counter(TEXT("Filter"),EAction::Filter,TEXT("PURIFIER"),-7.,-20.8,TEXT("POTABLE LOOP   /   W-17"));
        Counter(TEXT("Recycle"),EAction::Recycle,TEXT("RECYCLE"),-7.,-17.8,TEXT("SORT   /   METAL   FIBRE   RESIDUAL"));
    }
    const int Seats=Bay.WindowSeats();
    if(Seats>0) {
        const double WindowY=Bay.Index==-MeridianHabitat::LastRoomBay?4.65:-4.65;
        Prop(Seats==1?TEXT("SeatOne"):TEXT("SeatPair"),{14.,WindowY,0});
        for(int I=0;I<Seats;++I) {
            const double V=WindowY+(Seats==1?0.:(I?.455:-.455));
            Device(EAction::Sit,TEXT("WINDOW"),{14.05,V,.84},{15.25,V-.06,1.75},I,{14.02,V,1.62},FVector::XAxisVector);
        }
        Sign({13.59,WindowY,1.18},Seats==1?TEXT("READING   /   01"):TEXT("CONVERSATION   /   02"),7.f,180.,White);
    }
    if(Bay.Use()==EUse::Lounge) {
        Prop(TEXT("SeatPair"),{1.9,Y,0});Prop(TEXT("SeatPair"),{4.25,Y,0},180.);
        Device(EAction::Sit,TEXT("CLUB"),{1.96,Y+.45,.84},{3.05,Y+.45,1.75},0,{1.94,Y+.45,1.62},FVector::XAxisVector);
    }
    if(Bay.Index==0 && Bay.Side==1) {
        Sign({2.7,-2.12,2.9},Bay.Stop==1?TEXT("A22E   /   RESIDENCE\n<  WASH + LOCKERS     BERTHS  >"):TEXT("B22E   /   SHIFT MESS\n<  COLD STORE + TRAYS     TABLES  >"),15.f,0.,Gold);
        Support(0.);
        for(double V:{-27.,22.}) {
            Sign({4.,V,2.35},V<0?TEXT("LIFT 01   >   22 EAST"):TEXT("22 EAST   <   LIFT 01"),13.f,0.,Mint);
            Support(0.);
        }
    }
}
}
FIntVector FLayout::Cell(FVector Cm) {
    return {FMath::FloorToInt32(Cm.X/2500.),FMath::FloorToInt32(Cm.Y/2500.),FMath::FloorToInt32(Cm.Z/2500.)};
}
const FDevice* FLayout::Find(FName Id) const {const int* I=DeviceIndex.Find(Id);return I?&Devices[*I]:nullptr;}
void FLayout::Build() {
    Devices.Reset();Props.Reset();Signs.Reset();DeviceIndex.Reset();DeviceCells.Reset();SignCells.Reset();
    for(int Stop : {1,2}) for(int Bay=-21;Bay<=21;++Bay) for(int S : {-1,1}) {
        FBay Address{Stop,Bay,S};FFit{*this,Address,Address.Frame()}.Fit();
    }
    for(int Stop : {1,2}) {
        FFit Hall{*this,{Stop,0,1},MeridianHabitat::DeckFrame(0.,Stop==1?0.:180.)};
        for(double X : {-72.,-24.,24.,72.}) for(double Face : {0.,180.})
            Hall.Sign({X+(Face==0.?.297:-.297),7.,2.6},FString::Printf(TEXT("%c22   CENTRAL CONCOURSE\n%c   LIFT 01 / DOCK     WC / WATER   %c"),
                Stop==1?'A':'B',Face==0?'<':'>',Face==0?'>':'<'),13.f,Face,Gold);
        Hall.Sign({87.1,3.15,2.57},Stop==1?TEXT("A22 EAST   /   ARRIVALS\nLEFT  LOCKERS + SHOWER     RIGHT  BERTHS\nAHEAD  READING WINDOW"):TEXT("B22 EAST   /   ARRIVALS\nLEFT  GALLEY + TRAYS     RIGHT  TABLES\nAHEAD  PUBLIC WINDOW"),11.f,180.,Gold);
        Hall.Support(0.);
        Hall.Sign({86.25,2.85,2.19},TEXT("LIFT 01   /   DOCK 01"),11.f,0.,Mint);
        Hall.Support(0.);
    }
    FFit Dock{*this,{0,0,1},FTransform(FVector(410,0,90.025)*100.)};
    Dock.Prop(TEXT("Parcel"),{6.38,50.2,0},180.);
    Dock.Device(EAction::Parcel,TEXT("PARCEL"),{6.16,50.2,1.17},{5.05,50.2,1.75});
    Dock.Sign({6.17,50.2,2.38},TEXT("PARCEL 17   /   FILTER W-17"),12.f,180.,Gold);
    Dock.Prop(TEXT("Locker"),{6.38,53.0,0},180.);Dock.Sign({6.17,53.,2.39},TEXT("UNIFORM ISSUE"),11.f,180.);
    Dock.Device(EAction::Locker,TEXT("UNIFORM"),{6.13,53.,1.27},{5.0,53.,1.75});
    Dock.Prop(TEXT("Supplies"),{5.6,36.1,0},90.);Dock.Sign({5.6,36.36,2.37},TEXT("INBOUND  /  W-17"),10.f,90.);
    Dock.Prop(TEXT("Cart"),{4.6,48.4,0},0.);
    Dock.Prop(TEXT("BasaltSamples"),{5.77,36.95,.92},0.,false);
    Dock.Sign({5.20,37.06,1.52},TEXT("M-04  /  MERIDIAN BASALT\nINBOUND   >   KILN MARKET"),9.f,90.,Gold);
    Dock.Device(EAction::Mineral,TEXT("BASALT"),{5.54,37.05,1.18},{5.54,38.28,1.75});
    Dock.Sign({1.9,53.8,3.16},TEXT("RECEIVING   /   01\n<   RESIDENTIAL LIFT     DOCK 01 BEHIND"),17.f,90.,Gold);
    Dock.Support(4.82);
    Dock.Sign({-6.45,49.3,2.68},TEXT("LIFT 01\nA  BERTHS / WASH\nB  GALLEY / WINDOWS"),12.f,0.);
    Dock.Support(4.82);
    FFit Court{*this,{1,0,1},MeridianHabitat::DeckFrame(0,0)};
    Court.Counter(TEXT("Water"),EAction::Drink,TEXT("TEA"),59.4,10.2,TEXT("TEA PANTRY  /  HOT WATER"));
    Court.Prop(TEXT("SeatPair"),{62.,5.4,0},90.);
    Court.Prop(TEXT("SeatPair"),{66.,5.4,0},90.);
    Court.Sign({69.,-6.5,2.46},TEXT("LANTERN COURT  /  22 EAST\n<  SHARED TABLE     HOMES & WC  >"),11.f,-90.,Gold);
    Court.Support(0.);
    Court.Sign({75.3,-4.,2.70},TEXT("LIFT 01   >   DOCK 01"),11.f,180.);
    Court.Support(0.);
    Court.Sign({93.8,26.8,2.62},TEXT("GLASS GARDEN   ^\nCROSSLINE   /   KILN MARKET"),12.f,-90.);
    Court.Support(0.);
    FFit Park{*this,{1,0,1},MeridianHabitat::DeckFrame(0,1.2)};
    for(double Y:{-15.,11.})Park.Prop(TEXT("PlantBed"),{MeridianCity::PlanterX,Y,.64},0.,false,165);
    Park.Prop(TEXT("PlantBed"),{MeridianCity::IrrigationX,12.,0},90.,true,165);
    Park.Prop(TEXT("Bench"),{93.85,-7.9,0},0.);
    Park.Prop(TEXT("Bench"),{93.85,-5.6,0},0.);
    Park.Prop(TEXT("Filter"),{MeridianCity::IrrigationX,7.6,1.23},-90.,false);
    Park.Sign({MeridianCity::IrrigationX+1.322,7.6,1.01},TEXT("GARDEN  /  IRRIGATION"),5.5f);
    Park.Sign({99.7,13.9,2.38},TEXT("CROSSLINE  A   ^\n<  LANTERN COURT / LIFT"),11.f,-90.);
    Park.Support(0.);
    Park.Prop(TEXT("SeatOne"),{99.8,3.3,0});
    Park.Device(EAction::Sit,TEXT("GARDEN"),{99.88,3.3,.84},{101.05,3.3,1.75},0,{99.82,3.3,1.62},FVector::XAxisVector);
    FFit Terrace{*this,{2,0,1},MeridianHabitat::DeckFrame(0,184.2)};
    Terrace.Prop(TEXT("Tray"),{100.6,2.32,.88},0.,false);
    Terrace.Sign({97.7,3.,2.65},TEXT("KEEL YARD   ^   PUBLIC GALLERY\n<  CROSSLINE / LANTERN COURT"),12.f,-90.,Gold);
    Terrace.Support(0.);
    Terrace.Prop(TEXT("SeatPair"),{99.,0,0});
    Terrace.Device(EAction::Dine,TEXT("TERRACE"),{99.04,.45,.84},{100.25,.45,1.75},0,{99.01,.45,1.62},FVector::XAxisVector);
    FFit Market{*this,{2,0,1},MeridianHabitat::DeckFrame(0,183.)};
    Market.Prop(TEXT("Parcel"),{84.8,-34.6,0},180.);Market.Prop(TEXT("Cart"),{89.,-36.6,0});
    Market.Prop(TEXT("Supplies"),{84.8,-22.7,0});Market.Prop(TEXT("Cart"),{89.,-23.6,0},90.);
    Market.Sign({88.4,-33.,2.15},TEXT("01   GOODS IN\nM-04 / MERIDIAN BASALT"),10.f,0.,Gold);
    Market.Support(2.88);
    Market.Sign({88.4,-21.5,2.10},TEXT("02   SORTING\nDOCK 01   /   LOT M-04"),10.f);
    Market.Support(2.88);
    Market.Prop(TEXT("BasaltSamples"),{87.7,-10.,1.02},0.,false);
    Market.Sign({88.52,-10.,1.28},TEXT("03   MINERAL EXCHANGE\nM-04  /  MERIDIAN SURFACE"),9.f,0.,Gold);
    Market.Support(.97);
    Market.Device(EAction::Mineral,TEXT("BASALT"),{88.46,-10.,1.13},{89.65,-10.,1.75});
    Market.Prop(TEXT("Filter"),{86.6,1.50,1.02},0.,false);
    Market.Sign({88.52,1.5,1.28},TEXT("04   BENCH REPAIR\nSEALS  /  FILTERS"),9.f);
    Market.Support(.97);
    Market.Device(EAction::ToolBench,TEXT("REPAIR"),{88.46,1.5,1.13},{89.65,1.5,1.75});
    Market.Prop(TEXT("ColdStore"),{85.3,12.8,0});
    Market.Prop(TEXT("HotCounter"),{88.90,13.,0});
    Market.Sign({89.12,13.,2.28},TEXT("05   KILN KITCHEN\nBEAN BROTH    4   /   RICE   3"),10.f,0.,Gold,true);
    Market.Support(2.88);
    Market.Prop(TEXT("TrayStack"),{88.90,24.50,0});
    Market.Counter(TEXT("Water"),EAction::Drink,TEXT("MARKETWATER"),88.52,20.8,TEXT("WATER / TERRACE   >"));
    Market.Sign({93.6,33.9,2.45},TEXT("^   TERRACE  /  KEEL YARD\n<   CROSSLINE TO GLASS GARDEN"),11.f,-90.);
    Market.Support(0.);
    for(int I=0;I<Devices.Num();++I) {check(!DeviceIndex.Contains(Devices[I].Id));DeviceIndex.Add(Devices[I].Id,I);DeviceCells.FindOrAdd(Cell(Devices[I].Touch)).Add(I);}
    for(int I=0;I<Signs.Num();++I) {
        const auto& Sign=Signs[I];
        SignCells.FindOrAdd(Cell(Sign.Pose.GetLocation())).Add(I);
        TArray<FString> Lines;Sign.Text.ParseIntoArrayLines(Lines);
        int Width=0;for(const FString& Line:Lines) Width=FMath::Max(Width,Line.Len());
        if(Sign.Clock) {Width=FMath::Max(Width,28);Lines.Add(FString());}
        FTransform Plate=Sign.Pose;Plate.AddToTranslation(-Plate.GetUnitAxis(EAxis::X)*4.5);
        Plate.SetScale3D({1.,.01*Sign.Size*(.61*Width+2.),.01*Sign.Size*(Lines.Num()*1.25+.65)});
        Props.Add({TEXT("SignBoard"),NAME_None,Sign.Zone,Plate,Plate,EMotion::None,false,77.f});
    }
}
}
