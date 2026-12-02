#include "SurveySuit.h"
#include "CrewFoley.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"

void USurveySuit::FinishBodyBlend(bool Recorded,bool Reset,double Dt)
{
    if(Reset)
    {
        BlendFrom.Reset();BodyBlend=1.;
    }
    else if(Recorded!=WasRecorded)
    {
        BlendFrom=LastBodyPose;BodyBlend=0.;
    }
    WasRecorded=Recorded;
    if(BodyBlend<1. && BlendFrom.Num()==BoneSpaceTransforms.Num())
    {
        BodyBlend=FMath::Min(1.,BodyBlend+Dt/.17);
        const double Weight=FMath::SmoothStep(0.,1.,BodyBlend);
        for(int I=0;I<BoneSpaceTransforms.Num();++I)
            BoneSpaceTransforms[I].BlendWith(BlendFrom[I],1.-Weight);
        Rebuild();
    }
}

bool USurveySuit::RecordedPose(const FCrewPose& In,bool Reset)
{
    if(In.OnStairs || In.Seat>.001 || In.Reach>.005 || In.FeetTargets[0].IsSet() || In.FeetTargets[1].IsSet())
        return false;
    USkeletalMesh* Mesh=Cast<USkeletalMesh>(GetSkinnedAsset());
    const bool Enter=Reset || !WasRecorded;
    if(!Mesh || !Motion.Update(In,*Mesh,MotionAssets,Enter,BoneSpaceTransforms))return false;
    Rebuild();
    FinishBodyBlend(true,Reset,In.Dt);
    FitRecordedBoots(In,Enter);
    const FVector Ankles[]={ComponentPose[Joint(TEXT("foot_l"))].GetTranslation(),ComponentPose[Joint(TEXT("foot_r"))].GetTranslation()};
    Motion.RecordAnkles(Ankles,In.Dt,Enter);
    LastBodyPose=BoneSpaceTransforms;
    const double HeadZ=BindMarker(Joint(TEXT("head")),FVector(13.,0.,169.)).Z;
    // Keep the optical horizon steady on strides; follow the larger countermovement
    // and impact of the head during the jump, including the recovery after touchdown.
    const bool Jumping=In.JumpGather>=0. || !In.Grounded || Motion.CurrentTake().ToString().StartsWith(TEXT("Land"));
    const double Eye=Jumping?FMath::Clamp((HeadZ-162.)*.78,-27.,6.):FMath::Clamp((HeadZ-162.)*.34,-4.5,3.5);
    WalkingEyeZ=Reset?Eye:FMath::FInterpTo(WalkingEyeZ,Eye,In.Dt,Jumping?25.:14.);
    return true;
}

void USurveySuit::FitRecordedBoots(const FCrewPose& In,bool Reset)
{
    const FTransform Frame(In.Facing,In.Feet);
    const FVector Up=In.Facing.GetUpVector();
    const FVector Carry=In.MovingFrame && !Reset ? In.Feet-RecordedOrigin-In.Velocity*In.Dt : FVector::ZeroVector;
    FCollisionQueryParams Trace(SCENE_QUERY_STAT(CrewCapturedFoot),false,GetOwner());
    for(int I=0;I<2;++I)
    {
        if(Reset || !In.Grounded)
        {
            FootLatched[I]=false;FootHold[I]=0.;LastStepTime[I]=0.;
        }
        if(!In.Grounded)continue;
        const int Thigh=Joint(I?TEXT("thigh_r"):TEXT("thigh_l")),Shin=Joint(I?TEXT("calf_r"):TEXT("calf_l"));
        const int Foot=Joint(I?TEXT("foot_r"):TEXT("foot_l"));
        const FVector Heel=Frame.InverseTransformPosition(BootSurface(I)),Ball=Frame.InverseTransformPosition(BootSurface(I,true));
        const int Low=Heel.Z<Ball.Z?0:1;
        const FVector Pads[]={Heel,Ball};
        const double Lift=Pads[Low].Z;
        const FVector GroundProbe=Frame.TransformPosition(FVector(Pads[Low].X,Pads[Low].Y,0.));
        FHitResult Hit;
        const bool Solid=GetWorld()->LineTraceSingleByChannel(Hit,GroundProbe+Up*32.,GroundProbe-Up*37.,
            ECC_GameTraceChannel1,Trace) && Hit.ImpactNormal.Dot(Up)>.62;
        const double Floor=Solid?Frame.InverseTransformPosition(Hit.ImpactPoint).Z:0.;
        // The athlete in the source runs at 5 m/s. At the suited 3.5 m/s gait,
        // shorten the unloaded backswing while retaining its timing and support pose.
        const double Swing=In.JumpGather<0. ? FMath::SmoothStep(195.,335.,In.Velocity.Size())*
            FMath::SmoothStep(6.,34.,Lift) : 0.;
        RecordedAnchor[I]+=Carry;
        LastStepTime[I]+=In.Dt;
        const bool Was=FootLatched[I];
        if(Was)
        {
            const FVector Relative=Frame.InverseTransformPosition(RecordedAnchor[I]);
            const double Slip=FVector::Dist2D(Relative,Pads[AnchorMarker[I]]);
            if(Lift>4.0 || Slip>21.)FootLatched[I]=false;
            else if(AnchorMarker[I]!=Low && Pads[AnchorMarker[I]].Z>Lift+2.)
            {
                // Transfer the contact forward as the boot rolls onto the ball.
                RecordedAnchor[I]+=Frame.TransformVectorNoScale(Pads[Low]-Pads[AnchorMarker[I]]);
                AnchorMarker[I]=Low;
            }
        }
        // A passing boot can skim the surface after toe-off. It accepts body
        // weight again on the leading half of the stride, at the next strike.
        else if(Lift<2.3 && (!Motion.InStrideLoop() ||
            (ComponentPose[Foot].GetLocation()-BindPose[Foot].GetLocation()).Dot(
                In.Facing.UnrotateVector(In.Velocity).GetSafeNormal2D())>0.))
        {
            FootLatched[I]=true;AnchorMarker[I]=Low;
            RecordedAnchor[I]=Frame.TransformPosition(Pads[Low]);
            if(!Reset && LastStepTime[I]>.27 && In.Velocity.Size()>38.)
                CrewFoley::Play(this,In.MetalDeck?CrewFoley::Deck:Solid?CrewFoley::Paving:CrewFoley::Soil,
                    .28+FMath::Min(In.Velocity.Size()/590.,.45),I?1.035:.966);
            LastStepTime[I]=0.;
        }
        FootHold[I]=FMath::FInterpConstantTo(FootHold[I],FootLatched[I]?1.:0.,In.Dt,FootLatched[I]?23.:14.);
        const FVector Ankle=ComponentPose[Foot].GetLocation();
        FVector Shift=FVector::ZeroVector;
        if(FootHold[I]>.001)
        {
            Shift=Frame.InverseTransformPosition(RecordedAnchor[I])-Pads[AnchorMarker[I]];
            Shift.Z=0.;
            Shift=Shift.GetClampedToMaxSize(18.)*FootHold[I];
        }
        Shift.Z=Floor-FMath::Min(Lift,2.3)*FootHold[I]+FMath::Max(0.,-Lift)*(1.-FootHold[I])
            -.36*Swing*FMath::Max(0.,Lift-10.);
        const FVector Normal=Solid?Frame.InverseTransformVectorNoScale(Hit.ImpactNormal):FVector::UpVector;
        const FQuat Tilt=FQuat::Slerp(FQuat::Identity,FQuat::FindBetweenNormals(FVector::UpVector,Normal),FootHold[I]);
        const FQuat Rot=ComponentPose[Foot].GetRotation();
        const FVector Lever=Pads[Low]-Ankle;
        Shift+=Lever-Tilt.RotateVector(Lever);
        if(!Shift.IsNearlyZero(.01))
        {
            const FVector Pole=ComponentPose[Shin].GetLocation()-ComponentPose[Thigh].GetLocation();
            Solve(Thigh,Shin,Foot,Ankle+Shift,Pole);
        }
        const FQuat Boot=FQuat::Slerp(Rot,BindPose[Foot].GetRotation(),.26*Swing);
        Rotate(Foot,(Tilt*Boot*ComponentPose[Foot].GetRotation().Inverse()).GetNormalized());
        LastFoot[I]=Frame.TransformPosition(ComponentPose[Foot].GetLocation());
    }
}
