#pragma once

#include "CoreMinimal.h"
#include "Components/PoseableMeshComponent.h"
#include "CrewMotion.h"
#include "SurveySuit.generated.h"

struct FCrewPose
{
    double Dt=0., Seat=0., Reach=0., LookYaw=0., LookPitch=0.;
    double JumpGather=-1., LaunchSpeed=0.;
    TOptional<FVector> DesiredVelocity;
    bool Grounded=true, OnStairs=false, FirstPerson=false, MovingFrame=false, MetalDeck=false, SuitControl=false;
    FVector Feet=FVector::ZeroVector, Velocity=FVector::ZeroVector;
    FQuat Facing=FQuat::Identity;
    TOptional<FVector> FeetTargets[2], HandTargets[2];
    TOptional<FVector> PedalNormals[2];
    TOptional<FTransform> GripFrames[2];
    double HandWeight[2]={1.,1.}, FootWeight=1., Pointing=0.;
    FVector SeatedLean=FVector::ZeroVector;
    FVector StandingLean=FVector::ZeroVector;
    TOptional<double> StairPhase;
    FVector RailAxis=FVector::ForwardVector;
    FVector2D RailTravel=FVector2D::ZeroVector;
    int32 RailHand=INDEX_NONE;
    int32 PointingHand=1;
    void FollowStairRail(double Progress,FVector Centre,FVector LocalFacing,const struct FCrewStairExtension& Flight,const FTransform& Hull);
    void TouchFlightKey(FVector Local,const FTransform& Hull,double Amount);
    void FaceWorkSurface(FVector Target,double Amount);
};

UCLASS()
class USurveySuit : public UPoseableMeshComponent
{
    GENERATED_BODY()
public:
    USurveySuit(const FObjectInitializer& Init);
    void Pose(const FCrewPose& Input);
    void ResetContacts();
    FVector GloveSurface(int32 Side,bool Fingertip=false) const;
    FVector FingerJoint(int32 Side,int32 Finger,int32 Segment) const;
    FVector BootSurface(int32 Side,bool Ball=false) const;
    FVector SuitPanelSurface() const;
    FVector SeatedEyeMotion() const {return EyeMotion;}
    double WalkingEyeOffset() const {return WalkingEyeZ;}
private:
    friend class FCrewContacts;
    friend class FCrewLocomotion;
    friend class FCrewWalkRestart;
    friend class FCrewCapturedJump;
    UPROPERTY(Transient) TArray<TObjectPtr<class UAnimSequence>> MotionAssets;
    FCrewMotionPlayer Motion;
    FVector RecordedAnchor[2]{}, RecordedOrigin=FVector::ZeroVector;
    double FootHold[2]{}, LastStepTime[2]{}, WalkingEyeZ=0.;
    bool FootLatched[2]{};
    int32 AnchorMarker[2]{};
    TArray<FTransform> LastBodyPose, BlendFrom;
    bool WasRecorded=false;
    double BodyBlend=1.;
    void FitRecordedBoots(const FCrewPose& In,bool Reset);
    bool RecordedPose(const FCrewPose& In,bool Reset);
    void FinishBodyBlend(bool Recorded,bool Reset,double Dt);
    void FinishPose(const FCrewPose& In);
    TOptional<FVector> RestEye;
    FVector EyeMotion=FVector::ZeroVector;
    TArray<FTransform> ComponentPose;
    TArray<FTransform> BindPose;
    TArray<TArray<int32>> Descendants;
    FVector Planted[2]{}, SwingStart[2]{}, LastFoot[2]{};
    FVector LastOrigin=FVector::ZeroVector, LastForward=FVector::ForwardVector;
    FVector SettleFrom=FVector::ZeroVector;
    FVector FootTransition[2]{};
    bool Stance[2]{false,false}, Initialised=false, WasGrounded=true, WasWalking=false;
    double Phase=0., Moving=0., SpeedLast=0., Lean=0., LastVertical=0.;
    double LandingTime=1., LandingDepth=0., SettleTime=0.;
    int32 SettlingFoot=INDEX_NONE;
    int32 LastMode=INDEX_NONE;
    double ModeTime=1.;
    int32 Joint(const TCHAR* Name) const;
    void Rebuild();
    FVector BindMarker(int32 Bone,FVector MeshPoint) const;
    void Rotate(int32 Bone,const FQuat& ComponentDelta);
    void Solve(int32 Proximal,int32 Middle,int32 End,FVector Target,FVector Pole,double LateralLimit=DBL_MAX);
    void LevelBoot(int32 Foot,FVector Normal,double Toe);
    void ShapeGrip(int32 Side,const FTransform& Grip,double Weight);
    void RestOnRail(int32 Side,FVector Contact,FVector Axis,FVector2D Travel,double Weight);
};
