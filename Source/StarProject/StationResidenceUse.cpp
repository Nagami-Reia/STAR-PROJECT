#include "StationResidence.h"
using namespace StationLife;

namespace
{
bool PlaceToSit(EAction A)
{
    return A==EAction::Sit || A==EAction::Rest || A==EAction::Dine || A==EAction::Exam ||
           A==EAction::Exercise || A==EAction::Toilet;
}
}

FString UStationResidence::Prompt(const FDevice& D) const
{
    if(State.Seat==D.Id)return D.Action==EAction::Dine && State.Tray==EStationTray::Served?
        TEXT("E  Eat     F  Stand"):TEXT("F  Stand");
    const bool On=Setting(D.Id);
    switch(D.Action) {
    case EAction::Locker:return On?TEXT("F  Close locker"):TEXT("F  Open locker");
    case EAction::Drawer:return On?TEXT("F  Close drawer"):TEXT("F  Open drawer");
    case EAction::Fold:return On?TEXT("F  Stow desk"):TEXT("F  Unfold desk");
    case EAction::Charge:return On?TEXT("F  Disconnect charger"):TEXT("F  Connect charger");
    case EAction::Curtain:return On?TEXT("F  Draw curtain back"):TEXT("F  Close privacy curtain");
    case EAction::Reading:return On?TEXT("F  Reading light on"):TEXT("F  Reading light off");
    case EAction::Rest:return TEXT("F  Rest / rise");
    case EAction::Door:return On?TEXT("F  Close stall"):TEXT("F  Open stall");
    case EAction::Shower:return State.Shower==D.Id?TEXT("F  Stop shower"):TEXT("F  Start shower");
    case EAction::Toilet:return TEXT("F  Use WC");
    case EAction::Hands:return TEXT("F  Wash hands");
    case EAction::Laundry:return TEXT("F  Deposit used linen");
    case EAction::Linen:return TEXT("F  Collect clean linen");
    case EAction::Drink:return TEXT("F  Fill drinking cup");
    case EAction::Cold:return TEXT("F  Inspect cold store");
    case EAction::Tray:return TEXT("F  Take a clean tray");
    case EAction::Serve:return Serving(Shift())?TEXT("F  Collect hot meal"):TEXT("F  Collect packed meal");
    case EAction::Dine:return TEXT("F  Sit / rise     E  Eat");
    case EAction::Return:return TEXT("F  Return tray");
    case EAction::Clean:return TEXT("F  Check washer");
    case EAction::Sit:return TEXT("F  Sit / rise");
    case EAction::Exercise:return TEXT("F  Use exercise cycle");
    case EAction::Exam:return TEXT("F  Use examination bed");
    case EAction::Parcel:return TEXT("F  Collect parcel W-17");
    case EAction::Stock:return TEXT("F  Store W-17 cartridge");
    case EAction::Filter:return TEXT("F  Service drinking-water filter");
    case EAction::Recycle:return TEXT("F  Sort used cartridge");
    case EAction::Mineral:return TEXT("F  Inspect Meridian basalt");
    case EAction::ToolBench:return TEXT("F  Run tool diagnostic");
    }
    return {};
}

bool UStationResidence::Eat(FString& Reply)
{
    const auto* Table=Plan.Find(State.Seat);
    if(!Table || Table->Action!=EAction::Dine || State.Tray!=EStationTray::Served) {
        Reply=State.Tray==EStationTray::Used?TEXT("Meal finished. Return the tray."):TEXT("Bring a meal to a table.");return false;
    }
    State.Tray=EStationTray::Used;Reply=TEXT("Meal finished   /   07 RETURN TRAYS");RefreshProps(State.Seat);return true;
}
bool UStationResidence::Use(const FDevice& D,FVector Eye,FString& Reply)
{
    if(!State.Seat.IsNone() || FVector::DistSquared(Eye,D.Touch)>FMath::Square(247.))return false;
    if(PlaceToSit(D.Action)) {
        State.Seat=D.Id;RefreshProps(D.Id);Reply=Prompt(D);return true;
    }
    switch(D.Action) {
    case EAction::Mineral:Reply=TEXT("M-04  /  Meridian surface basalt  /  Dock 01 to Kiln Market");break;
    case EAction::ToolBench:Reply=TEXT("Service rig  /  continuity and seal test passed");break;
    case EAction::Locker:case EAction::Drawer:case EAction::Fold:case EAction::Charge:
    case EAction::Curtain:case EAction::Reading:case EAction::Door: {
        const bool On=!Setting(D.Id);
        if(On)State.Settings.Add(D.Id,true);else State.Settings.Remove(D.Id);
        RefreshProps(D.Id,true);
        if(D.Action==EAction::Reading)++LightRevision;
        Reply=Prompt(D);break;
    }
    case EAction::Shower: {
        const FName Last=State.Shower;State.Shower=Last==D.Id?NAME_None:D.Id;
        State.WaterUntil=State.ClockSeconds+16.*35.;
        if(!Last.IsNone())RefreshProps(Last);
        RefreshProps(D.Id);State.HandsClean=true;Reply=State.Shower.IsNone()?TEXT("Shower off"):TEXT("Shower running");break;
    }
    case EAction::Hands:State.HandsClean=true;Reply=TEXT("Hands clean");break;
    case EAction::Laundry:State.CleanLinen=false;Reply=TEXT("Linen sent to laundry");break;
    case EAction::Linen:State.CleanLinen=true;Reply=TEXT("Clean linen collected");break;
    case EAction::Drink:Reply=TEXT("Cup filled   /   W-17 potable loop");break;
    case EAction::Cold:Reply=TEXT("Cold store  3 C   /   stock rotation checked");break;
    case EAction::Tray:
        if(State.Tray!=EStationTray::None){Reply=TEXT("Already carrying one tray");return false;}
        if(!State.HandsClean){Reply=TEXT("02  Wash hands before collecting a tray");return false;}
        State.Tray=EStationTray::Clean;State.TraySource=D.Id;Reply=TEXT("Clean tray   /   04 MEAL SERVICE");break;
    case EAction::Serve:
        if(State.Tray!=EStationTray::Clean){Reply=State.Tray==EStationTray::Served?TEXT("Meal already served"):TEXT("03  Collect a clean tray first");return false;}
        State.Tray=EStationTray::Served;Reply=Serving(Shift())?TEXT("Hot meal served   /   05 DRINKS"):TEXT("Packed meal collected");break;
    case EAction::Return:
        if(State.Tray==EStationTray::None){Reply=TEXT("Tray rack ready");return false;}
        State.Tray=EStationTray::None;State.TraySource=NAME_None;State.HandsClean=false;
        Reply=TEXT("Tray returned   /   warewash");break;
    case EAction::Clean:Reply=Shift()==EShift::Cleaning?TEXT("Washer in cleaning cycle"):TEXT("Warewash ready");break;
    case EAction::Parcel:
        if(!State.FilterLocation.IsNone()){Reply=TEXT("W-17 consignment already released");return false;}
        State.FilterLocation=TEXT("IN TRANSIT");Reply=TEXT("W-17 cartridge   /   take to STORES");break;
    case EAction::Stock:
        if(State.FilterLocation!=TEXT("IN TRANSIT")){Reply=TEXT("W-17 stores   /   source DOCK 01 PARCEL 17");return false;}
        State.FilterLocation=D.Id;Reply=TEXT("W-17 issued to potable-water plant");break;
    case EAction::Filter: {
        const auto* Store=Plan.Find(State.FilterLocation);
        if(!Store || Store->Action!=EAction::Stock){Reply=TEXT("Replacement W-17 from STORES required");return false;}
        State.FilterLocation=D.Id;Reply=TEXT("W-17 installed   /   recycle spent core");break;
    }
    case EAction::Recycle: {
        const auto* Filter=Plan.Find(State.FilterLocation);
        if(!Filter || Filter->Action!=EAction::Filter){Reply=TEXT("Separated waste collection");return false;}
        State.FilterLocation=TEXT("RECYCLED");Reply=TEXT("Spent W-17 core recycled");break;
    }
    default:return false;
    }
    return true;
}

void UStationResidence::Restore(const FStationLifeState& Saved)
{
    State=Saved;
    if(!FMath::IsFinite(State.ClockSeconds) || State.ClockSeconds<0.)State.ClockSeconds=12.*3600.;
    if(!FMath::IsFinite(State.WaterUntil) || State.WaterUntil<=State.ClockSeconds || !Plan.Find(State.Shower))State.Shower=NAME_None;
    if(const auto* Seat=Plan.Find(State.Seat);!Seat || !PlaceToSit(Seat->Action))State.Seat=NAME_None;
    if(uint8(State.Tray)>uint8(EStationTray::Used) || !Plan.Find(State.TraySource))State.Tray=EStationTray::None;
    if(State.Tray==EStationTray::None)State.TraySource=NAME_None;
    for(auto It=State.Settings.CreateIterator();It;++It)if(!It.Value() || !Plan.Find(It.Key()))It.RemoveCurrent();
    Animation.Reset();PreviousShift=Shift();LastMinute=INDEX_NONE;++LightRevision;RefreshProps();
}
