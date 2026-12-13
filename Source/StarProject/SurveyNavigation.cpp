#include "SurveyMode.h"
#include "MeridianBerth.h"
#include "StationCity.h"
#include "SurveyFreight.h"
#include "SurveyOrbitalStation.h"
#include "StationResidence.h"
#include "MeridianCommsArray.h"
#include "SurveyVessel.h"
#include "SurveyPort.h"
#include "SurveyTerrain.h"
#include "SurveyGeology.h"
#include "Camera/CameraComponent.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Engine/TargetPoint.h"
#include "EngineUtils.h"
#include "UObject/UnrealType.h"
#include "Kismet/GameplayStatics.h"

namespace
{
FString CleanName(const FString& S){return S.TrimStartAndEnd().Left(64);}

// Only landed objects inside a shipped facility footprint are moved. Free-flight
// fixes, field waypoints and objects parked elsewhere keep their geographic fix.
void RestoreLegacyFreight(const ASurveyFreight& Network,FSurveyFix& Fix,FVector& Forward)
{
    struct FOldSite {const TCHAR* Id;double Latitude,Longitude,Heading;};
    static const FOldSite OldSites[]={
#include "LegacyFreightLayout.inl"
    };
    const FVector Old=Fix.Resolve();
    for(const auto& Entry:OldSites)
    {
        const FVector Up=FRotator(Entry.Latitude,Entry.Longitude,0.).Vector();
        if(FVector::DistSquared(Up,Fix.Direction)>FMath::Square(230000./SurveyTerrain::MeanRadius))continue;
        const int Id=Network.ByCode(Entry.Id);
        if(Id==INDEX_NONE)continue;
        const auto& Site=Network.Sites()[Id];
        const FVector East=FVector::UpVector.Cross(Up).GetSafeNormal();
        const FVector North=Up.Cross(East);
        const FQuat Frame=FRotationMatrix::MakeFromZX(Up,North.RotateAngleAxis(-Entry.Heading,Up)).ToQuat();
        const FVector Local=Frame.UnrotateVector(Old-Up*SurveyTerrain::GroundRadius(Up))*.01;
        const FVector2D Extent=Site.HalfExtent();
        if(FMath::Abs(Local.X)>Extent.X || FMath::Abs(Local.Y)>Extent.Y)continue;
        Fix=FSurveyFix::At(Site.At(Local.X,Local.Y,Fix.Height*.01));
        Forward=Site.Frame.TransformVectorNoScale(Frame.UnrotateVector(Forward));
        return;
    }
}
}
void ASurveyPawn::Report(const FString& Text)
{
    Notice=Text; NoticeUntil=GetWorld()->GetTimeSeconds()+5.;
}
bool ASurveyPawn::SelectFreight(int Index)
{
    if(!Freight || !Freight->Sites().IsValidIndex(Index)||!MeridianSignals())return false;
    const auto& S=Freight->Sites()[Index];
    const FString Key=TEXT("Freight/")+S.Code;
    const int Existing=Marks.IndexOfByPredicate([&](const FSurveyMark& M){return M.Source==Key;});
    if(Existing!=INDEX_NONE){
        Marks[Existing].Fix=FSurveyFix::At(S.Pad());Destination=20+Existing;
        Report(TEXT("Course set for ")+S.Code);return true;
    }
    return MarkPosition(S.Code+TEXT(" / ")+S.Name,S.Pad(),Key);
}
int32 ASurveyPawn::DeliveryTerminalAtPilot() const
{
    if (!IsValid(Freight) || !MeridianSignals() || bFlying || bRiding || bInCabin || bDrivingRover ||
        TravelTarget != INDEX_NONE || GravityAt(GetActorLocation()).Zone == ESurveyGravity::Space)
        return INDEX_NONE;
    return Freight->TerminalAt(GetActorLocation());
}

bool ASurveyPawn::SaveSuggestedFreightPlan(FString& Message)
{
    const int32 Index = DeliveryTerminalAtPilot();
    if (Index == INDEX_NONE || !Delivery.Initialize(Freight->Sites()))
    {
        Message = TEXT("An operational plan requires a known starting terminal.");
        return false;
    }
    const FString& Start = Freight->Sites()[Index].Code;
    const auto Proposal = Delivery.SuggestActiveJobPlan(Start);
    if (!Delivery.UpdateActiveJobPlan(Start, Proposal, Proposal.Revision, Message)) return false;
    if (bCheckpointEnabled && !WriteCheckpoint()) Message += TEXT(" Checkpoint pending.");
    return true;
}

bool ASurveyPawn::MoveFreightPlanStop(int32 From, int32 To, int32 ExpectedRevision, FString& Message)
{
    const int32 Index = DeliveryTerminalAtPilot();
    auto Proposal = Delivery.Get().Jobs.Plan;
    if (Index == INDEX_NONE || !Proposal.Actions.IsValidIndex(From) || !Proposal.Actions.IsValidIndex(To) ||
        ExpectedRevision != Proposal.Revision)
    {
        Message = TEXT("Plan or terminal changed. Refresh the plan.");
        return false;
    }
    Proposal.Actions.Swap(From, To);
    if (!Delivery.UpdateActiveJobPlan(Freight->Sites()[Index].Code, Proposal, ExpectedRevision, Message)) return false;
    if (bCheckpointEnabled && !WriteCheckpoint()) Message += TEXT(" Checkpoint pending.");
    return true;
}

bool ASurveyPawn::PrioritizeFreightJob(const FString& Id, int32 Priority, FString& Message)
{
    if (!Delivery.SetActiveJobPriority(Id, Priority))
    {
        Message = TEXT("The requested active job or priority is unavailable.");
        return false;
    }
    Message = Priority > 0 ? TEXT("Job marked high priority.") : TEXT("Job priority reset.");
    return true;
}

bool ASurveyPawn::ConductFreightAcceptance(const FFreightAcceptanceRequest& Request, FString& Message)
{
    const int32 Index = DeliveryTerminalAtPilot();
    if (Index == INDEX_NONE || !Delivery.Initialize(Freight->Sites()))
    {
        Message = TEXT("Delivery service is unavailable at this terminal.");
        return false;
    }
    const auto Result = Delivery.SubmitAcceptanceRequest(Request, Freight->Sites()[Index].Code);
    Message = Result.Message;
    if (!Result.Success()) return false;
    if (bCheckpointEnabled && !WriteCheckpoint())
        Message += TEXT(" Checkpoint pending. The assignment is active in this session.");
    return true;
}

bool ASurveyPawn::ConductDeliveryHandover(EFreightAction Action, const FString& Id, const TArray<FString>& CargoIds, FString& Message)
{
    const int32 Index = DeliveryTerminalAtPilot();
    if (Index == INDEX_NONE || !Delivery.Initialize(Freight->Sites()))
    {
        Message = TEXT("Delivery service is unavailable at this terminal.");
        return false;
    }
    const auto& Site = Freight->Sites()[Index];
    const bool Parked = IsValid(Ship) && IsShipLanded() &&
        FVector::Dist(ShipPosition(), Site.Desk()) <= Delivery.Radius() * 1.e5;
    if (!Delivery.Act(Action, Id, Site.Code, Parked, CargoIds, Message)) return false;
    if (Action == EFreightAction::Collect) TrackDelivery(Id, Message);
    if (Action == EFreightAction::Cancel && bCheckpointEnabled && !WriteCheckpoint())
        Message += TEXT(" Checkpoint pending.");
    return true;
}

bool ASurveyPawn::TrackDelivery(const FString& Id, FString& Message)
{
    if (!IsValid(Freight)) return false;
    const auto* Contract = Delivery.Find(Id);
    if (!Contract || !Contract->Active()) return false;
    FString TrackedMessage;
    if (!Delivery.Act(EFreightAction::Track, Id, Contract->Terms.Origin, false, {}, TrackedMessage)) return false;
    const bool Aboard = Contract->Cargo.ContainsByPredicate([&](const auto& Cargo) { return Cargo.Holder == Delivery.VesselId(); });
    const auto& T = Contract->Terms;
    const FString& Target = Aboard && Contract->Stage() != EContractStage::Returning ? T.Destination : T.Origin;
    if (!SelectFreight(Freight->ByCode(Target)))
        Message = TEXT("Contract tracked. Navigation target unavailable from this location.");
    else if (Message.IsEmpty())
        Message = TrackedMessage;
    return true;
}

bool ASurveyPawn::BuyFreightUpgrade(const FString& Id, FString& Message)
{
    const int32 Index = DeliveryTerminalAtPilot();
    if (Index != INDEX_NONE && Delivery.Initialize(Freight->Sites()))
    {
        const auto& Site = Freight->Sites()[Index];
        if (IsValid(Ship) && IsShipLanded() && FVector::Dist(ShipPosition(), Site.Desk()) <= Delivery.Radius() * 1.e5)
            return Delivery.BuyUpgrade(Site.Code, Id, Message);
    }
    Message = TEXT("Park the vessel at a regional freight hub to install an upgrade.");
    return false;
}

bool ASurveyPawn::UseFreightTerminal()
{
    if(bFlying || bRiding || bInCabin || !Freight)return false;
    FreightContext=Freight->TerminalAt(GetActorLocation());
    if(FreightContext==INDEX_NONE)return false;
    if (DeliveryTerminalAtPilot() != INDEX_NONE && Delivery.Initialize(Freight->Sites()))
    {
        const auto& Site = Freight->Sites()[FreightContext];
        const bool Parked = IsValid(Ship) && IsShipLanded() && FVector::Dist(ShipPosition(), Site.Desk()) <= Delivery.Radius() * 1.e5;
        Delivery.OpenMarket(Site.Code, Parked);
    }
    OpenNavigation();return true;
}
FString ASurveyPawn::TargetLabel(int I) const
{
    if(I==INDEX_NONE) return TEXT("Awaiting beacon");
    if(I<=-2) if(const auto* B=FindQuantumBeacon(I)) return B->Label;
    if(I==CityBeacon) return TEXT("Q1 / Civic Commons");
    if(I==StationBeacon) return TEXT("Q2 / Meridian Station");
    if(I==CommsBeacon) return AMeridianCommsArray::BeaconLabel;
    if(I==ASurveyOrbitalStation::DatumDestination) return TEXT("Civic Commons / orbital datum");
    if(I==ASurveyOrbitalStation::StationDestination) return TEXT("Meridian orbital station");
    if(I==1) return TEXT("Civic Commons");
    if(I>=20 && Marks.IsValidIndex(I-20)) return Marks[I-20].Name;
    return FString::Printf(TEXT("Meridian Spaceport / Hangar %02d"),I==0?1:I);
}
FVector ASurveyPawn::TargetPosition() const
{
    const int Effective=VisibleDestination();
    if(Effective!=Destination)return BeaconPosition(Effective);
    if(FindQuantumBeacon(Destination)||(Marks.IsValidIndex(Destination-20)&&BeaconIdsBySource.Contains(Marks[Destination-20].Source)))return BeaconPosition(Destination);
    if(Destination>=20 && Marks.IsValidIndex(Destination-20)) return Marks[Destination-20].Fix.Resolve();
    if(Destination==ASurveyOrbitalStation::DatumDestination || Destination==ASurveyOrbitalStation::StationDestination){
        TActorIterator<ASurveyOrbitalStation> Station(GetWorld());
        if(Station) return Destination==ASurveyOrbitalStation::DatumDestination
            ? (*Station)->FrameAtPhase(0.).GetLocation() : (*Station)->GetActorLocation();
        return FVector::ZeroVector;
    }
    if(!Port) return FVector(SurveyTerrain::MeanRadius,0,0);
    if(Destination==1) return Port->StationExit(true);
    return Port->PadPosition(Destination==0?0:Destination-1);
}
bool ASurveyPawn::PadGuidance(int& Pad,double& Lateral) const
{
    if(!Port||!MeridianSignals()||Destination<0||Destination==1||Destination>ASurveyPort::HangarCount)return false;
    Pad=Destination==0?1:Destination;
    const FVector T=TargetPosition();
    Lateral=FVector::VectorPlaneProject(GetActorLocation()-T,T.GetSafeNormal()).Size()/100.;
    return FVector::Dist(GetActorLocation(),T)<200000.;
}
bool ASurveyPawn::MarkPosition(FString Name,const FVector& Position,const FString& Source)
{
    Name=CleanName(Name);
    if(Name.IsEmpty() || Position.ContainsNaN() || Position.IsNearlyZero()) return false;
    if(!Source.IsEmpty())
        for(int I=0;I<Marks.Num();++I)
            if(Marks[I].Source==Source && (Source.StartsWith(TEXT("Freight/")) ||
                FVector::DistSquared(Marks[I].Fix.Resolve(),Position)<FMath::Square(300.)))
            {Marks[I].Fix=FSurveyFix::At(Position);Destination=20+I;Report(TEXT("Existing contact selected"));return true;}
    FSurveyMark M; M.Name=Name; M.Fix=FSurveyFix::At(Position); M.Source=Source;
    Destination=20+Marks.Add(M); Report(TEXT("Recorded: ")+Name);
    return true;
}
bool ASurveyPawn::EnterCoordinates(const FString& Name,const FString& Lat,const FString& Lon)
{
    double A=0.,B=0.;
    const FString Latitude=Lat.TrimStartAndEnd(),Longitude=Lon.TrimStartAndEnd();
    if(!Latitude.IsNumeric() || !Longitude.IsNumeric() || !LexTryParseString(A,*Latitude) || !LexTryParseString(B,*Longitude)
        || !FMath::IsFinite(A) || !FMath::IsFinite(B) || FMath::Abs(A)>90. || FMath::Abs(B)>180.) return false;
    A=FMath::DegreesToRadians(A); B=FMath::DegreesToRadians(B);
    const FVector N(FMath::Cos(A)*FMath::Cos(B),FMath::Cos(A)*FMath::Sin(B),FMath::Sin(A));
    return MarkPosition(CleanName(Name).IsEmpty()?TEXT("Surface coordinate"):Name,N*SurveyTerrain::GroundRadius(N),TEXT(""));
}
bool ASurveyPawn::RenameSelected(const FString& Name)
{
    if(!Marks.IsValidIndex(Destination-20) || CleanName(Name).IsEmpty()) return false;
    Marks[Destination-20].Name=CleanName(Name); Report(TEXT("Waypoint renamed")); return true;
}
bool ASurveyPawn::Scan()
{
    const FVector P=Camera->GetComponentLocation();
    constexpr double Range=150000.;
    FHitResult H;
    if(GetWorld()->LineTraceSingleByChannel(H,P,P+Camera->GetForwardVector()*Range,ECC_GameTraceChannel1))
    {
        if(auto* Bed=Cast<UHierarchicalInstancedStaticMeshComponent>(H.GetComponent()); Bed && Cast<ASurveyGeology>(H.GetActor())){
            FTransform T;
            if(Bed->GetInstanceTransform(H.Item,T,true))
                return MarkPosition(Bed->GetName(),T.GetLocation(),Bed->GetName());
        }
        if(Port && H.GetActor()==Port)
        {
            for(int I=0;I<ASurveyPort::HangarCount;++I)
                if(FVector::Dist(H.ImpactPoint,Port->PadPosition(I))<2400.)
                    return MarkPosition(FString::Printf(TEXT("Hangar %02d"),I+1),Port->PadPosition(I),TEXT("Landing pad"));
            return MarkPosition(FString::Printf(TEXT("Structure / %s"),*H.GetComponent()->GetName()),H.ImpactPoint,TEXT("Structure"));
        }
    }
    FVector Contact; FString Label; double Best=Range;
    auto Consider=[&](const FString& Name,const FVector& Point){
        const double D=FVector::Dist(P,Point);
        if(D<Best){Best=D;Label=Name;Contact=Point;}
    };
    if(Port){
        Consider(TEXT("Airport express station"),Port->StationExit(false));
        Consider(TEXT("Civic Commons station"),Port->StationExit(true));
    }
    for(TActorIterator<ATargetPoint> It(GetWorld());It;++It){
        const FVector Q=It->GetActorLocation();
        Consider(Q.Z>0.?TEXT("Ridge survey beacon"):TEXT("Basin survey beacon"),Q);
    }
    if(!Label.IsEmpty()) return MarkPosition(Label,Contact,Label);
    if(GetWorld()->LineTraceSingleByChannel(H,P,P+Camera->GetForwardVector()*Range,ECC_Visibility))
        return MarkPosition(TEXT("Terrain survey"),H.ImpactPoint,TEXT("Terrain"));
    Report(TEXT("No contact within 1.5 km. Aim at the surface or press M to mark here."));return false;
}
namespace
{
FVector RestoreFix(UWorld* World,const FSurveyFix& Fix,bool Landed,bool Flight)
{
    const FVector Up=Fix.Direction.GetSafeNormal();
    const double Ground=SurveyTerrain::GroundRadius(Up),Clear=Flight?220.:175.;
    double Radius=Ground+FMath::Max(Clear,Fix.Height);
    const FQuat Rot=FQuat::FindBetweenNormals(FVector::ZAxisVector,Up);
    const auto Shape=Flight?FCollisionShape::MakeSphere(160.f):FCollisionShape::MakeCapsule(32.f,75.f);
    const double Offset=Flight?0.:66.;
    // Recover from new construction or a shifted ledge before tracing back to support.
    double Step=100.;
    while(World->OverlapBlockingTestByChannel(Up*(Radius-Offset),Rot,ECC_GameTraceChannel1,Shape))
    {Radius+=Step;Step=FMath::Min(10000.,Step*2.);}
    if(Landed){
        FHitResult Hit;
        const bool Found=World->LineTraceSingleByChannel(Hit,Up*(Radius+1.),Up*(Ground-3.),ECC_GameTraceChannel1);
        Radius=(Found?FMath::Max(Ground,Hit.ImpactPoint.Size()):Ground)+Clear;
    }
    return Up*Radius;
}
FVector Tangent(const FVector& Forward,const FVector& Up)
{
    FVector F=FVector::VectorPlaneProject(Forward,Up).GetSafeNormal();
    if(F.IsNearlyZero()){FVector Spare;Up.FindBestAxisVectors(F,Spare);}return F;
}
}
bool ASurveyPawn::WriteCheckpoint()
{
    if(!bCheckpointEnabled || bFirstTick || !IsValid(Ship) || bDrivingRover) return false;
    auto* S=NewObject<USurveyJournal>();
    const FVector P=TransitSavePosition();
    S->Version=2;
    S->AxialPort=ClampedPort;
    if(OrbitalStation){S->AirlockPressurePa=OrbitalStation->LockPressure();S->AirlockToInterior=OrbitalStation->LockInteriorTarget();}
    S->FreightLayout=1;S->AirportLayout=1;S->CivicLayout=1;
    if(CommsArray) S->CommsOrbitSeconds=CommsArray->OrbitSeconds();
    S->Pilot=FSurveyFix::At(P);S->Vessel=FSurveyFix::At(ShipPosition());
    S->ShipForward=ShipLevelHeading();
    S->Forward=bFlying?S->ShipForward:Heading;
    S->Pitch=Pitch;
    if(OrbitalStation && OrbitalStation->Residence->Ready())S->Residence=OrbitalStation->Residence->SavedState();
    if(WheelRegion!=INDEX_NONE && OrbitalStation) {
        S->WheelRegion=WheelRegion; S->WheelEye=WheelEye; S->WheelHeading=WheelHeading;
        S->StationLanding=OrbitalStation->LiftDestination();
        if(WheelRegion==MeridianCity::PassengerRegion)S->CrosslineStop=MeridianCity::StopId(OrbitalStation->City->Destination());
    }
    const FQuat Level=FRotationMatrix::MakeFromZX((ShipPosition()-PlanetCenterAt(ShipPosition())).GetSafeNormal(),S->ShipForward).ToQuat();
    S->VesselTilt=(Level.Inverse()*Ship->GetActorQuat()).Rotator();
    S->MouseBank=MouseBank;
    S->HullVelocity=QuantumHasControl()?FVector::ZeroVector:HullVelocity; S->RollRate=RollRate;
    S->ExteriorSuit=!bFlying && !bInCabin && WheelRegion==INDEX_NONE && GravityAt(P).Zone==ESurveyGravity::Space;
    S->SuitDrift=PersonVelocity;
    S->PersonalUp=GetActorUpVector();
    S->InteriorVerticalSpeed=JumpSpeed;
    if(TravelTarget!=INDEX_NONE || bRiding || LiftBank!=INDEX_NONE){
        // A platform checkpoint has no velocity inherited from a jump, the
        // moving deck or a pitched section of guideway.
        S->SuitDrift=FVector::ZeroVector;S->InteriorVerticalSpeed=0.;
        S->PersonalUp=P.GetSafeNormal();
    }
    S->Flying=bFlying;
    S->PilotLanded=TravelTarget!=INDEX_NONE || bRiding || LiftBank!=INDEX_NONE ||
        (bFlying ? DeckStatus==EDeckStatus::Landed : !S->ExteriorSuit && SurfaceClearance()<=176.);
    S->PortHatchOpen=bHatchOpen; S->HatchTravel=AccessPose;
    S->WingsExtended=bWingsExtended; S->WingDeployment=WingDeployment;
    S->VesselLanded=DeckStatus==EDeckStatus::Landed;
    if(bInCabin){
        S->InCabin=true;S->CabinEye=Ship->GetActorTransform().InverseTransformPosition(P);S->CabinYaw=CabinYaw;
        S->PilotLanded=false;
    }
    if(WheelRegion!=INDEX_NONE) S->PilotLanded=false;
    S->Marks=Marks;S->Destination=Destination;S->Generation=SaveGeneration+1;
    S->FreightEconomy = Delivery.Get();
    if(OrbitSystem)S->SystemSeconds=OrbitSystem->Seconds();
    if(const auto* B=FindQuantumBeacon(Destination);B&&Destination<0){S->AtlasDestination=B->Source;S->Destination=0;}
    // Repeated saves at the same state (e.g. Save and quit followed by window
    // shutdown) must not evict the previous distinct generation.
    if(SaveGeneration>0){
        const FString LastSlot=Profile+FString::FromInt(SaveGeneration%2);
        auto* Last=Cast<USurveyJournal>(UGameplayStatics::LoadGameFromSlot(LastSlot,0));
        if(Last && Last->Generation==SaveGeneration && Last->Valid()){
            bool Same=true;
            for(TFieldIterator<FProperty> It(USurveyJournal::StaticClass(),EFieldIteratorFlags::ExcludeSuper);It;++It){
                if(It->GetFName()!=GET_MEMBER_NAME_CHECKED(USurveyJournal,Generation) && !It->Identical_InContainer(S,Last)){Same=false;break;}
            }
            if(Same){NextSave=GetWorld()->GetTimeSeconds()+30.;return true;}
        }
    }
    if(!S->Valid() || !UGameplayStatics::SaveGameToSlot(S,Profile+FString::FromInt(S->Generation%2),0))
    {Report(TEXT("Save failed; previous checkpoint retained"));return false;}
    SaveGeneration=S->Generation;NextSave=GetWorld()->GetTimeSeconds()+30.;return true;
}
bool ASurveyPawn::SaveAndQuit()
{
    if(!WriteCheckpoint()) return false;
    if(auto* PC=Cast<APlayerController>(GetController())) PC->ConsoleCommand(TEXT("quit"));
    return true;
}
bool ASurveyPawn::ContinueCheckpoint(bool Previous)
{
    if(!bCheckpointEnabled) return false;
    USurveyJournal* Best=nullptr;
    USurveyJournal* Older=nullptr;
    for(int I=0;I<2;++I){
        const FString Slot=Profile+FString::FromInt(I);
        if(!UGameplayStatics::DoesSaveGameExist(Slot,0)) continue;
        auto* S=Cast<USurveyJournal>(UGameplayStatics::LoadGameFromSlot(Slot,0));
        if(!S || !S->Valid())continue;
        if(!Best || S->Generation>Best->Generation){Older=Best;Best=S;}
        else if(S->Generation<Best->Generation)Older=S;
    }
    if(!Best || (Previous && !Older))return false;
    const int64 LatestGeneration=Best->Generation;
    if(Previous)Best=Older;
    if(OrbitSystem)OrbitSystem->SetSeconds(Best->SystemSeconds>=0.?Best->SystemSeconds:Best->CommsOrbitSeconds);
    for(const auto& Entry:ArrayActors)if(Entry.Value)Entry.Value->SetOrbitSeconds(
        Best->SystemSeconds<0.||Entry.Value==CommsArray?Best->CommsOrbitSeconds:Best->SystemSeconds);
    StopQuantum();
    CancelTransit();
    bRiding=false;bFlying=Best->Flying;JumpSpeed=0.;VerticalSpeed=0.;
    auto NearestHangar=[&](const FVector& Position){
        int Result=0;double Dist=TNumericLimits<double>::Max();
        for(int I=0;I<ASurveyPort::HangarCount;++I){
            const double D=FVector::DistSquared(Position,Port->PadPosition(I));
            if(D<Dist){Dist=D;Result=I;}
        }
        return Result;
    };
    auto MigrateLanded=[&](FSurveyFix Fix,bool Landed,bool Vessel){
        if(Port && Best->Version==1 && Landed){
            const FVector Old=Fix.Resolve();
            for(int I=0;I<19;++I){
                const FVector Pad=Port->LegacyPadPosition(I);
                const FVector Diff=Old-Pad;
                if(FMath::Abs(Diff.Dot(Pad.GetSafeNormal()))>350.)continue;
                const double Radius=I<3?2600.:3800.;
                if(FVector::VectorPlaneProject(Diff,Pad.GetSafeNormal()).Size()<Radius){
                    const FVector P=Port->PadPosition(NearestHangar(Pad));
                    Fix=FSurveyFix::At(P+P.GetSafeNormal()*(Vessel?220.:175.)+(Vessel?FVector::ZeroVector:FVector::YAxisVector*520.));
                    break;
                }
            }
        }
        return Fix;
    };
    FSurveyFix PilotFix=MigrateLanded(Best->Pilot,Best->PilotLanded,bFlying);
    FSurveyFix VesselFix=MigrateLanded(Best->Vessel,Best->VesselLanded,true);
    if(Port && (!Best->AirportLayout || !Best->CivicLayout) && !bFlying && Best->PilotLanded && !Best->InCabin && Best->WheelRegion==INDEX_NONE){
        // Older saves may be on the dismantled arrivals gallery or an old
        // wing kiosk now occupied by the back-to-back lift shafts.
        const FVector Local=Port->GetActorTransform().InverseTransformPosition(PilotFix.Resolve())*.01;
        const bool Gallery=Local.Y>108. && Local.Y<248. && FMath::Abs(Local.X-Port->AirportStation)<26.;
        const bool Link=FMath::Abs(Local.Y-196.)<5. && Local.X>-142. && Local.X<227.;
        if(!Best->AirportLayout && (Gallery || Link) && FMath::Abs(Local.Z-Port->RailPoint(0).Z)<6.)
            PilotFix=FSurveyFix::At(Port->StationExit(false));
        // The old upper street vestibule ended beyond the new rear wall.
        // Return only the affected pedestrians to the new public directory.
        if(!Best->CivicLayout && FMath::Abs(Local.X-Port->CityStation)<16.5 && Local.Y>83. && Local.Y<125. &&
            FMath::Abs(Local.Z-Port->RailPoint(Port->Spans).Z-1.45)<2.){
            const int Lobby=Port->Stops().IndexOfByPredicate([](const auto& S){return S.Label==TEXT("Civic station / lobby");});
            if(Lobby!=INDEX_NONE)PilotFix=FSurveyFix::At(Port->StopEye(Lobby));
        }
        for(const auto& Lift:Port->TransferLifts){
            if(Lift.Vertical?Best->CivicLayout:Best->AirportLayout)continue;
            for(int Stop:Lift.Stops){
                const FVector P=Port->LiftLanding(Stop).InverseTransformPosition(Local*100.);
                if(P.X> -340. && P.X<262. && FMath::Abs(P.Y)<342. && FMath::Abs(P.Z-175.)<90.)
                    PilotFix=FSurveyFix::At(Port->StopEye(Stop));
            }
        }
    }
    FVector PilotForward=Best->Forward,VesselForward=Best->ShipForward;
    if(Freight && Best->FreightLayout==0)
    {
        if(Best->PilotLanded)RestoreLegacyFreight(*Freight,PilotFix,PilotForward);
        if(Best->VesselLanded)RestoreLegacyFreight(*Freight,VesselFix,VesselForward);
    }
    if(Freight)
    {
        Freight->Stream(PilotFix.Resolve(),VesselFix.Resolve());
        if(!bFlying && !Best->InCabin) Freight->RestoreAirlock(PilotFix.Resolve());
    }
    auto Restore=[&](const FSurveyFix& Fix,bool Landed,bool Flight){
        const FVector Point=Fix.Resolve(),Center=PlanetCenterAt(Point);
        if(Center.IsZero())return RestoreFix(GetWorld(),Fix,Landed,Flight);
        return Point+(Point-Center).GetSafeNormal()*FMath::Max(0.,(Flight?220.:175.)-GroundClearanceAt(Point));
    };
    ClearBerth();
    if(OrbitalStation)OrbitalStation->RestoreAirlock(Best->AirlockPressurePa,Best->AirlockToInterior);
    const bool FixedInterior=OrbitalStation && !bFlying && !Best->InCabin && Best->WheelRegion==INDEX_NONE &&
        OrbitalStation->GravityAt(PilotFix.Resolve()).Zone==ESurveyGravity::Dock;
    const FVector P=FixedInterior?PilotFix.Resolve():Restore(PilotFix,Best->PilotLanded,bFlying);
    const FVector V=bFlying?P:Restore(VesselFix,Best->VesselLanded,true);
    const FVector Up=(P-PlanetCenterAt(P)).GetSafeNormal(),ShipUp=(V-PlanetCenterAt(V)).GetSafeNormal();
    Heading=Tangent(PilotForward,Up); Pitch=FMath::Clamp(Best->Pitch,-85.,85.);
    SetActorLocationAndRotation(P,FRotationMatrix::MakeFromZX(Up,Heading).Rotator());
    MouseBank=FMath::Clamp(Best->MouseBank,-12.,12.);
    const FQuat Level=FRotationMatrix::MakeFromZX(ShipUp,Tangent(VesselForward,ShipUp)).ToQuat();
    Ship->SetActorLocationAndRotation(V,Level*Best->VesselTilt.Quaternion());
    if(OrbitalStation && MeridianBerth::ValidPort(Best->AxialPort)) {
        ClampedPort=Best->AxialPort;PositionDockPilot(FTransform(MeridianBerth::ShipCentre(ClampedPort))*OrbitalStation->GetActorTransform());
    }
    if(bFlying) SetActorRotation(Ship->GetActorQuat());
    HullVelocity=Best->HullVelocity; RollRate=Best->RollRate;
    PersonVelocity=Best->SuitDrift;
    if(!bFlying && Best->PersonalUp.IsNormalized()) {
        SetActorRotation(FRotationMatrix::MakeFromZX(Best->PersonalUp,PilotForward).ToQuat());
        Heading=GetActorForwardVector();
    } else if(Best->ExteriorSuit) {
        SetActorRotation(Ship->GetActorQuat()*FRotator(0,Best->CabinYaw,0).Quaternion());
        Heading=GetActorForwardVector();
    }
    bInCabin=Best->InCabin;
    if(bInCabin){
        EnterCabin(Best->CabinEye);CabinYaw=Best->CabinYaw;Pitch=Best->Pitch;
        SetActorRotation(Ship->GetActorQuat()*FRotator(0,CabinYaw,0).Quaternion());Heading=GetActorForwardVector();
    }
    UpdateViewMount();
    if(OrbitalStation && OrbitalStation->Residence->Ready()) {
        OrbitalStation->Residence->Restore(Best->Residence);
        const auto* Seat=OrbitalStation->Residence->Layout().Find(Best->Residence.Seat);
        if(Seat && Seat->Zone!=Best->WheelRegion)OrbitalStation->Residence->Stand();
    }
    if(Best->WheelRegion!=INDEX_NONE && OrbitalStation) {
        OrbitalStation->RestoreLanding(Best->StationLanding);
        if(Best->WheelRegion==MeridianCity::PassengerRegion)OrbitalStation->City->RestoreTrain(Best->CrosslineStop);
        WheelRegion=Best->WheelRegion; WheelEye=Best->WheelEye; WheelHeading=Best->WheelHeading;
        PublishStationEye();
    }
    JumpSpeed=Best->InteriorVerticalSpeed;
    if(bInCabin)PersonVelocity=Best->SuitDrift;
    RefreshSkidContact(Best->VesselLanded);
    bHatchOpen=Best->PortHatchOpen || Best->StarboardHatchOpen;
    AccessPose=Best->HatchTravel<0.f ? (bHatchOpen?FullTravel:0.f) : FMath::Clamp(Best->HatchTravel,0.f,FullTravel);
    bWingsExtended=Best->WingsExtended; WingDeployment=FMath::Clamp(Best->WingDeployment,0.f,1.f);
    UpdateVesselMechanisms(0.f);
    if(OrbitalStation)OrbitalStation->RestoreBerth(ClampedPort,bHatchOpen && AccessPose>=FullTravel-.01f);
    Marks=Best->Marks;Destination=Best->Destination;
    if(const int* Id=BeaconIdsBySource.Find(Best->AtlasDestination))Destination=*Id;
    for(auto& Mark:Marks)
    {
        if(!Mark.Source.StartsWith(TEXT("Freight/")))continue;
        if(const int* Id=BeaconIdsBySource.Find(Mark.Source))Mark.Fix=FSurveyFix::At(BeaconPosition(*Id));
    }
    if(Best->Version>=2 && Destination==CommsBeacon && !CommsArray)Destination=0;
    // Journal entries retain their stable IDs (20+). Remap retired pad IDs spatially.
    if(Port && Best->Version==1 && Destination!=1 && Destination<20){
        const FVector Old=Port->LegacyPadPosition(Destination==0?0:Destination-1);
        const int Hangar=NearestHangar(Old);
        Destination=Hangar==0?0:Hangar+1;
    }
    Delivery.Restore(Best->FreightEconomy, Best->Logistics);
    if (IsValid(Freight)) Delivery.Initialize(Freight->Sites());
    SaveGeneration=LatestGeneration;NextSave=GetWorld()->GetTimeSeconds()+30.;
    Report(TEXT("Checkpoint restored"));return true;
}
