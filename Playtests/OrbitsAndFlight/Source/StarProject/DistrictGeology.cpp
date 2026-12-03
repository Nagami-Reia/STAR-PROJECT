#include "SurveyFieldDistrict.h"
#include "ProceduralMeshComponent.h"

namespace
{
struct FRockSurface
{
    TArray<FVector> Positions,Normals;
    TArray<int32> Indices;
    TArray<FVector2D> XY,Z;
    TArray<FLinearColor> Colors;

    void Quad(FVector A,FVector B,FVector C,FVector D,FLinearColor Color)
    {
        const FVector N=FVector::CrossProduct(B-A,C-A).GetSafeNormal();
        const int32 I=Positions.Num();
        for(const FVector& P : {A,B,C,D})
        {
            Positions.Add(P*100.);
            Normals.Add(N);
            XY.Emplace(P.X,P.Y);
            Z.Emplace(P.Z,0.);
            Colors.Add(Color);
        }
        Indices.Append({I,I+2,I+1,I,I+3,I+2});
    }

    void Install(UProceduralMeshComponent& Mesh)
    {
        Mesh.ClearAllMeshSections();
        if(!Indices.IsEmpty())
            Mesh.CreateMeshSection_LinearColor(0,Positions,Indices,Normals,XY,Z,{},{},Colors,{},true);
    }
};

constexpr double FirstX=148.,LastX=180.,Interval=2.;
double MarginY(ESurveyBody Body,double X)
{
    const double Along=X-FirstX;
    if(Body==ESurveyBody::Rime) return 27.2+1.35*FMath::Sin(.31*Along)+.37*FMath::Sin(.83*Along);
    return 27.9+1.55*FMath::Cos(.23*Along)+.65*FMath::Sin(.58*Along);
}
double LipHeight(ESurveyBody Body,double X)
{
    return Body==ESurveyBody::Rime ? 1.55+.36*FMath::Sin(.39*X) : 1.09+.20*FMath::Sin(1.25*X);
}
}

void ASurveyFieldDistrict::BuildGeology()
{
    FRockSurface Bed,First,Second;
    ContactLineCm.Reset();
    auto P=[this](double X,double Y,double H) { return LocalPoint(X,Y,H)*.01; };
    if(Body==ESurveyBody::Ferrum)
    {
        // The two exposed mine faces carry physically different bedded iron concentrations.
        for(int32 Cut=0; Cut<2; ++Cut)
        {
            FRockSurface& Face=Cut==0?First:Second;
            const double Mid=Cut==0?152.:173.;
            const FLinearColor Matrix(.19f,.086f,.051f),Ore(.43f,.105f,.028f);
            for(int32 I=0; I<6; ++I)
            {
                const double A=Mid-4.8+1.6*I,B=A+1.6;
                auto Exposure=[&](double X,double H)
                {
                    return P(X,26.+.32*FMath::Sin(X*.91)+.10*H,H);
                };
                const double Lower=.43+.09*FMath::Sin(.67*A),NextLower=.43+.09*FMath::Sin(.67*B);
                const double Upper=Lower+(Cut==0?.42:1.37),NextUpper=NextLower+(Cut==0?.42:1.37);
                const double Top=2.65+.21*FMath::Cos(A),NextTop=2.65+.21*FMath::Cos(B);
                Face.Quad(Exposure(A,-.26),Exposure(B,-.26),Exposure(B,NextLower),Exposure(A,Lower),Matrix);
                Face.Quad(Exposure(A,Lower),Exposure(B,NextLower),Exposure(B,NextUpper),Exposure(A,Upper),Ore);
                Face.Quad(Exposure(A,Upper),Exposure(B,NextUpper),Exposure(B,NextTop),Exposure(A,Top),Matrix*.80f);
                Bed.Quad(Exposure(A,Top),Exposure(B,NextTop),P(B,31.,.18),P(A,31.,.18),Matrix*1.22f);
                if(I==0) Bed.Quad(P(A,31.,-.26),Exposure(A,-.26),Exposure(A,Top),P(A,31.,.18),Matrix);
                if(I==5) Bed.Quad(Exposure(B,-.26),P(B,31.,-.26),P(B,31.,.18),Exposure(B,NextTop),Matrix);
            }
        }
    }
    else
    {
        const bool Ice=Body==ESurveyBody::Rime;
        const FLinearColor Lower=Ice?FLinearColor(.065f,.075f,.08f):FLinearColor(.26f,.21f,.17f);
        const FLinearColor Upper=Ice?FLinearColor(.64f,.81f,.85f):FLinearColor(.048f,.046f,.052f);
        const FLinearColor Edge=Ice?FLinearColor(.37f,.58f,.66f):FLinearColor(.075f,.061f,.060f);
        for(double X=FirstX; X<LastX; X+=Interval)
        {
            const double B=X+Interval,AY=MarginY(Body,X),BY=MarginY(Body,B);
            const FVector FootA=P(X,AY,.24),FootB=P(B,BY,.24);
            if (ContactLineCm.IsEmpty()) ContactLineCm.Add(FootA*100.);
            ContactLineCm.Add(FootB*100.);
            const FVector LipA=P(X,AY,LipHeight(Body,X)),LipB=P(B,BY,LipHeight(Body,B));
            // The old bench or flow visibly continues beneath the younger sheet.
            Bed.Quad(P(X,17.,.08),P(B,17.,.08),FootB,FootA,Lower);
            Bed.Quad(FootA,FootB,P(B,BY+6.,.20),P(X,AY+6.,.20),Lower);
            First.Quad(FootA,FootB,LipB,LipA,Edge);
            FVector NearA=LipA,NearB=LipB;
            for(int32 Strip=1; Strip<=6; ++Strip)
            {
                const double Depth=Strip*1.8;
                auto Top=[&](double AtX,double AtY)
                {
                    const double Relief=Ice ? .045*FMath::Sin(AtX*.47+Depth*.35) :
                        .15+.58*FMath::Pow(.5+.5*FMath::Cos(Depth*1.52+.055*AtX),3.);
                    return P(AtX,AtY+Depth,LipHeight(Body,AtX)+Relief);
                };
                const FVector FarA=Top(X,AY),FarB=Top(B,BY);
                Bed.Quad(NearA,NearB,FarB,FarA,Upper*(Ice?1.f:Strip%2?.85f:1.14f));
                NearA=FarA; NearB=FarB;
            }
            Bed.Quad(NearA,NearB,P(B,BY+13.,-.12),P(X,AY+13.,-.12),Upper);
        }
    }
    Bed.Install(*CountryRock);
    First.Install(*ExposureA);
    Second.Install(*ExposureB);
}

FVector ASurveyFieldDistrict::SignalPoint(const FFieldInvestigation* Book) const
{
    if(Body==ESurveyBody::Ferrum)
    {
        const auto* Face=Book && Book->Reading(EFieldExposure::CutA)?ExposureB.Get():ExposureA.Get();
        return Face->Bounds.Origin;
    }
    if(ContactLineCm.IsEmpty()) return FieldWaypoint();
    int Index=ContactLineCm.Num()/2;
    if(Body==ESurveyBody::Rime && Book && !Book->Observations.IsEmpty())
    {
        const FVector First=GetActorTransform().InverseTransformPosition(Book->Observations[0].Site.Resolve(GetWorld()));
        const int Low=ContactLineCm.Num()/5,High=ContactLineCm.Num()-1-Low;
        Index=FVector::DistSquared(First,ContactLineCm[Low])>FVector::DistSquared(First,ContactLineCm[High])?Low:High;
    }
    return GetActorTransform().TransformPosition(ContactLineCm[Index]);
}

bool ASurveyFieldDistrict::ReadExposure(const FHitResult& Hit,FFieldObservation& Result) const
{
    const auto* Component=Hit.GetComponent();
    const bool bOnFace=Component==ExposureA || Component==ExposureB;
    const bool bOnIceMarginBed=Body==ESurveyBody::Rime && Component==CountryRock;
    if(Hit.GetActor()!=this || (!bOnFace && !bOnIceMarginBed)) return false;
    FFieldObservation Sample;
    FVector Site=Hit.ImpactPoint;
    if(Body==ESurveyBody::Ferrum)
    {
        Sample.Exposure=Component==ExposureA?EFieldExposure::CutA:EFieldExposure::CutB;
        Sample.IronMassPercent=Component==ExposureA?32.4:58.7;
    }
    else
    {
        if (ContactLineCm.Num()<2) return false;
        const FVector LocalHit=GetActorTransform().InverseTransformPosition(Site);
        double ClosestSq=TNumericLimits<double>::Max();
        FVector Closest=FVector::ZeroVector;
        for (int32 Index=1; Index<ContactLineCm.Num(); ++Index)
        {
            const FVector Candidate=FMath::ClosestPointOnSegment(LocalHit,ContactLineCm[Index-1],ContactLineCm[Index]);
            const double DistanceSq=FVector::DistSquared(LocalHit,Candidate);
            if (DistanceSq<ClosestSq)
            {
                ClosestSq=DistanceSq;
                Closest=Candidate;
            }
        }
        // A map fix requires sighting the junction from either exposed surface.
        if (Body==ESurveyBody::Rime && ClosestSq>FMath::Square(35.)) return false;
        Site=GetActorTransform().TransformPosition(Closest);
        Sample.Exposure=Body==ESurveyBody::Rime?EFieldExposure::IceRockContact:EFieldExposure::FlowOverlap;
    }
    Sample.Site=FSurveyFix::At(Site,Body,GetWorld());
    Result=Sample;
    return true;
}
