#include "SurveyMode.h"
#include "SurveyOrbitalStation.h"
#include "StationResidence.h"

bool ASurveyPawn::UseResidence(APlayerController& PC,int Zone,FVector Eye,FVector Look)
{
    auto& R=*OrbitalStation->Residence;
    if(!R.Ready())return false;
    const bool Use=PC.WasInputKeyJustPressed(EKeys::F);
    const auto* Seat=R.Layout().Find(R.SavedState().Seat);
    if(Seat && Seat->Zone==Zone && Zone>0) {
        WheelEye=Seat->Seated;
        const FVector Up=-FVector(0,WheelEye.Y,WheelEye.Z).GetSafeNormal();
        const FVector Forward=FVector::VectorPlaneProject(Seat->Facing,Up).GetSafeNormal();
        const double Yaw=FMath::RadiansToDegrees(FMath::Atan2(WheelHeading.Dot(Up^Forward),WheelHeading.Dot(Forward)));
        WheelHeading=Forward.RotateAngleAxis(FMath::Clamp(Yaw,-118.,118.),Up);
        if(Use) {
            const FTransform Frame=OrbitalStation->WheelFrame();
            const FVector Out=Frame.TransformPosition(Seat->Approach),WorldUp=Frame.TransformVectorNoScale(Up);
            FHitResult Floor;
            // Choose a physically supported exit, including when a stall door has closed.
            const FVector Side=Frame.TransformVectorNoScale(Up^Forward);
            for(double Step:{0.,42.,-42.,82.,-82.}) {
                const FVector Candidate=Out+Side*Step;
                if(!GetWorld()->LineTraceSingleByChannel(Floor,Candidate-WorldUp*85.,Candidate-WorldUp*265.,ECC_GameTraceChannel1) ||
                    Floor.ImpactNormal.Dot(WorldUp)<.70)continue;
                const FVector At=Floor.ImpactPoint+WorldUp*MeridianHabitat::EyeM*100.;
                if(GetWorld()->OverlapBlockingTestByChannel(At-WorldUp*82.,FQuat::FindBetweenNormals(FVector::ZAxisVector,WorldUp),
                    ECC_GameTraceChannel1,FCollisionShape::MakeCapsule(29.,74.)))continue;
                R.Stand();WheelEye=Frame.InverseTransformPosition(At);PersonVelocity=FVector::ZeroVector;JumpSpeed=0.;bBootPlanted=false;break;
            }
        } else if(PC.WasInputKeyJustPressed(EKeys::E)) {
            FString Reply;R.Eat(Reply);Report(Reply);
        }
        R.HandLabel(Zone,R.SavedState().Seat.IsNone()?nullptr:Seat,WheelEye,{});
        PublishStationEye();return true;
    }
    auto* D=R.Focus(Zone,Eye,Look);
    if(D && Use) {
        FString Reply;R.Use(*D,Eye,Reply);Report(Reply);
        HandControl=D->Id;HandNotice=Reply;HandNoticeUntil=GetWorld()->GetTimeSeconds()+1.3;
        if(R.SavedState().Seat==D->Id) {
            WheelEye=D->Seated;WheelHeading=D->Facing;Pitch=0.;JumpSpeed=0.;PersonVelocity=FVector::ZeroVector;bBootPlanted=false;PublishStationEye();
        }
    }
    R.HandLabel(Zone,D,Eye,D && D->Id==HandControl && GetWorld()->GetTimeSeconds()<HandNoticeUntil?HandNotice:FString());
    return D && Use;
}
