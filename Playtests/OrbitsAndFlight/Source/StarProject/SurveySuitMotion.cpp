#include "SurveySuit.h"
#include "CrewFoley.h"
#include "CrewCabinDeck.h"
#include "SurveyMode.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"

bool FCrewPose::FindSupport(UWorld& World,const FCollisionQueryParams& Query,FVector Probe,double Above,double Below,double MinNormal,FHitResult& Hit) const
{
    const FVector Up=Facing.GetUpVector();
    FVector Point;
    if(CabinDatum.IsSet() && CrewCabinDeck::Contact(*CabinDatum,Probe,Point))
    {
        const double Delta=(Point-Probe).Dot(Up);
        if(Delta<=Above && Delta>=-Below)
        {
            Hit.ImpactPoint=Point;Hit.ImpactNormal=CabinDatum->GetUnitAxis(EAxis::Z);
            return Hit.ImpactNormal.Dot(Up)>=MinNormal;
        }
    }
    return World.LineTraceSingleByChannel(Hit,Probe+Up*Above,Probe-Up*Below,ECC_GameTraceChannel1,Query) &&
        Hit.ImpactNormal.Dot(Up)>=MinNormal;
}

void USurveySuit::AnimateLoad(const FCrewPose& In,bool Reset)
{
    const double Dt=FMath::Clamp(In.Dt,0.,.10);
    const FVector Local=In.Facing.UnrotateVector(In.Velocity);
    const double Speed=FVector2D(Local.X,Local.Y).Size();
    if(Reset)
    {
        ChestRoll=ChestPitch=BreathPhase=0.;
        PreviousStrideSpeed=Speed;
    }
    if(Dt<UE_SMALL_NUMBER) return;
    const double Effort=FMath::SmoothStep(40.,390.,Speed);
    BreathPhase=FMath::Fmod(BreathPhase+Dt*(1.46+.96*Effort),2.*UE_PI);
    const double Rise=FMath::Sin(BreathPhase)+.16*FMath::Sin(2.*BreathPhase);
    const double Accel=FMath::Clamp((Speed-PreviousStrideSpeed)/Dt,-700.,700.);
    PreviousStrideSpeed=Speed;
    const double Free=In.Grounded && !In.OnStairs ? (1.-In.Seat)*(1.-In.Reach) : 0.;
    const double Pitch=Rise*(.44-.20*Effort)+Accel*.002*FMath::Clamp(Local.X/75.,-1.,1.);
    const double Roll=-FMath::Clamp(Local.Y*.004,-.88,.88)+.11*FMath::Cos(BreathPhase);
    const double Blend=1.-FMath::Exp(-Dt*8.5);
    ChestPitch=FMath::Lerp(ChestPitch,Free*Pitch,Blend);
    ChestRoll=FMath::Lerp(ChestRoll,Free*Roll,Blend);
}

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
    SupportRecordedWeight(In,Enter);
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
        const bool Solid=In.FindSupport(*GetWorld(),Trace,GroundProbe,32.,37.,.62,Hit);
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
            {
                CrewFoley::Play(this,In.MetalDeck?CrewFoley::Deck:Solid?CrewFoley::Paving:CrewFoley::Soil,
                    .28+FMath::Min(In.Velocity.Size()/590.,.45),I?1.035:.966);
                if(!In.MetalDeck)
                    if(auto* Pilot=Cast<ASurveyPawn>(GetOwner()))
                    {
                        const FVector GroundUp=Solid?Hit.ImpactNormal:Up;
                        const FVector Sole=Solid?Hit.ImpactPoint:GroundProbe;
                        const FVector Fore=Frame.TransformVectorNoScale(Ball-Heel);
                        Pilot->DisturbGround(RecordedAnchor[I],GroundUp,.46+.0028*In.Velocity.Size(),
                            Sole+FVector::VectorPlaneProject(Fore,GroundUp)*(Low?-.5:.5),Fore);
                    }
            }
            LastStepTime[I]=0.;
        }
        // The heel or ball takes weight where it actually strikes. Release can roll off gradually.
        FootHold[I]=FootLatched[I]?1.:FMath::FInterpConstantTo(FootHold[I],0.,In.Dt,14.);
        const FVector Ankle=ComponentPose[Foot].GetLocation();
        FVector Shift=FVector::ZeroVector;
        if(FootHold[I]>.001)
        {
            Shift=Frame.InverseTransformPosition(RecordedAnchor[I])-Pads[AnchorMarker[I]];
            Shift.Z=0.;
            Shift=Shift.GetClampedToMaxSize(21.)*FootHold[I];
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

void USurveySuit::SettleCabinBoots(const FCrewPose& In,bool Recorded,bool Reset)
{
    const FTransform Frame(In.Facing,In.Feet);
    const bool Standing=In.CabinDatum.IsSet() && In.Grounded && In.Seat<.005 && !In.OnStairs;
    for(int Side=0;Side<2;++Side)
    {
        if(Reset)CabinPad[Side].Reset();
        if(!Standing || !(Recorded?FootLatched[Side]:Stance[Side])){CabinPad[Side].Reset();continue;}
        const FTransform& Deck=*In.CabinDatum;
        const FVector Heel=BootSurface(Side),Toe=BootSurface(Side,true);
        const FVector Up=Deck.GetUnitAxis(EAxis::Z);
        const int Lower=(Toe-Heel).Dot(Up)<0.?1:0;
        if(Recorded || !CabinPad[Side].IsSet())
        {
            CabinMarker[Side]=Recorded?AnchorMarker[Side]:Lower;
            FVector Point;
            if(!CrewCabinDeck::Contact(Deck,CabinMarker[Side]?Toe:Heel,Point)){CabinPad[Side].Reset();continue;}
            CabinPad[Side]=Deck.InverseTransformPosition(Point);
            if(Recorded)continue;
        }
        else if(Lower!=CabinMarker[Side] && FMath::Abs((Toe-Heel).Dot(Up))>2.)
        {
            // Hand the load between the heel and ball around the existing shoe, in the deck plane.
            const FVector Offset=Deck.InverseTransformVectorNoScale(Lower?Toe-Heel:Heel-Toe);
            CabinPad[Side].GetValue()+=FVector(Offset.X,Offset.Y,0.);CabinMarker[Side]=Lower;
        }
        const FVector Target=Deck.TransformPosition(*CabinPad[Side]);
        const FVector Correction=Frame.InverseTransformVectorNoScale(Target-(CabinMarker[Side]?Toe:Heel));
        const int Foot=Joint(Side?TEXT("foot_r"):TEXT("foot_l"));
        const int Knee=Joint(Side?TEXT("calf_r"):TEXT("calf_l"));
        const int Thigh=Joint(Side?TEXT("thigh_r"):TEXT("thigh_l"));
        const FQuat Rotation=ComponentPose[Foot].GetRotation();
        Solve(Thigh,Knee,Foot,ComponentPose[Foot].GetTranslation()+Correction,
            ComponentPose[Knee].GetTranslation()-ComponentPose[Thigh].GetTranslation());
        Rotate(Foot,(Rotation*ComponentPose[Foot].GetRotation().Inverse()).GetNormalized());
        LastFoot[Side]=Frame.TransformPosition(ComponentPose[Foot].GetTranslation());
    }
}

void USurveySuit::SupportRecordedWeight(const FCrewPose& In,bool Reset)
{
    if(Reset){RecordedPelvisDrop=0.;LastSupportedHipZ.Reset();}
    const int Hips=Joint(TEXT("pelvis"));
    if(Hips<0)return;
    const double RawHip=ComponentPose[Hips].GetTranslation().Z;
    const bool Jump=In.JumpGather>=0. || !In.Grounded || Motion.CurrentTake().ToString().StartsWith(TEXT("Land"));
    if(!Jump && !FootLatched[0] && !FootLatched[1] && RecordedPelvisDrop<.005)
    {LastSupportedHipZ=RawHip;return;}
    const FTransform Frame(In.Facing,In.Feet);
    const FVector Up=In.Facing.GetUpVector();
    const int Thigh[]={Joint(TEXT("thigh_l")),Joint(TEXT("thigh_r"))};
    const int Shin[]={Joint(TEXT("calf_l")),Joint(TEXT("calf_r"))};
    const int Foot[]={Joint(TEXT("foot_l")),Joint(TEXT("foot_r"))};
    FVector Goals[2],Poles[2];
    FQuat BootRotation[2];
    FCollisionQueryParams Query(SCENE_QUERY_STAT(SuitedLoadSurface),true,GetOwner());
    double RequiredDrop=0.;
    for(int Side=0;Side<2;++Side)
    {
        Goals[Side]=ComponentPose[Foot[Side]].GetLocation();
        BootRotation[Side]=ComponentPose[Foot[Side]].GetRotation();
        const FVector Hip=ComponentPose[Thigh[Side]].GetLocation();
        const FVector Knee=ComponentPose[Shin[Side]].GetLocation();
        Poles[Side]=Knee-Hip;
        if(!FootLatched[Side])continue;
        FVector Support=Frame.InverseTransformPosition(RecordedAnchor[Side]);Support.Z=0.;
        const FVector Probe=Frame.TransformPosition(Support);
        FHitResult Hit;
        if(!In.FindSupport(*GetWorld(),Query,Probe,42.,48.,.61,Hit))continue;
        const FVector Marker=Frame.InverseTransformPosition(BootSurface(Side,AnchorMarker[Side]!=0));
        const double Length=(Knee-Hip).Size()+(Goals[Side]-Knee).Size()-.22;
        Goals[Side]+=Frame.InverseTransformPosition(Hit.ImpactPoint)-Marker;
        const double Vertical=FMath::Sqrt(FMath::Max(0.,Length*Length-FVector::DistSquared2D(Hip,Goals[Side])));
        RequiredDrop=FMath::Max(RequiredDrop,Hip.Z-Goals[Side].Z-Vertical);
    }
    const double Previous=RecordedPelvisDrop;
    RecordedPelvisDrop=FMath::Clamp(FMath::Max(RequiredDrop,Previous-85.*In.Dt),0.,14.);
    double Hip=RawHip-RecordedPelvisDrop;
    if(Jump && LastSupportedHipZ.IsSet())
    {
        // The support leg extends at the suited push-off rate. Releasing a spring-loaded knee
        // across a long graphics frame must preserve the preceding body pose at toe-off.
        Hip=FMath::Clamp(Hip,LastSupportedHipZ.GetValue()-245.*In.Dt,LastSupportedHipZ.GetValue()+185.*In.Dt);
        if(RequiredDrop>0.)Hip=FMath::Min(Hip,RawHip-FMath::Min(RequiredDrop,14.));
    }
    LastSupportedHipZ=Hip;
    if(FMath::Abs(Hip-RawHip)>.005)
    {
        const int Parent=GetSkinnedAsset()->GetRefSkeleton().GetParentIndex(Hips);
        const FVector Offset(0.,0.,Hip-RawHip);
        BoneSpaceTransforms[Hips].AddToTranslation(Parent<0?Offset:ComponentPose[Parent].InverseTransformVector(Offset));
        Rebuild();
    }
    for(int Side=0;Side<2;++Side)
    {
        if(In.Grounded && (!Jump || FootLatched[Side]) && FVector::DistSquared(Goals[Side],ComponentPose[Foot[Side]].GetLocation())>.0001)
        {
            Solve(Thigh[Side],Shin[Side],Foot[Side],Goals[Side],Poles[Side]);
            Rotate(Foot[Side],(BootRotation[Side]*ComponentPose[Foot[Side]].GetRotation().Inverse()).GetNormalized());
        }
        LastFoot[Side]=Frame.TransformPosition(ComponentPose[Foot[Side]].GetLocation());
    }
}
