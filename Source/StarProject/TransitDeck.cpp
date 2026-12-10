#include "SurveyMode.h"
#include "SurveyPort.h"
#include "Camera/CameraComponent.h"
#include "ProceduralMeshComponent.h"

FVector ASurveyPawn::TransitSavePosition() const
{
    // Restore on a supported landing even when a saved moving car is elsewhere.
    if(Port && LiftBank!=INDEX_NONE)return Port->StopEye(Port->TransferLifts[LiftBank].Target);
    if(Port && TravelTarget!=INDEX_NONE)return Port->StopEye(TravelTarget);
    if(Port && bRiding)return Port->StationExit(Port->CityBound());
    return GetActorLocation();
}

void ASurveyPawn::BoardDeck(const FTransform& Frame,FVector Local)
{
    DeckEye=Local;
    DeckHeading=Frame.InverseTransformVectorNoScale(Heading).GetSafeNormal2D(UE_SMALL_NUMBER,FVector::ForwardVector);
    JumpSpeed=VerticalSpeed=0.;PersonVelocity=FVector::ZeroVector;
    Heading=Frame.TransformVectorNoScale(DeckHeading);
    SetActorLocationAndRotation(Frame.TransformPosition(DeckEye),Frame.GetRotation()*DeckHeading.Rotation().Quaternion());
    Camera->SetRelativeRotation(FRotator(Pitch,0,0));
}

bool ASurveyPawn::TryWalkAboard()
{
    const FVector P=GetActorLocation();
    const int Stop=Port->NearbyInteriorStop(P);
    for(int Bank=0;Bank<UE_ARRAY_COUNT(Port->TransferLifts);++Bank){
        const auto& Lift=Port->TransferLifts[Bank];
        if(Lift.Here!=Stop || (Lift.Phase!=ASurveyPort::ETransferPhase::Open &&
            Lift.Phase!=ASurveyPort::ETransferPhase::Opening))continue;
        const FTransform Frame=Lift.Cabin->GetComponentTransform();
        const FVector Eye=Frame.InverseTransformPosition(P);
        if(Eye.X>188. || Eye.X< -140. || FMath::Abs(Eye.Y)>83. || Eye.Z<130. || Eye.Z>285.)return false;
        LiftBank=Bank;
        BoardDeck(Frame,{Eye.X,Eye.Y,FMath::Max(175.,Eye.Z)});
        return true;
    }
    // Once the leaves have opened wide enough to walk through, the car is
    // already motionless even if the final opening animation is still playing.
    const auto* Line=Stop>=0?Port->Services.Find(Port->Stops()[Stop].Network):nullptr;
    const bool Metro=Line && (Port->MetroAt(Stop) || (Line->Duration>0. && Line->Destination==Stop &&
        Line->Elapsed>=Line->Duration-Port->DoorSeconds));
    if(!Metro && (Port->Progress*100.<100.-Port->DoorSeconds || Port->NearbyStation(P)!=int(Port->CityBound())))return false;
    const int Coach=Metro?Stop:INDEX_NONE;
    const FTransform Frame=Port->CoachFrame(Coach);
    const FVector Eye=Frame.InverseTransformPosition(P);
    const double Across=Eye.Y*Port->BoardingSide(Coach);
    // Capture over the upper end of the physical sill, before the first foot
    // probe could fall between the platform and the collision-free coach mesh.
    if(FMath::Abs(Eye.X)>80. || Across>228. || Across<110. || Eye.Z<139. || Eye.Z>252.)return false;
    bRiding=!Metro;TravelTarget=Coach;bWalkOn=true;
    BoardDeck(Frame,{Eye.X,Eye.Y,191.});
    return true;
}

bool ASurveyPawn::TickTransitDeck(APlayerController& PC,float Dt)
{
    const bool Elevator=LiftBank!=INDEX_NONE;
    if(!Elevator && !bRiding && (TravelTarget<0 || !Port->Services.Contains(Port->Stops()[TravelTarget].Network)))return false;
    const bool Controls=!NavigationPanel.IsValid();
    if(Controls && PC.WasInputKeyJustPressed(EKeys::F5) && WriteCheckpoint())Report(TEXT("Checkpoint saved"));
    if(Controls && PC.WasInputKeyJustPressed(EKeys::F9) && ContinueCheckpoint())return true;
    if(Controls && PC.WasInputKeyJustPressed(EKeys::N))OpenNavigation();
    auto Leave=[&](FVector P){
        SetActorLocation(P);
        Heading=FVector::VectorPlaneProject(Heading,P.GetSafeNormal()).GetSafeNormal();
        SetActorRotation(FRotationMatrix::MakeFromZX(P.GetSafeNormal(),Heading).ToQuat());
        JumpSpeed=VerticalSpeed=0.;PersonVelocity=FVector::ZeroVector;
        LiftBank=TravelTarget=INDEX_NONE;bRiding=bWalkOn=false;
    };
    const auto* Lift=Elevator?&Port->TransferLifts[LiftBank]:nullptr;
    const bool Docked=Elevator?Lift->Phase==ASurveyPort::ETransferPhase::Open:
        bRiding?!Port->IsMoving():Port->MetroAt(TravelTarget);
    // T on the platform preserves the existing automatic set-down. A walk-on
    // passenger may remain in the vehicle for the return working.
    if(!Elevator && Docked && !bWalkOn){
        if(!bRiding)Report(Port->Stops()[TravelTarget].Label);
        Leave(TransitSavePosition());
        return true;
    }
    const FTransform Frame=Elevator?Lift->Cabin->GetComponentTransform():Port->CoachFrame(TravelTarget);
    float Dx=0.f,Dy=0.f;
    if(Controls)PC.GetInputMouseDelta(Dx,Dy);
    DeckHeading=DeckHeading.RotateAngleAxis(Dx*.16,FVector::UpVector).GetSafeNormal2D();
    Pitch=FMath::Clamp(Pitch+Dy*.16,-85.,85.);
    const auto Key=[&](FKey K){return int(Controls && PC.IsInputKeyDown(K));};
    const FVector Move=(DeckHeading*(Key(EKeys::W)-Key(EKeys::S))+
        (FVector::UpVector^DeckHeading)*(Key(EKeys::D)-Key(EKeys::A))).GetClampedToMaxSize(1.);
    const double Speed=Elevator?230.:290.;
    FVector Next=DeckEye+Move*(Speed*FMath::Min(Dt,.08f));
    const double Side=Elevator?1.:Port->BoardingSide(TravelTarget);
    if(Elevator){
        const bool Door=Docked && FMath::Abs(Next.Y)<=77.;
        Next.X=FMath::Clamp(Next.X,-126.,Door?265.:152.);
        const double Limit=Next.X>152.?77.:192.;
        Next.Y=FMath::Clamp(Next.Y,-Limit,Limit);
    }else{
        // 16.4 m express / 9.6 m district. Seats start at |y|=.95 m,
        // poles at |x|=1.20 m. Slide along the occupied seat rows while
        // allowing lateral movement through the two-metre centre vestibule.
        const double End=bRiding?715.:375.;
        const double Limit=FMath::Abs(DeckEye.Y)>62.?(FMath::Abs(DeckEye.Y)>100.?76.:96.):End;
        Next.X=FMath::Clamp(Next.X,-Limit,Limit);
        const double Width=FMath::Abs(Next.X)>96.?62.:FMath::Abs(Next.X)>76.?100.:153.;
        const bool Door=Docked && FMath::Abs(Next.X)<=76.;
        Next.Y=Side*FMath::Clamp(Next.Y*Side,-Width,Door?269.:Width);
    }
    const bool Jump=Controls && PC.WasInputKeyJustPressed(EKeys::SpaceBar);
    FSurveyGravity::MoveOnDeck(Next.Z,JumpSpeed,Elevator?175.:191.,Elevator?277.:FMath::Abs(Next.Y)>115.?222.:245.,Jump,Dt);
    PersonVelocity=(Next-DeckEye)/FMath::Max(.001f,Dt);
    VerticalSpeed=JumpSpeed*.01;DeckEye=Next;
    Heading=Frame.TransformVectorNoScale(DeckHeading);
    SetActorLocationAndRotation(Frame.TransformPosition(DeckEye),Frame.GetRotation()*DeckHeading.Rotation().Quaternion());
    Camera->SetRelativeRotation(FRotator(Pitch,0,0));
    if(!Docked)return true;
    if((Elevator && Next.X>=241.) || (!Elevator && Next.Y*Side>=239.)){
        FVector Step=Next;Step.Z=Elevator?175.:191.;
        Leave(Frame.TransformPosition(Step));
        return true;
    }
    const bool Use=Controls && PC.WasInputKeyJustPressed(EKeys::F);
    if(Elevator){
        if(Use && FVector::Dist(Next,FVector(-162,0,152))<219.)OpenLiftDirectory();
    }else if(Use || (Controls && PC.WasInputKeyJustPressed(EKeys::T))){
        if(Next.Y*Side>148.)Report(TEXT("Step clear of the doors"));
        else if(bRiding)Port->RequestTrip(int(Port->CityBound()));
        else if(const int To=Port->RequestMetro(TravelTarget);To!=INDEX_NONE)TravelTarget=To;
    }
    return true;
}
