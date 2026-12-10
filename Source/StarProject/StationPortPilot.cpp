#include "SurveyMode.h"
#include "SurveyOrbitalStation.h"
#include "SurveyVessel.h"
#include "MeridianBerth.h"

using namespace MeridianBerth;

int ASurveyPawn::ApproachPort() const
{
    if(!OrbitalStation || !Ship)return INDEX_NONE;
    const auto& Fixed=OrbitalStation->GetActorTransform();
    const auto& Hull=Ship->GetActorTransform();
    int Best=INDEX_NONE;double Range=DBL_MAX;
    for(int I=0;I<PortCount;++I) {
        const auto A=Measure(I,Fixed,Hull,HullVelocity);
        if(A.InApproach() && A.Error.SizeSquared()<Range){Best=I;Range=A.Error.SizeSquared();}
    }
    return Best;
}
void ASurveyPawn::PositionDockPilot(const FTransform& Pose,FVector Velocity)
{
    HullVelocity=Velocity;FlightSpeedMS=Velocity.Size()*.01;VerticalSpeed=Velocity.Dot(Pose.GetUnitAxis(EAxis::Z))*.01;
    RollRate=MouseBank=0.;Ship->SetActorTransform(Pose);
    if(bFlying)SetActorLocationAndRotation(Pose.GetLocation(),Pose.GetRotation());
}
void ASurveyPawn::ClearBerth()
{
    ClampedPort=AutoPort=INDEX_NONE;bOnFinal=bReleasing=bDockKeyPending=bDockKeyConsumed=false;DockKeyTime=ReleaseTravel=0.;
    if(OrbitalStation)OrbitalStation->SetBerthedVessel(INDEX_NONE,false);
}
void ASurveyPawn::LatchPort(int PortId)
{
    ClampedPort=PortId;AutoPort=INDEX_NONE;bOnFinal=false;
    PositionDockPilot(FTransform(ShipCentre(PortId))*OrbitalStation->GetActorTransform());
    SetDeckStatus(EDeckStatus::Flight);
    PositionLandingGear(10000.);bWingsExtended=false;bHatchOpen=true;
    UpdateVesselMechanisms(0.f);
    Report(FString(PortName(PortId))+TEXT("   /   HARD DOCK"));
}
bool ASurveyPawn::TickDockPilot(APlayerController& PC,double Dt)
{
    const int Candidate=ApproachPort();
    const bool Busy=ClampedPort!=INDEX_NONE || AutoPort!=INDEX_NONE;
    if(PC.WasInputKeyJustPressed(EKeys::N) && (Busy || (Candidate!=INDEX_NONE && !IsShipLanded()))) {
        bDockKeyPending=true;bDockKeyConsumed=false;DockKeyTime=0.;
    }
    if(bDockKeyPending && PC.IsInputKeyDown(EKeys::N)) {
        DockKeyTime+=Dt;
        if(!bDockKeyConsumed && DockKeyTime>=.8) {
            bDockKeyConsumed=true;
            if(ClampedPort!=INDEX_NONE) {bReleasing=true;bHatchOpen=false;}
            else if(AutoPort!=INDEX_NONE) {AutoPort=INDEX_NONE;Report(TEXT("Automatic docking cancelled"));return true;}
            else if(Candidate!=INDEX_NONE) {
                if(HullVelocity.Size()>2200.)Report(TEXT("Reduce closing speed below 22 m/s for automatic docking"));
                else {StopQuantum();AutoPort=Candidate;bOnFinal=false;bWingsExtended=false;bHatchOpen=false;}
            }
        }
    }
    if(bDockKeyPending && !PC.IsInputKeyDown(EKeys::N)) {
        const bool Tap=!bDockKeyConsumed;bDockKeyPending=bDockKeyConsumed=false;
        if(Tap) {OpenNavigation();return true;}
    }
    if(ClampedPort==INDEX_NONE && AutoPort==INDEX_NONE)return false;
    if(PC.WasInputKeyJustPressed(EKeys::F9)) {ContinueCheckpoint();return true;}
    if(PC.WasInputKeyJustPressed(EKeys::F5))WriteCheckpoint();
    const auto& Fixed=OrbitalStation->GetActorTransform();
    const FVector Normal=Fixed.GetUnitAxis(EAxis::Y);
    if(ClampedPort!=INDEX_NONE) {
        if(bReleasing) {
            bHatchOpen=false;
            if(AccessPose>0.)return true;
            OrbitalStation->SetBerthedVessel(INDEX_NONE,false);
            if(!OrbitalStation->CollarStowed(ClampedPort))return true;
            ReleaseTravel=FMath::Min(1000.,ReleaseTravel+Dt*175.);
            const FVector At=ShipCentre(ClampedPort)+FVector(0,ReleaseTravel,0);
            PositionDockPilot(FTransform(At)*Fixed);
            if(ReleaseTravel>=1000.) {ClearBerth();Report(TEXT("Clear of axial port"));}
        } else if(PC.WasInputKeyJustPressed(EKeys::X) || PC.WasInputKeyJustPressed(EKeys::F))EnterCabin(SurveyVessel::AisleEye);
        return true;
    }
    for(const auto Key:{EKeys::W,EKeys::A,EKeys::S,EKeys::D,EKeys::SpaceBar,EKeys::LeftControl,EKeys::Q,EKeys::E,EKeys::X,EKeys::F})
        if(PC.IsInputKeyDown(Key)) {AutoPort=INDEX_NONE;Report(TEXT("Manual flight control"));return false;}
    bHatchOpen=bWingsExtended=false;
    if(AccessPose>0.f || WingDeployment>0.f) {HullVelocity=FVector::ZeroVector;return true;}
    const FTransform From=Ship->GetActorTransform();
    const FVector Final=Fixed.TransformPosition(ShipCentre(AutoPort));
    const FVector Stand=Final+Normal*3200.;
    const double Standoff=(From.GetLocation()-Final).Dot(Normal);
    const bool BackOut=!bOnFinal && Standoff<3050.;
    const FVector Target=bOnFinal?Final:BackOut?From.GetLocation()+Normal*(3200.-Standoff):Stand;
    const double Range=FVector::Dist(From.GetLocation(),Target);
    const double Speed=bOnFinal?FMath::Clamp(Range*.9,18.,620.):FMath::Clamp(Range*1.2,100.,2600.);
    const FVector At=FMath::VInterpConstantTo(From.GetLocation(),Target,Dt,Speed);
    const double Angle=From.GetRotation().AngularDistance(Fixed.GetRotation());
    const FQuat Q=BackOut?From.GetRotation():FQuat::Slerp(From.GetRotation(),Fixed.GetRotation(),
        FMath::Min(1.,Dt*FMath::DegreesToRadians(35.)/FMath::Max(Angle,1.e-8))).GetNormalized();
    const FTransform Next(Q,At);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(AxialApproach),false,Ship);
    for(const double X:{-655.,0.,655.}) {
        FHitResult Hit;const FVector Start=From.TransformPosition({X,0,0}),End=Next.TransformPosition({X,0,0});
        if(!Start.Equals(End,.01) && GetWorld()->SweepSingleByChannel(Hit,Start,End,FQuat::Identity,ECC_GameTraceChannel1,
            FCollisionShape::MakeSphere(150.f),Query)) {
            AutoPort=INDEX_NONE;PositionDockPilot(From);Report(TEXT("Approach obstructed   /   manual control"));return true;
        }
    }
    PositionDockPilot(Next,(At-From.GetLocation())/FMath::Max(.0001,Dt));
    if(!bOnFinal && At.Equals(Stand,2.) && Q.AngularDistance(Fixed.GetRotation())<.006) bOnFinal=true;
    if(bOnFinal && Measure(AutoPort,Fixed,Next,HullVelocity).CanLatch())LatchPort(AutoPort);
    return true;
}

void ASurveyPawn::CheckManualCapture(const FTransform& PreviousHull,FVector PreviousVelocity)
{
    if(!OrbitalStation || IsShipLanded() || bReleasing || ClampedPort!=INDEX_NONE)return;
    const auto& Fixed=OrbitalStation->GetActorTransform();
    const FTransform Now=Ship->GetActorTransform();
    if(FVector::DistSquared(Now.GetLocation(),Fixed.GetLocation())>FMath::Square(60000.))return;
    for(int I=0;I<PortCount;++I) {
        const auto Before=Measure(I,Fixed,PreviousHull,PreviousVelocity),After=Measure(I,Fixed,Now,HullVelocity);
        if(!Before.InApproach())continue;
        if(!bHatchOpen && !bWingsExtended && AccessPose<=.001 && WingDeployment<=.001 && After.CanLatch() &&
           Before.Velocity.Size()<.95 && Before.Error.Y>=-.01) {LatchPort(I);return;}
        if(Before.Error.Y>.24 && After.Error.Y<=.24) {
            const auto Crossing=FMath::Lerp(Before.Error,After.Error,(Before.Error.Y-.24)/(Before.Error.Y-After.Error.Y));
            // The outer frame and hatch armour can touch well before their centrelines align.
            if(FMath::Abs(Crossing.X)>2.85 || FMath::Abs(Crossing.Z)>2.4)continue;
            const FVector Out=Fixed.GetUnitAxis(EAxis::Y);
            const FVector Stop=Now.GetLocation()+Out*(.40-After.Error.Y)*100.;
            PositionDockPilot(FTransform(Now.GetRotation(),Stop),FVector::VectorPlaneProject(HullVelocity,Out));
            Report(TEXT("Collar contact rejected   /   check alignment, speed and hatch"));return;
        }
    }
}
