#include "FieldLandforms.h"

namespace
{
double Belt(double A,double B,double X){return FMath::SmoothStep(A,B,X);}
double Window(double E,double N)
{
    const double R=FMath::Sqrt(E*E+N*N);
    return Belt(345.,790.,R)*(1.-Belt(6450.,10600.,R));
}
double RiftAxis(double E)
{
    return 1680.+.12*E+310.*FMath::Sin(E/1190.+.19)+108.*FMath::Sin(E/437.);
}
double RimeIce(double E,double N)
{
    const double Cross=N-RiftAxis(E);
    const double Width=260.+54.*FMath::Sin(E/629.);
    const double Side=FMath::Abs(Cross)/(Cross<0.?Width*1.26:Width);
    const double Reach=1.-Belt(2550.,5270.,FMath::Abs(E+240.));
    const double Floor=-125.*(1.-Belt(.39,1.03,Side));
    const double Shelf=99.*(Belt(.52,.91,Side)-Belt(1.52,3.08,Side));
    const double High=71.*(Belt(.93,1.25,Side)-Belt(1.91,3.60,Side));
    const double Flute=15.*FMath::Sin(E/113.+Cross/187.)*(Belt(.42,.8,Side)-Belt(1.51,2.65,Side));
    const double Shoulder=(Cross>0.?60.:27.)*FMath::Exp(-FMath::Square((Side-2.07)/1.42));
    return Reach*(Floor+Shelf+High+Flute+Shoulder);
}
double Lobe(double E,double N,double CentreE,double CentreN,double A,double B,double Skew,double Seed)
{
    const double X=(E-CentreE)/A;
    const double Y=(N-CentreN-Skew*(E-CentreE))/B;
    const double R=FMath::Sqrt(X*X+Y*Y);
    const double Angle=FMath::Atan2(Y,X);
    return R-.075*FMath::Sin(3.*Angle+Seed)-.049*FMath::Sin(7.*Angle-.71*Seed)-.027*FMath::Cos(11.*Angle+.64);
}
double CinderFlow(double E,double N)
{
    const double Old=Lobe(E,N,-960.,1910.,2740.,635.,-.23,.83);
    const double Young=Lobe(E,N,1370.,1320.,2310.,555.,.28,2.15);
    const double Apron=133.*(1.-Belt(.84,1.19,Old));
    const double Toe=118.*(1.-Belt(.87,1.12,Young));
    const double Levee=54.*FMath::Exp(-FMath::Square((Young-.79)/.18))*(1.-Belt(1.03,1.18,Young));
    const double Skylight=92.*FMath::Exp(-FMath::Square((E-1470.)/305.)-FMath::Square((N-1280.)/207.));
    const double DistantCone=278.*FMath::Exp(-FMath::Square((E+3570.)/805.)-FMath::Square((N+1910.)/670.));
    const double Breach=112.*FMath::Exp(-FMath::Square((E+3500.)/265.)-FMath::Square((N+1920.)/250.));
    return Apron+Toe+Levee-Skylight+DistantCone-Breach;
}
}

FVector2D FieldLandforms::DepositLine(ESurveyBody Body,int Strand,double Along)
{
    if(Body==ESurveyBody::Cinder)
    {
        const bool Young=Strand<2;
        const double Angle=Along*2.*UE_PI,Seed=Young?2.15:.83;
        const double Boundary=1.+.075*FMath::Sin(3.*Angle+Seed)+.049*FMath::Sin(7.*Angle-.71*Seed)+.027*FMath::Cos(11.*Angle+.64);
        const double R=Boundary*(Strand%2?.80:1.01);
        const double East=(Young?2310.:2740.)*R*FMath::Cos(Angle);
        const double North=(Young?555.:635.)*R*FMath::Sin(Angle)+(Young?.28:-.23)*East;
        return FVector2D(East+(Young?1370.:-960.),North+(Young?1320.:1910.));
    }
    const double E=FMath::Lerp(-3050.,3120.,Along);
    if(Body==ESurveyBody::Rime)
    {
        const double Width=260.+54.*FMath::Sin(E/629.);
        const double Side=Strand%2?1.:-1.26;
        return FVector2D(E,RiftAxis(E)+Side*Width*(Strand<2?.73:1.35));
    }
    const double Northern=2100.+.17*E+310.*FMath::Sin(E/1800.);
    const double Southern=-1620.+.28*E;
    return FVector2D(E,(Strand<2?Northern:Southern)+(Strand%2?280.:-225.));
}

double FieldLandforms::Relief(ESurveyBody Body,double East,double North)
{
    if(FMath::Abs(East)>10600. || FMath::Abs(North)>10600.)return 0.;
    const double W=Window(East,North);
    if(W<=0.)return 0.;
    if(Body==ESurveyBody::Rime)return W*RimeIce(East,North);
    if(Body==ESurveyBody::Cinder)return W*CinderFlow(East,North);
    return 0.;
}

FLinearColor FieldLandforms::ExposedColor(ESurveyBody Body,double East,double North,double H,FLinearColor Background)
{
    const double W=Window(East,North);
    if(W<=0.)return Background;
    if(Body==ESurveyBody::Rime)
    {
        const double Width=260.+54.*FMath::Sin(East/629.);
        const double Cross=North-RiftAxis(East),Side=FMath::Abs(Cross)/(Cross<0.?1.26*Width:Width);
        const double BodyIce=(Belt(.34,.74,Side)-Belt(1.7,2.92,Side))*(1.-Belt(2550.,5270.,FMath::Abs(East+240.)));
        const double Seam=.5+.5*FMath::Sin(H*.122+.0027*East+.23*FMath::Sin(North*.009));
        const auto Layer=FMath::Lerp(FLinearColor(.118f,.296f,.350f),FLinearColor(.405f,.58f,.64f),float(Belt(.18,.64,Seam)));
        return FMath::Lerp(Background,Layer,float(.83*W*BodyIce));
    }
    const double Young=Lobe(East,North,1370.,1320.,2310.,555.,.28,2.15);
    const double Old=Lobe(East,North,-960.,1910.,2740.,635.,-.23,.83);
    const auto Rust=FMath::Lerp(Background,FLinearColor(.17f,.081f,.040f),float(W*.76*(1.-Belt(.91,1.25,Old))));
    return FMath::Lerp(Rust,FLinearColor(.025f,.029f,.034f),float(W*.9*(1.-Belt(.88,1.2,Young))));
}
