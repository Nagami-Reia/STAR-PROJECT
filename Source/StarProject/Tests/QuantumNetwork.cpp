#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "SurveyFlightFixture.h"
#include "../SurveyFreight.h"
#include "../SurveyOrbitalStation.h"
#include "../MeridianCommsArray.h"
#include "../SurveyPort.h"
#include "../SurveySettlement.h"
#include "../SurveyTerrain.h"
#include "Engine/GameViewportClient.h"
#include "Engine/TargetPoint.h"
#include "Components/WidgetComponent.h"
#include "EngineUtils.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonSerializer.h"
#include "UnrealClient.h"
#include <cmath>

namespace
{
// Export the planet's registered targets at a common epoch, independent of the camera or current save.
bool ExportMeridianBeacons(const TArray<FQuantumBeacon>& Beacons,const ASurveyOrbitSystem& System,
    const ASurveyOrbitalStation& Station,const TMap<int,TObjectPtr<AMeridianCommsArray>>& Arrays,const FString& Path)
{
    TArray<TSharedPtr<FJsonValue>> Rows;
    for(const auto& B:Beacons){
        FVector Point=B.Position;
        FString Kind=TEXT("site"),OrbitId;
        if(B.Orbit!=INDEX_NONE){
            const auto& O=System.Orbits()[B.Orbit];
            if(B.Orbit==System.Meridian()){
                Kind=TEXT("arrival");Point=System.PrimaryFix(B.Orbit,0.);
            }else if(O.Primary==System.Meridian()){
                OrbitId=O.Id;
                if(auto* A=Arrays.FindRef(B.Orbit).Get()){Kind=TEXT("station");Point=A->FrameAt(0.).GetLocation();}
                else{Kind=TEXT("om");Point=System.Position(B.Orbit,0.);}
            }else continue;
        }else if(B.Id==ASurveyPawn::StationBeacon){Kind=TEXT("station");Point=Station.FrameAtPhase(0.).GetLocation();}
        else if(B.Id==ASurveyPawn::CityBeacon)Kind=TEXT("city");
        else if(B.Source.StartsWith(TEXT("Freight/")))Kind=TEXT("freight");
        else if(B.Source.StartsWith(TEXT("Survey/")))Kind=TEXT("survey");
        const double XY=std::hypot(Point.X,Point.Y),Radius=Point.Size();
        if(Point.ContainsNaN()||Radius<=0.)return false;
        const auto Row=MakeShared<FJsonObject>();
        Row->SetStringField(TEXT("id"),B.Source);Row->SetStringField(TEXT("name"),B.Label);Row->SetStringField(TEXT("kind"),Kind);
        if(!OrbitId.IsEmpty())Row->SetStringField(TEXT("orbitId"),OrbitId);
        Row->SetNumberField(TEXT("lat"),FMath::RoundToDouble(FMath::RadiansToDegrees(std::atan2(Point.Z,XY))*1.e8)/1.e8);
        const double Lon=XY>Radius*1.e-12?FMath::RadiansToDegrees(std::atan2(Point.Y,Point.X)):0.;
        Row->SetNumberField(TEXT("lon"),FMath::RoundToDouble(Lon*1.e8)/1.e8);
        Row->SetNumberField(TEXT("altKm"),FMath::RoundToDouble((Radius-SurveyTerrain::MeanRadius)*10.)/1.e6);
        Rows.Add(MakeShared<FJsonValueObject>(Row));
    }
    FString Json;
    return FJsonSerializer::Serialize(Rows,TJsonWriterFactory<>::Create(&Json)) &&
        FFileHelper::SaveStringToFile(Json,*Path,FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
}

void CheckEditorBeacons(FAutomationTestBase& Test,const TArray<FQuantumBeacon>& Beacons)
{
    TMap<FString,FVector> Fixed;
    FString ExportPath;
    const bool Export=FParse::Value(FCommandLine::Get(),TEXT("AtlasBeaconExport="),ExportPath);
    FString Csv=TEXT("id,lat,lon,altKm\n");
    for(const auto& B:Beacons){
        if(B.Orbit!=INDEX_NONE)continue;
        Fixed.Add(B.Source,B.Position);
        if(Export){
            const double Lat=std::atan2(B.Position.Z,std::hypot(B.Position.X,B.Position.Y));
            const double Lon=std::atan2(B.Position.Y,B.Position.X);
            Csv+=FString::Printf(TEXT("%s,%.8f,%.8f,%.6f\n"),*B.Source,FMath::RadiansToDegrees(Lat),FMath::RadiansToDegrees(Lon),
                (B.Position.Size()-SurveyTerrain::MeanRadius)*1.e-5);
        }
    }
    if(Export)Test.TestTrue(TEXT("Export live fixed beacon positions"),FFileHelper::SaveStringToFile(Csv,*ExportPath,FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM));

    FString Html;
    if(!Test.TestTrue(TEXT("Open the offline editor"),FFileHelper::LoadFileToString(Html,
        *(FPaths::ProjectDir()/TEXT("StarChart/orbit editor/index.html")))))return;
    const FString Tag=TEXT("<script id=\"meridian-beacons\" type=\"application/json\">");
    const int32 Open=Html.Find(Tag);
    const int32 End=Html.Find(TEXT("</script>"),ESearchCase::IgnoreCase,ESearchDir::FromStart,Open+Tag.Len());
    TArray<TSharedPtr<FJsonValue>> Rows;
    if(!Test.TestTrue(TEXT("Read the editor's Meridian beacon catalog"),Open!=INDEX_NONE && End>Open+Tag.Len() &&
        FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Html.Mid(Open+Tag.Len(),End-Open-Tag.Len())),Rows)))return;
    double WorstCm=0.;
    FString WorstId;
    for(const auto& Value:Rows){
        const TSharedPtr<FJsonObject>* Row=nullptr;
        FString Id;FVector Live;double Lat,Lon,Alt;
        if(!Value->TryGetObject(Row) || !(*Row)->TryGetStringField(TEXT("id"),Id) || !Fixed.RemoveAndCopyValue(Id,Live) ||
           !(*Row)->TryGetNumberField(TEXT("lat"),Lat) || !(*Row)->TryGetNumberField(TEXT("lon"),Lon) ||
           !(*Row)->TryGetNumberField(TEXT("altKm"),Alt)){
            Test.AddError(TEXT("Invalid, unknown or duplicate atlas beacon: ")+Id);return;
        }
        const double Phi=FMath::DegreesToRadians(Lat),Lambda=FMath::DegreesToRadians(Lon);
        const double Radius=SurveyTerrain::MeanRadius+Alt*1.e5;
        const FVector Editor=Radius*FVector(std::cos(Phi)*std::cos(Lambda),std::cos(Phi)*std::sin(Lambda),std::sin(Phi));
        const double ErrorCm=FVector::Dist(Editor,Live);
        if(ErrorCm>WorstCm){WorstCm=ErrorCm;WorstId=Id;}
    }
    Test.TestTrue(TEXT("Offline editor covers every fixed runtime beacon"),Fixed.IsEmpty());
    Test.AddInfo(FString::Printf(TEXT("%d fixed atlas beacons, maximum position error %.3f cm at %s"),Rows.Num(),WorstCm,*WorstId));
    // The published table uses cooked Win64 berths. The editor's procedural berths
    // differ by up to 1.13 cm at Meridian's 1,500 km radius.
    const double ToleranceCm=FPlatformProperties::RequiresCookedData()?1.:2.;
    Test.TestTrue(FString::Printf(TEXT("Offline atlas agrees with live beacons within %.0f cm"),ToleranceCm),WorstCm<ToleranceCm);
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FQuantumAlignmentTest,"StarProject.Flight.QuantumDepartureAlignment",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FQuantumAlignmentTest::RunTest(const FString&)
{
    const FQuat Hull=FRotator(73.,-124.,146.).Quaternion();
    const auto Turn=SurveyFlight::FQuantumAlignment::Plan(Hull,-Hull.GetForwardVector());
    TestTrue(TEXT("An inverted ship starts its about-face in its actual pose"),Turn.Attitude(0.).Equals(Hull,1.e-9));
    TestTrue(TEXT("Halfway through the turn the nose faces local starboard"),
        Turn.Attitude(Turn.Duration*.5).GetForwardVector().Equals(Hull.GetRightVector(),1.e-8));
    TestTrue(TEXT("An about-face ends looking aft"),Turn.Attitude(Turn.Duration).GetForwardVector().Equals(-Hull.GetForwardVector(),1.e-8));
    for(int Hz:{30,60,144})
    {
        double Peak=0.;
        FQuat Previous=Hull;
        for(double Time=0.;Time<Turn.Duration;Time+=1./Hz)
        {
            const FQuat Frame=Turn.Attitude(Time+1./Hz);
            Peak=FMath::Max(Peak,FMath::RadiansToDegrees(Previous.AngularDistance(Frame))*Hz);
            TestTrue(TEXT("Turning around keeps the rolled ship's own up axis"),Frame.GetUpVector().Equals(Hull.GetUpVector(),1.e-8));
            Previous=Frame;
        }
        TestTrue(TEXT("The about-face respects the angular rate limit at every frame rate"),Peak>74. && Peak<=75.001);
    }
    const auto Straight=SurveyFlight::FQuantumAlignment::Plan(Hull,Hull.GetForwardVector());
    TestTrue(TEXT("An aligned ship can depart immediately"),Straight.Duration<1.e-6 && Straight.Attitude(0.).Equals(Hull,1.e-9));
    AddInfo(FString::Printf(TEXT("Rolled 180 degree turn completed in %.2f s; bounded at 30, 60 and 144 Hz"),Turn.Duration));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FQuantumNetworkTest,"StarProject.Flight.QuantumBeaconNetwork",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FQuantumNetworkTest::RunTest(const FString&)
{
    auto* W=GEngine->GameViewport?GEngine->GameViewport->GetWorld():nullptr;
    auto* PC=W?W->GetFirstPlayerController():nullptr;
    auto* P=PC?Cast<ASurveyPawn>(PC->GetPawn()):nullptr;
    if(!TestNotNull(TEXT("Pilot"),P) || !TestNotNull(TEXT("Network"),P->Freight.Get())) return false;
    TMap<FString,FVector> Sites;
    for(const auto& S:P->Freight->Sites()) Sites.Add(TEXT("Freight/")+S.Code,S.Pad());
    const auto Config=FFreightSettings::Read();
    TestEqual(TEXT("Every configured freight facility exists"),Sites.Num(),Config.Hubs+Config.Medium+Config.Small);
    Sites.Add(TEXT("Quantum/City"),P->Port->StationExit(true));
    Sites.Add(TEXT("Quantum/Spaceport"),P->Port->PadPosition(0));
    Sites.Add(TEXT("Quantum/Station"),P->OrbitalStation->GetActorLocation());
    for(int I=0;P->OrbitSystem&&I<P->OrbitSystem->Orbits().Num();++I){
        const auto& O=P->OrbitSystem->Orbits()[I];
        if(O.Kind==EAtlasBody::Planet)Sites.Add(TEXT("Planet/")+O.Id,P->OrbitSystem->PrimaryFix(I,P->OrbitSystem->Seconds()));
        else if(auto* A=P->ArrayActors.FindRef(I).Get())
            Sites.Add(A==P->CommsArray?FString(AMeridianCommsArray::BeaconSource):TEXT("Orbit/")+O.Id,A->GetActorLocation());
        else if(O.Kind==EAtlasBody::OrbitMark)Sites.Add(TEXT("Orbit/")+O.Id,P->OrbitSystem->Position(I,P->OrbitSystem->Seconds()));
    }
    for(TActorIterator<ASurveySettlement> It(W);It;++It)
        Sites.Add(It->IsQuarry()?TEXT("Quantum/Quarry04"):TEXT("Quantum/Exchange"),It->ServicePoint());
    for(TActorIterator<ATargetPoint> It(W);It;++It) Sites.Add(TEXT("Survey/")+It->GetName(),It->GetActorLocation());
    TestEqual(TEXT("One beacon per map location"),P->QuantumBeacons.Num(),Sites.Num());
    TSet<int> Ids;
    for(const auto& B:P->QuantumBeacons)
    {
        const auto* Actual=Sites.Find(B.Source);
        TestTrue(TEXT("Matches surveyed world position: ")+B.Label,Actual && Actual->Equals(P->BeaconPosition(B.Id),.01));
        Sites.Remove(B.Source); Ids.Add(B.Id);
    }
    TestTrue(TEXT("No missing fixes or duplicate identities"),Sites.IsEmpty() && Ids.Num()==P->QuantumBeacons.Num());
    FString CatalogPath;
    if(FParse::Value(FCommandLine::Get(),TEXT("MeridianBeaconExport="),CatalogPath))
        TestTrue(TEXT("Export registered Meridian targets at epoch zero"),P->OrbitSystem && P->OrbitalStation &&
            ExportMeridianBeacons(P->QuantumBeacons,*P->OrbitSystem,*P->OrbitalStation,P->ArrayActors,CatalogPath));
    CheckEditorBeacons(*this,P->QuantumBeacons);
    const auto OldMarks=P->Marks;
    const int OldDestination=P->Destination;
    P->ResetDeveloperPosition(); FSurveyFlightFixture::AtSeat(P);
    PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::F,IE_Pressed,1.f));
    auto After=[](float Sec,TFunction<void()> Fn){
        FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FDelayedFunctionLatentCommand>(MoveTemp(Fn),Sec));
    };
    After(.2f,[=,this]{
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::F,IE_Released,0.f));
        TestTrue(TEXT("Real seat interaction enabled flight"),P->IsFlying());
    });
    auto Aim=[P](FVector Eye,FVector Fix,double Roll=0.){
        const FQuat Q=FRotationMatrix::MakeFromX(Fix-Eye).ToQuat()*FQuat(FVector::ForwardVector,Roll);
        const FVector Origin=Eye-Q.RotateVector(SurveyVessel::SeatEye);
        P->SetActorLocationAndRotation(Origin,Q); P->Ship->SetActorLocationAndRotation(Origin,Q);
    };
    auto Prepare=[P]{
        P->StopQuantum(); P->Destination=0;
        P->TickQuantum(false,false,0,.1f);
        for(int I=0;I<11;++I) P->TickQuantum(true,false,0,.1f);
        P->TickQuantum(false,false,0,.1f);
    };
    int PairCount=0, Curves=0;
    double Shortest=DBL_MAX,Longest=0.,WorstKink=0.,MinimumGround=DBL_MAX,WorstSpeedError=0.;
    const auto Local=P->QuantumBeacons.FilterByPredicate([](const auto& B){return !B.Source.StartsWith(TEXT("Planet/"));});
    for(const auto& Origin:Local)
        for(const auto& Destination:Local)
        {
            if(Origin.Id==Destination.Id) continue;
            const FVector Start=Origin.Position+Origin.Position.GetSafeNormal()*40.e5;
            const FVector Target=P->BeaconPosition(Destination.Id);
            if(FVector::Dist(Start,Target)<P->QuantumMinRangeKm*1.e5) continue;
            const auto Route=P->PlanQuantumRoute(Start,Target);
            ++PairCount;Curves+=Route.Angle>0.;
            Shortest=FMath::Min(Shortest,Route.Duration);Longest=FMath::Max(Longest,Route.Duration);
            TestTrue(TEXT("Route ends on the destination release sphere"),FMath::IsNearlyEqual(FVector::Dist(Route.End,Target),15.e5,.01));
            FVector Last=Route.Direction(0.);
            FVector PreviousPoint=Start;
            const double ExpectedStep=Route.LengthCm()/240.;
            for(int I=0;I<=240;++I)
            {
                const double Fraction=double(I)/240.;
                const FVector Point=Route.Position(Fraction),Direction=Route.Direction(Fraction);
                if(I>0)
                    WorstSpeedError=FMath::Max(WorstSpeedError,FMath::Abs(FVector::Dist(PreviousPoint,Point)/ExpectedStep-1.));
                PreviousPoint=Point;
                MinimumGround=FMath::Min(MinimumGround,Point.Size()-SurveyTerrain::GroundRadius(Point));
                WorstKink=FMath::Max(WorstKink,FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Last.Dot(Direction),-1.,1.))));
                Last=Direction;
            }
        }
    AddInfo(FString::Printf(TEXT("%d facility pairs (%d curved), %.2f to %.2f s, largest sampled tangent change %.3f deg, minimum AGL %.2f km"),
        PairCount,Curves,Shortest,Longest,WorstKink,MinimumGround/1.e5));
    TestTrue(TEXT("Every eligible facility pair stays clear and within the travel window"),
        PairCount>0 && Curves>0 && Shortest>=10. && Longest<=15. && MinimumGround>160. && WorstKink<4.);
    AddInfo(FString::Printf(TEXT("Largest deviation from cruise speed across all 240 intervals per route: %.3f%%"),WorstSpeedError*100.));
    TestTrue(TEXT("Straight and curved routes cover equal distances in equal times"),WorstSpeedError<.005);
    auto Completed=MakeShared<int>(0);
    // Each run advances the same drive, input gates, collision sweeps and arrival
    // code as the pawn tick. Fixed input intervals avoid a 20-minute real-time wait.
    for(const auto& B:Local)
    {
        After(0.f,[=,this]{
            const FVector Fix=P->BeaconPosition(B.Id),Up=Fix.GetSafeNormal();
            for(const double Km:{21.5,40.})
            {
                Aim(Fix+Up*Km*1.e5,Fix,1.19);
                Prepare();
                TArray<QuantumSight::FMarker> Markers;
                P->QuantumMarkers(Markers);
                const auto* Mark=Markers.FindByPredicate([&](const auto& M){return M.Id==B.Id;});
                const bool Available=Km>25.;
                TestTrue(B.Label+TEXT(" / projected on correct bearing and colour"),
                    Mark && Mark->Anchor.Equals(QuantumSight::Centre,.04) && Mark->Available==Available);
                TestEqual(B.Label+TEXT(" / closest true sight"),P->AimedBeacon,B.Id);
                if(!Available)
                {
                    for(int I=0;I<82;++I) P->TickQuantum(false,true,0,.1f);
                    TestTrue(B.Label+TEXT(" / nearby jump inhibited"),P->CalibrationFraction()==0. && P->QuantumPhase()==EQuantumPhase::Calibrating);
                    continue;
                }
                for(int I=0;I<61;++I) P->TickQuantum(false,true,0,.1f);
                TestTrue(B.Label+TEXT(" / calibration requires a fresh launch press"),P->QuantumPhase()==EQuantumPhase::Ready);
                P->TickQuantum(false,false,0,.1f);
                for(int I=0;I<11;++I) P->TickQuantum(false,true,0,.1f);
                for(int I=0;I<80 && P->QuantumPhase()==EQuantumPhase::Aligning;++I)
                {
                    if(auto* Array=P->ArrayActors.FindRef(B.Orbit).Get())Array->Tick(.05f);
                    P->TickQuantum(false,false,0,.05f);
                }
                TestTrue(B.Label+TEXT(" / launch"),P->QuantumPhase()==EQuantumPhase::Travelling && P->DriveTarget==B.Id);
                double Transit=P->DriveTime;
                for(int I=0;I<300 && P->QuantumPhase()==EQuantumPhase::Travelling;++I)
                {
                    const float Step=I%2 ? .16f : .04f;
                    Transit+=Step;
                    if(auto* Array=P->ArrayActors.FindRef(B.Orbit).Get())Array->Tick(Step);
                    P->TickQuantum(false,false,0,Step);
                }
                TestTrue(B.Label+TEXT(" / native drive releases in 10-15 seconds"),Transit>=10. && Transit<=15.);
                const FVector ArrivalFix=P->BeaconPosition(B.Id);
                if(P->ArrayActors.Contains(B.Orbit))
                {
                    TestTrue(TEXT("Array moved during quantum intercept"),FVector::Distance(Fix,ArrivalFix)>1.e5);
                    TestTrue(TEXT("Navigation book follows the arriving array"),P->TargetPosition().Equals(ArrivalFix,.01));
                    AddInfo(FString::Printf(TEXT("Q3 translated %.3f km during transit; release %.4f km from the antenna"),
                        FVector::Distance(Fix,ArrivalFix)*1.e-5,FVector::Dist(P->ShipPosition(),ArrivalFix)*1.e-5));
                }
                const bool Reached=P->QuantumPhase()==EQuantumPhase::Idle && P->LastArrival==B.Id &&
                    FMath::IsNearlyEqual(FVector::Dist(P->ShipPosition(),ArrivalFix)*1.e-5,15.,.01) && P->PlottedBeacon()==B.Id;
                TestTrue(B.Label+TEXT(" / arrived at matching facility"),Reached);
                TestTrue(B.Label+TEXT(" / hull and instruments stop on the release frame"),
                    P->HullVelocity.IsZero() && P->RollRate==0. && P->FlightSpeedMS==0. && P->VerticalSpeed==0.);
                if(Reached) ++*Completed;
            }
        });
    }
    After(.05f,[=,this]{
        TestEqual(TEXT("All local destinations calibrated, launched and arrived"),*Completed,Local.Num());
        // Sight directly along the line shared by two close real-world facilities.
        const FVector City=P->BeaconPosition(P->CityBeacon), Exchange=P->Exchange->ServicePoint();
        const FVector Eye=City+(City-Exchange).GetSafeNormal()*800.e5;
        Aim(Eye,Exchange);Prepare();
        TSet<int> CycleIds;
        const int First=P->AimedBeacon;
        for(int I=0;I<P->QuantumBeacons.Num();++I)
        {
            CycleIds.Add(P->AimedBeacon);
            for(int J=0;J<15;++J) P->TickQuantum(false,false,0,.1f);
            P->TickQuantum(false,true,1,.1f);
            TestTrue(TEXT("Cycling starts a fresh calibration and launch hold"),P->CalibrationTime<=.101 && P->HoldLaunch==0.);
            if(P->AimedBeacon==First) break;
        }
        const auto* ExchangeBeacon=P->QuantumBeacons.FindByPredicate([](const auto& B){return B.Source==TEXT("Quantum/Exchange");});
        TestTrue(TEXT("Both coincident locations can be individually selected"),ExchangeBeacon && CycleIds.Contains(P->CityBeacon) && CycleIds.Contains(ExchangeBeacon->Id));
        TArray<QuantumSight::FMarker> Markers;
        P->QuantumMarkers(Markers);
        bool Separated=true;
        for(int I=0;I<Markers.Num();++I) for(int J=0;J<I;++J)
            Separated &= FVector2D::Distance(Markers[I].Centre,Markers[J].Centre)>=Markers[I].Radius+Markers[J].Radius;
        TestTrue(TEXT("Crowded visible symbols have separate outlines"),Separated);
        AddInfo(FString::Printf(TEXT("Aligned group %d, visible distinct markers %d"),CycleIds.Num(),Markers.Num()));
    });
    After(.05f,[=,this]{
        const FVector City=P->BeaconPosition(P->CityBeacon);
        const FVector Eye=City+City.GetSafeNormal()*14.e5;
        const FQuantumBeacon* Remote=nullptr;
        for(const auto& B:P->QuantumBeacons)
            if(B.Source.StartsWith(TEXT("Freight/")) && (!Remote ||
                FVector::DistSquared(B.Position,Eye)>FVector::DistSquared(Remote->Position,Eye))) Remote=&B;
        if(!TestNotNull(TEXT("Far hemisphere freight station"),Remote)) return;
        auto Engage=[&]{
            Aim(Eye,Remote->Position,1.19);Prepare();
            for(int I=0;I<61;++I) P->TickQuantum(false,false,0,.1f);
            P->HullVelocity=P->Ship->GetActorRightVector()*25000.;
            P->RollRate=40.;P->MouseBank=8.;
            const FQuat Start=P->Ship->GetActorQuat();
            for(int I=0;I<10;++I) P->TickQuantum(false,true,0,.1f);
            TestTrue(TEXT("Launch begins the turn from the pilot's current attitude"),
                P->QuantumPhase()==EQuantumPhase::Aligning && P->Ship->GetActorQuat().Equals(Start,1.e-8));
            TestTrue(TEXT("The alignment takes over manual cruise and roll"),
                P->HullVelocity.IsZero() && P->RollRate==0. && P->MouseBank==0. && P->FlightSpeedMS==0.);
            TestEqual(TEXT("Free aim acquires the distant region without a plotted route"),P->DriveTarget,Remote->Id);
        };
        Engage();
        const FQuat Start=P->Ship->GetActorQuat();
        FQuat Last=Start;
        for(int I=0;I<61 && P->QuantumPhase()==EQuantumPhase::Aligning;++I)
        {
            P->TickQuantum(true,false,1,1.f/60.f);
            const FQuat Now=P->Ship->GetActorQuat();
            TestTrue(TEXT("Hull and cockpit turn together in place at a bounded rate"),
                P->GetActorQuat().Equals(Now,1.e-8) && P->ShipPosition().Equals(P->DriveRoute.Start,.01) &&
                FMath::RadiansToDegrees(Last.AngularDistance(Now))<=75./60.+.001);
            Last=Now;
        }
        TestTrue(TEXT("B cancels mid-turn at the current attitude and position"),P->QuantumPhase()==EQuantumPhase::Idle &&
            Start.AngularDistance(Last)>.1 && P->ShipPosition().Equals(P->DriveRoute.Start,.01) && P->FlightSpeedMS==0.);
        Engage();
    });
    After(.5f,[=,this]{
        if(!TestTrue(TEXT("The pilot sees the departure turn before translation"),P->QuantumPhase()==EQuantumPhase::Aligning)) return;
        TestTrue(TEXT("A released launch button leaves the drive turning in place"),P->DriveTime>0. &&
            P->ShipPosition().Equals(P->DriveRoute.Start,.01) && P->GetActorQuat().Equals(P->DriveAlignment.Attitude(P->DriveTime),1.e-8));
        FScreenshotRequest::RequestScreenshot(TEXT("QuantumDepartureAlignment.png"),false,false);
    });
    After(.15f,[=,this]{
        const auto* Remote=P->FindQuantumBeacon(P->DriveTarget);
        if(!TestNotNull(TEXT("Departure target remains locked"),Remote)) return;
        const double TurnSeconds=P->DriveAlignment.Duration;
        const double Degrees=FMath::RadiansToDegrees(P->DriveAlignment.Attitude(0.).AngularDistance(P->DriveAlignment.Attitude(TurnSeconds)));
        FQuat Last=P->Ship->GetActorQuat();
        for(int I=0;I<300 && P->QuantumPhase()==EQuantumPhase::Aligning;++I)
        {
            P->TickQuantum(false,false,1,1.f/60.f);
            const FQuat Now=P->Ship->GetActorQuat();
            TestTrue(TEXT("Completing alignment and entering cruise is continuous"),FMath::RadiansToDegrees(Last.AngularDistance(Now))<=75./60.+.001);
            Last=Now;
        }
        TestTrue(TEXT("The first travel frame faces the curve and advances only its share of the frame"),
            P->QuantumPhase()==EQuantumPhase::Travelling && P->DriveTime<=1./60.+1.e-6 &&
            P->Ship->GetActorForwardVector().Equals(P->DriveRoute.Direction(P->DriveTime/P->DriveRoute.Duration),1.e-6) &&
            P->ShipPosition().Equals(P->DriveRoute.Position(P->DriveTime/P->DriveRoute.Duration),.01));
        AddInfo(FString::Printf(TEXT("Actual curved departure turned %.2f degrees in %.2f s before cruise"),Degrees,TurnSeconds));
        double MinClearance=DBL_MAX;
        int Steps=0;
        while(P->QuantumPhase()==EQuantumPhase::Travelling && Steps++<4000)
        {
            P->TickQuantum(false,false,1,.1f);
            MinClearance=FMath::Min(MinClearance,P->ShipPosition().Size()-SurveyTerrain::GroundRadius(P->ShipPosition()));
        }
        TestTrue(TEXT("Planet-spanning journey clears terrain and retains launch target"),
            P->LastArrival==Remote->Id && P->PlottedBeacon()==Remote->Id && MinClearance>0. &&
            FMath::IsNearlyEqual(FVector::Distance(P->ShipPosition(),Remote->Position)*1.e-5,15.,.01));
        AddInfo(FString::Printf(TEXT("Far route to %s from %.1f km, %d steps, minimum terrain clearance %.1f km"),
            *Remote->Label,FVector::Distance(P->DriveRoute.Start,Remote->Position)*1.e-5,Steps,MinClearance*1.e-5));
    });
    const auto Sample=P->QuantumBeacons.FindByPredicate([](const auto& B){return B.Source.StartsWith(TEXT("Freight/"));});
    if(Sample)
    {
        TArray<FQuantumBeacon> Examples{*Sample,*P->FindQuantumBeacon(P->CityBeacon)};
        if(const auto* Comms=P->FindQuantumBeacon(P->CommsBeacon))Examples.Add(*Comms);
        Examples.Add(*P->FindQuantumBeacon(P->StationBeacon));
        for(const auto& B:Examples) for(bool Near:{false,true})
        {
            After(.06f,[=]{
                const FVector Fix=P->BeaconPosition(B.Id);
                Aim(Fix+Fix.GetSafeNormal()*(Near?21.5e5:40.e5),Fix); Prepare();
            });
            After(.24f,[=,this]{
                auto* Glass=FindObjectFast<UWidgetComponent>(P->Ship,TEXT("CockpitHologram"));
                if(!TestNotNull(TEXT("Physical HUD projector"),Glass)) return;
                TArray<QuantumSight::FMarker> Markers;
                P->QuantumMarkers(Markers);
                double Worst=0.;
                const FVector2D Pivot=Glass->GetPivot()*Glass->GetDrawSize();
                for(const auto& M:Markers)
                {
                    const FVector2D Offset=M.Anchor-Pivot;
                    const FVector Ink=Glass->GetComponentTransform().TransformPosition({0.,-Offset.X,-Offset.Y});
                    FVector2D Place,ProjectedInk;
                    if(!PC->ProjectWorldLocationToScreen(P->BeaconPosition(M.Id),Place) || !PC->ProjectWorldLocationToScreen(Ink,ProjectedInk))
                    {AddError(TEXT("Visible HUD mark failed projection"));return;}
                    Worst=FMath::Max(Worst,FVector2D::Distance(Place,ProjectedInk));
                }
                TestTrue(TEXT("World targets and their glass anchors project to the same screen pixel"),Worst<.1);
                AddInfo(FString::Printf(TEXT("%s / %s: %d HUD anchors, max projection error %.4f px"),
                    *B.Label,Near?TEXT("near"):TEXT("available"),Markers.Num(),Worst));
                FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("QuantumSight_%d_%s.png"),B.Id,Near?TEXT("Near"):TEXT("Available")),false,false);
            });
        }
    }
    After(.15f,[=,this]{
        TestTrue(TEXT("Nearby station and distant city share the aim cone"),P->AimedBeacon==P->StationBeacon && P->CycleChoiceCount>=2);
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::MouseScrollDown,IE_Pressed,1.f));
    });
    After(.15f,[=,this]{
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::MouseScrollDown,IE_Released,0.f));
        TestTrue(TEXT("Wheel can select an available destination behind a red station"),
            P->AimedBeacon!=P->StationBeacon && P->AimedBeacon==P->DriveTarget && P->CalibrationFraction()>0.);
    });
    After(.3f,[=]{P->StopQuantum();P->Marks=OldMarks;P->Destination=OldDestination;P->ResetDeveloperPosition();});
    return true;
}
#endif
