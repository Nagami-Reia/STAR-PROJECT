#include "SurveyPort.h"
#include "MeridianTransit.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Components/TextRenderComponent.h"
#include "Materials/MaterialInterface.h"

void ASurveyPort::CreateMetroServices()
{
    for(int I=0;I<InteriorStops.Num();++I){
        const FName Net=InteriorStops[I].Network;
        if(!Net.ToString().StartsWith(TEXT("Metro")))continue;
        auto& Line=Services.FindOrAdd(Net);
        if(Line.Origin==INDEX_NONE){Line.Origin=I;continue;}
        Line.Destination=I;
        Line.Path=MetroPath(Line.Origin,I);
        for(int J=1;J<Line.Path.Num();++J)Line.Length+=FVector::Dist(Line.Path[J-1],Line.Path[J]);
        Line.Vehicle=NewObject<USceneComponent>(this);
        Line.Vehicle->SetMobility(EComponentMobility::Movable);
        Line.Vehicle->SetupAttachment(GetRootComponent());Line.Vehicle->RegisterComponent();
        const int LineIndex=Net.ToString().Right(1)[0]-'0';
        const FString Code=LineTitle(LineIndex);
        InstallPlatform(Line.Origin,false,TEXT("CIVIC CENTRAL"),Code);
        InstallPlatform(Line.Destination,true,InteriorStops[I].Label.ToUpper(),Code);
        Line.Doors=FitCoach(Line.Vehicle,false,Code.Left(2)+TEXT("   /   DISTRICT TRANSIT"));
        const FVector Right=Line.Path[1]-Line.Path[0];
        Line.PlatformSide=FMath::Sign(FVector::DotProduct(FVector::CrossProduct(FVector::UpVector,Right),
            InteriorStops[Line.Origin].Local-Line.Path[0]));
        SetTransitDoors(Line.Doors,Line.Destination,Line.Origin,Line.PlatformSide,2.*DoorSeconds,2.*DoorSeconds);
        PositionMetro(Line,0.);
    }
}
void ASurveyPort::PositionMetro(FMetroService& Line,double Distance)
{
    for(int I=1;I<Line.Path.Num();++I){
        const FVector A=Line.Path[I-1],D=Line.Path[I]-A;
        const double L=D.Size();
        if(Distance<=L || I==Line.Path.Num()-1){
            // Blend the tangent through each sampled bend. This keeps the
            // walker's view continuous without changing the surveyed track.
            const double T=FMath::Clamp(Distance/L,0.,1.);
            const FVector Unit=D.GetSafeNormal();
            const FVector In=I>1?(A-Line.Path[I-2]).GetSafeNormal():Unit;
            const FVector Out=I+1<Line.Path.Num()?(Line.Path[I+1]-Line.Path[I]).GetSafeNormal():Unit;
            const FVector Tangent=MeridianTransit::Tangent(In,Unit,Out,T);
            Line.Vehicle->SetRelativeLocationAndRotation((A+D*T)*100.,(Line.Reversed?-Tangent:Tangent).Rotation());
            return;
        }
        Distance-=L;
    }
}
const TCHAR* ASurveyPort::LineTitle(int Index)
{
    static const TCHAR* Titles[]={TEXT("W1  WEST / MARKET + MEDICAL"),TEXT("W2  WEST / CITY CUSTOMS"),TEXT("W3  WEST / OUTER CUSTOMS"),TEXT("E1  EAST / CITY CUSTOMS"),TEXT("E2  EAST / OUTER CUSTOMS")};
    return Titles[FMath::Clamp(Index,0,4)];
}
FString ASurveyPort::StopTitle(const FInteriorStop& Stop)
{
    if(Stop.Label.StartsWith(TEXT("City rail interchange / "))){
        const int Line=FCString::Atoi(*Stop.Label.Right(1))-1;
        return FString::Printf(TEXT("L%02d   %s"),Line+2,LineTitle(Line));
    }
    return Stop.Label;
}
FString ASurveyPort::MetroBoard(int Stop,bool Passenger,bool StatusOnly) const
{
    const auto& Station=InteriorStops[Stop];
    const auto* Line=Services.Find(Station.Network);
    if(!Line)return {};
    const int Peer=Line->Origin==Stop?Line->Destination:Line->Origin;
    const int Seconds=FMath::CeilToInt(FMath::Max(0.,Line->Duration-Line->Elapsed));
    if(Passenger)return FString::Printf(TEXT("Next: %s   |   %ds"),*Station.Label,Seconds);
    FString State;
    if(Line->Duration>0.)
        State=Line->Destination==Stop?FString::Printf(TEXT("Approaching  %ds"),Seconds):TEXT("Departed");
    else State=Line->Origin==Stop?TEXT("Ready   [T] Board"):TEXT("[T] Call train");
    return StatusOnly?State:InteriorStops[Peer].Label+TEXT("   |   ")+State;
}
void ASurveyPort::RefreshPlatformBoards()
{
    for(const FBoardFace& Face:PlatformBoards){
        FString Display;
        if(Face.Stop>=0)Display=MetroBoard(Face.Stop,false,Face.StatusOnly);
        else if(IsMoving())
            Display=(bCityBound==(Face.Stop==CivicPlatform))?
                FString::Printf(TEXT("ARRIVING   %02d s"),FMath::CeilToInt((1.-Progress)*100.)):TEXT("TRAIN DEPARTED");
        else Display=(bCityBound==(Face.Stop==CivicPlatform))?TEXT("READY   [T] BOARD"):TEXT("[T] CALL EXPRESS");
        if(Face.Text->Text.ToString()!=Display)Face.Text->SetText(FText::FromString(Display));
    }
}
bool ASurveyPort::MetroAt(int Stop) const
{
    const auto* Line=Services.Find(InteriorStops[Stop].Network);
    return Line && Line->Duration==0. && Line->Origin==Stop;
}
bool ASurveyPort::MetroMoving(int Stop) const
{
    const auto* Line=Services.Find(InteriorStops[Stop].Network);
    return Line && Line->Duration>0.;
}
FVector ASurveyPort::MetroPassengerEye(int Stop) const
{
    return CoachFrame(Stop).TransformPosition({0,0,191.});
}
FTransform ASurveyPort::CoachFrame(int Stop) const
{
    return Stop==INDEX_NONE?Car->GetComponentTransform():
        Services.FindChecked(InteriorStops[Stop].Network).Vehicle->GetComponentTransform();
}
double ASurveyPort::BoardingSide(int Stop) const
{
    return Stop==INDEX_NONE?1.:Services.FindChecked(InteriorStops[Stop].Network).PlatformSide;
}
int ASurveyPort::RequestMetro(int Stop)
{
    auto* Line=Services.Find(InteriorStops[Stop].Network);
    if(!Line || Line->Duration>0.)return INDEX_NONE;
    Line->Elapsed=0.;
    Line->Duration=Line->Length/(85.*.9)+2.*DoorSeconds;
    return Stop==Line->Origin?Line->Destination:INDEX_NONE;
}
void ASurveyPort::AdvanceMetroServices(double Dt)
{
    for(auto& Entry:Services){
        auto& Line=Entry.Value;
        if(Line.Duration<=0.)continue;
        Line.Elapsed+=Dt;
        const double T=FMath::Clamp((Line.Elapsed-DoorSeconds)/(Line.Duration-2.*DoorSeconds),0.,1.);
        SetTransitDoors(Line.Doors,Line.Origin,Line.Destination,Line.PlatformSide,Line.Elapsed,Line.Duration);
        const double Position=T<.1?5.*T*T:T>.9?.9-5.*FMath::Square(1.-T):T-.05;
        PositionMetro(Line,Line.Length*Position/.9);
        if(Line.Elapsed>=Line.Duration){
            Swap(Line.Origin,Line.Destination);
            Algo::Reverse(Line.Path);
            Line.Reversed=!Line.Reversed;
            Line.Duration=0.;
        }
    }
}
