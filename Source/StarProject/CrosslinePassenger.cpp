#include "SurveyMode.h"
#include "StationCity.h"
#include "SurveyOrbitalStation.h"
#include "Camera/CameraComponent.h"

bool ASurveyPawn::TickCrossline(APlayerController& PC,float Dt)
{
    auto& City=*OrbitalStation->City;
    if(PC.WasInputKeyJustPressed(EKeys::F5))WriteCheckpoint();
    if(PC.WasInputKeyJustPressed(EKeys::F9) && ContinueCheckpoint())return true;
    float Dx,Dy;PC.GetInputMouseDelta(Dx,Dy);
    WheelHeading=FVector::VectorPlaneProject(WheelHeading,FVector::ZAxisVector).GetSafeNormal(UE_SMALL_NUMBER,FVector::XAxisVector);
    WheelHeading=WheelHeading.RotateAngleAxis(Dx*.16,FVector::ZAxisVector);Pitch=FMath::Clamp(Pitch+Dy*.16,-85.,85.);
    const FVector Move=(WheelHeading*(int(PC.IsInputKeyDown(EKeys::W))-int(PC.IsInputKeyDown(EKeys::S)))+
        (FVector::ZAxisVector^WheelHeading)*(int(PC.IsInputKeyDown(EKeys::D))-int(PC.IsInputKeyDown(EKeys::A)))).GetClampedToMaxSize(1.);
    FVector Next=WheelEye+Move*(290.*FMath::Min(Dt,.08f));
    const bool Door=City.OpenAt(City.At) && FMath::Abs(Next.Y)<102.;
    Next.X=FMath::Clamp(Next.X,Door?-275.:-177.,170.);Next.Y=FMath::Clamp(Next.Y,-631.,631.);
    // Two rows of fixed end seats leave the central door aisle clear.
    if(FMath::Abs(Next.Y)>268. && FMath::Abs(Next.Y)<620.)Next.X=FMath::Min(Next.X,57.);
    FSurveyGravity::MoveOnDeck(Next.Z,JumpSpeed,175.,280.,PC.WasInputKeyJustPressed(EKeys::SpaceBar),Dt);
    PersonVelocity=Move*290.+FVector::ZAxisVector*JumpSpeed;
    WheelEye=Next;PublishStationEye();
    if(Door && Next.X< -247.) {BoardStationFrame(City.At);return true;}
    const FVector Look=City.TrainFrame().InverseTransformVectorNoScale(Camera->GetForwardVector());
    if(PC.WasInputKeyJustPressed(EKeys::F) && City.AtCabinButton(WheelEye,Look))City.Depart();
    return true;
}
