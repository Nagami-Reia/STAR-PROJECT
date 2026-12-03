#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "../SurveyDeck.h"
#include "../SurveyShip.h"
#include "../SurveySuit.h"
#include "../CrewStairs.h"
#include "../CrewCabinDeck.h"
#include "../CrewPilotGrip.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Engine/SkinnedAsset.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCrewPrivateDeck,"StarProject.Crew.RotatingCabinDeckSupport",
    EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FCrewPrivateDeck::RunTest(const FString&)
{
    UWorld* World=GEngine->GameViewport?GEngine->GameViewport->GetWorld():nullptr;
    if(!World)return false;
    const FTransform Hull(FRotator(24.,113.,-17.),FVector(13682.,-9839.,48000.));
    FCrewPose Pose;Pose.CabinDatum=Hull;Pose.Facing=Hull.GetRotation();
    FCollisionQueryParams Query(SCENE_QUERY_STAT(CabinSupportFixture),true);
    for(const FVector P:{FVector(12.,-15.,-29.),FVector(87.,126.,-29.),FVector(121.,163.9,-29.)})
    {
        const FVector Floor=Hull.TransformPosition(P);
        FHitResult Hit;
        if(!TestTrue(TEXT("The boot finds its own tilted slab"),
            Pose.FindSupport(*World,Query,Floor+Hull.GetUnitAxis(EAxis::Z)*8.,18.,42.,.6,Hit)))return false;
        TestTrue(TEXT("Sole locks to the simulated deck within 0.01 mm"),FVector::Dist(Floor,Hit.ImpactPoint)<.001);
        TestTrue(TEXT("The cabin supplies its own normal"),FVector::DotProduct(Hull.GetUnitAxis(EAxis::Z),Hit.ImpactNormal)>.99999);
    }
    FVector Outside;
    TestFalse(TEXT("The open shaft beside the threshold has no deck"),CrewCabinDeck::Contact(Hull,
        Hull.TransformPosition(FVector(220.,130.,-29.)),Outside));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCrewContacts,"StarProject.Crew.ContactSurfaces",
    EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FCrewContacts::RunTest(const FString&)
{
    UWorld* World=GEngine->GameViewport?GEngine->GameViewport->GetWorld():nullptr;
    if(!TestNotNull(TEXT("Native play world"),World))return false;
    TActorIterator<ASurveyShip> Ships(World);
    if(!Ships || !Ships->Deck)return false;
    ASurveyShip* Ship=*Ships;
    USurveySuit* Suit=NewObject<USurveySuit>(Ship);
    Suit->RegisterComponent();
    Suit->SetVisibility(false);
    const FTransform Hull=Ship->GetActorTransform();
    FCrewPose Pose;
    Pose.Dt=1./60.;Pose.Facing=Hull.GetRotation();Pose.Feet=Hull.TransformPosition(FVector(398.,0.,-1.));
    Pose.Seat=Pose.Reach=1.;
    for(int I=0;I<2;++I)
    {
        Pose.HandTargets[I]=Ship->PilotContact(I);Pose.FeetTargets[I]=Ship->PilotContact(I+2);
        Pose.GripFrames[I]=Ship->PilotGripFrame(I);
        Pose.PedalNormals[I]=Ship->PilotPedalNormal(I);
    }
    Suit->Pose(Pose);
    for(int I=0;I<2;++I)
    {
        const double Grip=FVector::Dist(Suit->GloveSurface(I),Ship->PilotContact(I));
        const double Boot=FVector::Dist(Suit->BootSurface(I,true),Ship->PilotContact(I+2));
        AddInfo(FString::Printf(TEXT("Rest contact %d: glove %.2f cm, boot %.2f cm"),I,Grip,Boot));
        TestTrue(TEXT("Pilot palm on control"),Grip<2.);
        TestTrue(TEXT("Boot forefoot on pedal"),Boot<2.);
    }
    double MaxTip=0.,MaxEyeAdvance=0.; int Count=0;FVector2D Worst;
    auto Check=[&](double U,double V)
    {
        const double Tan=FMath::Tan(FMath::DegreesToRadians(46.));
        const FVector Ray=FRotator(-19.,0.,0.).RotateVector(FVector(1.,(U/836.-1.)*Tan,(1.-V/470.5)*Tan*941./1672.)).GetSafeNormal();
        const TOptional<FVector> Point=Ship->Deck->ButtonContact(Ray);
        if(!TestTrue(TEXT("Authored cap resolves"),Point.IsSet()))return;
        const FVector Local=Point.GetValue();
        for(int I=0;I<2;++I) Pose.HandTargets[I]=Ship->PilotContact(I);
        Pose.TouchFlightKey(Local,Hull,1.);
        Suit->Pose(Pose);
        const FVector Eye=FVector(398.,0.,139.)+Suit->SeatedEyeMotion();
        const auto Picked=Ship->Deck->ButtonContact(USurveyDeck::AimFromEye(Eye,(Local-Eye).GetSafeNormal()));
        TestTrue(TEXT("The button stays under the reaching pilot's gaze"),Picked.IsSet() && Picked.GetValue().Equals(Local,.1));
        TestTrue(TEXT("Head remains behind the instrument"),Local.X-Eye.X>14.);
        MaxEyeAdvance=FMath::Max(MaxEyeAdvance,Eye.X-398.);
        const double Gap=FVector::Dist(Suit->GloveSurface(Pose.PointingHand,true),Pose.HandTargets[Pose.PointingHand].GetValue());
        if(Gap>MaxTip){MaxTip=Gap;Worst=FVector2D(U,V);}
        ++Count;
    };
    for(int Y=0;Y<4;++Y)for(double U:{736.,805.,840.,875.,930.}) Check(U,303.+28.*Y);
    for(int Y=0;Y<5;++Y)
    {
        for(double U:{434.,678.,1004.,1250.})Check(U,276.+36.*Y);
        for(double U:{733.,935.})Check(U,476.+19.5*Y);
    }
    AddInfo(FString::Printf(TEXT("Seated finger: %d physical keys, greatest gap %.2f cm at %.0f,%.0f"),Count,MaxTip,Worst.X,Worst.Y));
    TestTrue(TEXT("Glove index reaches all selected caps"),MaxTip<2.);
    AddInfo(FString::Printf(TEXT("Seated eye follows the upper body by up to %.2f cm"),MaxEyeAdvance));
    TestTrue(TEXT("The seated eye follows the actual reach"),MaxEyeAdvance>10.);
    Pose=FCrewPose{};Pose.Dt=1./60.;Pose.OnStairs=true;Pose.Reach=1.;
    const FVector Facing=Hull.TransformVectorNoScale(FVector(0.,-1.,0.));
    Pose.Facing=FRotationMatrix::MakeFromZX(Hull.GetUnitAxis(EAxis::Z),Facing).ToQuat();
    double MaxLatch=0.,MaxSole=0.,WorstAngle=0.;
    auto* Leaf=CastChecked<UStaticMeshComponent>(Ship->GetDefaultSubobjectByName(TEXT("PressureHatch")));
    auto* Latch=CastChecked<UStaticMeshComponent>(Ship->GetDefaultSubobjectByName(TEXT("LatchSpindle")));
    const FTransform WasLeaf=Leaf->GetRelativeTransform(),WasLatch=Latch->GetRelativeTransform();
    for(int Step=0;Step<=35;++Step)
    {
        const double Open=Step/35.;
        Ship->SetHatch(Open);
        const double Move=CrewStairs::DoorSidestep(Open);
        const FVector Foot=FVector(87.5,166.,-29.)+FVector(85.,6.,0.)*Move;
        Pose.Feet=Hull.TransformPosition(Foot);
        Pose.Facing=FRotationMatrix::MakeFromZX(Hull.GetUnitAxis(EAxis::Z),Facing).ToQuat();
        Pose.FaceWorkSurface(Ship->HatchContact(false,Pose.Feet+Pose.Facing.GetUpVector()*137.,Open),1.);
        const FVector Shoulder=Pose.Feet+Pose.Facing.GetUpVector()*145.+Pose.Facing.GetRightVector()*23.;
        Pose.HandTargets[1]=Ship->HatchContact(false,Shoulder,Open);
        const FVector DoorPad=Leaf->GetComponentTransform().InverseTransformPosition(Pose.HandTargets[1].GetValue());
        TestTrue(TEXT("The palm passes around the pressure leaf when changing sides"),
            DoorPad.Y>=6. || DoorPad.Y<=.3 || DoorPad.X>=96.4);
        for(int I=0;I<2;++I) Pose.FeetTargets[I]=Hull.TransformPosition(Foot+FVector(I?14.:-14.,0.,0.));
        Suit->Pose(Pose);
        const double Gap=FVector::Dist(Suit->GloveSurface(1),Pose.HandTargets[1].GetValue());
        if(Gap>MaxLatch){MaxLatch=Gap;WorstAngle=105.*Open;}
        for(int I=0;I<2;++I)MaxSole=FMath::Max(MaxSole,FVector::Dist(Suit->BootSurface(I),Pose.FeetTargets[I].GetValue()));
    }
    Leaf->SetRelativeTransform(WasLeaf);Latch->SetRelativeTransform(WasLatch);
    AddInfo(FString::Printf(TEXT("36 door poses: largest palm gap %.2f cm at %.0f deg, largest sole gap %.2f cm"),MaxLatch,WorstAngle,MaxSole));
    TestTrue(TEXT("Outside glove follows the swinging leaf"),MaxLatch<2.);
    TestTrue(TEXT("Both soles settle on the landing"),MaxSole<1.);
    double RailGap=0.,ShoeGap=0.,Buried=0.,ElbowBack=0.,ElbowOut=0.,ElbowTravel=0.,TorsoRoll=0.;
    int FullGrips=0;
    FString WorstElbow;
    for(int Direction:{-1,1})
    {
        const bool Down=Direction>0;
        const int RailHand=Down?1:0;
        const FVector Along(0.,Direction,0.);
        FVector PreviousArm[2]{};
        Pose=FCrewPose{}; Pose.Reach=1.; Pose.OnStairs=true; Pose.Dt=1./60.;
        Pose.Facing=FRotationMatrix::MakeFromZX(Hull.GetUnitAxis(EAxis::Z),Hull.TransformVectorNoScale(Along)).ToQuat();
        for(int Step=0;Step<=160;++Step)
        {
            const double T=Down?1.-Step/160.:Step/160.;
            const FVector Centre=CrewStairs::BetweenTreads(T);
            Pose.Feet=Hull.TransformPosition(Centre);
            Pose.FollowStairRail(T,Centre,Along,{},Hull);
            for(int I=0;I<2;++I) Pose.FeetTargets[I]=Hull.TransformPosition(CrewStairs::BootOnStairs(T,I,Along));
            for(int Frame=0;Frame<(Step==0?16:1);++Frame) Suit->Pose(Pose);
            if(Pose.HandWeight[RailHand]>.999)
            {
                ++FullGrips;
                const FVector Surface=Pose.HandTargets[RailHand].GetValue();
                const FVector Palm=Suit->GloveSurface(RailHand);
                const FVector Nearest=FMath::ClosestPointOnSegment(Palm,Surface+Pose.RailAxis*Pose.RailTravel.X,
                    Surface+Pose.RailAxis*Pose.RailTravel.Y);
                RailGap=FMath::Max(RailGap,FVector::Dist(Palm,Nearest));
            }
            auto Bone=[&](const TCHAR* Name){return Suit->ComponentPose[Suit->Joint(Name)].GetTranslation();};
            const FVector Spine=Bone(TEXT("chest"))-Bone(TEXT("pelvis"));
            TorsoRoll=FMath::Max(TorsoRoll,FMath::Abs(FMath::RadiansToDegrees(FMath::Atan2(Spine.Y,Spine.Z))));
            for(int I=0;I<2;++I)
            {
                const FVector Arm=Bone(I?TEXT("lowerarm_r"):TEXT("lowerarm_l"))-Bone(I?TEXT("upperarm_r"):TEXT("upperarm_l"));
                if(-Arm.X>ElbowBack)
                {
                    const FVector Wrist=Bone(I?TEXT("hand_r"):TEXT("hand_l"))-Bone(I?TEXT("upperarm_r"):TEXT("upperarm_l"));
                    WorstElbow=FString::Printf(TEXT("%s at %.3f, %s arm, wrist %s"),Down?TEXT("downhill"):TEXT("uphill"),T,
                        I==RailHand?TEXT("support"):TEXT("free"),*Wrist.ToCompactString());
                }
                ElbowBack=FMath::Max(ElbowBack,-Arm.X);
                ElbowOut=FMath::Max(ElbowOut,FMath::Abs(Arm.Y));
                if(Step>0)ElbowTravel=FMath::Max(ElbowTravel,FVector::Dist(Arm,PreviousArm[I]));
                PreviousArm[I]=Arm;
                const FVector Sole=Hull.InverseTransformPosition(Suit->BootSurface(I));
                const FVector Ball=Hull.InverseTransformPosition(Suit->BootSurface(I,true));
                ShoeGap=FMath::Max(ShoeGap,FVector::Dist(Suit->BootSurface(I),Pose.FeetTargets[I].GetValue()));
                for(int N=1;N<=7;++N)
                {
                    const FVector Tread=CrewStairs::Tread(N);
                    const double MinY=Sole.Y-(Down?11.8:24.7),MaxY=Sole.Y+(Down?24.7:11.8);
                    if(MinY<=Tread.Y+18.25 && MaxY>=Tread.Y-18.25)
                        Buried=FMath::Max(Buried,Tread.Z-FMath::Min(Sole.Z,Ball.Z));
                }
            }
        }
    }
    AddInfo(FString::Printf(TEXT("322 ascending and descending poses: greatest foot target error %.2f cm, forefoot penetration %.2f cm, full-grip rail gap %.2f cm"),ShoeGap,Buried,RailGap));
    TestTrue(TEXT("Soles follow the seven treads in both directions"),ShoeGap<1.);
    TestTrue(TEXT("Toe clears the nosings in both directions"),Buried<.5);
    TestTrue(TEXT("Rail hand is reachable on ascent and descent"),RailGap<2.);
    AddInfo(FString::Printf(TEXT("%d full rail contacts, torso roll %.2f deg, maximum elbow setback %.2f cm and lateral spread %.2f cm"),FullGrips,TorsoRoll,ElbowBack,ElbowOut));
    AddInfo(FString::Printf(TEXT("%s; greatest elbow movement between adjacent poses %.2f cm"),*WorstElbow,ElbowTravel));
    TestTrue(TEXT("Both directions spend the middle flight in full contact"),FullGrips>150);
    TestTrue(TEXT("Torso stays upright and elbows hang beside the ribs"),TorsoRoll<4. && ElbowBack<12. && ElbowOut<15.);
    TestTrue(TEXT("The supporting elbow slides continuously through the load transfer"),ElbowTravel<4.5);
    double InsideGap=0.;
    Pose=FCrewPose{};Pose.Reach=1.;Pose.Dt=1./60.;
    Pose.Feet=Hull.TransformPosition(FVector(93.,91.,-29.));
    for(int I=0;I<=35;++I)
    {
        const double Open=I/35.;
        Ship->SetHatch(Open);
        Pose.Facing=Hull.GetRotation();
        Pose.FaceWorkSurface(Ship->HatchContact(true,Pose.Feet+Hull.GetUnitAxis(EAxis::Z)*137.,Open),1.);
        const FVector Shoulder=Pose.Feet+Pose.Facing.GetUpVector()*145.+Pose.Facing.GetRightVector()*23.;
        Pose.HandTargets[1]=Ship->HatchContact(true,Shoulder,Open);
        Suit->Pose(Pose);
        InsideGap=FMath::Max(InsideGap,FVector::Dist(Suit->GloveSurface(1),Pose.HandTargets[1].GetValue()));
    }
    Leaf->SetRelativeTransform(WasLeaf);Latch->SetRelativeTransform(WasLatch);
    Pose.StandingLean=FVector::ZeroVector;Pose.Facing=Hull.GetRotation();Pose.Pointing=1.;
    double DeskGap=0.;
    for(FVector Surface:{FVector(46.,18.,124.),FVector(47.,7.,119.),FVector(50.,24.,132.)})
    {
        Pose.HandTargets[1]=FTransform(Pose.Facing,Pose.Feet).TransformPosition(Surface);
        Suit->Pose(Pose);
        DeskGap=FMath::Max(DeskGap,FVector::Dist(Suit->GloveSurface(1,true),Pose.HandTargets[1].GetValue()));
    }
    Pose.SuitControl=true;Suit->Pose(Pose);
    const double ChestGap=FVector::Dist(Suit->GloveSurface(1,true),Suit->SuitPanelSurface());
    AddInfo(FString::Printf(TEXT("Inside door palm %.2f cm in 36 poses, work panel finger %.2f cm, suit console finger %.2f cm"),InsideGap,DeskGap,ChestGap));
    TestTrue(TEXT("Palm follows the cabin haul strap"),InsideGap<2.);
    TestTrue(TEXT("Index touches nearby controls and the chest console"),DeskGap<1. && ChestGap<1.);
    Suit->DestroyComponent();
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCrewGripSweep,"StarProject.Crew.GripSweep",
    EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FCrewGripSweep::RunTest(const FString&)
{
    UWorld* World=GEngine->GameViewport?GEngine->GameViewport->GetWorld():nullptr;
    if(!World) return false;
    TActorIterator<ASurveyShip> Ships(World);
    if(!Ships)return false;
    ASurveyShip* Ship=*Ships;
    USurveySuit* Suit=NewObject<USurveySuit>(Ship); Suit->RegisterComponent();Suit->SetVisibility(false);
    auto* Stick=CastChecked<UStaticMeshComponent>(Ship->GetDefaultSubobjectByName(TEXT("CrewStick")));
    auto* Lever=CastChecked<UStaticMeshComponent>(Ship->GetDefaultSubobjectByName(TEXT("CrewThrottle")));
    const FTransform WasStick=Stick->GetRelativeTransform(),WasLever=Lever->GetRelativeTransform();
    const FTransform Hull=Ship->GetActorTransform();
    const double FingerRadius[]={1.05,1.10,1.04,.93,1.25};
    double Deepest=0.,SmallestArc=360.,FarthestFinger=0.,FarthestPalm=0.;
    int Poses=0,Chords=0;
    FString Bones;
    const bool Export=FParse::Param(FCommandLine::Get(),TEXT("CrewGripSkin"));
    FCrewPose Pose;Pose.Dt=1./60.;Pose.Seat=Pose.Reach=1.; Pose.Facing=Hull.GetRotation();
    Pose.Feet=Hull.TransformPosition(FVector(398.,0.,-1.));
    for(double Pitch:{-13.,0.,13.}) for(double Roll:{-16.,0.,16.})
    {
        Stick->SetRelativeRotation(FRotator(Pitch,0.,Roll));
        Lever->SetRelativeRotation(FRotator(Pitch*24./13.,0.,0.));
        for(int S=0;S<2;++S)
        {
            Pose.HandTargets[S]=Ship->PilotContact(S); Pose.GripFrames[S]=Ship->PilotGripFrame(S);
            Pose.FeetTargets[S]=Ship->PilotContact(S+2);Pose.PedalNormals[S]=Ship->PilotPedalNormal(S);
        }
        Suit->Pose(Pose);
        if(Export)Suit->RefreshBoneTransforms(nullptr);
        for(int S=0;S<2;++S)
        {
            const FTransform Grip=Pose.GripFrames[S].GetValue();
            FarthestPalm=FMath::Max(FarthestPalm,FVector::Dist(Suit->GloveSurface(S),Ship->PilotContact(S)));
            for(int F=0;F<5;++F)
            {
                double Arc=0.,Nearest=100.;
                for(int J=0;J<3;++J)
                {
                    const FVector A=Grip.InverseTransformPosition(Suit->FingerJoint(S,F,J));
                    const FVector B=Grip.InverseTransformPosition(Suit->FingerJoint(S,F,J+1));
                    const FVector Ra=(A-CrewPilotGrip::Centre(S,A)).GetSafeNormal(), Rb=(B-CrewPilotGrip::Centre(S,B)).GetSafeNormal();
                    Arc+=FMath::RadiansToDegrees(FMath::Atan2(CrewPilotGrip::Axis(S).Dot(Ra.Cross(Rb)),Ra.Dot(Rb)));
                    for(int K=0;K<=12;++K)
                    {
                        const double T=K/12.;
                        const double Radius=FingerRadius[F]*(J==0 ? 1. : J==1 ? .94 : .84)
                            *(J==2 && T>.67 ? FMath::Sqrt(FMath::Max(0.,1.-FMath::Square((T-.67)/.33))) : 1.);
                        const double Gap=CrewPilotGrip::Clearance(S,FMath::Lerp(A,B,T))-Radius;
                        Deepest=FMath::Max(Deepest,-Gap);Nearest=FMath::Min(Nearest,Gap);
                    }
                    ++Chords;
                }
                const double SignedArc=Arc*((S!=0)^(F==4) ? -1. : 1.);
                SmallestArc=FMath::Min(SmallestArc,SignedArc);
                FarthestFinger=FMath::Max(FarthestFinger,Nearest);
            }
            if(Export)
            {
                const auto& Ref=Suit->GetSkinnedAsset()->GetRefSkeleton();
                const TArray<FTransform>& Actual=Suit->GetComponentSpaceTransforms();
                TArray<FTransform> Bind;
                for(int I=0;I<Ref.GetNum();++I)
                {
                    const int P=Ref.GetParentIndex(I);
                    Bind.Add(P<0 ? Ref.GetRefBonePose()[I] : Ref.GetRefBonePose()[I]*Bind[P]);
                    const FTransform Skin=Bind[I].Inverse()*Actual[I]*Suit->GetComponentTransform().GetRelativeTransform(Grip);
                    const FVector O=Skin.GetLocation();
                    Bones+=FString::Printf(TEXT("%d,%d,%s,%.8f,%.8f,%.8f"),Poses,S,*Ref.GetBoneName(I).ToString(),O.X,O.Y,O.Z);
                    for(FVector Axis:{FVector::XAxisVector,FVector::YAxisVector,FVector::ZAxisVector})
                    {
                        const FVector V=Skin.TransformVector(Axis); Bones+=FString::Printf(TEXT(",%.8f,%.8f,%.8f"),V.X,V.Y,V.Z);
                    }
                    Bones+=LINE_TERMINATOR;
                }
            }
        }
        ++Poses;
    }
    if(Export)
    {
        const FString Folder=FPaths::ProjectSavedDir()/TEXT("Automation");
        IFileManager::Get().MakeDirectory(*Folder,true);
        TestTrue(TEXT("Saved control-space deformation matrices"),FFileHelper::SaveStringToFile(Bones,*(Folder/TEXT("CrewGripBones.csv")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM));
    }
    AddInfo(FString::Printf(TEXT("%d poses, %d phalanx chords; deepest glove %.3f cm, largest contact gap %.3f cm, least wrap %.1f deg, largest palm gap %.3f cm"),Poses,Chords,Deepest,FarthestFinger,SmallestArc,FarthestPalm));
    TestTrue(TEXT("Thumb opposes the four fingers around each control"),SmallestArc>32.);
    TestTrue(TEXT("Each digit touches the moving surface"),FarthestFinger<1.);
    TestTrue(TEXT("Phalanx shells clear both handles"),Deepest<.15);
    TestTrue(TEXT("Both palms stay on their grip"),FarthestPalm<.8);
    Stick->SetRelativeTransform(WasStick); Lever->SetRelativeTransform(WasLever);
    Suit->DestroyComponent();return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCrewLocomotion,"StarProject.Crew.GroundedStride",
    EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FCrewLocomotion::RunTest(const FString&)
{
    UWorld* World=GEngine->GameViewport?GEngine->GameViewport->GetWorld():nullptr;
    if(!World)return false;
    TActorIterator<ASurveyShip> Ships(World); if(!Ships)return false;
    ASurveyShip* Ship=*Ships;
    USurveySuit* Suit=NewObject<USurveySuit>(Ship);Suit->RegisterComponent();Suit->SetVisibility(false);
    const FTransform Hull=Ship->GetActorTransform();
    const FVector Start=Hull.TransformPosition(FVector(0.,0.,6000.));
    const FVector Ahead=Hull.GetUnitAxis(EAxis::X),Up=Hull.GetUnitAxis(EAxis::Z);
    for(double Speed:{145.,350.})
    {
        Suit->ResetContacts();
        FCrewPose P; P.Facing=Hull.GetRotation();P.Dt=1./60.;P.Feet=Start;
        FVector Previous[2]{},PreviousBall[2]{}; int Stationary[2]{},Longest[2]{};
        double Lift[2]{},HeelPitch=0.,PushPitch=0.;
        int LastCross[2]{},Crossings[2]{},Shortest=INT_MAX,LongestPeriod=0,WrongGait=0;
        bool AheadOfHip[2]{};
        double Extreme[2]{},PriorAnkleX[2]{};
        bool Rearward[2]{};
        int Reversals[2]{},RearPause[2]{},LongestRearPause=0;
        FString Trace;
        const bool Export=FParse::Param(FCommandLine::Get(),TEXT("CrewStrideTrace"));
        for(int Frame=0;Frame<670;++Frame)
        {
            P.Velocity=Ahead*Speed*FMath::SmoothStep(0.,34.,double(Frame));
            P.Feet+=P.Velocity*P.Dt;
            Suit->Pose(P);
            if(Frame>80 && Suit->Motion.CurrentTake()!=FName(Speed<200.?TEXT("WalkF"):TEXT("RunF")))++WrongGait;
            for(int S=0;S<2;++S)
            {
                const FVector Sole=Suit->BootSurface(S),Ball=Suit->BootSurface(S,true);
                const double Z=(Sole-Start).Dot(Up),B=(Ball-Start).Dot(Up);
                if(Frame>70)
                {
                    const double X=(Sole-P.Feet).Dot(Ahead);
                    const double AnkleX=Suit->ComponentPose[Suit->Joint(S?TEXT("foot_r"):TEXT("foot_l"))].GetTranslation().X;
                    if(Export)Trace+=FString::Printf(TEXT("%d,%d,%.3f,%.3f,%.3f,%.3f,%d,%.3f,%d\n"),
                        Frame,S,AnkleX,X,Z,B,Suit->FootLatched[S]?1:0,Suit->FootHold[S],Suit->AnchorMarker[S]);
                    if(Frame==71) Extreme[S]=PriorAnkleX[S]=AnkleX;
                    RearPause[S]=(AnkleX< -10. && FMath::Abs(AnkleX-PriorAnkleX[S])<Speed*P.Dt*.08)?RearPause[S]+1:0;
                    LongestRearPause=FMath::Max(LongestRearPause,RearPause[S]);
                    PriorAnkleX[S]=AnkleX;
                    if(Rearward[S])
                    {
                        Extreme[S]=FMath::Min(Extreme[S],AnkleX);
                        if(AnkleX>Extreme[S]+2.)
                        {
                            if(Extreme[S]< -10.)++Reversals[S];
                            Rearward[S]=false;Extreme[S]=AnkleX;
                        }
                    }
                    else
                    {
                        Extreme[S]=FMath::Max(Extreme[S],AnkleX);
                        if(AnkleX<Extreme[S]-2.){Rearward[S]=true;Extreme[S]=AnkleX;}
                    }
                    if(X>5.)AheadOfHip[S]=true;
                    if(AheadOfHip[S] && X< -5.)
                    {
                        if(LastCross[S])
                        {
                            Shortest=FMath::Min(Shortest,Frame-LastCross[S]);
                            LongestPeriod=FMath::Max(LongestPeriod,Frame-LastCross[S]);
                        }
                        AheadOfHip[S]=false;LastCross[S]=Frame;++Crossings[S];
                    }
                    const bool HeelHolds=FVector::Dist(Sole,Previous[S])<.20 && FMath::Abs(Z)<1.;
                    const bool BallHolds=FVector::Dist(Ball,PreviousBall[S])<.20 && FMath::Abs(B)<1.;
                    Stationary[S]=(HeelHolds || BallHolds)?Stationary[S]+1:0;
                    Longest[S]=FMath::Max(Longest[S],Stationary[S]);
                    Lift[S]=FMath::Max(Lift[S],FMath::Min(Z,B));
                    const double Angle=FMath::RadiansToDegrees(FMath::Atan2(B-Z,(Ball-Sole).Dot(Ahead)));
                    HeelPitch=FMath::Max(HeelPitch,Angle);PushPitch=FMath::Min(PushPitch,Angle);
                }
                Previous[S]=Sole;
                PreviousBall[S]=Ball;
            }
        }
        P.Velocity=FVector::ZeroVector;
        FVector Settled[2];
        for(int Frame=0;Frame<90;++Frame)
        {
            Suit->Pose(P);
            if(Frame==70)for(int S=0;S<2;++S)Settled[S]=Suit->BootSurface(S);
        }
        const FTransform AtRest(P.Facing,P.Feet);
        double Drift=0.,Stagger=0.;
        for(int S=0;S<2;++S)
        {
            const FVector Sole=Suit->BootSurface(S);
            Drift=FMath::Max(Drift,FVector::Dist(Sole,Settled[S]));
            Stagger=FMath::Max(Stagger,FMath::Abs(AtRest.InverseTransformPosition(Sole).X));
        }
        AddInfo(FString::Printf(TEXT("%.0f cm/s: stationary stance %d/%d frames, clearance %.1f/%.1f cm, boot pitch %.1f..%.1f deg, rest drift %.2f cm, stance reach %.1f cm"),
            Speed,Longest[0],Longest[1],Lift[0],Lift[1],PushPitch,HeelPitch,Drift,Stagger));
        TestTrue(TEXT("Both support boots hold a ground point"),FMath::Min(Longest[0],Longest[1])>=(Speed<200.?6:3));
        TestTrue(TEXT("Both swing feet clear ground"),FMath::Min(Lift[0],Lift[1])>3.);
        TestTrue(TEXT("Heel strike rolls through to toe-off"),HeelPitch>7. && PushPitch< -12.);
        AddInfo(FString::Printf(TEXT("Rearward passes %d/%d, stride periods %d..%d frames at 60 Hz, frames outside the straight gait %d"),Crossings[0],Crossings[1],Shortest,LongestPeriod,WrongGait));
        TestTrue(TEXT("Straight gait keeps the alternating cadence through loop seams"),
            FMath::Min(Crossings[0],Crossings[1])>=5 && LongestPeriod-Shortest<=10 && WrongGait==0);
        AddInfo(FString::Printf(TEXT("Trailing ankle reversed %d/%d times; longest near-stationary rear swing %d frames"),Reversals[0],Reversals[1],LongestRearPause));
        if(Export)
        {
            const FString Folder=FPaths::ProjectSavedDir()/TEXT("Automation");
            IFileManager::Get().MakeDirectory(*Folder,true);
            TestTrue(TEXT("Saved the sampled stride"),FFileHelper::SaveStringToFile(Trace,*(Folder/FString::Printf(TEXT("Stride%.0f.csv"),Speed))));
        }
        TestTrue(TEXT("Each backswing turns forward once without hanging behind the hip"),
            FMath::Abs(Reversals[0]-Crossings[0])<=1 && FMath::Abs(Reversals[1]-Crossings[1])<=1 && LongestRearPause<7);
        TestTrue(TEXT("Both boots settle beneath the stopped pilot in the captured idle"),Drift<1. && Stagger<32. && Suit->Motion.CurrentTake()==FName(TEXT("Idle")));
    }
    Suit->DestroyComponent();return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCrewWalkRestart,"StarProject.Crew.WalkRestart",
    EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FCrewWalkRestart::RunTest(const FString&)
{
    UWorld* World=GEngine->GameViewport?GEngine->GameViewport->GetWorld():nullptr;
    if(!World)return false;
    TActorIterator<ASurveyShip> Ships(World);if(!Ships)return false;
    ASurveyShip* Ship=*Ships;
    auto* Suit=NewObject<USurveySuit>(Ship);Suit->RegisterComponent();Suit->SetVisibility(false);
    const FTransform Hull=Ship->GetActorTransform();
    const FVector Forward=Hull.GetUnitAxis(EAxis::X),Right=Hull.GetUnitAxis(EAxis::Y);
    auto Restart=[&](double Before,double Pause,FVector Target,const FString& Loop)
    {
        Suit->ResetContacts();
        FCrewPose P;P.Dt=1./60.;P.Facing=Hull.GetRotation();P.Feet=Hull.TransformPosition(FVector(0.,0.,6500.));
        auto Tick=[&](FVector Desired)
        {
            P.DesiredVelocity=Desired;
            P.Velocity+=((Desired-P.Velocity)*6.5).GetClampedToMaxSize(550.)*P.Dt;
            P.Feet+=P.Velocity*P.Dt;Suit->Pose(P);
        };
        for(int I=0;I<100;++I)Tick(Forward*Before);
        for(int I=0;I<FMath::RoundToInt(Pause/P.Dt);++I)Tick(FVector::ZeroVector);
        FString Sequence;
        FName Last;
        int OtherFrames=0;
        const FString Gait=Loop.StartsWith(TEXT("Run"))?TEXT("Run"):TEXT("Walk");
        for(int I=0;I<90;++I)
        {
            Tick(Target);
            const FName Name=Suit->Motion.CurrentTake();
            const FString Take=Name.ToString();
            if(Name!=Last){Sequence+=FString::Printf(TEXT(" %d=%s"),I,*Take);Last=Name;}
            if(!Take.StartsWith(Gait+TEXT("Start")) && Take!=Loop)++OtherFrames;
        }
        const FString Case=FString::Printf(TEXT("From %.0f cm/s, %.2f s pause, %s"),Before,Pause,*Loop);
        AddInfo(Case+TEXT(" clips:")+Sequence);
        TestEqual(Case+TEXT(" frames in an unrelated gait or stop"),OtherFrames,0);
        TestEqual(Case+TEXT(" settled stride"),Last,FName(*Loop));
    };
    for(double Before:{145.,350.})
        for(double Pause:{.18,.50,1.15})
            Restart(Before,Pause,Forward*145.,TEXT("WalkF"));
    Restart(145.,.65,Right*145.,TEXT("WalkRR"));
    Restart(145.,.65,-Forward*145.,TEXT("WalkB"));
    Restart(145.,1.15,Forward*350.,TEXT("RunF"));
    Suit->DestroyComponent();
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCrewCapturedJump,"StarProject.Crew.CapturedJump",
    EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FCrewCapturedJump::RunTest(const FString&)
{
    UWorld* World=GEngine->GameViewport?GEngine->GameViewport->GetWorld():nullptr;
    if(!World)return false;
    TActorIterator<ASurveyShip> Ships(World);if(!Ships)return false;
    ASurveyShip* Ship=*Ships;
    auto* Suit=NewObject<USurveySuit>(Ship);Suit->RegisterComponent();Suit->SetVisibility(false);
    FCrewPose P;P.Dt=1./60.;P.Facing=Ship->GetActorQuat();P.FirstPerson=true;
    const FVector Up=P.Facing.GetUpVector(),Base=Ship->GetActorLocation()+Up*7000.;
    P.Feet=Base;
    auto Hip=[&]{return Suit->ComponentPose[Suit->Joint(TEXT("pelvis"))].GetTranslation().Z;};
    for(int I=0;I<75;++I)Suit->Pose(P);
    TestTrue(TEXT("Captured idle and its retargeted clips are loaded"),Suit->Motion.CurrentTake()==FName(TEXT("Idle")) &&
        Suit->MotionAssets.Num()>=40 && !Suit->MotionAssets.Contains(nullptr));
    const double Idle=Hip();
    double Lowest=Idle,EyeLow=Suit->WalkingEyeOffset(),EyeRest=EyeLow;
    double PreviousHip=Hip(),PeakRise=0.;
    for(int I=0;I<24;++I)
    {
        P.JumpGather=double(I)/24.;Suit->Pose(P);
        PeakRise=FMath::Max(PeakRise,(Hip()-PreviousHip)/P.Dt);PreviousHip=Hip();
        Lowest=FMath::Min(Lowest,Hip());EyeLow=FMath::Min(EyeLow,Suit->WalkingEyeOffset());
    }
    TestTrue(TEXT("Countermovement lowers the hips and the first-person eye while still grounded"),Idle-Lowest>7. && EyeRest-EyeLow>5.);
    TestTrue(TEXT("Extending a planted suit never lifts the hip faster than its push-off"),PeakRise<=185.1);
    TestTrue(TEXT("Grounded push plays a standing takeoff capture"),Suit->Motion.CurrentTake().ToString().StartsWith(TEXT("LaunchStand")));
    const double G=762.;
    P.JumpGather=-1.;P.Grounded=false;P.LaunchSpeed=FMath::Sqrt(2.*G*78.);
    double Split=0.;
    for(double T=0.;T<2.*P.LaunchSpeed/G;T+=P.Dt)
    {
        P.Velocity=Up*(P.LaunchSpeed-G*T);
        P.Feet=Base+Up*(P.LaunchSpeed*T-.5*G*T*T);
        Suit->Pose(P);
        Split=FMath::Max(Split,FMath::Abs(Up.Dot(Suit->BootSurface(1)-Suit->BootSurface(0))));
    }
    TestTrue(TEXT("Airborne suit tucks its legs and prepares a landing"),Split>17. && Suit->Motion.CurrentTake().ToString().StartsWith(TEXT("Land")));
    P.Feet=Base;P.Velocity=FVector::ZeroVector;P.Grounded=true;
    double Impact=Idle;
    for(int I=0;I<110;++I)
    {
        Suit->Pose(P);if(I<28)Impact=FMath::Min(Impact,Hip());
    }
    AddInfo(FString::Printf(TEXT("Hip compression: takeoff %.1f cm, landing %.1f cm; FP eye lowers %.1f cm; airborne foot separation %.1f cm"),Idle-Lowest,Idle-Impact,EyeRest-EyeLow,Split));
    TestTrue(TEXT("Landing absorbs impact then returns to standing capture"),Idle-Impact>10. && Suit->Motion.CurrentTake()==FName(TEXT("Idle")));
    const FVector Ahead=P.Facing.GetForwardVector();
    P.DesiredVelocity=Ahead*145.;P.JumpGather=0.;Suit->Pose(P);
    TestTrue(TEXT("Walking and jumping on the same input frame starts a moving takeoff"),
        Suit->Motion.CurrentTake().ToString().StartsWith(TEXT("LaunchMove")));
    P.JumpGather=-1.;P.Grounded=false;P.DesiredVelocity=FVector::ZeroVector;
    P.Velocity=Ahead*123.-Up*(.8*P.LaunchSpeed);Suit->Pose(P);
    TestTrue(TEXT("Releasing walk in flight keeps the moving landing appropriate to the actual velocity"),
        Suit->Motion.CurrentTake().ToString().StartsWith(TEXT("LandMove")));
    Suit->DestroyComponent();return true;
}
#endif
