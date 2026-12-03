#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "../PortFlightOperations.h"
#include "../PortCraftPerformance.h"
#include "Components/BoxComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "../SurveyJournal.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/World.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPortChaseTest,"StarProject.Campaign.ChaseCameraClearsRealObstruction",
    EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FPortChaseTest::RunTest(const FString&)
{
    UWorld* World=GEngine->GameViewport?GEngine->GameViewport->GetWorld():nullptr;
    if(!TestNotNull(TEXT("Packaged flight world"),World))return false;
    const FVector Origin(7700000.,5750000.,8670000.);
    auto* Ops=World->SpawnActor<APortFlightOperations>(Origin,FRotator::ZeroRotator);
    if(!TestNotNull(TEXT("Chase-camera rig"),Ops))return false;
    const FVector Anchor(0.,0.,84.),Wanted(-1580.,0.,515.);
    TestTrue(TEXT("Unobstructed chase keeps the normal camera offset"),Ops->FindChaseEye(Anchor,Wanted).Equals(Wanted,.01));
    auto* Wall=World->SpawnActor<AActor>();
    auto* Block=NewObject<UBoxComponent>(Wall);
    Wall->SetRootComponent(Block);Wall->AddInstanceComponent(Block);
    Block->SetBoxExtent(FVector(45.,420.,210.));Block->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    Block->SetCollisionResponseToAllChannels(ECR_Ignore);Block->SetCollisionResponseToChannel(ECC_Camera,ECR_Block);
    Block->RegisterComponent();Wall->SetActorLocation(Origin+FVector(-740.,0.,250.));
    const double Blocked=Ops->ChaseClearanceCm(Anchor,Wanted);
    const FVector Safe=Ops->FindChaseEye(Anchor,Wanted);
    const double Length=FVector::Dist(Safe,Anchor);
    TestTrue(TEXT("The control view passes through the installed roof"),Blocked<850.);
    TestTrue(TEXT("The new sightline includes the complete 27 cm swept lens"),Length>1500. &&
        !Safe.Equals(Wanted,10.) && Ops->ChaseClearanceCm(Anchor,Safe)>=Length-.02);
    AddInfo(FString::Printf(TEXT("Blocked boom %.2f cm; clear alternative %.2f cm"),Blocked,Length));
    Wall->Destroy();Ops->Destroy();return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPortHullContactTest,"StarProject.Physics.ServiceHullAndThinWall",
    EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FPortHullContactTest::RunTest(const FString&)
{
    UWorld* W=GEngine->GameViewport?GEngine->GameViewport->GetWorld():nullptr;
    if(!W)return false;
    const FVector Origin(7860520.,5860280.,8901600.);
    auto* Ops=W->SpawnActor<APortFlightOperations>(Origin,FRotator::ZeroRotator);
    auto* Wall=W->SpawnActor<AActor>();
    auto* Block=NewObject<UBoxComponent>(Wall);Wall->SetRootComponent(Block);
    Block->SetBoxExtent(FVector(4.,2400.,1800.));Block->SetCollisionProfileName(TEXT("BlockAll"));
    Block->SetCollisionResponseToChannel(ECC_GameTraceChannel1,ECR_Block);Block->RegisterComponent();
    Wall->SetActorLocation(Origin);
    for(int Rig=0;Rig<3;++Rig)
    {
        FQuat Basis=FQuat::Identity;
        FVector End(39.,1.,0.),Speed(98.,9.,0.);
        const double Before=Speed.SizeSquared(),Fuel=300.;double Heat=0.;
        const bool Contact=Ops->HullContact(Rig,FVector(-37.,0.,0.),FQuat::Identity,End,Basis,Speed,Fuel,Heat);
        TestTrue(TEXT("A fast service hull stops before the eight centimetre wall"),Contact && End.X<-.8 && End.X>-12.);
        TestTrue(TEXT("Impact and tangential friction remove kinetic energy"),Heat>0. && Speed.X<0. && Speed.SizeSquared()<Before);
        TestTrue(TEXT("Lost kinetic energy is accounted for as contact work"),
            FMath::Abs(Heat-.0005*FPortCraftPerformance::Get(Rig).MassAt(Fuel)*(Before-Speed.SizeSquared()))<.001);
        const FVector Start=End;End=Start+FVector(-10.,0.,0.);
        TestFalse(TEXT("The same hull is free to move away from the real wall"),
            Ops->HullContact(Rig,Start,Basis,End,Basis,Speed,Fuel,Heat));
    }
    Wall->Destroy();Ops->Destroy();return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAirCoverTest,"StarProject.Flight.AirCover",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FAirCoverTest::RunTest(const FString&)
{
    FPortFlightLog F;
    F.Start(EPortContract::GlassTide,ESurveyBody::Meridian,false);
    TestFalse(TEXT("A relay cannot advance an air-cover sortie"),F.ReleasePulse(true));
    for(int32 I=0;I<1000 && F.InFlight();++I)F.AdvanceAirCover(.05,true,false);
    TestTrue(TEXT("Standing by costs the carrier its cover"),F.Phase==EPortFlightPhase::Missed);
    F.Start(EPortContract::GlassTide,F.Body,true);
    auto& A=F.Air;
    TestTrue(TEXT("An off-mark cannon burst spends rounds"),A.Gun(false) && A.Stores.Rounds==147 && A.Condition==12);
    TestFalse(TEXT("Rate limiter holds the next burst"),A.Gun(true));
    TestFalse(TEXT("Radar initially has no track"),A.Ready(true,true));
    A.Selected=EAirStore::Infrared;
    TestTrue(TEXT("The infrared cue needs the sight over the rival"),A.Ready(true,true) && !A.Ready(true,false));
    TestTrue(TEXT("Uncued round leaves the rail"),A.Launch(false,FVector::ZeroVector,FVector(40.,0.,0.)));
    for(int32 I=0;I<60;++I)F.AdvanceAirCover(.05,true,true);
    TestTrue(TEXT("A missed infrared shot clears without damage"),A.Shots.IsEmpty() && A.Stores.Infrared==2 && A.Condition==12);
    A.Selected=EAirStore::ActiveRadar;
    TestTrue(TEXT("Radar track survives release outside the sight"),A.Ready(true,false) && A.Launch(true,FVector::ZeroVector,FVector(50.,8.,12.)));
    auto* Journal=NewObject<USurveyJournal>();Journal->Version=USurveyJournal::CurrentVersion;
    Journal->Generation=1;Journal->PortFlight=F;
    TArray<uint8> Bytes;
    if(!TestTrue(TEXT("The airborne missile can be written to the normal journal"),UGameplayStatics::SaveGameToMemory(Journal,Bytes)))return false;
    auto* Saved=Cast<USurveyJournal>(UGameplayStatics::LoadGameFromMemory(Bytes));
    if(!TestNotNull(TEXT("The airborne journal reopens"),Saved))return false;
    FPortFlightLog Copy=Saved->PortFlight;
    TestTrue(TEXT("Magazine, active warning and in-flight round all persist"),Copy.Air.Stores.Radar==2 &&
        Copy.Air.Warning==A.Warning && Copy.Air.Shots.Num()==1 && Copy.Air.Shots[0].OnMark);
    for(int32 I=0;I<35;++I)Copy.AdvanceAirCover(.05,true,false);
    TestTrue(TEXT("A saved outgoing round resolves after loss of the cue"),Copy.Air.Shots.IsEmpty() && Copy.Air.Condition==4);
    TestTrue(TEXT("The rival has issued a radar warning"),A.Warning==EAirWarning::Radar);
    TestTrue(TEXT("The wrong dispenser spends its cartridge"),A.Dispense(EAirStore::Flare) && A.Warning==EAirWarning::Radar);
    for(int32 I=0;I<9;++I)F.AdvanceAirCover(.05,true,true);
    TestTrue(TEXT("The foil burst clears the matching warning"),A.Dispense(EAirStore::Chaff) && A.Warning==EAirWarning::Clear && A.Deflections==1);
    for(int Tick=0;Tick<2400 && F.InFlight();++Tick)
    {
        if(A.Warning==EAirWarning::Radar)A.Dispense(EAirStore::Chaff);
        if(A.Warning==EAirWarning::Infrared)A.Dispense(EAirStore::Flare);
        if(A.Condition>4 && A.Shots.IsEmpty())A.Launch(true,FVector::ZeroVector,FVector(80.,25.,10.));
        A.Gun(true);F.AdvanceAirCover(.05,true,true);
        if(F.Leg==1 && F.LegSeconds<.001)A.Selected=EAirStore::Infrared;
    }
    TestTrue(TEXT("Three distinct passes escort the carrier safely"),F.Phase==EPortFlightPhase::Safe && F.Completed==32 && A.Defeated==3 && F.Valid());
    const auto Stock=A.ReserveAtCheckpoint;
    F.Start(EPortContract::GlassTide,F.Body,true);
    TestTrue(TEXT("Retry uses the stocks recorded on reaching the last contact"),A.Stores.Rounds==Stock.Rounds && A.Stores.Radar==Stock.Radar && A.Stores.Flares==Stock.Flares);
    A.Stores.Rounds=A.Stores.Radar=A.Stores.Infrared=A.Stores.Chaff=A.Stores.Flares=0;
    TestTrue(TEXT("Empty racks and drums cannot fire"),!A.Gun(true) && !A.Launch(true,FVector::ZeroVector,FVector::ZeroVector) &&
        !A.Dispense(EAirStore::Chaff) && !A.Dispense(EAirStore::Flare));
    FPortFlightLog Old;Old.Start(EPortContract::GlassTide,ESurveyBody::Ferrum,false);Old.Leg=1;Old.Link=.5;Old.Completed=2;
    Old.MigrateAirCover();
    TestTrue(TEXT("An older active journal resumes on the same world and pass"),Old.Leg==1 && Old.Body==ESurveyBody::Ferrum &&
        Old.Completed==2 && Old.Air.Defeated==1 && Old.Air.Stores.Radar==3 && Old.Link==0. && Old.Valid());
    return true;
}
#endif
