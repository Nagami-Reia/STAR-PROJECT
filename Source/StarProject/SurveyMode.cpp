#include "SurveyMode.h"
#include "SurveyOrbitalStation.h"
#include "SurveyVessel.h"
#include "Components/TextRenderComponent.h"
#include "SurveyAtmosphereModel.h"
#include "SurveySettlement.h"
#include "SurveyPort.h"
#include "Engine/Canvas.h"
#include "Engine/GameViewportClient.h"
#include "SurveyTerrain.h"
#include "CollisionQueryParams.h"
#include "SurveyWorld.h"
#include "EngineUtils.h"
#include "Camera/CameraComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerStart.h"
#include "InputCoreTypes.h"
#include "ProceduralMeshComponent.h"

namespace
{
constexpr double EyeHeight = 175.;
constexpr double ShipHeight = 220.;
FVector Surface(const FVector& Direction, double Height)
{
    return Direction.GetSafeNormal() * (SurveyTerrain::GroundRadius(Direction) + Height);
}

// Standing height includes climbable ledges below the feet. Head-high rock walls
// are handled by the body sweep rather than being treated as a new floor.
double WalkingFloor(UWorld* World, const FVector& Eye, double Clearance=EyeHeight)
{
    const FVector Up=Eye.GetSafeNormal();
    const double Ground=SurveyTerrain::GroundRadius(Up);
    const FVector Feet=Eye-Up*Clearance;
    FHitResult Hit;
    if (World->LineTraceSingleByChannel(Hit,Feet+Up*32.,Up*(Ground-3.),ECC_GameTraceChannel1)
        && FVector::DotProduct(Hit.ImpactNormal,Up)>.55)
        return FMath::Max(Ground,Hit.ImpactPoint.Size());
    // On a convex edge the body can contact a sloping face while the short
    // foot probe starts inside it. Restore standing height before handling input.
    if (Clearance==EyeHeight && Feet.Size()>Ground+1. &&
        World->OverlapBlockingTestByChannel(Eye-Up*66.,FQuat::FindBetweenNormals(FVector::ZAxisVector,Up),
            ECC_GameTraceChannel1,FCollisionShape::MakeCapsule(32.f,75.f)) &&
        World->LineTraceSingleByChannel(Hit,Eye,Feet-Up*4.,ECC_GameTraceChannel1) &&
        !Hit.bStartPenetrating && FVector::DotProduct(Hit.ImpactNormal,Up)>.55)
        return FMath::Max(Ground,Hit.ImpactPoint.Size());
    return Ground;
}

// Sample the middle of each skid sole in the vessel's actual pose.
struct FSkidContact
{
    double MinGap=DBL_MAX, MaxGap=-DBL_MAX;
    bool Aligned=false;
};

FSkidContact SampleSkids(UWorld* World,const FVector& Center,const FQuat& Frame)
{
    FSkidContact Contact;
    FVector Ground[4];
    int Index=0;
    for(double X : {-575.5,284.5})
        for(double Y : {-119.,119.})
        {
            const FVector Sole=Center+Frame.RotateVector(FVector(X,Y,-ShipHeight));
            const FVector Up=Sole.GetSafeNormal();
            const double Radius=WalkingFloor(World,Sole+Up*180.,0.);
            Ground[Index++]=Up*Radius;
            const double Gap=Sole.Size()-Radius;
            Contact.MinGap=FMath::Min(Contact.MinGap,Gap);
            Contact.MaxGap=FMath::Max(Contact.MaxGap,Gap);
        }
    const FVector Along=(Ground[2]-Ground[0])+(Ground[3]-Ground[1]);
    const FVector Across=(Ground[1]-Ground[0])+(Ground[3]-Ground[2]);
    FVector Normal=FVector::CrossProduct(Along,Across).GetSafeNormal();
    if(Normal.Dot(Center)<0.) Normal=-Normal;
    Contact.Aligned=Frame.GetUpVector().Dot(Normal)>=FMath::Cos(FMath::DegreesToRadians(2.))
        && Contact.MaxGap-Contact.MinGap<=8.;
    return Contact;
}

FVector SweepRock(UWorld* World,const FVector& Start,const FVector& End,bool Flying)
{
    const FVector Up=Start.GetSafeNormal();
    // Keep shoe-height chips traversable. The upper part of the capsule blocks boulders.
    const FVector Offset=Flying ? FVector::ZeroVector : Up*(-66.);
    const FCollisionShape Shape=Flying ? FCollisionShape::MakeSphere(160.f) : FCollisionShape::MakeCapsule(32.f,75.f);
    FHitResult Hit;
    const FVector Delta=End-Start;
    const FQuat Rotation=FQuat::FindBetweenNormals(FVector::ZAxisVector,Up);
    if (Delta.IsNearlyZero() || !World->SweepSingleByChannel(Hit,Start+Offset,End+Offset,Rotation,ECC_GameTraceChannel1,Shape))
        return End;
    if (Hit.bStartPenetrating && Hit.PenetrationDepth > 0.)
    {
        const FVector Resolved = Start + Hit.Normal * (Hit.PenetrationDepth + 1.);
        FHitResult Retry;
        if (!World->SweepSingleByChannel(Retry,Resolved+Offset,Resolved+Offset+Delta,Rotation,ECC_GameTraceChannel1,Shape))
            return Resolved + Delta;
        return Resolved;
    }
    const FVector Contact=Start+Delta*FMath::Max(0.,double(Hit.Time)-.002);
    const FVector Remaining=End-Contact;
    const FVector Slide=Remaining-FMath::Min(0.,FVector::DotProduct(Remaining,Hit.Normal))*Hit.Normal;
    if (!Slide.IsNearlyZero() && !World->SweepSingleByChannel(Hit,Contact+Offset,Contact+Offset+Slide,Rotation,ECC_GameTraceChannel1,Shape))
        return Contact+Slide;
    return Contact;
}

AActor* MakeBody(UWorld* World)
{
    auto* Body = World->SpawnActor<AActor>();
    auto* Root = NewObject<USceneComponent>(Body);
    Body->SetRootComponent(Root);
    Root->RegisterComponent();
    return Body;
}



}

ASurveyMode::ASurveyMode()
{
    DefaultPawnClass = ASurveyPawn::StaticClass();
    HUDClass = ASurveyHUD::StaticClass();
}
AActor* ASurveyMode::ChoosePlayerStart_Implementation(AController* Player)
{
    if (auto* Existing = Super::ChoosePlayerStart_Implementation(Player)) return Existing;
    return GetWorld()->SpawnActor<APlayerStart>(Surface(FVector::XAxisVector,EyeHeight),FRotator::ZeroRotator);
}
void ASurveyMode::StartPlay()
{
    if (!TActorIterator<ASurveyPlanet>(GetWorld()))
        GetWorld()->SpawnActor<ASurveyPlanet>();
    if (!TActorIterator<ASurveyStar>(GetWorld()))
        GetWorld()->SpawnActor<ASurveyStar>(ASurveyStar::InitialPosition(), FRotator::ZeroRotator);
    TActorIterator<ASurveyPort> Ports(GetWorld());
    if (Ports) {
        ASurveySettlement::InstallSites(GetWorld(), **Ports);
        TActorIterator<ASurveyOrbitalStation> Existing(GetWorld());
        auto* Station = Existing ? *Existing : GetWorld()->SpawnActor<ASurveyOrbitalStation>();
        if (Station) Station->InitializeOrbit(**Ports);
    }
    Super::StartPlay();
}

ASurveyPawn::ASurveyPawn()
{
    PrimaryActorTick.bCanEverTick = true;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Body")));
    Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("View"));
    Camera->SetupAttachment(RootComponent);
}
void ASurveyPawn::BeginPlay()
{
    Super::BeginPlay();
    Profile=TEXT("MeridianJournal");
    const FString Cmd=FCommandLine::Get();
    FString TestProfile;
    const bool HasTestProfile=FParse::Value(*Cmd,TEXT("SurveyTestProfile="),TestProfile) && !TestProfile.IsEmpty()
        && TestProfile.Len()<48 && TestProfile==FPaths::MakeValidFileName(TestProfile);
    const bool Testing=Cmd.Contains(TEXT("Automation RunTests")) || GetWorld()->WorldType==EWorldType::PIE;
    bCheckpointEnabled=!Testing || HasTestProfile;
    if(HasTestProfile) Profile=TEXT("SurveyTest_")+TestProfile;
    NextSave=30.;
    if(auto* Viewport=GetWorld()->GetGameViewport())
        Viewport->OnCloseRequested().AddWeakLambda(this,[this](FViewport*){WriteCheckpoint();});
    SetActorLocation(Surface(FVector::XAxisVector,EyeHeight+33.));
    TActorIterator<ASurveyPort> Ports(GetWorld());
    if(Ports){ Port=*Ports; AddTickPrerequisiteActor(Port); }
    for (TActorIterator<ASurveySettlement> Site(GetWorld()); Site; ++Site)
    {
        if (Site->IsQuarry()) Quarry = *Site;
        else Exchange = *Site;
    }
    Ship = MakeBody(GetWorld());
    Ship->SetActorLocation(Surface(FVector(SurveyTerrain::MeanRadius,775,0),ShipHeight+33.));
    if(Port){
        const FVector Stand=Port->PadPosition(0),Up=Stand.GetSafeNormal();
        Ship->SetActorLocation(Stand+Up*ShipHeight);
        SetActorLocation(Stand+Up*EyeHeight+FVector::CrossProduct(Up,Heading).GetSafeNormal()*460.+Heading*220.);
    }
    if(!Port) SetActorLocation(Surface(ShipPosition()+FVector::CrossProduct(ShipPosition().GetSafeNormal(),Heading).GetSafeNormal()*460.+Heading*220.,EyeHeight));
    Ship->SetActorRotation(FRotationMatrix::MakeFromZX(Ship->GetActorLocation().GetSafeNormal(),Heading).Rotator());
    SurveyVessel::Build(*Ship,LadderStages);
    LandingScreen=NewObject<UTextRenderComponent>(Ship,TEXT("LandingScreen"));
    LandingScreen->SetupAttachment(Ship->GetRootComponent());
    LandingScreen->SetRelativeLocationAndRotation(FVector(637.,0.,23.),FRotator(20.,180.,0.));
    LandingScreen->SetHorizontalAlignment(EHTA_Center);
    LandingScreen->SetVerticalAlignment(EVRTA_TextCenter);
    LandingScreen->SetWorldSize(6.8f);
    LandingScreen->SetTextMaterial(LoadObject<UMaterialInterface>(nullptr,TEXT("/Engine/EngineMaterials/UnlitText")));
    LandingScreen->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    LandingScreen->SetCastShadow(false);
    LandingScreen->RegisterComponent();
    RefreshSkidContact();
}
double ASurveyPawn::Altitude() const
{
    return GetActorLocation().Size() - SurveyTerrain::GroundRadius(GetActorLocation());
}
double ASurveyPawn::SurfaceClearance() const
{
    const FVector P=GetActorLocation();
    return P.Size()-WalkingFloor(GetWorld(),P,bFlying?ShipHeight:EyeHeight);
}
void ASurveyPawn::EndPlay(const EEndPlayReason::Type Reason)
{
    if(Reason==EEndPlayReason::Quit || Reason==EEndPlayReason::EndPlayInEditor || Reason==EEndPlayReason::LevelTransition) WriteCheckpoint();
    CloseNavigation();
    Super::EndPlay(Reason);
}
void ASurveyPawn::Tick(float Dt)
{
    Super::Tick(Dt);
    auto* PC = Cast<APlayerController>(GetController());
    if (!PC || !Ship) return;
    UpdateLadders(Dt);
    if(bFirstTick){bFirstTick=false;ContinueCheckpoint();}
    if(NavigationPanel.IsValid()) return;
    if(PC->WasInputKeyJustPressed(EKeys::F10)){OpenDeveloperMenu();return;}
    if(bCheckpointEnabled && GetWorld()->GetTimeSeconds()>=NextSave){NextSave=GetWorld()->GetTimeSeconds()+30.;WriteCheckpoint();}
    FVector P=GetActorLocation(),Up=P.GetSafeNormal();
    float Dx,Dy;
    PC->GetInputMouseDelta(Dx,Dy);
    const bool AimLocked=bFlying && DeckStatus==EDeckStatus::Landed;
    // Read the same hull frame that carries the pilot's camera. In this frame
    // +Y is screen right and +Z is screen up, even when inverted or vertical.
    FQuat FlightFrame=Ship->GetActorQuat();
    if(bFlying)
    {
        FlightFrame=FQuat::FindBetweenNormals(ShipPosition().GetSafeNormal(),Up)*FlightFrame;
        double RollDelta=(int(PC->IsInputKeyDown(EKeys::E))-int(PC->IsInputKeyDown(EKeys::Q)))*90.*Dt;
        if(!AimLocked && Dt>UE_SMALL_NUMBER)
        {
            const FVector AimAxis(0.,-Dy,Dx);
            const FVector BeforeUp=FlightFrame.UnrotateVector(Up);
            FlightFrame*=FQuat::MakeFromRotationVector(AimAxis*FMath::DegreesToRadians(.45));
            // A diagonal turn can also twist the horizon. Cancel that twist
            // about the new nose, independently of the requested sightline.
            // The horizon is a line (modulo pi) and vanishes at vertical.
            const FVector AfterUp=FlightFrame.UnrotateVector(Up);
            const FVector2D BeforeHorizon(BeforeUp.Z,BeforeUp.Y), AfterHorizon(AfterUp.Z,AfterUp.Y);
            const double HorizonWeight=FMath::SmoothStep(0.,.2,FMath::Min(BeforeHorizon.Size(),AfterHorizon.Size()));
            const double Twist=FMath::Atan2(FVector2D::CrossProduct(AfterHorizon,BeforeHorizon),
                FVector2D::DotProduct(AfterHorizon,BeforeHorizon));
            const double LineTwist=.5*FMath::Atan2(FMath::Sin(2.*Twist),FMath::Cos(2.*Twist));
            FlightFrame*=FQuat(FVector::ForwardVector,HorizonWeight*LineTwist);
            const double NextBank=FMath::Lerp(MouseBank,FMath::Clamp(.25*Dx/Dt,-12.,12.),1.-FMath::Exp(-Dt/.24));
            RollDelta+=NextBank-MouseBank;
            MouseBank=NextBank;
        }
        FlightFrame*=FQuat(FVector::ForwardVector,FMath::DegreesToRadians(-RollDelta));
        FlightFrame.Normalize();
    }
    else
    {
        Heading=FVector::VectorPlaneProject(Heading,Up).GetSafeNormal().RotateAngleAxis(Dx*.16,Up);
        Pitch=FMath::Clamp(Pitch+Dy*.16,-85.,85.);
    }
    if(bInCabin)
    {
        if(PC->WasInputKeyJustPressed(EKeys::F5)) WriteCheckpoint();
        if(PC->WasInputKeyJustPressed(EKeys::F9)){ContinueCheckpoint();return;}
        TickCabin(*PC,Dt,Dx);
        return;
    }
    if(TravelTarget!=INDEX_NONE){
        AdvanceInteriorTrip(Dt);
        SetActorRotation(FRotationMatrix::MakeFromZX(GetActorLocation().GetSafeNormal(),Heading).Rotator());
        Camera->SetRelativeRotation(FRotator(Pitch,0,0));
        return;
    }
    const bool Use=PC->WasInputKeyJustPressed(EKeys::F);
    const bool UseShip=Use && (bFlying || (!bRiding && FVector::Dist(P,ShipPosition())<850.));
    if(Use && !UseShip && Port && !bRiding){
        const int Stop=Port->NearbyInteriorStop(GetActorLocation());
        if(Stop!=INDEX_NONE){OpenTransitPanel(Stop);return;}
    }
    if(PC->WasInputKeyJustPressed(EKeys::N)){OpenNavigation();return;}
    if(PC->WasInputKeyJustPressed(EKeys::F5) && WriteCheckpoint()) Report(TEXT("Checkpoint saved"));
    if(PC->WasInputKeyJustPressed(EKeys::F9)){if(!ContinueCheckpoint()) Report(TEXT("No valid checkpoint"));return;}
    if(PC->WasInputKeyJustPressed(EKeys::R)) Scan();
    if(Use && !UseShip) UseSurveyDesk();
    if (PC->WasInputKeyJustPressed(EKeys::G))
        if (auto* Desk = NearbyDesk()) Desk->SwitchLockerValve();
    if(PC->WasInputKeyJustPressed(EKeys::M)) MarkPosition(FString::Printf(TEXT("Field mark %d"),Marks.Num()+1),GetActorLocation(),TEXT(""));
    const float RealDt=Dt;
    Dt = FMath::Min(Dt,.05f);
    if(Port && !bFlying && !bRiding && PC->WasInputKeyJustPressed(EKeys::T)){
        const int Stop=Port->NearbyInteriorStop(P);
        if(Stop!=INDEX_NONE && Port->Stops()[Stop].Network.ToString().StartsWith(TEXT("Metro"))){
            TravelTarget=Port->RequestMetro(Stop);TravelTime=0.;
            return;
        }
        bRiding=Port->RequestTrip(Port->NearbyStation(P));
    }
    if(bRiding)
    {
        JumpSpeed=0.;
        if(Port->IsMoving())
        {
            SetActorLocation(Port->PassengerEye());
            SetActorRotation(FRotationMatrix::MakeFromZX(Up,Heading).Rotator());
            Camera->SetRelativeRotation(FRotator(Pitch,0,0));
            return;
        }
        P=Port->StationExit(Port->CityBound());
        bRiding=false;
    }
    auto Axis = [PC](FKey A, FKey B) { return int(PC->IsInputKeyDown(A))-int(PC->IsInputKeyDown(B)); };
    const bool Stand=PC->WasInputKeyJustPressed(EKeys::X);
    if (bFlying && (Stand || (UseShip && DeckStatus!=EDeckStatus::Landed)))
    {
        EnterCabin(SurveyVessel::AisleEye);
        return;
    }
    if (!bFlying && Stand && FVector::Dist(P,ShipPosition())<850.)
    {
        const double Side=Ship->GetActorTransform().InverseTransformPosition(P).Y>=0.?1.:-1.;
        EnterCabin(SurveyVessel::HatchEye*FVector(1,Side,1));
        return;
    }
    if (UseShip)
    {
        if (!bFlying && FVector::Dist(P,Ship->GetActorLocation()) < 850.)
        {
            bFlying = true;
            P = Ship->GetActorLocation();
            Camera->SetRelativeLocation(SurveyVessel::SeatEye);
            Heading=ShipLevelHeading();
            JumpSpeed = 0;
        }
        else if (bFlying && DeckStatus==EDeckStatus::Landed)
        {
            for (int32 Side = 0; Side < 8; ++Side)
            {
                const FVector Direction = P + Ship->GetActorForwardVector()*220. + Ship->GetActorRightVector()*(Side%2?-1.:1.)*(320.+60.*(Side/2));
                const FVector Probe = Direction.GetSafeNormal() * (P.Size()-ShipHeight+EyeHeight+32.);
                const double ExitFloor = FMath::Max(WalkingFloor(GetWorld(),Probe), P.Size()-ShipHeight-32.);
                const FVector Exit = Direction.GetSafeNormal() * (ExitFloor+EyeHeight);
                const FVector LocalUp = Exit.GetSafeNormal();
                const FQuat Rotation = FQuat::FindBetweenNormals(FVector::ZAxisVector, LocalUp);
                if (GetWorld()->OverlapBlockingTestByChannel(Exit - LocalUp * 66., Rotation,
                    ECC_GameTraceChannel1, FCollisionShape::MakeCapsule(32.f, 75.f)))
                    continue;
                P = Exit;
                Heading=ShipLevelHeading();
                bFlying = false;
                Camera->SetRelativeLocation(FVector::ZeroVector);
                break;
            }
        }
    }
    const FVector MoveStart=P;
    const double OldFloor=bFlying ? 0. : WalkingFloor(GetWorld(),P);
    const bool Grounded=!bFlying && P.Size()-OldFloor<=EyeHeight+1.;
    Up = P.GetSafeNormal();
    const FVector Right = bFlying ? FlightFrame.GetRightVector() : FVector::CrossProduct(Up,Heading).GetSafeNormal();
    const FVector View = FlightFrame.GetForwardVector();
    FVector Move = (bFlying ? View : Heading)*Axis(EKeys::W,EKeys::S) + Right*Axis(EKeys::D,EKeys::A);
    if (bFlying) Move += Up*Axis(EKeys::SpaceBar,EKeys::LeftControl);
    const double Cruise=FMath::Clamp(24000.+FMath::Max(0.,P.Size()-SurveyTerrain::MeanRadius-15000.)*1.8,24000.,8000000.);
    double Speed = bFlying ? (PC->IsInputKeyDown(EKeys::LeftShift) ? Cruise : 4200.) : 560.;
    if (bFlying && PC->IsInputKeyDown(EKeys::LeftAlt)) Speed=250.; // Precision approach, 2.5 m/s in any direction.
    const FVector Delta = Move.GetClampedToMaxSize(1.) * Speed * Dt;
    double NextRadius = P.Size() + FVector::DotProduct(Delta,Up);
    const FVector NextUp = (P + Delta).GetSafeNormal();
    if (Grounded && JumpSpeed<=0.)
    {
        const double StepFloor = WalkingFloor(GetWorld(),NextUp*NextRadius);
        if (StepFloor >= OldFloor-32.) NextRadius=StepFloor+EyeHeight;
    }
    P = NextUp * NextRadius;
    if (!bFlying)
    {
        if (PC->WasInputKeyJustPressed(EKeys::SpaceBar) && Grounded) JumpSpeed = 450.;
        const double HeightM = (P.Size() - SurveyTerrain::MeanRadius) * .01;
        JumpSpeed -= 100. * SurveyAtmosphere::GravityAtAltitude(SurveyAtmosphere::GetPlanet(0), HeightM) * Dt;
        P += Up*JumpSpeed*Dt;
    }
    P=SweepRock(GetWorld(),MoveStart,P,bFlying);
    const double Floor=bFlying ? ShipHeight : EyeHeight;
    // Probe from the previous foot height as well as the destination so a fast descent
    // cannot start the support trace inside a slab and skip its upper face.
    const FVector Probe=P.GetSafeNormal()*FMath::Max(P.Size(),MoveStart.Size());
    const double Support=WalkingFloor(GetWorld(),Probe,Floor);
    const FVector Radial=P.GetSafeNormal();
    if(bFlying) FlightFrame=FQuat::FindBetweenNormals(Up,Radial)*FlightFrame;
    else Heading=FVector::VectorPlaneProject(Heading,Radial).GetSafeNormal();
    double RequiredHeight=Floor;
    FSkidContact Skids;
    if(bFlying)
    {
        // Project the tilted hull envelope onto the surface normal. Move the
        // ship clear of the pad while preserving the pilot's requested aim.
        const FVector LocalUp=FlightFrame.UnrotateVector(Radial);
        RequiredHeight=950.*FMath::Abs(LocalUp.X)+437.5*FMath::Abs(LocalUp.Y)
            +FMath::Max(ShipHeight*LocalUp.Z,-230.*LocalUp.Z);
        if(P.Size()-Support<1500.)
        {
            Skids=SampleSkids(GetWorld(),P,FlightFrame);
            if(Skids.Aligned)
                RequiredHeight=FMath::Max(110.,P.Size()-Support-Skids.MinGap);
        }
    }
    const double SupportLift=FMath::Max(0.,Support+RequiredHeight-P.Size());
    if (P.Size() <= Support+RequiredHeight)
    {
        P = P.GetSafeNormal()*(Support+RequiredHeight);
        JumpSpeed = 0;
    }
    VerticalSpeed=(P.Size()-MoveStart.Size())/(100.*FMath::Max(RealDt,.0001f));
    SetActorLocation(P);
    SetActorRotation(bFlying ? FlightFrame : FRotationMatrix::MakeFromZX(Radial,Heading).ToQuat());
    Camera->SetRelativeRotation(bFlying ? FRotator::ZeroRotator : FRotator(Pitch,0,0));
    if (bFlying)
    {
        Ship->SetActorLocationAndRotation(P,GetActorQuat());
        const double Gap=P.Size()-Support-RequiredHeight;
        const bool Approaching=Gap<3000. && (VerticalSpeed<-.01 || (DeckStatus==EDeckStatus::Landing && VerticalSpeed<=.01));
        if(Skids.Aligned && Skids.MinGap+SupportLift<=2. && Skids.MaxGap+SupportLift<=8.)
            SetDeckStatus(EDeckStatus::Landed);
        else if(Gap<=2.) SetDeckStatus(EDeckStatus::AlignGear);
        else SetDeckStatus(Approaching ? EDeckStatus::Landing : EDeckStatus::Flight);
        SetLaddersDeployed(DeckStatus==EDeckStatus::Landed);
    }
}
ASurveySettlement* ASurveyPawn::NearbyDesk() const
{
    if (bFlying || bRiding) return nullptr;
    const FVector P = GetActorLocation();
    for (ASurveySettlement* Site : {Exchange.Get(), Quarry.Get()})
        if (Site && FVector::DistSquared(P, Site->ServicePoint()) <= FMath::Square(220.)) return Site;
    return nullptr;
}

void ASurveyPawn::RefreshSkidContact()
{
    const FSkidContact Contact=SampleSkids(GetWorld(),ShipPosition(),Ship->GetActorQuat());
    const bool Landed=Contact.Aligned && FMath::Abs(Contact.MinGap)<=2. && Contact.MaxGap<=8.;
    SetDeckStatus(Landed ? EDeckStatus::Landed : EDeckStatus::Flight);
    SetLaddersDeployed(Landed);
}

void ASurveyPawn::SetDeckStatus(EDeckStatus Status)
{
    if(DeckStatus==Status) return;
    DeckStatus=Status;
    switch(Status)
    {
    case EDeckStatus::Offline: break;
    case EDeckStatus::AlignGear:
        LandingScreen->SetText(FText::FromString(TEXT("ALIGN GEAR")));
        LandingScreen->SetTextRenderColor(FColor(255,198,99));
        break;
    case EDeckStatus::Landing:
        LandingScreen->SetText(FText::FromString(TEXT("LANDING\nSLOW DESCENT")));
        LandingScreen->SetTextRenderColor(FColor(255,198,99));
        break;
    case EDeckStatus::Landed:
        LandingScreen->SetText(FText::FromString(TEXT("LANDED\nAIM LOCKED")));
        LandingScreen->SetTextRenderColor(FColor(153,255,201));
        break;
    case EDeckStatus::Flight:
        LandingScreen->SetText(FText::FromString(TEXT("FLIGHT")));
        LandingScreen->SetTextRenderColor(FColor(158,224,247));
        break;
    }
}

void ASurveyPawn::SetLaddersDeployed(bool Deployed)
{
    bLaddersDeployed=Deployed;
}

void ASurveyPawn::UpdateLadders(float Dt)
{
    const float Next=FMath::FInterpConstantTo(LadderExtension,bLaddersDeployed?1.f:0.f,Dt,1.5f);
    if(Next==LadderExtension) return;
    LadderExtension=Next;
    for(int I=0;I<LadderStages.Num();++I)
    {
        const int Stage=I%4;
        const double Side=I<4?-1.:1.;
        const FVector StowOffset(0,-Side*(17.+Stage*21.),10.+Stage*28.);
        LadderStages[I]->SetRelativeLocation(StowOffset*(1.-Next));
    }
}

FVector ASurveyPawn::ShipLevelHeading() const
{
    const FVector Up=ShipPosition().GetSafeNormal();
    const FVector Nose=Ship->GetActorForwardVector();
    if(FMath::Abs(Nose.Dot(Up))>.9)
        return FVector::CrossProduct(Ship->GetActorRightVector(),Up).GetSafeNormal();
    return FVector::VectorPlaneProject(Nose,Up).GetSafeNormal();
}

void ASurveyPawn::EnterCabin(FVector LocalEye)
{
    bFlying=false;
    bInCabin=true;
    VerticalSpeed=JumpSpeed=Pitch=CabinYaw=0.;
    Camera->SetRelativeLocationAndRotation(FVector::ZeroVector,FRotator::ZeroRotator);
    SetActorLocationAndRotation(Ship->GetActorTransform().TransformPosition(LocalEye),Ship->GetActorQuat());
    Heading=Ship->GetActorForwardVector();
}

void ASurveyPawn::TickCabin(APlayerController& PC,float Dt,float Dx)
{
    const FTransform Frame=Ship->GetActorTransform();
    FVector Eye=Frame.InverseTransformPosition(GetActorLocation());
    CabinYaw=FMath::UnwindDegrees(CabinYaw+Dx*.16);
    const FRotator Look(0,CabinYaw,0);
    auto Axis=[&PC](FKey A,FKey B){return int(PC.IsInputKeyDown(A))-int(PC.IsInputKeyDown(B));};
    const FVector Input(Axis(EKeys::W,EKeys::S),Axis(EKeys::D,EKeys::A),0.);
    Eye+=Look.RotateVector(Input.GetClampedToMaxSize(1.))*220.*FMath::Min(Dt,.05f);
    // Walkable deck inset by the pilot's shoulder radius, ending behind the seat back.
    Eye.X=FMath::Clamp(Eye.X,130.,460.);
    const double AisleHalfWidth=Eye.X<332.?70.:86.;
    Eye.Y=FMath::Clamp(Eye.Y,-AisleHalfWidth,AisleHalfWidth);
    Eye.Z=SurveyVessel::AisleEye.Z;
    SetActorLocationAndRotation(Frame.TransformPosition(Eye),Frame.GetRotation()*Look.Quaternion());
    Heading=GetActorForwardVector();
    Camera->SetRelativeRotation(FRotator(Pitch,0,0));
    if(!PC.WasInputKeyJustPressed(EKeys::F)) return;
    if(Eye.X>=350. && FMath::Abs(Eye.Y)<72.)
    {
        bFlying=true; bInCabin=false; Heading=ShipLevelHeading(); Pitch=0.;
        SetActorLocationAndRotation(Frame.GetLocation(),Frame.GetRotation());
        Camera->SetRelativeLocationAndRotation(SurveyVessel::SeatEye,FRotator::ZeroRotator);
    }
    else if(FMath::Abs(Eye.X-220.)<75. && FMath::Abs(Eye.Y)>50.)
    {
        if(DeckStatus!=EDeckStatus::Landed)
        {Report(TEXT("Hatch locked while airborne"));return;}
        const FVector Probe=Frame.TransformPosition(FVector(220,FMath::Sign(Eye.Y)*320.,0));
        const FVector Up=Probe.GetSafeNormal();
        const FVector Exit=Up*(WalkingFloor(GetWorld(),Probe)+EyeHeight);
        if(GetWorld()->OverlapBlockingTestByChannel(Exit-Up*66.,FQuat::FindBetweenNormals(FVector::ZAxisVector,Up),
            ECC_GameTraceChannel1,FCollisionShape::MakeCapsule(32.f,75.f)))
        {Report(TEXT("Hatch exit obstructed"));return;}
        bInCabin=false;SetActorLocation(Exit);
    }
    else Report(TEXT("Approach pilot seat or side hatch"));
}

bool ASurveyPawn::UseSurveyDesk()
{
    const auto* Desk = NearbyDesk();
    if (!Desk || !Quarry) return false;
    if (Desk->IsQuarry())
        return MarkPosition(TEXT("Core 04 / columnar basalt"), Desk->ServicePoint(), TEXT("Quarry core record"));
    return MarkPosition(TEXT("Quarry 04 / sample counter"), Quarry->ServicePoint(), TEXT("Exchange dispatch"));
}

FString ASurveyPawn::TransitHint() const
{
    if(!Port || bFlying) return {};
    if(bRiding) return Port->CityBound()?TEXT("MERIDIAN EXPRESS  >  Civic Commons"):TEXT("MERIDIAN EXPRESS  >  Spaceport");
    const FVector P=GetActorLocation();
    if(TravelTarget!=INDEX_NONE){
        const FString Board=Port->MetroBoard(TravelTarget,true);
        return Board.IsEmpty()?TEXT("Lift to ")+Port->Stops()[TravelTarget].Label:Board;
    }
    const int Interior=Port->NearbyInteriorStop(P);
    if(Interior!=INDEX_NONE && Port->Stops()[Interior].Network.ToString().StartsWith(TEXT("Metro")))
        return Port->MetroBoard(Interior);
    if(Interior!=INDEX_NONE)return FString::Printf(TEXT("%s   |   F  Destinations"),*Port->Stops()[Interior].Label);
    if (const auto* Desk = NearbyDesk())
    {
        const auto Exterior = SurveyAtmosphere::Sample(SurveyAtmosphere::GetPlanet(0),
            (P.Size()-SurveyTerrain::MeanRadius)*.01, FMath::Asin(P.GetSafeNormal().Z));
        const double Inside = Desk->LockerPressure();
        return FString::Printf(TEXT("%s   |   G  %s   |   Locker %.1f kPa   Outside %.1f   Delta %+.1f kPa"),
            Desk->IsQuarry() ? TEXT("F  Log basalt core") : TEXT("F  Chart quarry route"),
            Desk->IsVenting() ? TEXT("Pressurize") : TEXT("Vent"),
            Inside*.001, Exterior.PressurePa*.001, SurveyAtmosphere::PressureDifferencePa(Inside, Exterior)*.001);
    }
    const int Stop=Port->NearbyStation(P);
    if(Stop!=INDEX_NONE)
    {
        if(Port->IsMoving()) return TEXT("MERIDIAN EXPRESS  |  Train in service");
        return Stop==int(Port->CityBound()) ? TEXT("MERIDIAN EXPRESS  |  T to board") : TEXT("MERIDIAN EXPRESS  |  T to call train");
    }
    if (Exchange && FVector::DistSquared(P, Exchange->ServicePoint()) < FMath::Square(8500.))
        return FString::Printf(TEXT("Geological exchange  |  %.0f m to survey desk"),
            FVector::Dist(P, Exchange->ServicePoint()) * .01);
    if (Quarry && FVector::DistSquared(P, Quarry->ServicePoint()) < FMath::Square(8500.))
        return FString::Printf(TEXT("Quarry 04  |  %.0f m to sample counter"),
            FVector::Dist(P, Quarry->ServicePoint()) * .01);
    double Metres=0.;
    const int Closest=Port->ClosestTerminal(P,Metres);
    if(Closest!=INDEX_NONE){
        if(Metres<24. && Port->Stops()[Closest].Network.ToString().StartsWith(TEXT("Metro")))
            return FString::Printf(TEXT("Boarding line  %.0f m   |   %s"),Metres,*Port->MetroBoard(Closest));
        const FVector D=Port->StopEye(Closest)-P;
        const double Turn=FMath::RadiansToDegrees(FMath::Atan2(D.Dot(GetActorRightVector()),D.Dot(GetActorForwardVector())));
        return FString::Printf(TEXT("%s   |   %.0f m   |   %s %.0f deg"),*Port->Stops()[Closest].Label,Metres,
            Turn<0?TEXT("Left"):TEXT("Right"),FMath::Abs(Turn));
    }
    const double Distance=FVector::Dist(P,Port->StationExit(false))/100.;
    if(Distance<120.) return FString::Printf(TEXT("City express platform  |  %.0f m east of apron entrance ahead"),Distance);
    return {};
}
void ASurveyHUD::DrawHUD()
{
    Super::DrawHUD();
    const auto* Pilot = Cast<ASurveyPawn>(GetOwningPawn());
    if (!Pilot) return;
    if(!Canvas || Pilot->NavigationPanel.IsValid()) return;
    DrawAtmosphereInstruments(*Pilot);
    const float W=Canvas->ClipX,H=Canvas->ClipY;
    const FLinearColor White(.93,.96,1.), Cyan(.38,.91,.97), Shade(.015,.03,.05,.83);
    const FVector P=Pilot->GetActorLocation(), Up=P.GetSafeNormal(), Target=Pilot->TargetPosition();
    const FVector TargetUp=Target.GetSafeNormal();
    const double Angle=FMath::Atan2(FVector::CrossProduct(Up,TargetUp).Size(),FVector::DotProduct(Up,TargetUp));
    FVector Course=FVector::VectorPlaneProject(TargetUp,Up).GetSafeNormal();
    FVector East=FVector::CrossProduct(FVector::ZAxisVector,Up).GetSafeNormal();
    if(East.IsNearlyZero()) East=FVector::YAxisVector;
    const FVector North=FVector::CrossProduct(Up,East);
    if(Course.IsNearlyZero()) Course=North;
    const double Bearing=FMath::Fmod(360.+FMath::RadiansToDegrees(FMath::Atan2(Course.Dot(East),Course.Dot(North))),360.);
    const double Relative=FMath::RadiansToDegrees(FMath::Atan2(Course.Dot(Pilot->GetActorRightVector()),Course.Dot(Pilot->GetActorForwardVector())));
    const double Distance=FVector::Dist(P,Target)*.01;
    DrawRect(Shade,20,18,480,100);
    DrawText(Pilot->TargetLabel(Pilot->Destination),Cyan,32,26);
    DrawText(FString::Printf(TEXT("%s   |   %03.0f deg   |   %s %.0f deg"),
        *(Distance>1000.?FString::Printf(TEXT("%.2f km"),Distance/1000.):FString::Printf(TEXT("%.0f m"),Distance)),
        Bearing,Relative<0?TEXT("Left"):TEXT("Right"),FMath::Abs(Relative)),White,32,55);
    DrawText(FString::Printf(TEXT("%s   |   AGL %.1f m   |   Vertical %+.1f m/s"),Pilot->IsFlying()?TEXT("FLIGHT"):Pilot->bInCabin?TEXT("CABIN"):TEXT("SURFACE"),
        Pilot->SurfaceClearance()/100.,Pilot->VerticalSpeed),White,32,83);
    if(Angle<.1 && Distance>4. && (Target-P).Dot(Pilot->Camera->GetForwardVector())>0.){
        const FVector Screen=Project(Target+TargetUp*100.);
        if(Screen.X>16 && Screen.X<W-16 && Screen.Y>16 && Screen.Y<H-16){
            const float X=Screen.X,Y=Screen.Y;
            DrawLine(X-8,Y,X,Y-8,Cyan,2);DrawLine(X,Y-8,X+8,Y,Cyan,2);
            DrawLine(X+8,Y,X,Y+8,Cyan,2);DrawLine(X,Y+8,X-8,Y,Cyan,2);
        }
    }
    int Pad=0;double Offset=0.;
    if(Pilot->IsFlying() && Pilot->PadGuidance(Pad,Offset)){
        const FVector Deck=Pilot->Port->PadPosition(Pad-1);
        const FTransform& Frame=Pilot->Port->GetActorTransform();
        const FVector Local=Frame.InverseTransformVectorNoScale(P-Deck)*.01;
        const double AGL=Local.Z-2.2;
        const bool Landed=Offset<50. && Pilot->DeckStatus==EDeckStatus::Landed;
        const TCHAR* State=Landed?TEXT("Touchdown  /  F to exit"):
            Offset>48.?TEXT("Approach above roof  /  150 m minimum"):Offset>10.?TEXT("Centre over flight well"):
            Pilot->VerticalSpeed < -5.?TEXT("Hold Alt for precision descent"):TEXT("Aligned  /  Alt + Ctrl to descend");
        DrawRect(Shade,20,126,510,40);
        DrawText(FString::Printf(TEXT("HANGAR %02d   |   Offset %.1f m   |   %s"),Pad,Offset,State),Cyan,32,134);
        if(!Landed){
            // Keep guidance over the roof until the pilot is inside the open well.
            const double Height=Offset>48.?FMath::Clamp(150.+Offset*.15,150.,400.):FMath::Clamp(AGL*.5,4.,150.);
            const FVector Gate=Deck+Frame.GetUnitAxis(EAxis::Z)*Height*100.;
            const FVector Pixel=Project(Gate);
            if((Gate-P).Dot(Pilot->Camera->GetForwardVector())>0. && Pixel.X>45 && Pixel.X<W-95 && Pixel.Y>80 && Pixel.Y<H-85){
                const float X=Pixel.X,Y=Pixel.Y;
                for(int Side:{-1,1}){
                    DrawLine(X+Side*19,Y-11,X+Side*19,Y+11,Cyan,2);
                    DrawLine(X+Side*19,Y-11,X+Side*11,Y-11,Cyan,2);
                    DrawLine(X+Side*19,Y+11,X+Side*11,Y+11,Cyan,2);
                }
                DrawText(FString::Printf(TEXT("%02d / %.0f m"),Pad,Height),Cyan,X+24,Y-9);
            }
        }
    }
    const FString Hint=Pilot->TransitHint();
    if(!Hint.IsEmpty())DrawText(Hint,Cyan,28,H-105);
    if(Pilot->NoticeUntil>GetWorld()->GetTimeSeconds()) DrawText(Pilot->Notice,White,28,H-76);
    if(Pilot->bInCabin) DrawText(TEXT("WASD Walk   F Use pilot seat / side hatch"),White,28,H-42);
    else DrawText(TEXT("X Cabin   N Navigation   R Scan   M Mark   F5 Save   F9 Continue   F Ship   Q/E Roll   V Atmosphere   F10 Developer"),White,28,H-42);
}
