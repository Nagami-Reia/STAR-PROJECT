#include "SurveySuit.h"
#include "CrewPilotGrip.h"
#include "CrewStairs.h"
#include "CrewFoley.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "Engine/SkeletalMesh.h"
#include "SurveyGait.inl"

namespace
{
// Distal endpoints and glove radii from the skinned Surveyor bind mesh, in cm.
struct FGloveDigit { const TCHAR* Name; FVector Tip; double Radius; };
const FGloveDigit Digits[]={
    {TEXT("index"), {36.033,23.890,88.671},1.05},{TEXT("middle"),{34.851,23.012,86.260},1.10},
    {TEXT("ring"),{32.220,22.841,85.323},1.04},{TEXT("pinky"),{28.835,23.463,85.665},.93},
    {TEXT("thumb"),{32.713,21.739,96.216},1.25}};

FName DigitBone(int32 Side,int32 Finger,int32 Segment)
{
    struct FBones
    {
        FName Name[2][5][3];
        FBones()
        {
            for(int S=0;S<2;++S)for(int F=0;F<5;++F)for(int J=0;J<3;++J)
                Name[S][F][J]=FName(*FString::Printf(TEXT("%s_0%d_%s"),Digits[F].Name,J+1,S?TEXT("r"):TEXT("l")));
        }
    };
    static const FBones Table;
    return Table.Name[Side][Finger][Segment];
}
}

USurveySuit::USurveySuit(const FObjectInitializer& Init) : Super(Init)
{
    SetCanEverAffectNavigation(false);
    SetCollisionEnabled(ECollisionEnabled::NoCollision);
    SetAbsolute(true,true,false);
    SetSkinnedAssetAndUpdate(LoadObject<USkeletalMesh>(nullptr,TEXT("/Game/Survey/Crew/Surveyor")));
    VisibilityBasedAnimTickOption=EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
    BoundsScale=1.45f;
}

int32 USurveySuit::Joint(const TCHAR* Name) const { return GetBoneIndex(FName(Name)); }
void USurveySuit::ResetContacts()
{
    Initialised=false;
    LastBodyPose.Reset();
    FootLatched[0]=FootLatched[1]=false;
    WalkingEyeZ=0.;LastSupportedHipZ.Reset();RecordedPelvisDrop=StairHipDrop=0.;
}

FVector USurveySuit::BindMarker(int32 Bone,FVector MeshPoint) const
{
    return ComponentPose[Bone].TransformPosition(BindPose[Bone].InverseTransformPosition(MeshPoint));
}

FVector USurveySuit::FingerJoint(int32 Side,int32 Finger,int32 Segment) const
{
    const int32 Bone=GetBoneIndex(DigitBone(Side,Finger,FMath::Min(Segment,2)));
    if(!ComponentPose.IsValidIndex(Bone))return GetComponentLocation();
    FVector Position=ComponentPose[Bone].GetLocation();
    if(Segment==3)
    {
        FVector Tip=Digits[Finger].Tip;
        if(!Side) Tip.Y=-Tip.Y;
        Position=BindMarker(Bone,Tip);
    }
    return GetComponentTransform().TransformPosition(Position);
}

FVector USurveySuit::GloveSurface(int32 Side,bool Fingertip) const
{
    const int32 B=Joint(Fingertip?(Side?TEXT("index_03_r"):TEXT("index_03_l")):(Side?TEXT("hand_r"):TEXT("hand_l")));
    if(!ComponentPose.IsValidIndex(B))return GetComponentLocation();
    const double Sign=Side?1.:-1.;
    const FVector Ref=Fingertip?FVector(36.033,Sign*23.890,88.671):FVector(25.316,Sign*25.803,94.325);
    return GetComponentTransform().TransformPosition(BindMarker(B,Ref));
}

FVector USurveySuit::BootSurface(int32 Side,bool Ball) const
{
    const int32 B=Joint(Ball?(Side?TEXT("ball_r"):TEXT("ball_l")):(Side?TEXT("foot_r"):TEXT("foot_l")));
    if(!ComponentPose.IsValidIndex(B)) return GetComponentLocation();
    return GetComponentTransform().TransformPosition(BindMarker(B,FVector(Ball?14.5:-.5,Side?12.:-12.,0.)));
}

FVector USurveySuit::SuitPanelSurface() const
{
    // Crown of the centre key on the sloping chest control module.
    return GetComponentTransform().TransformPosition(BindMarker(Joint(TEXT("chest")),FVector(18.96,1.,137.35)));
}

void FCrewPose::TouchFlightKey(FVector Local,const FTransform& Hull,double Amount)
{
    PointingHand=Local.Y< -10.?0:1;
    const FVector Rest=Hull.InverseTransformPosition(HandTargets[PointingHand].GetValue());
    FVector Path=FMath::Lerp(Rest,Local,Amount);
    Path+=FVector(-4.,0.,4.)*FMath::Sin(UE_PI*Amount);
    HandTargets[PointingHand]=Hull.TransformPosition(Path);
    SeatedLean=FVector(40.,FMath::Clamp(Local.Y*.59,-26.,26.),5.5)*Amount;
    Pointing=Amount;
}

void FCrewPose::FaceWorkSurface(FVector Target,double Amount)
{
    RailHand=INDEX_NONE;
    const FVector Up=Facing.GetUpVector();
    const FVector To=FVector::VectorPlaneProject(Target-Feet,Up).GetSafeNormal();
    if(To.IsNearlyZero())return;
    const FQuat Towards=FRotationMatrix::MakeFromZX(Up,To.RotateAngleAxis(-32.,Up)).ToQuat();
    Facing=FQuat::Slerp(Facing,Towards,Amount).GetNormalized();
    StandingLean=FVector(12.,6.,-7.)*Amount;
}

void FCrewPose::FollowStairRail(double Progress,FVector Centre,FVector Along,const FCrewStairExtension& Flight,const FTransform& Hull)
{
    StairPhase=Progress*8.*UE_PI;
    const double End=-double(Flight.Risers)/8.;
    const double Blend=Flight.Risers?FMath::SmoothStep(End+.025,End+.14,Progress)*(1.-FMath::SmoothStep(.67,.80,Progress)):CrewStairs::RailWeight(Progress);
    const bool Down=Along.Y>0.;
    RailHand=Down?1:0;
    HandWeight[RailHand]=Blend*FMath::SmoothStep(.25,.80,FMath::Abs(Along.Y));
    Reach=1.;
    const double Y=Centre.Y+(Down?14.:-22.);
    FVector Centreline=CrewStairs::RailCentre(Y);
    FVector A=CrewStairs::RailCentre(235.),B=CrewStairs::RailCentre(413.);
    if(Flight.Risers && Y>=413.)
    {
        const FVector Low=Flight.Rail(Flight.Risers),High=Flight.Rail(0);
        A=Y>=High.Y?High:B;
        B=Y>=High.Y?Low:High;
        Centreline=FMath::ClosestPointOnSegment(FVector(Centre.X,Y,Centre.Z)+Flight.Up*86.,A,B);
    }
    const FVector Tangent=(B-A).GetSafeNormal(UE_SMALL_NUMBER,FVector::RightVector);
    const double Ahead=(Centreline-Centre).Dot(Along);
    HandWeight[RailHand]*=FMath::SmoothStep(-1.,9.,Ahead);
    const FVector Slide=Down?Tangent:-Tangent;
    const double Start=(A-Centreline).Dot(Slide),EndSlide=(B-Centreline).Dot(Slide);
    RailTravel=FVector2D(FMath::Min(Start,EndSlide),FMath::Max(Start,EndSlide));
    RailAxis=Hull.TransformVectorNoScale(Slide);
    const FVector Over=FVector::VectorPlaneProject(FVector::UpVector,Tangent).GetSafeNormal();
    // Palm rests on the upper, inboard quadrant of the 52 mm tube.
    HandTargets[RailHand]=Hull.TransformPosition(Centreline+2.6*(Over+FVector(.24,0.,0.)).GetSafeNormal());
}

void USurveySuit::Rebuild()
{
    const auto& Ref=GetSkinnedAsset()->GetRefSkeleton();
    for(int32 I=0;I<BoneSpaceTransforms.Num();++I)
    {
        const int32 P=Ref.GetParentIndex(I);
        ComponentPose[I]=P==INDEX_NONE?BoneSpaceTransforms[I]:BoneSpaceTransforms[I]*ComponentPose[P];
    }
}

void USurveySuit::Rotate(int32 Bone,const FQuat& Delta)
{
    if(Bone==INDEX_NONE) return;
    const int32 Parent=GetSkinnedAsset()->GetRefSkeleton().GetParentIndex(Bone);
    const FQuat ParentQ=Parent==INDEX_NONE?FQuat::Identity:ComponentPose[Parent].GetRotation();
    BoneSpaceTransforms[Bone].SetRotation((ParentQ.Inverse()*Delta*ComponentPose[Bone].GetRotation()).GetNormalized());
    const auto& Ref=GetSkinnedAsset()->GetRefSkeleton();
    for(int32 I:Descendants[Bone])
    {
        const int32 P=Ref.GetParentIndex(I);
        ComponentPose[I]=P<0?BoneSpaceTransforms[I]:BoneSpaceTransforms[I]*ComponentPose[P];
    }
}

void USurveySuit::Solve(int32 A,int32 B,int32 C,FVector Target,FVector Pole,double LateralLimit)
{
    if(A<0 || B<0 || C<0) return;
    const FVector Start=ComponentPose[A].GetLocation(), Bend=ComponentPose[B].GetLocation(), End=ComponentPose[C].GetLocation();
    const double L1=FVector::Dist(Start,Bend), L2=FVector::Dist(Bend,End);
    const FVector Dir=(Target-Start).GetSafeNormal();
    const double Dist=FMath::Clamp(FVector::Dist(Start,Target),FMath::Abs(L1-L2)+.1,L1+L2-.1);
    if(Dir.IsZero() || Dist<1.) return;
    const double Along=(L1*L1-L2*L2+Dist*Dist)/(2.*Dist);
    FVector Plane=FVector::VectorPlaneProject(Pole,Dir).GetSafeNormal();
    const double Radius=FMath::Sqrt(FMath::Max(0.,L1*L1-Along*Along));
    if(LateralLimit<DBL_MAX && Radius>.01)
    {
        // The elbow tracks the ribs. Keep the bending plane on the same side
        // of the arm even when the wrist passes directly beneath the shoulder.
        const FVector Lateral=FVector::VectorPlaneProject(FVector::RightVector,Dir);
        const double Width=Lateral.Size();
        if(Width>.01)
        {
            const FVector Out=Lateral/Width;
            const double ElbowY=FMath::Clamp(Dir.Y*Along+.58*Radius*Width*FMath::Sign(Pole.Y),-LateralLimit,LateralLimit);
            const double Side=FMath::Clamp((ElbowY-Dir.Y*Along)/(Radius*Width),-1.,1.);
            Plane=Out*Side+Out.Cross(Dir)*FMath::Sqrt(1.-Side*Side);
        }
    }
    const FVector JointGoal=Start+Dir*Along+Plane*Radius;
    Rotate(A,FQuat::FindBetweenNormals((Bend-Start).GetSafeNormal(),(JointGoal-Start).GetSafeNormal()));
    const FVector BendNow=ComponentPose[B].GetLocation();
    Rotate(B,FQuat::FindBetweenNormals((ComponentPose[C].GetLocation()-BendNow).GetSafeNormal(),
        (Start+Dir*Dist-BendNow).GetSafeNormal()));
}

void USurveySuit::LevelBoot(int32 Foot,FVector Normal,double Toe)
{
    if(Foot<0) return;
    const FQuat Goal=FQuat::FindBetweenNormals(FVector::ZAxisVector,Normal.GetSafeNormal())*
        FQuat(FVector::YAxisVector,FMath::DegreesToRadians(Toe));
    // Keep the imported foot joint's bind axis even if the FBX uses a rolled bone.
    Rotate(Foot,(Goal*BindPose[Foot].GetRotation()*ComponentPose[Foot].GetRotation().Inverse()).GetNormalized());
}

void USurveySuit::ShapeGrip(int32 Side,const FTransform& Grip,double Weight)
{
    const int32 Upper=Joint(Side?TEXT("upperarm_r"):TEXT("upperarm_l"));
    const int32 Elbow=Joint(Side?TEXT("lowerarm_r"):TEXT("lowerarm_l"));
    const int32 Hand=Joint(Side?TEXT("hand_r"):TEXT("hand_l"));
    if(Upper<0 || Elbow<0 || Hand<0) return;
    const double Sign=Side?1.:-1.;
    const FVector BindAlong=FVector(.70,Sign*.05,-.71).GetSafeNormal();
    const FVector BindNormal(-.03516,-Sign*.99874,.03567);
    const FQuat BindFrame=FRotationMatrix::MakeFromXY(BindAlong,BindNormal).ToQuat();
    const FQuat PadFrame=FRotationMatrix::MakeFromXY(CrewPilotGrip::FingerDirection(Side),-CrewPilotGrip::Radial(Side)).ToQuat();
    const FQuat Turn=(Grip.GetRotation()*PadFrame*BindFrame.Inverse()).GetNormalized();
    const FVector BindPad(25.316,Sign*25.803,94.325);
    // The angled stick crosses a flat, 7.4 cm wide sewn palm pad.
    const FVector Pad= CrewPilotGrip::PalmContact(Side) + CrewPilotGrip::Radial(Side)*(Side?.105:0.);
    const FVector Wrist=Grip.TransformPosition(Pad)-Turn.RotateVector(BindPad-BindPose[Hand].GetLocation());
    Solve(Upper,Elbow,Hand,FMath::Lerp(ComponentPose[Hand].GetLocation(),Wrist,Weight),FVector(-.65,Sign,-.15));
    const FQuat PalmRotation=(Turn*BindPose[Hand].GetRotation()*ComponentPose[Hand].GetRotation().Inverse()).GetNormalized();
    Rotate(Hand,FQuat::Slerp(FQuat::Identity,PalmRotation,Weight));
    for(int32 F=0;F<UE_ARRAY_COUNT(Digits);++F)
    {
        const bool Thumb=F==4;
        const int32 Joints[]={GetBoneIndex(DigitBone(Side,F,0)),GetBoneIndex(DigitBone(Side,F,1)),
                              GetBoneIndex(DigitBone(Side,F,2))};
        if(Joints[0]<0 || Joints[1]<0 || Joints[2]<0) continue;
        FVector Tip=Digits[F].Tip; Tip.Y*=Sign;
        for(int32 J=0;J<3;++J)
        {
            const int32 Bone=Joints[J];
            const FVector Start=ComponentPose[Bone].GetLocation();
            const FVector End=J<2 ? ComponentPose[Joints[J+1]].GetLocation() : BindMarker(Bone,Tip);
            const double Length=FVector::Dist(Start,End);
            if(Length<.1) continue;
            const double Axial=Thumb ? (Side ? (J==0?.18:J==1?-.05:-.16) : (J==0?-.26:-.23)) : (F-1.5)*.025;
            const FVector Wrap=CrewPilotGrip::SegmentDirection(Side,Grip.InverseTransformPosition(Start),Length,
                Digits[F].Radius*(J==0 ? .95 : J==1 ? .86 : .79)+(Thumb && !Side?.022:0.),Axial,Thumb);
            const FQuat Bend=FQuat::FindBetweenNormals((End-Start)/Length,Grip.TransformVectorNoScale(Wrap));
            Rotate(Bone,FQuat::Slerp(FQuat::Identity,Bend,Weight));
        }
    }
}

void USurveySuit::RestOnRail(int32 Side,FVector Contact,FVector Axis,FVector2D Travel,double Weight)
{
    const double Sign=Side?1.:-1.;
    const int Upper=Joint(Side?TEXT("upperarm_r"):TEXT("upperarm_l"));
    const int Elbow=Joint(Side?TEXT("lowerarm_r"):TEXT("lowerarm_l"));
    const int Hand=Joint(Side?TEXT("hand_r"):TEXT("hand_l"));
    const FVector Above=FVector::VectorPlaneProject(FVector::UpVector,Axis).GetSafeNormal();
    const FVector Across=Axis.Cross(Above)*(-Sign);
    const FVector Normal=(Above-Across*.24).GetSafeNormal();
    const FQuat Rest=FRotationMatrix::MakeFromXY(FVector(.70,Sign*.05,-.71),FVector(-.03516,-Sign*.99874,.03567)).ToQuat();
    const FQuat PalmFrame=FRotationMatrix::MakeFromXY(Across+Axis*.55,-Normal).ToQuat();
    const FQuat Orient=(PalmFrame*Rest.Inverse()).GetNormalized();
    const FVector RefPad(25.316,Sign*25.803,94.325);
    FVector Wrist=Contact-Orient.RotateVector(RefPad-BindPose[Hand].GetLocation());
    // The hand slides along the rail as the feet transfer load to the next tread.
    const FVector UpperPos=ComponentPose[Upper].GetLocation(),ElbowPos=ComponentPose[Elbow].GetLocation();
    const double Reach=FVector::Dist(UpperPos,ElbowPos)+FVector::Dist(ElbowPos,ComponentPose[Hand].GetLocation())-1.8;
    const FVector Delta=Wrist-UpperPos;
    const double Span=FMath::Sqrt(FMath::Max(0.,Reach*Reach-FVector::VectorPlaneProject(Delta,Axis).SizeSquared()));
    const double AxialDistance=Delta.Dot(Axis);
    const double Slide=FMath::Clamp(FMath::Clamp(0.,-AxialDistance-Span,-AxialDistance+Span),Travel.X,Travel.Y);
    Wrist+=Slide*Axis;
    const FVector Centre=Contact+Slide*Axis-Normal*2.6;
    Solve(Upper,Elbow,Hand,FMath::Lerp(ComponentPose[Hand].GetLocation(),Wrist,Weight),FVector(.16,Sign*.09,-1.),12.);
    const FQuat Turn=Orient*BindPose[Hand].GetRotation()*ComponentPose[Hand].GetRotation().Inverse();
    Rotate(Hand,FQuat::Slerp(FQuat::Identity,Turn.GetNormalized(),Weight));
    for(int F=0;F<UE_ARRAY_COUNT(Digits);++F)
    {
        const bool Thumb=F==4;
        FVector BindTip=Digits[F].Tip;
        if(!Side)BindTip.Y=-BindTip.Y;
        for(int J=0;J<3;++J)
        {
            const int Bone=GetBoneIndex(DigitBone(Side,F,J));
            const FVector Start=ComponentPose[Bone].GetLocation();
            const FVector End=J<2?ComponentPose[GetBoneIndex(DigitBone(Side,F,J+1))].GetLocation():BindMarker(Bone,BindTip);
            const FVector Radial=FVector::VectorPlaneProject(Start-Centre,Axis);
            const double D=Radial.Size(),Length=FVector::Dist(Start,End);
            if(D<.05 || Length<.05)continue;
            const FVector Out=Radial/D;
            const FVector Around=Axis.Cross(Out)*(Thumb?Sign:-Sign);
            const double Along=Thumb?.52:.22;
            const double Planar=Length*FMath::Sqrt(1.-Along*Along);
            const double Radius=2.6+Digits[F].Radius*(1.-.10*J);
            const double NextR2=Radius*Radius+FMath::Square(.5*Planar);
            const double Angle=FMath::Min(FMath::Clamp((D*D+Planar*Planar-NextR2)/(2.*D*Planar),-.93,.97),
                FMath::Sqrt(FMath::Max(0.,1.-FMath::Square(Radius/D))));
            const FVector Dir=(Around*FMath::Sqrt(1.-Angle*Angle)-Out*Angle)*(Planar/Length)+Axis*Along;
            Rotate(Bone,FQuat::Slerp(FQuat::Identity,FQuat::FindBetweenNormals((End-Start)/Length,Dir),Weight));
        }
    }
}

void USurveySuit::UpdateDetailFloor(const FTransform& SuitFrame)
{
    // Animation expands the culling bounds beyond the suit. Base the closest
    // useful detail on the projected body height, independent of those bounds.
    const auto* PC=GetWorld()->GetFirstPlayerController();
    const auto* Camera=PC?PC->PlayerCameraManager.Get():nullptr;
    if(!Camera || GetForcedLOD()>0) return;
    const FVector Chest=SuitFrame.TransformPosition(FVector(0.,0.,107.));
    const double HalfAngle=FMath::DegreesToRadians(FMath::Clamp(double(Camera->GetFOVAngle()),5.,165.)*.5);
    const double Range=FVector::Distance(Camera->GetCameraLocation(),Chest)*FMath::Tan(HalfAngle);
    constexpr double Cuts[]={238.,680.,1540.};
    int32 Level=DetailFloor;
    while(Level<UE_ARRAY_COUNT(Cuts) && Range>Cuts[Level]*1.06) ++Level;
    while(Level>0 && Range<Cuts[Level-1]*.94) --Level;
    if(Level!=DetailFloor)
    {
        DetailFloor=Level;
        OverrideMinLOD(Level);
    }
}

void USurveySuit::Pose(const FCrewPose& In)
{
#if !UE_BUILD_SHIPPING
    for(int32 Side=0;Side<2;++Side)
    {
        RecordedGrips[Side]=In.HandTargets[Side];
        RecordedReach[Side]=FMath::Clamp(In.HandWeight[Side]*In.Reach,0.,1.);
        RecordedPoint[Side]=In.PointingHand==Side?In.Pointing:0.;
    }
#endif
    if(!GetSkinnedAsset() || !IsRegistered()) return;
    const auto& Ref=GetSkinnedAsset()->GetRefSkeleton();
    if(!Ref.GetNum()) return;
    const double Dt=FMath::Clamp(In.Dt,0.,.12);
    const auto Frame=FTransform(In.Facing,In.Feet);
    SetWorldTransform(Frame);
    UpdateDetailFloor(Frame);
    BoneSpaceTransforms=Ref.GetRefBonePose();
    ComponentPose.SetNumUninitialized(BoneSpaceTransforms.Num());
    Rebuild();
    if(BindPose.Num()!=ComponentPose.Num())
    {
        BindPose=ComponentPose;
        Descendants.SetNum(ComponentPose.Num());
        for(int32 I=0;I<ComponentPose.Num();++I)
            for(int32 J=I;J>=0;J=Ref.GetParentIndex(J))Descendants[J].Add(I);
    }
    const bool BodyReset=LastBodyPose.IsEmpty() || (!In.MovingFrame && FVector::DistSquared(RecordedOrigin,In.Feet)>FMath::Square(200.));
    AnimateLoad(In,BodyReset);
    if(BodyReset || !In.OnStairs) StairHipDrop=0.;
    if(RecordedPose(In,BodyReset))
    {
        RecordedOrigin=In.Feet;
        SettleCabinBoots(In,true,BodyReset);
        FinishPose(In);
        return;
    }
    const bool CarryStride=WasRecorded && !BodyReset && In.Grounded && In.CabinDatum.IsSet() && In.Seat<.005;
    if(WasRecorded)Initialised=false;
    RecordedOrigin=In.Feet;
    WalkingEyeZ=FMath::FInterpTo(WalkingEyeZ,0.,Dt,12.);
    const FVector Up=In.Facing.GetUpVector();
    const FVector V=Frame.InverseTransformVectorNoScale(In.Velocity);
    const double Speed=FVector2D(V.X,V.Y).Size();
    if(Initialised && In.MovingFrame)
    {
        const FVector Carry=In.Feet-LastOrigin-In.Velocity*Dt;
        for(auto& Anchor:Planted) Anchor+=Carry;
        for(auto& Foot:LastFoot) Foot+=Carry;
        for(auto& Start:SwingStart) Start+=Carry;
        SettleFrom+=Carry;
        LastOrigin+=Carry;
    }
    const bool Reset=!Initialised || FVector::DistSquared(LastOrigin,In.Feet)>FMath::Square(200.);
    const FVector Forward=In.Facing.GetForwardVector();
    const double Turn=Reset?0.:FMath::Abs(FMath::Atan2(Up.Dot(LastForward.Cross(Forward)),LastForward.Dot(Forward)));
    const double Travel=Reset?0.:FVector::VectorPlaneProject(In.Feet-LastOrigin,Up).Size();
    LastOrigin=In.Feet;
    LastForward=Forward;
    if(Reset)
    {
        for(int I=0;I<2;++I)
        {
            if(!CarryStride)LastFoot[I]=Frame.TransformPosition(FVector(-2.,I?13.:-13.,10.5));
            Planted[I]=SwingStart[I]=LastFoot[I];
            Stance[I]=CarryStride?FootLatched[I]:true;
        }
        Phase=CarryStride && !FootLatched[0] && FootLatched[1]?.60:.10;
        Initialised=true; WasGrounded=In.Grounded; WasWalking=CarryStride;
        Moving=Lean=LandingDepth=0.; SettlingFoot=INDEX_NONE;
    }
    const bool Walking=In.Grounded && !In.OnStairs && In.Seat<.005 && !In.FeetTargets[0].IsSet();
    const double StepSpeed=Dt>.0001?FMath::Max(Speed,19.*Turn/Dt):Speed;
    const bool Standing=Walking && StepSpeed<5.;
    const double RunMix=FMath::SmoothStep(167.,325.,Speed);
    const double WalkCycle=FMath::Lerp(61.,137.,FMath::SmoothStep(0.,145.,StepSpeed));
    const double Cycle=FMath::Lerp(WalkCycle,FMath::Clamp(190.+.12*(Speed-190.),182.,225.),RunMix);
    if(Walking) Phase=FMath::Fmod(Phase+FMath::Max(Travel,19.*Turn)/Cycle,1.);
    Moving=FMath::FInterpTo(Moving,Walking?FMath::Clamp(StepSpeed/110.,0.,1.):0.,Dt,9.);
    const double Accel=Dt>.0001 && !Reset?(V.X-SpeedLast)/Dt:0.;
    SpeedLast=V.X;
    Lean=FMath::FInterpTo(Lean,Walking?FMath::Clamp(Accel*.007+V.X*.012,-8.,11.):0.,Dt,6.);
    if(!WasGrounded && In.Grounded && !Reset)
    {
        LandingTime=0.;
        LandingDepth=FMath::Clamp(-LastVertical*.050,0.,10.);
    }
    LastVertical=V.Z;WasGrounded=In.Grounded;
    LandingTime=FMath::Min(LandingTime+Dt,.32);
    const double Landing=FMath::Square(FMath::Sin(UE_PI*LandingTime/.32))*LandingDepth;
    if(!Standing) SettlingFoot=INDEX_NONE;
    else if(SettlingFoot==INDEX_NONE)
    {
        double Furthest=8.;
        for(int I=0;I<2;++I)
        {
            const FVector Local=Frame.InverseTransformPosition(LastFoot[I]);
            const double Offset=FVector::Dist2D(Local,FVector(-2.,I?13.:-13.,0.))+
                FMath::Max(0.,Local.Z-10.5)*2.+(Stance[I]?0.:16.);
            if(Offset>Furthest) {Furthest=Offset; SettlingFoot=I;}
        }
        if(SettlingFoot!=INDEX_NONE) {SettleFrom=LastFoot[SettlingFoot];SettleTime=0.;}
    }
    if(SettlingFoot!=INDEX_NONE) SettleTime=FMath::Min(1.,SettleTime+Dt/.27);
    const double Index=Phase*32.;
    const int A=FMath::FloorToInt(Index)%32, B=(A+1)%32;
    auto Track=[&](int Channel){
        const double Walk=FMath::Lerp(SurveyGait::Walk[A][Channel],SurveyGait::Walk[B][Channel],float(Index-A));
        const double Run=FMath::Lerp(SurveyGait::Run[A][Channel],SurveyGait::Run[B][Channel],float(Index-A));
        return FMath::Lerp(Walk,Run,RunMix);
    };
    const double Wave=FMath::Sin(Phase*2.*UE_PI);
    FVector SeatedLean=In.SeatedLean;
    if(In.GripFrames[0].IsSet() && In.Seat>0.)
    {
        const FVector Lever=Frame.InverseTransformPosition(In.GripFrames[0]->TransformPosition(CrewPilotGrip::PalmContact(0)));
        // The forward end of the quadrant lies beyond a relaxed pilot's arm span.
        const double Follow=FMath::Clamp((Lever.X-54.)*1.24,0.,12.)*In.Seat*(1.-In.Pointing);
        SeatedLean+=FVector(Follow,-.18*Follow,0.);
    }
    const int32 Hips=Joint(TEXT("pelvis"));
    const double BodyReach=In.StairPhase.IsSet()?FMath::Clamp(In.StandingLean.X/12.,0.,1.):In.Reach;
    if(Hips>=0)
    {
        const int32 P=Ref.GetParentIndex(Hips);
        const double GroundReach=BodyReach*(1.-In.Seat);
        const FVector TravelHip=FVector(-3.*GroundReach+3.5*In.Seat-1.4*Landing/10.,(Track(1)*.44-1.75*Wave)*Moving,
            -2.+(Track(0)*.81-2.8-2.*RunMix)*Moving-46.*In.Seat-7.*GroundReach-Landing)+SeatedLean*FVector(.34,.16,1.)+
            In.StandingLean*FVector(.30,.30,1.);
        BoneSpaceTransforms[Hips].AddToTranslation(P<0?TravelHip:ComponentPose[P].InverseTransformVector(TravelHip));
        Rebuild();
        Rotate(Hips,FQuat(FVector::ZAxisVector,FMath::DegreesToRadians(-4.8*FMath::Cos(Phase*2.*UE_PI)*Moving))*
            FQuat(FVector::XAxisVector,FMath::DegreesToRadians(2.5*Wave*Moving)));
    }
    Rotate(Joint(TEXT("spine")),FQuat(FVector::XAxisVector,FMath::DegreesToRadians(-In.StandingLean.Y))*
        FQuat(FVector::YAxisVector,FMath::DegreesToRadians(Lean+8.*BodyReach-8.*In.Seat+In.StandingLean.X)));
    if(In.Seat>.01)
    {
        Rotate(Joint(TEXT("spine")),FQuat(FVector::YAxisVector,FMath::DegreesToRadians(8.*In.Seat+SeatedLean.X*.63)));
        Rotate(Joint(TEXT("chest")),FQuat(FVector::XAxisVector,FMath::DegreesToRadians(-SeatedLean.Y*.43))*
            FQuat(FVector::YAxisVector,FMath::DegreesToRadians(SeatedLean.X*.38)));
    }
    Rotate(Joint(TEXT("chest")),FQuat(FVector::ZAxisVector,FMath::DegreesToRadians(8.*FMath::Cos(Phase*2.*UE_PI)*Moving))*
        FQuat(FVector::XAxisVector,FMath::DegreesToRadians(-3.2*Wave*Moving)));
    const int32 Thigh[]={Joint(TEXT("thigh_l")),Joint(TEXT("thigh_r"))};
    const int32 Calf[]={Joint(TEXT("calf_l")),Joint(TEXT("calf_r"))};
    const int32 Boots[]={Joint(TEXT("foot_l")),Joint(TEXT("foot_r"))};
    const int32 Upper[]={Joint(TEXT("upperarm_l")),Joint(TEXT("upperarm_r"))};
    const int32 Elbow[]={Joint(TEXT("lowerarm_l")),Joint(TEXT("lowerarm_r"))};
    const int32 Hands[]={Joint(TEXT("hand_l")),Joint(TEXT("hand_r"))};
    const int32 Mode=In.OnStairs?1:In.Seat>.005?2:In.Grounded?0:3;
    const bool Changed=!Reset && LastMode!=INDEX_NONE && Mode!=LastMode;
    LastMode=Mode;
    ModeTime=Changed?0.:Reset?1.:FMath::Min(1.,ModeTime+Dt/.19);
    FVector Ankles[2],Normals[2];
    double Pitches[2],BallFlex[2];
    for(int I=0;I<2;++I)
    {
        const double Side=I?1.:-1., Part=FMath::Fmod(Phase+.5*I,1.);
        const int Channel=2+5*I;
        const double Contact=FMath::Lerp(.605,.395,RunMix);
        const double Swing=FMath::Clamp((Part-Contact)/(1.-Contact),0.,1.);
        const bool Support=Standing?SettlingFoot!=I:Part<=Contact;
        const FVector Direction=FVector(V.X,V.Y,0.).GetSafeNormal();
        constexpr double SoleToAnkle=10.5;
        const FVector Neutral(-2.,Side*13.,SoleToAnkle);
        FVector Ankle=Neutral, Normal=FVector::UpVector;
        bool HardSurface=false;
        double Toe=0.,ToeFlex=0.;
        if(In.FeetTargets[I].IsSet())
        {
            FVector FootToAnkle(0.,0.,SoleToAnkle);
            if(In.PedalNormals[I].IsSet())
            {
                Normal=FMath::Lerp(FVector::UpVector,Frame.InverseTransformVectorNoScale(In.PedalNormals[I].GetValue()),In.FootWeight).GetSafeNormal();
                FootToAnkle=FQuat::FindBetweenNormals(FVector::UpVector,Normal).RotateVector(FVector(-15.,0.,SoleToAnkle));
            }
            Ankle=FMath::Lerp(FMath::Lerp(Neutral,FVector(42.,Side*17.,6.),In.Seat),
                Frame.InverseTransformPosition(In.FeetTargets[I].GetValue())+FootToAnkle,In.FootWeight);
        }
        else if(In.Seat>.001)
            Ankle=FMath::Lerp(Neutral,FVector(42.,Side*17.,6.),In.Seat);
        else if(!In.Grounded)
            Ankle+=FVector(5.+(I?3.:-3.)*Wave,0.,FMath::Clamp(6.+V.Z*.030,2.,14.));
        else
        {
            const FVector HeelStrike=Neutral+Direction*Cycle*Contact*.5*Moving;
            if(Standing && SettlingFoot==I)
            {
                const double E=FMath::SmoothStep(0.,1.,SettleTime);
                Ankle=FMath::Lerp(Frame.InverseTransformPosition(SettleFrom),Neutral,E);
                Planted[I]=Frame.TransformPosition(Ankle);
            }
            else if(Support)
            {
                if(!WasWalking || (!Stance[I] && Standing)) Planted[I]=LastFoot[I];
                else if(!Stance[I] || FVector::DistSquared(Planted[I],In.Feet)>FMath::Square(104.))
                    Planted[I]=Frame.TransformPosition(HeelStrike);
                Ankle=Frame.InverseTransformPosition(Planted[I]);
            }
            else
            {
                if(Stance[I] || !WasWalking) SwingStart[I]=LastFoot[I];
                const FVector Predicted=HeelStrike+Direction*(1.-Swing)*(1.-Contact)*Cycle*Moving;
                Ankle=FMath::Lerp(Frame.InverseTransformPosition(SwingStart[I]),Predicted,FMath::SmoothStep(0.,1.,Swing));
            }
            FHitResult Hit;
            FCollisionQueryParams Trace(SCENE_QUERY_STAT(SuitSole),false,GetOwner());
            const FVector Point=Frame.TransformPosition(FVector(Ankle.X,Ankle.Y,0.));
            Ankle.Z=SoleToAnkle;
            if(In.FindSupport(*GetWorld(),Trace,Point,33.,42.,.59,Hit))
            {
                HardSurface=true;
                Normal=Frame.InverseTransformVectorNoScale(Hit.ImpactNormal);
                Ankle.Z=Frame.InverseTransformPosition(Hit.ImpactPoint).Z+SoleToAnkle/FMath::Max(.59,Normal.Z);
            }
            if(Standing && SettlingFoot==I)
            {
                const double Height=FMath::Max(0.,Frame.InverseTransformPosition(SettleFrom).Z-Ankle.Z);
                Ankle.Z+=Height*(1.-FMath::SmoothStep(0.,1.,SettleTime))+4.2*FMath::Sin(UE_PI*SettleTime);
            }
            else if(!Standing)
            {
                const double StancePart=Part/Contact;
                const double TravelForward=FMath::Clamp(Direction.X,-1.,1.);
                const double ContactPitch=-13.*(1.-FMath::SmoothStep(0.,.21,StancePart))
                    +30.*FMath::SmoothStep(.52,1.,StancePart);
                Toe=(Support ? ContactPitch : FMath::Lerp(30.,-13.,FMath::SmoothStep(0.,.84,Swing)))*Moving*TravelForward;
                if(!Support)
                {
                    const double Arc=FMath::Sin(UE_PI*Swing);
                    Ankle.Z+=(FMath::Clamp(Track(Channel+3),0.,37.)*.58+4.8*Arc)*Arc*Moving;
                }
                // Roll about the heel or forefoot and flex the skinned toe at the sole split.
                const FVector Pivot(Toe>0.?15.:-10.,0.,-SoleToAnkle);
                const FQuat Rock(FVector::YAxisVector,FMath::DegreesToRadians(Toe));
                Ankle+=FQuat::FindBetweenNormals(FVector::UpVector,Normal).RotateVector(Pivot-Rock.RotateVector(Pivot));
                ToeFlex=FMath::Max(0.,Toe)*(Support?1.:1.-FMath::SmoothStep(0.,.45,Swing));
            }
        }
        if(!Reset && !Stance[I] && Support && In.Grounded && !In.OnStairs && In.Seat<.01 && Moving>.25)
            CrewFoley::Play(this,In.MetalDeck?CrewFoley::Deck:HardSurface?CrewFoley::Paving:CrewFoley::Soil,
                .28+FMath::Clamp(Speed/550.,0.,.45),I?1.035:.966);
        if(Changed)
            FootTransition[I]=(Frame.InverseTransformPosition(LastFoot[I])-Ankle).GetClampedToMaxSize(40.);
        if(ModeTime<1.)
        {
            Ankle+=FootTransition[I]*(1.-FMath::SmoothStep(0.,1.,ModeTime));
            Ankle.Z+=FMath::Min(5.,FootTransition[I].Size2D()*.14)*FMath::Sin(UE_PI*ModeTime);
        }
        Stance[I]=Support && Walking;
        Ankles[I]=Ankle; Normals[I]=Normal; Pitches[I]=Toe; BallFlex[I]=ToeFlex;
    }
    if(SettleTime>=1. && SettlingFoot!=INDEX_NONE)
    {
        Stance[SettlingFoot]=true;
        SettlingFoot=INDEX_NONE;
    }
    WasWalking=Walking;
    if(Hips>=0 && (In.OnStairs || (Walking && Moving>.01)))
    {
        double Lower=0.;
        for(int I=0;I<2;++I)
        {
            const FVector Hip=ComponentPose[Thigh[I]].GetLocation();
            const double Leg=FVector::Dist(Hip,ComponentPose[Calf[I]].GetLocation())+
                FVector::Dist(ComponentPose[Calf[I]].GetLocation(),ComponentPose[Boots[I]].GetLocation())-1.;
            const double Height=FMath::Sqrt(FMath::Max(0.,Leg*Leg-FVector::DistSquared2D(Hip,Ankles[I])));
            Lower=FMath::Max(Lower,Hip.Z-Ankles[I].Z-Height);
        }
        if(In.OnStairs)
        {
            // Flex as far as the supporting leg needs. Straighten gradually
            // when the other boot clears a nosing and stops limiting reach.
            StairHipDrop=FMath::Max(Lower,StairHipDrop-32.*Dt);
            Lower=StairHipDrop;
        }
        if(Lower>0.)
        {
            const int32 P=Ref.GetParentIndex(Hips);
            const FVector Drop(0.,0.,-Lower);
            BoneSpaceTransforms[Hips].AddToTranslation(P<0?Drop:ComponentPose[P].InverseTransformVector(Drop));
            Rebuild();
        }
    }
    for(int I=0;I<2;++I)
    {
        const double Side=I?1.:-1.;
        const int Channel=2+5*I;
        Solve(Thigh[I],Calf[I],Boots[I],Ankles[I],FVector(1.,Side*.13,0.));
        LevelBoot(Boots[I],Normals[I],Pitches[I]);
        if(In.BootFacing[I].IsSet())
        {
            const FVector Direction=Frame.InverseTransformVectorNoScale(*In.BootFacing[I]);
            Rotate(Boots[I],FQuat(FVector::UpVector,FMath::Atan2(Direction.Y,Direction.X)));
        }
        if(BallFlex[I]>.01)
            Rotate(Joint(I?TEXT("ball_r"):TEXT("ball_l")),FQuat(FVector::YAxisVector,FMath::DegreesToRadians(-BallFlex[I])));
        LastFoot[I]=Frame.TransformPosition(ComponentPose[Boots[I]].GetLocation());
        if(Hands[I]<0 || Upper[I]<0 || Elbow[I]<0) continue;
        FVector Palm=ComponentPose[Hands[I]].GetLocation();
        Palm+=FVector(4.,Side*(2.+Moving),2.+Moving*Track(Channel+1)*.72)+
            FVector(V.X,V.Y,0.).GetSafeNormal()*(Track(Channel)*Moving*.78);
        Palm=FMath::Lerp(Palm,FVector(39.,Side*24.,84.),In.Seat);
        const double Weight=FMath::Clamp(In.Reach*In.HandWeight[I],0.,1.);
        const bool Gripping=In.HandTargets[I].IsSet() && Weight>.005;
        if(In.StairPhase.IsSet())
        {
            const double Swing=FMath::Cos(In.StairPhase.GetValue())*Side;
            const FVector Shoulder=ComponentPose[Upper[I]].GetLocation();
            const FVector Wrist=Shoulder+FVector(10.+8.*Swing,Side*4.,-50.+1.5*Swing);
            if(In.RailHand==I || !Gripping)
            {
                Solve(Upper[I],Elbow[I],Hands[I],Wrist,FVector(-.22,Side*.15,-1.),12.);
                if(Gripping)
                    RestOnRail(I,Frame.InverseTransformPosition(In.HandTargets[I].GetValue()),
                        Frame.InverseTransformVectorNoScale(In.RailAxis),In.RailTravel,Weight);
                continue;
            }
            Palm=Wrist;
        }
        FName MiddleName(I?TEXT("middle_01_r"):TEXT("middle_01_l"));
        const int Knuckle=GetBoneIndex(MiddleName);
        const double Point=I==In.PointingHand?In.Pointing:0.;
        auto ContactPad=[&]()->FVector
        {
            const FVector PalmPad=Frame.InverseTransformPosition(GloveSurface(I));
            return Point<=0.?PalmPad:FMath::Lerp(PalmPad,Frame.InverseTransformPosition(GloveSurface(I,true)),Point);
        };
        FVector GripDirection=FVector::ForwardVector;
        if(Gripping)
        {
            const FVector Grip=I==1 && In.SuitControl?Frame.InverseTransformPosition(SuitPanelSurface()):
                Frame.InverseTransformPosition(In.HandTargets[I].GetValue());
            GripDirection=(Grip-ComponentPose[Upper[I]].GetLocation()).GetSafeNormal();
            const FVector Wrist=ComponentPose[Hands[I]].GetLocation();
            const double PalmLength=FVector::Dist(ContactPad(),Wrist);
            Palm=FMath::Lerp(Palm,Grip-GripDirection*PalmLength,Weight);
        }
        FVector BendPole(-.6,Side,0.);
        if(I==1 && In.StairPhase.IsSet() && In.StandingLean.X>0.)
        {
            // Keep the sleeve on the operator's side of the hatch while the
            // hand turns the latch. The elbow drops beside the torso.
            const double Working=FMath::Clamp(In.StandingLean.X/12.,0.,1.);
            BendPole=FMath::Lerp(FVector(-.22,Side*.15,-1.),FVector(-.7,-.38,-1.),Working);
        }
        Solve(Upper[I],Elbow[I],Hands[I],Palm,BendPole);
        if(Gripping && Knuckle>=0)
        {
            const FVector Fingers=(ContactPad()-ComponentPose[Hands[I]].GetLocation()).GetSafeNormal();
            Rotate(Hands[I],FQuat::Slerp(FQuat::Identity,FQuat::FindBetweenNormals(Fingers,GripDirection),Weight));
            const double Wrap=In.GripFrames[I].IsSet()?Weight*(1.-FMath::SmoothStep(0.,.55,Point)):0.;
            if(Wrap>0.) ShapeGrip(I,In.GripFrames[I].GetValue().GetRelativeTransform(Frame),Wrap);
            if(Wrap>=.999)continue;
            for(int F=0;F<UE_ARRAY_COUNT(Digits);++F)
            {
                const int Base=GetBoneIndex(DigitBone(I,F,0)),Mid=GetBoneIndex(DigitBone(I,F,1)),Tip=GetBoneIndex(DigitBone(I,F,2));
                if(Base<0 || Mid<0 || Tip<0) continue;
                const FVector First=(ComponentPose[Mid].GetLocation()-ComponentPose[Base].GetLocation()).GetSafeNormal();
                const FVector Second=(ComponentPose[Tip].GetLocation()-ComponentPose[Mid].GetLocation()).GetSafeNormal();
                const FVector Axis=FVector::CrossProduct(First,Second).GetSafeNormal();
                if(Axis.IsNearlyZero()) continue;
                const double Curl=Weight*(1.-Wrap)*(F==0?1.-Point:1.);
                Rotate(Base,FQuat(Axis,FMath::DegreesToRadians(24.*Curl)));
                Rotate(Mid,FQuat(Axis,FMath::DegreesToRadians(37.*Curl)));
                Rotate(Tip,FQuat(Axis,FMath::DegreesToRadians(19.*Curl)));
            }
        }
    }
    FinishBodyBlend(false,BodyReset,Dt);
    SettleCabinBoots(In,false,BodyReset);
    LastBodyPose=BoneSpaceTransforms;
    FinishPose(In);
}

void USurveySuit::FinishPose(const FCrewPose& In)
{
    // Add the breathing and load response after the base motion is cached.
    // Constrained poses use their original hand, eye and pedal references.
    if(!In.FirstPerson && !In.OnStairs && In.Seat<.001 && In.Reach<.001 &&
       !In.HandTargets[0].IsSet() && !In.HandTargets[1].IsSet() && In.Grounded)
    {
        const FQuat Carry=FQuat(FVector::YAxisVector,FMath::DegreesToRadians(ChestPitch))*
            FQuat(FVector::XAxisVector,FMath::DegreesToRadians(ChestRoll));
        Rotate(Joint(TEXT("chest")),Carry);
        Rotate(Joint(TEXT("neck")),FQuat::Slerp(FQuat::Identity,Carry.Inverse(),.74));
    }
    Rotate(Joint(TEXT("neck")),FQuat(FVector::ZAxisVector,FMath::DegreesToRadians(FMath::Clamp(In.LookYaw,-52.,52.)*.48)));
    const int32 Head=Joint(TEXT("head"));
    Rotate(Head,FQuat(FVector::ZAxisVector,FMath::DegreesToRadians(FMath::Clamp(In.LookYaw,-52.,52.)*.52))*
        FQuat(FVector::YAxisVector,FMath::DegreesToRadians(-FMath::Clamp(In.LookPitch,-38.,35.))));

    EyeMotion=FVector::ZeroVector;
    if(In.Seat>=.99 && Head>=0)
    {
        const FVector Eye=BindMarker(Head,FVector(13.,0.,169.));
        if(In.Pointing<.001 || !RestEye.IsSet()) RestEye=Eye;
        else EyeMotion=Eye-RestEye.GetValue();
    }
    else RestEye.Reset();
    WalkingEyeShift=FVector::ZeroVector;
    if(In.FirstPerson && Head>=0 && In.Seat<.001)
    {
        const FVector Eye=BindMarker(Head,FVector(15.,0.,169.));
        WalkingEyeShift=GetComponentTransform().TransformVectorNoScale(FVector(Eye.X-8.,Eye.Y,0.).GetClampedToMaxSize(32.));
    }
    if(In.FirstPerson && Head>=0)
    {
        // Derive the eye from the full pose before hiding the helmet and the
        // exposed end of the neck inside the pressure collar.
        const int32 Neck=Joint(TEXT("neck"));
        BoneSpaceTransforms[Neck>=0?Neck:Head].SetScale3D(FVector(.001));
    }
#if !UE_BUILD_SHIPPING
    if(In.SuitControl && In.HandTargets[1].IsSet())RecordedGrips[1]=SuitPanelSurface();
#endif
    MarkRefreshTransformDirty();
    if(In.FirstPerson!=bLastEyes)
    {
        bLastEyes=In.FirstPerson;
        RefreshBoneTransforms(nullptr);
    }
}

