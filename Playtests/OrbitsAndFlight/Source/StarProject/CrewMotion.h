#pragma once

#include "CoreMinimal.h"
#include "BoneContainer.h"

class UAnimSequence;
class USkeletalMesh;
struct FCrewPose;

// Animations are baked onto the player's skeleton. The authored playspace follows
// the radial up vector; all database velocities and boot positions are suit-local.
class FCrewMotionPlayer
{
public:
    bool Update(const FCrewPose& In,USkeletalMesh& Mesh,TArray<TObjectPtr<UAnimSequence>>& Assets,
        bool Reset,TArray<FTransform>& LocalPose);
    void RecordAnkles(const FVector (&Ankles)[2],double Dt,bool Reset);
    FName CurrentTake() const;
    double CurrentSeconds() const {return Time;}
    bool InStrideLoop() const {return FollowingStride;}
private:
    FBoneContainer Bones;
    int32 Clip=INDEX_NONE;
    double Time=0., QueryIn=0., BlendTime=1., BlendDuration=.16, Recovery=0., GroundIdle=0.;
    bool Ready=false, Grounded=true, FollowingStride=false;
    FVector Forward=FVector::ForwardVector, Ankle[2]{}, AnkleVelocity[2]{};
    TArray<FTransform> Previous, Offset;
};
