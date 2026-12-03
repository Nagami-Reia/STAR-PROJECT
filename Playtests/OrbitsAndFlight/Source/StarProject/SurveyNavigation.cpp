#include "SurveyMode.h"
#include "SurveyScene.h"
#include "CrewStairs.h"
#include "BerthGangway.h"
#include "SurveyShip.h"
#include "SurveyPort.h"
#include "SurveyFieldDistrict.h"
#include "SurveyOrbitalStation.h"
#include "Components/AudioComponent.h"
#include "Kismet/GameplayStatics.h"
#include "SurveyTerrain.h"
#include "SurveyGeology.h"
#include "SurveyAtmosphereModel.h"
#include "Camera/CameraComponent.h"
#include "CollisionQueryParams.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Engine/TargetPoint.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace
{
FString CleanName(const FString& S){return S.TrimStartAndEnd().Left(64);}
}
void ASurveyPawn::Report(const FString& Text)
{
    Notice=Text; NoticeUntil=GetWorld()->GetTimeSeconds()+5.;
}
FString ASurveyPawn::TargetLabel(int I) const
{
    if(I==1) return BodyFrame==ESurveyBody::Meridian ? TEXT("Civic Commons") : TEXT("Civic Commons (Meridian)");
    if(I>=20 && Marks.IsValidIndex(I-20)) return Marks[I-20].Name;
    return FString::Printf(TEXT("Meridian Spaceport / Pad %02d"),I==0?1:I);
}
FVector ASurveyPawn::TargetPosition() const
{
    if(Destination>=20 && Marks.IsValidIndex(Destination-20)) return Marks[Destination-20].Fix.Resolve(GetWorld());
    if(!Port) return FVector(SurveyTerrain::MeanRadius,0,0);
    if(Destination==1) return Port->StationExit(true);
    return Port->PadPosition(Destination==0?0:Destination-1);
}
bool ASurveyPawn::IsLocatingShip() const
{
    const int32 Index=Destination-20;
    const ESurveyBody TargetBody=Marks.IsValidIndex(Index) ? Marks[Index].Fix.Body : ESurveyBody::Meridian;
    return !bFlying && !bRiding && Ship && (bLocateShip || TargetBody!=BodyFrame);
}
bool ASurveyPawn::PadGuidance(int& Pad,double& Lateral) const
{
    if(BodyFrame != ESurveyBody::Meridian || SystemFlight.InTransfer() || !Port || Destination==1 || Destination>=20) return false;
    Pad=Destination==0?1:Destination;
    const FVector T=TargetPosition();
    Lateral=FVector::VectorPlaneProject(GetActorLocation()-T,T.GetSafeNormal()).Size()/100.;
    return FVector::Dist(GetActorLocation(),T)<200000.;
}
bool ASurveyPawn::MarkPosition(FString Name,const FVector& Position,const FString& Source)
{
    Name=CleanName(Name);
    if(Name.IsEmpty() || Position.ContainsNaN() || (BodyFrame!=ESurveyBody::DeepSpace && Position.IsNearlyZero())) return false;
    bLocateShip=false;
    const ESurveyBody Frame = BodyFrame==ESurveyBody::DeepSpace?BodyFrame:SurveySystem::ReferenceAt(Position*.01,GetWorld());
    if(!Source.IsEmpty())
        for(int I=0;I<Marks.Num();++I)
            if(Marks[I].Fix.Body == Frame && Marks[I].Source==Source && FVector::DistSquared(Marks[I].Fix.Resolve(GetWorld()),Position)<FMath::Square(300.))
            {Destination=20+I;Report(TEXT("Existing contact selected"));return true;}
    FSurveyMark M; M.Name=Name; M.Fix=FSurveyFix::At(Position,Frame,GetWorld()); M.Source=Source;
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
    const ESurveyBody Body=CoordinateBody();
    const FVector Point = SurveySystem::WorldCm(Body,N*SurveyTerrain::GroundRadius(N,Body),GetWorld());
    if (!MarkPosition(CleanName(Name).IsEmpty()?TEXT("Surface coordinate"):Name,Point,TEXT(""))) return false;
    if (bFlying) PlotSelectedMark();
    return true;
}
bool ASurveyPawn::RenameSelected(const FString& Name)
{
    if(!Marks.IsValidIndex(Destination-20) || CleanName(Name).IsEmpty()) return false;
    Marks[Destination-20].Name=CleanName(Name); Report(TEXT("Waypoint renamed")); return true;
}
bool ASurveyPawn::CanRenameSelection(const FString& Name) const
{
    const int32 Index=Destination-20;
    if(bLocateShip || !Marks.IsValidIndex(Index)) return false;
    const FString Edited=CleanName(Name);
    return !Edited.IsEmpty() && Edited!=Marks[Index].Name;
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
            for(int I=0;I<19;++I)
                if(FVector::Dist(H.ImpactPoint,Port->PadPosition(I))<2400.)
                    return MarkPosition(FString::Printf(TEXT("Landing pad %02d"),I+1),Port->PadPosition(I),TEXT("Landing pad"));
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
FVector RestoreFix(UWorld* World,const FSurveyFix& Fix,bool Landed,bool Flight,const AActor* Ignore=nullptr)
{
    if (Fix.Body == ESurveyBody::DeepSpace) return Fix.Resolve(World);
    const FVector Up=Fix.Direction.GetSafeNormal();
    const FVector Centre=SurveySystem::StageCentreM(Fix.Body,World)*100.;
    const double Ground=SurveyTerrain::GroundRadius(Up,Fix.Body),Clear=Flight?220.:175.;
    double Radius=Ground+FMath::Max(Clear,Fix.Height);
    const FQuat Rot=FQuat::FindBetweenNormals(FVector::ZAxisVector,Up);
    const auto Shape=Flight?FCollisionShape::MakeSphere(160.f):FCollisionShape::MakeCapsule(32.f,75.f);
    const double Offset=Flight?0.:66.;
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(RestoreSurveyFix), false, Ignore);
    // Recover from new construction or a shifted ledge before tracing back to support.
    double Step=100.;
    while(World->OverlapBlockingTestByChannel(Centre+Up*(Radius-Offset),Rot,ECC_GameTraceChannel1,Shape,Query))
    {Radius+=Step;Step=FMath::Min(10000.,Step*2.);}
    if(Landed){
        FHitResult Hit;
        const bool Found=World->LineTraceSingleByChannel(Hit,Centre+Up*(Radius+1.),Centre+Up*(Ground-3.),ECC_GameTraceChannel1,Query);
        Radius=(Found?FMath::Max(Ground,(Hit.ImpactPoint-Centre).Size()):Ground)+Clear;
    }
    return Centre+Up*Radius;
}
FVector Tangent(const FVector& Forward,const FVector& Up)
{
    FVector F=FVector::VectorPlaneProject(Forward,Up).GetSafeNormal();
    if(F.IsNearlyZero()){FVector Spare;Up.FindBestAxisVectors(F,Spare);}return F;
}
}
void ASurveyPawn::RecoverToShip()
{
    if(!bSurveyStarted || !Ship) return;
    const bool AtStation=Station.Access!=EStationAccess::Away && Station.Access!=EStationAccess::Approach;
    bFrontDeskOpen=false;
    CloseNavigation();
    UGameplayStatics::SetGamePaused(this,false);
    if(ArchivistVoice) ArchivistVoice->Stop();
    bArchivistSpeaking=false;
    Ship->StopFlightBody();
    Ship->EndDeckWalk();
    Ship->StopWalking();
    Ship->StowProbe();
    ResetLocalView();
    const bool Shoulder=Crew.bShoulder;
    Crew=FSurveyCrewLog{};
    Crew.bShoulder=Shoulder;
    Crew.Place=ECrewPlace::Pilot;
    Crew.Seat=1.;
    Crew.DeckFeet=FVector(398.,0.,-1.);
    bRiding=bOperatingHatch=bLocateShip=bCameraAtEyes=bGroundWarning=false;
    TrainStep=-1.;
    DeckVelocity=FVector2D::ZeroVector;
    DesiredFootVelocity=FVector::ZeroVector;
    GloveReach=HatchApproach=AcquireTime=ActionReachUntil=ScanUntil=0.;
    StationTouchM.Reset();
    bFlying=true;
    VerticalSpeed=JumpSpeed=LastSinkMS=LastSideMS=0.;
    PilotLog.Throttle=0.;
    PilotLog.bBoost=PilotLog.bPropulsionDisabled=false;
    Ship->PropellantKg=SurveyLaunch::TankKg;
    Ship->Airframe=FSurveyAirframe{};
    PilotLog.Spin=FVector::ZeroVector;
    PilotLog.CircuitLeg=0;
    Ship->SetPilotAboard(true);
    Ship->SetHatch(0.);
    SystemFlight.Drive=ESurveyDrive::Local;
    SystemFlight.bViewingCityApproach=SystemFlight.bArrived=false;
    bGearContact=!AtStation;
    if(AtStation)
    {
        Station.Access=EStationAccess::Berthed;
        Station.RelativeMS=Station.ShipM=FVector::ZeroVector;
        Station.ViewYaw=Station.ViewPitch=Station.ViewRoll=Station.CycleRemaining=0.;
        Station.bBraking=Station.bDeparting=false;
        Ship->Hardware.Restore(0.,0.,false,true);
        ApplyStationPose();
        PilotLog.HullUp=Ship->GetActorUpVector();
    }
    else
    {
        const auto Home=SurveySystem::IsLandable(BodyFrame)?BodyFrame:ESurveyBody::Meridian;
        Station.Access=EStationAccess::Away;
        ApplyReference(Home);
        const auto* District=CurrentDistrict();
        const AActor* Site=Home==ESurveyBody::Meridian?static_cast<AActor*>(Port.Get()):static_cast<const AActor*>(District);
        const FVector FallbackUp=SurveySystem::DefaultLandingDirection(Home);
        const FVector Pad=Site?(Home==ESurveyBody::Meridian?Port->PadPosition(0):District->PadPoint()):
            SurveySystem::StageCentreM(Home,GetWorld())*100.+FallbackUp*SurveyTerrain::GroundRadius(FallbackUp,Home);
        const FVector Up=SurveySystem::LocalCm(Home,Pad,GetWorld()).GetSafeNormal();
        const FVector P=Pad+Up*220.;
        Heading=Tangent(Site?Site->GetActorForwardVector():Heading,Up);
        const FQuat Hull=FRotationMatrix::MakeFromZX(Up,Heading).ToQuat();
        Ship->Hardware.Restore(1.,0.,true,false);
        SetActorLocationAndRotation(P,Hull);
        Ship->SetActorLocationAndRotation(P,Hull);
        SystemFlight.PositionM=P*.01;
        SystemFlight.VelocityMS=FVector::ZeroVector;
        SystemFlight.CabinUp=PilotLog.HullUp=Up;
        Pitch=0.;
        UpdatePilotView(0.);
    }
    if(bCheckpointEnabled && !WriteCheckpoint()) return;
    Report(LogText(AtStation?TEXT("Recovery.ReturnedBerth"):TEXT("Recovery.ReturnedPad")).ToString());
}

bool ASurveyPawn::WriteCheckpoint()
{
    if(!bCheckpointEnabled || !bSurveyStarted || bFirstTick || !IsValid(Ship)) return false;
    auto* S=NewObject<USurveyJournal>();
    S->Version = USurveyJournal::CurrentVersion;
    S->EpochSeconds=USurveyScene::Time(GetWorld());
    S->PilotLog=PilotLog;
    S->PortFlight=PortDuty;
    S->PowerWatch=PowerWatch;
    S->PilotLog.PropellantKg=Ship->PropellantKg;
    S->PilotLog.Airframe=Ship->Airframe;
    S->Crew=Crew;
    S->Crew.JumpReturnSeconds=Ship->JumpReturnRemaining();
    S->PilotLog.GearExtension=Ship->Hardware.Gear;
    S->PilotLog.StairExtension=Ship->Hardware.Stair;
    S->PilotLog.bGearDown=Ship->Hardware.bGearDown;
    S->PilotLog.HullUp=Ship->GetActorUpVector();
    S->QuarryCommission = QuarryCommission;
    S->Investigations=Investigations;
    S->Station=Station;
    StoreWeather(S->Weather);
    S->bAtlasSubmitted=bAtlasSubmitted;
    S->bArchivistSpeaking=bArchivistSpeaking;
    if(Port)
    {
        S->bTrainRecorded=true; S->bTrainCityBound=Port->CityBound();
        S->TrainProgress=Port->TripProgress(); S->bPassenger=bRiding;
    }
    const FVector P=GetActorLocation();
    S->Pilot=FSurveyFix::At(P,BodyFrame,GetWorld());
    S->Vessel=FSurveyFix::At(ShipPosition(),bFlying || Station.Attached()?BodyFrame:SurveySystem::ReferenceAt(ShipPosition()*.01,GetWorld()),GetWorld());
    S->Planet=BodyFrame==ESurveyBody::DeepSpace ? TEXT("DeepSpace") : SurveyAtmosphere::GetPlanet(uint8(BodyFrame)).Name;
    S->SystemFlight=SystemFlight;
    if(!Station.Attached()) S->SystemFlight.PositionM=P*.01;
    S->Forward=Heading;S->ShipForward=Ship->GetActorForwardVector();S->Pitch=Pitch;
    S->Flying=bFlying;
    S->PilotLanded=!SystemFlight.InTransfer() && (bFlying?bGearContact:bRiding || SurfaceClearance()<=176.);
    if(S->Crew.JumpReturnSeconds>0.)S->PilotLanded=false;
    S->VesselLanded=!Station.Attached() && (!bFlying || S->PilotLanded);
    S->Marks=Marks;S->Destination=Destination;S->Generation=SaveGeneration+1;
    S->bLocateShip=bLocateShip;
    if(!S->WriteSlot(Profile+FString::FromInt(S->Generation%2)))
    {Report(TEXT("Save failed; previous checkpoint retained"));return false;}
#if !UE_BUILD_SHIPPING
    if(Camera && FParse::Param(FCommandLine::Get(),TEXT("CrewViewTrace")))
    {
        const FTransform Frame=bFlying?Ship->GetActorTransform():GetActorTransform();
        const FVector LocalEye=Frame.InverseTransformPositionNoScale(Camera->GetComponentLocation());
        const FVector LocalView=Frame.InverseTransformVectorNoScale(Camera->GetForwardVector());
        UE_LOG(LogTemp,Display,TEXT("CrewView generation=%d chase=%d looking=%d yaw=%.2f pitch=%.2f eye=(%.2f,%.2f,%.2f) direction=(%.4f,%.4f,%.4f)"),
            S->Generation,bFlying?bLocalChase:Crew.bShoulder,bLookingAround,FreeLook.X,FreeLook.Y,
            LocalEye.X,LocalEye.Y,LocalEye.Z,LocalView.X,LocalView.Y,LocalView.Z);
    }
#endif
    SaveGeneration=S->Generation;NextSave=GetWorld()->GetTimeSeconds()+30.;return true;
}
bool ASurveyPawn::SaveAndQuit()
{
    if(!WriteCheckpoint()) return false;
    if(auto* PC=Cast<APlayerController>(GetController())) PC->ConsoleCommand(TEXT("quit"));
    return true;
}
bool ASurveyPawn::ContinueCheckpoint()
{
    if(!bCheckpointEnabled) return false;
    bool bDamaged=false;
    return RestoreCheckpoint(USurveyJournal::ReadNewest(Profile,bDamaged));
}

bool ASurveyPawn::RestoreCheckpoint(USurveyJournal* Best)
{
    if(!Best) return false;
    Best->MigrateOrbitalCoordinates();
    PortDuty=Best->Version>=14?Best->PortFlight:FPortFlightLog{};
    if(Best->Version<18)PortDuty.SupplyLegacyTanks();
    if(Best->Version<21)PortDuty.MigrateAirCover();
    PowerWatch=Best->Version>=17?Best->PowerWatch:FStationPowerWatch{};
    bDutyView=false;
    GetWorld()->GetSubsystem<USurveyScene>()->Seconds=Best->EpochSeconds;
    NextWeatherDisplay=0.;
    ResetLocalView();
    Ship->StopFlightBody();
    Ship->EndDeckWalk();
    Ship->StopWalking();
    TrainStep=-1.;
    bCameraAtEyes=bGroundWarning=false;
    Crew=Best->Version>=10?Best->Crew:FSurveyCrewLog{};
    if(Best->Flying) {Crew.Place=ECrewPlace::Pilot; Crew.Seat=1.; Crew.Hatch=0.;}
    Ship->SetHatch(Crew.Hatch);
    bOperatingHatch=Crew.Hatch>0. && Crew.Hatch<1.;
    HatchApproach=bOperatingHatch?.18:0.;
    DeckVelocity=FVector2D::ZeroVector;
    AcquireTime=ScanUntil=0.;
    PilotLog=Best->Version>=8 ? Best->PilotLog : FSurveyPilotLog{};
    Ship->PropellantKg=PilotLog.PropellantKg;
    Ship->Airframe=PilotLog.Airframe;
    bRiding=false;bFlying=Best->Flying;JumpSpeed=0.;VerticalSpeed=0.;
    Ship->SetPilotAboard(bFlying);
    SystemFlight=Best->Version>=3 ? Best->SystemFlight : FSurveySystemFlight{};
    Station=Best->Version>=6 ? Best->Station : FStationVisit{};
    if(Station.Access==EStationAccess::Berthed && Crew.Place==ECrewPlace::Gangway && !bFlying)
        Crew.DeckFeet=Best->Version<11?BerthGangway::RestoreLegacyFeet(Crew.DeckFeet):BerthGangway::Settle(Crew.DeckFeet);
    RestoreWeather(Best->Version>=7 ? Best->Weather : FWeatherLog{});
    bAtlasSubmitted=Best->Version>=7 && Best->bAtlasSubmitted;
    bArchivistSpeaking=Best->Version>=7 && Best->bArchivistSpeaking;
    if (Station.Attached())
    {
        ApplyReference(ESurveyBody::Meridian);
        ApplyStationPose();
        if(StationActor) StationActor->PositionFor(Station,SystemFlight.PositionM,true);
    }
    else if (SystemFlight.InTransfer())
    {
        ApplyReference(SurveyEphemeris::ReferenceAt(SystemFlight.InertialM,Best->EpochSeconds));
        ProjectInertialState();
        Heading=Best->Forward.GetSafeNormal();
        if (Heading.IsNearlyZero()) Heading=FVector::YAxisVector;
        Pitch=0.;
        ApplyTransferPose();
    }
    else
    {
        ApplyReference(Best->Pilot.Body);
        const FSurveyFix& VesselFix=bFlying?Best->Pilot:Best->Vessel;
        const bool SavedAttitude=PilotLog.HullUp.IsUnit(.001) && Best->ShipForward.IsUnit(.001) &&
            FMath::Abs(PilotLog.HullUp.Dot(Best->ShipForward))<.015;
        const bool TiltedLanding=SavedAttitude && VesselFix.Direction.Dot(PilotLog.HullUp)<.999;
        const bool Settle=(bFlying?Best->PilotLanded:Best->VesselLanded) && !TiltedLanding;
        const FVector V=RestoreFix(GetWorld(),VesselFix,Settle,true,Ship);
        const FVector ShipUp=SurveySystem::LocalCm(VesselFix.Body,V,GetWorld()).GetSafeNormal();
        const FQuat RestoredHull=SavedAttitude?FRotationMatrix::MakeFromXZ(Best->ShipForward,PilotLog.HullUp).ToQuat():
            FRotationMatrix::MakeFromZX(ShipUp,Tangent(Best->ShipForward,ShipUp)).ToQuat();
        Ship->SetActorLocationAndRotation(V,RestoredHull);
        if(!bFlying) Ship->SurveyBoardingFooting();
        const bool OnDeck=!bFlying && (Crew.Place==ECrewPlace::Cabin || Crew.Place==ECrewPlace::Stairs || Crew.Place==ECrewPlace::Gangway);
        const FVector P=bFlying?V:OnDeck?Best->Pilot.Resolve(GetWorld())+(V-VesselFix.Resolve(GetWorld())):
            RestoreFix(GetWorld(),Best->Pilot,Best->PilotLanded,false);
        const FVector Up=SurveySystem::LocalCm(BodyFrame,P,GetWorld()).GetSafeNormal();
        const FVector ViewUp=Crew.Place==ECrewPlace::Stairs?
            CrewStairs::StairUp(Crew.Stair,Ship->BoardingExtension,Up,RestoredHull.GetUpVector()):OnDeck?RestoredHull.GetUpVector():Up;
        Heading=Tangent(Best->Forward,ViewUp); Pitch=FMath::Clamp(Best->Pitch,-85.,85.);
        SetActorLocationAndRotation(P,FRotationMatrix::MakeFromZX(ViewUp,Heading).Rotator());
        Camera->SetRelativeRotation(FRotator(Pitch,0.,0.));
        if(bFlying)
        {
            const FQuat Level=FRotationMatrix::MakeFromZX(Up,Heading).ToQuat();
            if(SystemFlight.bViewingCityApproach)
            {
                Pitch=0.;
                PilotLog.Spin=FVector::ZeroVector;
            }
            const FQuat Hull=!SystemFlight.bViewingCityApproach && PilotLog.HullUp.IsUnit(.001) ?
                FRotationMatrix::MakeFromXZ(Best->ShipForward,PilotLog.HullUp).ToQuat() : Level;
            SetActorRotation(Hull);
            Ship->SetActorRotation(Hull);
            bGearContact=Best->PilotLanded;
            UpdatePilotView(0.);
        }
        SystemFlight.PositionM=P*.01;
        SystemFlight.CabinUp=Up;
    }
    const bool InSpace=Station.Attached() || SystemFlight.InTransfer();
    const bool Parked=!InSpace && (!bFlying || Best->PilotLanded);
    Ship->Hardware.Restore(Best->Version>=9?PilotLog.GearExtension:double(Parked),
        Best->Version>=9?PilotLog.StairExtension:double(Parked && !bFlying),
        Best->Version>=9?PilotLog.bGearDown:Parked,InSpace);
    Marks=Best->Marks;Destination=Best->Destination;SaveGeneration=Best->Generation;
    bLocateShip=!bFlying && Best->bLocateShip;
    QuarryCommission = Best->RestoreCommission();
    Investigations=Best->Version>=5 ? Best->Investigations : TArray<FFieldInvestigation>{};
    const bool InvalidApproach=!ArchiveUnlocked() && Station.Access==EStationAccess::Approach && !Station.bDeparting;
    if(!ArchiveUnlocked() && (PilotLog.Assignment==4 || Station.bCourse))
    {
        PilotLog.Assignment=0;
        Station.bCourse=false;
        SystemFlight.bCoursePlotted=false;
        SystemFlight.CourseMark=INDEX_NONE;
        if(SystemFlight.Drive==ESurveyDrive::Cruise) SystemFlight.Drive=ESurveyDrive::Braking;
    }
    if(Port && Best->bTrainRecorded)
    {
        Port->RestoreService(Best->bTrainCityBound,Best->Version<13?ASurveyPort::RestoreLegacyTime(Best->TrainProgress):Best->TrainProgress);
        bRiding=Best->bPassenger && (Best->Version>=10 || Port->IsMoving());
        if(Best->bPassenger)
        {
            if(Best->Version<10) Crew.DeckFeet=FVector(260.,0.,129.);
            SetActorLocation(bRiding?Port->CarFrame().TransformPosition(Crew.DeckFeet+FVector(0.,0.,175.)):
                Port->StationExit(Port->CityBound()));
        }
    }
    else if(Port && !bFlying && BodyFrame==ESurveyBody::Meridian && !Station.Attached() &&
        FVector::DistSquared(GetActorLocation(),Port->StationExit(true))<FMath::Square(18000.))
        Port->RestoreService(true,1.);
    if(!bFlying && !bRiding && !Station.Attached() && Crew.Place==ECrewPlace::Ground && !Best->PilotLanded)
        Ship->ResumeJumpReturn(Crew.JumpReturnSeconds);
    RefreshFieldMarkers();
    AdvanceFiledAssignment();
    if(InvalidApproach) { RecoverToShip(); return true; }
    if (bArchivistSpeaking) OpenAtlasReceipt(true);
    Report(TEXT("Checkpoint restored"));return true;
}
