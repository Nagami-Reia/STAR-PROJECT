#include "CrewMotion.h"
#include "SurveySuit.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimationPoseData.h"
#include "Animation/AttributesRuntime.h"
#include "Engine/SkeletalMesh.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace
{
enum class EMotion { Idle,Move,Start,Stop,Pivot,Turn,LaunchStand,LaunchMove,LandStand,LandMove,Fall };

struct FMotionSample
{
    double Time;
    FVector2D Speed,Future;
    double Turn;
    FVector Ankle[2],Velocity[2];
};
struct FTake
{
    FName Name;
    EMotion Kind;
    TArray<FMotionSample> Frames;
    double LoopStart=0.,LoopEnd=0.;
    bool Running=false;
    const FMotionSample& At(double Time) const
    {
        return Frames[FMath::Clamp(FMath::RoundToInt(Time*10.),0,Frames.Num()-1)];
    }
    void FindStrideLoop()
    {
        if(Kind!=EMotion::Move || Frames.Num()<10)return;
        const double Length=Frames.Last().Time;
        double Best=DBL_MAX;
        for(const FMotionSample& A:Frames)
        {
            if(A.Time<.20 || A.Time>Length*.5)continue;
            for(const FMotionSample& B:Frames)
            {
                if(B.Time-A.Time<Length*.48 || B.Time>Length-.09)continue;
                double Error=0.;
                for(int Side=0;Side<2;++Side)
                    Error+=FVector::DistSquared(A.Ankle[Side],B.Ankle[Side])+
                        .008*FVector::DistSquared(A.Velocity[Side],B.Velocity[Side]);
                if(Error<Best){Best=Error;LoopStart=A.Time;LoopEnd=B.Time;}
            }
        }
    }
};
const TArray<FTake>& Library()
{
    static const TArray<FTake> Data=[]
    {
        const TMap<FString,EMotion> Kinds={{TEXT("Idle"),EMotion::Idle},{TEXT("Move"),EMotion::Move},
            {TEXT("Start"),EMotion::Start},{TEXT("Stop"),EMotion::Stop},{TEXT("Pivot"),EMotion::Pivot},
            {TEXT("Turn"),EMotion::Turn},{TEXT("LaunchStand"),EMotion::LaunchStand},{TEXT("LaunchMove"),EMotion::LaunchMove},
            {TEXT("LandStand"),EMotion::LandStand},{TEXT("LandMove"),EMotion::LandMove},{TEXT("Fall"),EMotion::Fall}};
        TArray<FTake> Takes;
        TArray<FString> Rows,Cells;
        FFileHelper::LoadFileToStringArray(Rows,*(FPaths::ProjectContentDir()/TEXT("SurveyData/SurveyorMotion.csv")));
        for(int I=1;I<Rows.Num();++I)
        {
            Rows[I].ParseIntoArray(Cells,TEXT(","),false);
            if(Cells.Num()!=20 || !Kinds.Contains(Cells[1]))continue;
            const FName Name(*Cells[0]);
            if(Takes.IsEmpty() || Takes.Last().Name!=Name)
            {
                FTake& Take=Takes.Add_GetRef({Name,Kinds[Cells[1]],{}});
                Take.Running=Cells[0].StartsWith(TEXT("Run"));
            }
            auto Number=[&](int N){return FCString::Atod(*Cells[N]);};
            auto Point=[&](int N){return FVector(Number(N),Number(N+1),Number(N+2));};
            Takes.Last().Frames.Add({Number(2),{Number(3),Number(4)},{Number(5),Number(6)},Number(7),
                {Point(8),Point(11)},{Point(14),Point(17)}});
        }
        for(FTake& Take:Takes)Take.FindStrideLoop();
        return Takes;
    }();
    return Data;
}

bool IsLaunch(EMotion Kind) {return Kind==EMotion::LaunchStand || Kind==EMotion::LaunchMove;}
bool IsLanding(EMotion Kind) {return Kind==EMotion::LandStand || Kind==EMotion::LandMove;}
double FootCost(const FMotionSample& Sample,const FVector (&Pos)[2],const FVector (&Vel)[2])
{
    double Cost=0.;
    for(int S=0;S<2;++S)
        Cost+=.020*FVector::DistSquared(Pos[S],Sample.Ankle[S])+
            .00030*FVector::DistSquared(Vel[S],Sample.Velocity[S]*.74);
    return Cost;
}
}

FName FCrewMotionPlayer::CurrentTake() const
{
    return Library().IsValidIndex(Clip)?Library()[Clip].Name:NAME_None;
}

void FCrewMotionPlayer::RecordAnkles(const FVector (&Points)[2],double Dt,bool Reset)
{
    for(int S=0;S<2;++S)
    {
        const FVector Rate=Dt>.0001 && !Reset?(Points[S]-Ankle[S])/Dt:FVector::ZeroVector;
        AnkleVelocity[S]=FMath::VInterpTo(AnkleVelocity[S],Rate.GetClampedToMaxSize(800.),Dt,24.);
        Ankle[S]=Points[S];
    }
}

bool FCrewMotionPlayer::Update(const FCrewPose& In,USkeletalMesh& Mesh,TArray<TObjectPtr<UAnimSequence>>& Assets,
    bool Reset,TArray<FTransform>& Out)
{
    const auto& Takes=Library();
    if(!Ready)
    {
        Ready=true;
        TArray<FBoneIndexType> Indices;
        for(int I=0;I<Mesh.GetRefSkeleton().GetNum();++I)Indices.Add(static_cast<FBoneIndexType>(I));
        Bones.InitializeTo(Indices,UE::Anim::FCurveFilterSettings(UE::Anim::ECurveFilterMode::DisallowAll),Mesh);
        for(const FTake& Take:Takes)
            Assets.Add(LoadObject<UAnimSequence>(nullptr,*(FString(TEXT("/Game/Survey/Crew/Motion/"))+Take.Name.ToString())));
    }
    if(Takes.IsEmpty())return false;
    const double Dt=FMath::Clamp(In.Dt,0.,.12);
    const FVector LocalV=In.Facing.UnrotateVector(In.Velocity);
    const FVector2D Speed(LocalV.X,LocalV.Y);
    const FVector Intent=In.Facing.UnrotateVector(In.DesiredVelocity.Get(In.Velocity));
    const FVector2D Wanted(Intent.X,Intent.Y);
    const FVector NewForward=In.Facing.GetForwardVector();
    const double Turn=Reset || Dt<.0001?0.:FMath::Clamp(FMath::RadiansToDegrees(FMath::Atan2(
        In.Facing.GetUpVector().Dot(Forward.Cross(NewForward)),Forward.Dot(NewForward)))/Dt,-360.,360.);
    Forward=NewForward;
    if(Reset)
    {
        Clip=INDEX_NONE;Previous.Reset();Offset.Reset();QueryIn=0.;Recovery=0.;GroundIdle=0.;
        Grounded=In.Grounded;
        Ankle[0]=FVector(-1.,-12.,10.5);Ankle[1]=FVector(-1.,12.,10.5);
        AnkleVelocity[0]=AnkleVelocity[1]=FVector::ZeroVector;
    }
    const double PlanarSpeed=Speed.Size(),IntentSpeed=Wanted.Size();
    const bool HasIntent=IntentSpeed>8.;
    const bool RunningGait=HasIntent?IntentSpeed>220.:(Clip>=0 && Takes[Clip].Running);
    bool Changed=false;
    bool FollowLoop=false;
    auto Switch=[&](int Id,double T,double Blend)
    {
        Changed=true;Clip=Id;Time=T;BlendTime=0.;BlendDuration=Blend;
    };
    auto SelectEvent=[&](EMotion Kind,double T,double Blend)
    {
        double Best=DBL_MAX;int Id=INDEX_NONE;
        for(int I=0;I<Takes.Num();++I) if(Assets[I] && Takes[I].Kind==Kind)
        {
            if(Kind==EMotion::Start && Takes[I].Running!=RunningGait)continue;
            const double Cost=FootCost(Takes[I].At(T),Ankle,AnkleVelocity);
            if(Cost<Best){Best=Cost;Id=I;}
        }
        if(Id>=0)Switch(Id,T,Blend);
    };
    auto Kind=[&]{return Clip==INDEX_NONE?EMotion::Idle:Takes[Clip].Kind;};
    const bool Gathering=In.JumpGather>=0.;
    if(Gathering)
    {
        if(!IsLaunch(Kind()))SelectEvent(FMath::Max(PlanarSpeed,IntentSpeed)>65.?EMotion::LaunchMove:EMotion::LaunchStand,0.,.095);
        Time=FMath::Clamp(In.JumpGather,0.,1.)*(Kind()==EMotion::LaunchMove?.32:.40);
        Recovery=0.;
    }
    else if(!In.Grounded)
    {
        const double Fraction=In.LaunchSpeed>1.?FMath::Clamp(LocalV.Z/In.LaunchSpeed,-1.,1.):0.;
        if(Reset && In.LaunchSpeed>1.)SelectEvent(PlanarSpeed>65.?EMotion::LaunchMove:EMotion::LaunchStand,0.,.10);
        if((IsLaunch(Kind()) || IsLanding(Kind())) && In.LaunchSpeed<=1.)SelectEvent(EMotion::Fall,0.,.14);
        if(IsLaunch(Kind()) && Fraction<-.60)
            SelectEvent(PlanarSpeed>65.?EMotion::LandMove:EMotion::LandStand,.27,.19);
        if(IsLaunch(Kind()))
        {
            const double Start=Kind()==EMotion::LaunchMove?.32:.40;
            const double Apex=Kind()==EMotion::LaunchMove?.70:.83;
            Time=FMath::Max(Time,Apex-(Apex-Start)*Fraction);
        }
        else if(IsLanding(Kind()))
            Time=FMath::Max(Time,FMath::Lerp(.27,.50,FMath::Clamp((-.60-Fraction)/.4,0.,1.)));
        else
        {
            if(Kind()!=EMotion::Fall)SelectEvent(EMotion::Fall,0.,.14);
            if(Clip>=0)Time=FMath::Fmod(Time+Dt,Assets[Clip]->GetPlayLength());
        }
        GroundIdle=0.;
    }
    else
    {
        if(!Grounded)
        {
            if(!IsLanding(Kind())) SelectEvent(PlanarSpeed>65.?EMotion::LandMove:EMotion::LandStand,.50,.095);
            else if(Time<.49) Switch(Clip,.50,.095);
            Time=FMath::Max(Time,.50);
            Recovery=Wanted.Size()>70.?.25:.53;
            QueryIn=0.;
        }
        if(Recovery>0.)
        {
            Recovery=FMath::Max(0.,Recovery-Dt);
            if(Wanted.Size()>70.)Recovery=FMath::Min(Recovery,.24);
            Time+=Dt;
        }
        else
        {
            const bool Stationary=Speed.Size()<8. && Wanted.Size()<8. && FMath::Abs(Turn)<22.;
            GroundIdle=Stationary?GroundIdle+Dt:0.;
            const FVector2D Prediction=FMath::Lerp(Speed,Wanted,.82);
            const bool End=Clip==INDEX_NONE || Time+.035>=Assets[Clip]->GetPlayLength();
            QueryIn-=Dt;
            const bool ForwardStep=HasIntent && Wanted.X>.90*IntentSpeed;
            const bool NewStep=HasIntent && (Kind()==EMotion::Idle || Kind()==EMotion::Stop || Kind()==EMotion::Turn);
            if(NewStep && ForwardStep && PlanarSpeed<.55*IntentSpeed)
                SelectEvent(EMotion::Start,0.,.13);
            // Play the weight transfer on the chosen lead foot before matching the loop.
            const bool FirstStep=Kind()==EMotion::Start && Takes[Clip].Running==RunningGait &&
                ForwardStep && Time<.42 && FMath::Abs(Turn)<50.;
            const bool Aligned=PlanarSpeed<20. || (Speed|Wanted)>.82*PlanarSpeed*IntentSpeed;
            if(!FirstStep && HasIntent && (NewStep || (Aligned && FMath::Abs(Turn)<8.)))
            {
                int Gait=INDEX_NONE;
                double BestSpeed=DBL_MAX;
                for(int I=0;I<Takes.Num();++I)
                {
                    const FTake& Take=Takes[I];
                    if(!Assets[I] || Take.LoopEnd<=0. || Take.Running!=RunningGait)continue;
                    const double Error=(Take.Frames[1].Speed*.73-Wanted).SizeSquared();
                    if(Error<BestSpeed){BestSpeed=Error;Gait=I;}
                }
                if(Gait!=INDEX_NONE)
                {
                    const FTake& Take=Takes[Gait];
                    if(Gait!=Clip || Time>Take.LoopEnd+.05)
                    {
                        double Best=DBL_MAX,Entry=Take.LoopStart;
                        for(const FMotionSample& F:Take.Frames)
                        {
                            if(F.Time>Take.LoopEnd-.20)break;
                            const double Error=FootCost(F,Ankle,AnkleVelocity);
                            if(Error<Best){Best=Error;Entry=F.Time;}
                        }
                        Switch(Gait,Entry,.16);
                    }
                    FollowLoop=true;
                }
            }
            const bool Braking=!HasIntent && (Kind()==EMotion::Start || Kind()==EMotion::Move || Kind()==EMotion::Pivot);
            if(!FirstStep && !FollowLoop && (QueryIn<=0. || Braking || End || IsLaunch(Kind()) || IsLanding(Kind()) || Kind()==EMotion::Fall))
            {
                QueryIn=.105;
                double Best=DBL_MAX,Continuing=DBL_MAX,BestTime=0.;int BestClip=INDEX_NONE;
                auto Cost=[&](const FMotionSample& F)
                {
                    return .003*(F.Speed*.73-Speed).SizeSquared()+.009*(F.Future*.73-Prediction).SizeSquared()+
                        .0025*FMath::Square(F.Turn*.85-Turn)+FootCost(F,Ankle,AnkleVelocity);
                };
                for(int I=0;I<Takes.Num();++I)
                {
                    if(!Assets[I])continue;
                    const FTake& Take=Takes[I];
                    if(Take.Kind>EMotion::Turn)continue;
                    if(Take.Kind>=EMotion::Move && Take.Kind<=EMotion::Pivot && Take.Running!=RunningGait)continue;
                    if(!HasIntent && (Take.Kind==EMotion::Start || Take.Kind==EMotion::Move || Take.Kind==EMotion::Pivot))continue;
                    if(HasIntent && Take.Kind==EMotion::Stop)continue;
                    if(GroundIdle>.48 && Take.Kind!=EMotion::Idle)continue;
                    if(Take.Kind==EMotion::Turn && (Speed.Size()>45. || FMath::Abs(Turn)<22.))continue;
                    const double EndTime=Assets[I]->GetPlayLength()-.20;
                    if(Clip==I && !End)Continuing=Cost(Take.At(Time));
                    for(const FMotionSample& F:Take.Frames)
                    {
                        if(F.Time>EndTime)break;
                        const double C=Cost(F);
                        if(C<Best){Best=C;BestTime=F.Time;BestClip=I;}
                    }
                }
                if(BestClip>=0 && (End || Best+19.<Continuing) &&
                    (BestClip!=Clip || FMath::Abs(BestTime-Time)>.26 || End))
                    Switch(BestClip,BestTime,End?.16:.19);
            }
            if(Clip>=0)
            {
                const double Recorded=Takes[Clip].At(Time).Speed.Size();
                double Rate=1.;
                if(Kind()==EMotion::Move && Recorded>30.)Rate=FMath::Clamp(Speed.Size()/Recorded,.55,1.2);
                else if(Kind()!=EMotion::Idle)Rate=.84;
                Time+=Dt*Rate;
                const FTake& Take=Takes[Clip];
                if(FollowLoop && Time>=Take.LoopEnd)
                    Time=Take.LoopStart+FMath::Fmod(Time-Take.LoopEnd,Take.LoopEnd-Take.LoopStart);
            }
        }
    }
    Grounded=In.Grounded;
    FollowingStride=FollowLoop;
    if(Clip==INDEX_NONE || !Assets[Clip])return false;
    FMemMark Mark(FMemStack::Get());
    FCompactPose Pose;
    Pose.SetBoneContainer(&Bones);Pose.ResetToRefPose();
    FBlendedCurve Curves;Curves.InitFrom(Bones);
    UE::Anim::FStackAttributeContainer Attributes;
    FAnimationPoseData Data(Pose,Curves,Attributes);
    const double Sample=FMath::Clamp(Time,0.,double(Assets[Clip]->GetPlayLength()));
    Assets[Clip]->GetAnimationPose(Data,FAnimExtractContext(Sample,false));
    const FTake& Take=Takes[Clip];
    if(FollowLoop && Sample>Take.LoopEnd-.16)
    {
        FCompactPose Next;
        Next.SetBoneContainer(&Bones);Next.ResetToRefPose();
        FAnimationPoseData Incoming(Next,Curves,Attributes);
        Assets[Clip]->GetAnimationPose(Incoming,FAnimExtractContext(Take.LoopStart+(Sample-Take.LoopEnd),false));
        const double Alpha=FMath::SmoothStep(Take.LoopEnd-.16,Take.LoopEnd,Sample);
        for(FCompactPoseBoneIndex Bone:Pose.ForEachBoneIndex())Pose[Bone].BlendWith(Next[Bone],Alpha);
    }
    const bool StartBlend=Changed && Previous.Num()==Out.Num();
    if(StartBlend)Offset.SetNum(Out.Num());
    else if(Changed)Offset.Reset();
    const double Tail=1.-FMath::SmoothStep(0.,BlendDuration,BlendTime);
    for(FCompactPoseBoneIndex Bone:Pose.ForEachBoneIndex())
    {
        const int I=Bone.GetInt();
        FTransform T=Pose[Bone];
        if(StartBlend)
            Offset[I]=FTransform((Previous[I].GetRotation()*T.GetRotation().Inverse()).GetNormalized(),
                Previous[I].GetTranslation()-T.GetTranslation());
        if(Tail>0. && Offset.IsValidIndex(I))
        {
            T.SetRotation((FQuat::Slerp(FQuat::Identity,Offset[I].GetRotation(),Tail)*T.GetRotation()).GetNormalized());
            T.AddToTranslation(Offset[I].GetTranslation()*Tail);
        }
        Out[I]=T;
    }
    Previous=Out;BlendTime+=Dt;
    return true;
}
