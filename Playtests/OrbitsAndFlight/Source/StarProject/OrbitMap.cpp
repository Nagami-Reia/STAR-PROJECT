#include "SurveyMode.h"
#include "SurveyEventCalendar.h"
#include "HudPen.h"
#include "SurveyAtmosphereModel.h"
#include "SurveyCruise.h"
#include "SurveyScene.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace
{
    FString Interval(double Seconds)
    {
        const int64 Total=FMath::Max<int64>(0,FMath::RoundToInt64(Seconds));
        if(Total>=86400) return FString::Printf(TEXT("%lld d %02lld h"),Total/86400,(Total/3600)%24);
        if(Total>=3600) return FString::Printf(TEXT("%lld h %02lld min"),Total/3600,(Total/60)%60);
        return FString::Printf(TEXT("%lld min %02lld s"),Total/60,Total%60);
    }
}

void ASurveyHUD::DrawOrbitMap(const ASurveyPawn& Pilot,FHudPen& P)
{
    using namespace SurveyEphemeris;
    const auto* Scene=GetWorld()->GetSubsystem<USurveyScene>();
    const double T=Scene->Seconds;
    const float U=P.S,Width=FMath::Min(P.W-40.f*U,1400.f*U),Height=FMath::Min(P.H-40.f*U,860.f*U);
    const float X=(P.W-Width)*.5f,Y=(P.H-Height)*.5f,Side=FMath::Min(Height-100.f*U,Width*.64f);
    const FVector2f Centre(X+Side*.50f+22.f*U,Y+Height*.53f);
    const FVector2f Text(X+Side+44.f*U,Y+112.f*U);
    const FLinearColor Paper(.012f,.022f,.034f,.98f),White(.82f,.89f,.92f),Dim(.34f,.47f,.52f),
        Line(.065f,.115f,.14f),Star(1.f,.56f,.18f),Selected(.27f,.85f,.76f);
    const FLinearColor BodyColours[4]={{.65f,.80f,.81f},{.82f,.38f,.23f},{.52f,.72f,1.f},{.71f,.58f,.39f}};
    const double Scale=Side*.46/Body(ESurveyBody::Rime).SemiMajorM;
    const auto Plot=[&](const FVector& V){return Centre+FVector2f(float(V.X*Scale),float(-V.Y*Scale));};
    P.Box(X,Y,Width,Height,9.f*U,Paper);
    P.Write(TEXT("System map"),P.Body(30),X+32.f*U,Y+46.f*U,White);
    P.Write(TEXT("O   Return to flight"),P.Label(16),X+Width-30.f*U,Y+44.f*U,Dim,FHudPen::EAlign::Right);
    P.Line({X+22.f*U,Y+65.f*U},{X+Width-22.f*U,Y+65.f*U},U,Line);
    for(int32 I=0;I<SurveySystem::LandableBodies;++I)
    {
        const auto Id=ESurveyBody(I);
        FVector2f From=Plot(Planet(Id,T).PositionM);
        for(int32 J=1;J<=96;++J)
        {
            const FVector2f To=Plot(Planet(Id,T+Body(Id).PeriodS*J/96.).PositionM);
            P.Line(From,To,U,Line); From=To;
        }
    }
    const FVector Own=Scene->UnprojectM(Pilot.GetActorLocation()*.01);
    const auto& Flight=Pilot.SystemFlight;
    if(Flight.bCoursePlotted)
    {
        if(T<PreviewEpoch || T-PreviewEpoch>4. || PreviewCourse!=int32(Flight.Course) ||
            PreviewMark!=Flight.CourseMark || bPreviewStation!=Pilot.Station.bCourse)
        {
            PreviewEpoch=T; PreviewCourse=int32(Flight.Course); PreviewMark=Flight.CourseMark;
            bPreviewStation=Pilot.Station.bCourse; PreviewOrbitM.Reset(); PreviewOrbitM.Add(Own);
            const auto Now=Pilot.CourseState(T,true);
            const auto Id=Pilot.Station.bCourse?ESurveyBody::Meridian:Flight.Course;
            const auto Ground=InBody(Id,Now,T);
            auto Destination=[&](double At) { return Pilot.Station.bCourse?Pilot.CourseState(At,true):FromBody(Id,Ground,At); };
            FState Moving=Flight.bInertial?FState{Flight.InertialM,Flight.InertialMS}:
                FromBody(Scene->Resident,{SurveySystem::LocalCm(Scene->Resident,Pilot.GetActorLocation(),GetWorld())*.01,Flight.VelocityMS},T);
            const double Departure=Flight.Drive==ESurveyDrive::Cruise && Flight.DepartureRangeM>0.?
                Flight.DepartureRangeM:FVector::Distance(Own,Now.PositionM);
            for(int32 J=0;J<1040;++J)
            {
                constexpr double Dt=.25;
                const double At=T+J*Dt;
                const auto Target=Destination(At);
                const double Lead=SurveyCruise::LeadSeconds(Departure,FVector::Distance(Moving.PositionM,Target.PositionM));
                const bool Arrived=SurveyCruise::Step(Moving,Departure,Target,
                    Destination(At+Lead).PositionM,Id,At,Dt);
                if(J%16==0 || Arrived) PreviewOrbitM.Add(Moving.PositionM);
                if(Arrived) break;
            }
        }
        for(int32 J=1;J<PreviewOrbitM.Num();++J)
            P.Line(Plot(PreviewOrbitM[J-1]),Plot(PreviewOrbitM[J]),1.7f*U,Selected);
    }
    else { PreviewCourse=-2; PreviewEpoch=-1.e6; }
    P.Diamond(Centre,6.f*U,Star);
    for(int32 I=0;I<4;++I)
    {
        const auto Id=ESurveyBody(I);
        const FVector2f Dot=Plot(Planet(Id,T).PositionM);
        P.Diamond(Dot,4.f*U,BodyColours[I]);
        const bool Below=I==1 || I==3;
        P.Write(SurveyAtmosphere::GetPlanet(I).Name,P.Label(15),Dot.X+7.f*U,Dot.Y+(Below?18.f:-7.f)*U,BodyColours[I]);
    }
    P.Arc(Plot(Own),9.f*U,2.f*U,0.f,1.f,White);
    P.Write(TEXT("COURSE"),P.Label(15,75),Text.X,Text.Y,Dim);
    P.Write(Flight.bCoursePlotted?Pilot.CourseLabel().ToString():TEXT("No course selected"),P.Body(23),Text.X,Text.Y+36.f*U,White);
    if(Flight.bCoursePlotted)
    {
        const double Range=FVector::Distance(Own,Pilot.CourseState(T,true).PositionM);
        P.Write(FString::Printf(TEXT("%.2f million km"),Range/1.e9),P.Instrument(18),Text.X,Text.Y+69.f*U,Selected);
    }
    P.Write(TEXT("NEXT ECLIPSE"),P.Label(15,75),Text.X,Text.Y+153.f*U,Dim);
    const FString Observer=(Pilot.Station.Attached() || Pilot.Station.bCourse || !SurveySystem::IsPlanet(Scene->Resident))?
        TEXT("Research Station"):SurveyAtmosphere::GetPlanet(int32(Scene->Resident)).Name;
    const auto* Event=SurveyEventCalendar().FindByPredicate([&](const FSurveyEclipse& E){return E.Observer==Observer && E.End>=T;});
    if(Event)
    {
        P.Write(Event->Occluder+TEXT(" from ")+Observer,P.Body(19),Text.X,Text.Y+189.f*U,White);
        const FString When=T<Event->Begin?TEXT("Begins in ")+Interval(Event->Begin-T):TEXT("Ends in ")+Interval(Event->End-T);
        P.Write(When,P.Instrument(17),Text.X,Text.Y+220.f*U,White);
        P.Write(FString::Printf(TEXT("%.1f%% of the star at maximum"),100.*Event->Depth),P.Body(16),Text.X,Text.Y+248.f*U,Dim);
    }
    else P.Write(TEXT("No event in the current tables"),P.Body(17),Text.X,Text.Y+189.f*U,White);
    P.Arc({Text.X+6.f*U,Y+Height-76.f*U},6.f*U,1.6f*U,0.f,1.f,White);
    P.Write(TEXT("Your ship"),P.Body(16),Text.X+23.f*U,Y+Height-70.f*U,White);
    P.Write(TEXT("N   Choose destination"),P.Label(16),Text.X,Y+Height-34.f*U,Dim);
}
