#include "ServiceMedia.h"

void FServiceWeave::Link(int A,int B,double Compliance,double Slack)
{
    Threads.Add({A,B,FVector::Dist(Points[A].P,Points[B].P)*Slack,Compliance,0.});
}
void FServiceWeave::Cable(FVector A,FVector B,double Sag)
{
    Type=EServiceWeave::Cable;Width=17;Height=1;Points.Reset();Threads.Reset();Remainder=0.;
    const double Segment=FVector::Dist(A,B)/(Width-1);
    Area=.025*Segment;
    for(int I=0;I<Width;++I)
    {
        const double T=double(I)/(Width-1);
        const FVector P=FMath::Lerp(A,B,T)-FVector::UpVector*(4.*Sag*T*(1.-T));
        Points.Add({P,FVector::ZeroVector,P,I==0 || I==Width-1?0.:1./(.19*Segment)});
    }
    for(int I=1;I<Width;++I) Link(I-1,I,2.e-7);
    for(int I=2;I<Width;++I) Link(I-2,I,8.e-4);
}
void FServiceWeave::Foil()
{
    Type=EServiceWeave::Foil;Width=11;Height=7;Points.Reset();Threads.Reset();Remainder=0.;
    Area=1.97*.96/((Width-1)*(Height-1));
    for(int Y=0;Y<Height;++Y)for(int X=0;X<Width;++X)
    {
        const double U=double(X)/(Width-1),V=double(Y)/(Height-1);
        const double Edge=FMath::Lerp(FMath::Lerp(1.43,1.15,U),FMath::Lerp(1.06,1.51,U),V);
        const FVector P(-.99+1.97*U,-.48+.96*V,Edge-.10*FMath::Sin(UE_DOUBLE_PI*U)*FMath::Sin(UE_DOUBLE_PI*V));
        const bool Pinned=(X==0 || X==Width-1) && (Y==0 || Y==Height-1);
        Points.Add({P,FVector::ZeroVector,P,Pinned?0.:1./(.48*Area)});
    }
    for(int Y=0;Y<Height;++Y)for(int X=0;X<Width;++X)
    {
        const int I=Index(X,Y);
        if(X)Link(I-1,I,3.e-7,1.012);
        if(Y)Link(I-Width,I,3.e-7,1.012);
        if(X && Y){Link(I-Width-1,I,8.e-6);Link(I-Width,I-1,8.e-6);}
        if(X>1)Link(I-2,I,1.7e-3);
        if(Y>1)Link(I-2*Width,I,1.7e-3);
    }
}
void FServiceWeave::Advance(double Seconds,double Gravity,double Density,FVector Wind,TOptional<FVector> Contact)
{
    constexpr double H=1./120.;
    Remainder+=FMath::Clamp(Seconds,0.,.40);
    while(Remainder>=H-1.e-12)
    {
        Step(H,Gravity,Density,Wind,Contact);
        Remainder-=H;
    }
}
void FServiceWeave::Step(double H,double Gravity,double Density,FVector Wind,TOptional<FVector> Contact)
{
    for(int I=0;I<Points.Num();++I)
    {
        auto& Node=Points[I];Node.Previous=Node.P;
        if(Node.InverseMass==0.)continue;
        const int X=I%Width,Y=I/Width;
        const FVector Length=Points[Index(FMath::Min(X+1,Width-1),Y)].P-Points[Index(FMath::Max(X-1,0),Y)].P;
        const FVector Relative=Wind-Node.V;
        FVector Projected;
        if(Type==EServiceWeave::Cable)Projected=FVector::VectorPlaneProject(Relative,Length.GetSafeNormal());
        else
        {
            const FVector Cross=Points[Index(X,FMath::Min(Y+1,Height-1))].P-Points[Index(X,FMath::Max(Y-1,0))].P;
            const FVector Normal=FVector::CrossProduct(Length,Cross).GetSafeNormal();
            Projected=Normal*Relative.Dot(Normal);
        }
        const FVector Air=.5*1.12*Density*Area*Node.InverseMass*Projected.Size()*Projected;
        Node.V*=FMath::Exp(-1.25*H);
        Node.P+=H*Node.V+H*H*(Air.GetClampedToMaxSize(160.)-FVector::UpVector*Gravity);
    }
    for(auto& Edge:Threads)Edge.Lambda=0.;
    for(int Pass=0;Pass<7;++Pass)
    {
        for(auto& Edge:Threads)
        {
            auto& A=Points[Edge.A];auto& B=Points[Edge.B];
            const FVector Delta=B.P-A.P;const double L=Delta.Size();
            if(L<1.e-9)continue;
            const double Alpha=Edge.Compliance/(H*H);
            const double Correction=(-(L-Edge.Rest)-Alpha*Edge.Lambda)/(A.InverseMass+B.InverseMass+Alpha);
            Edge.Lambda+=Correction;
            const FVector Offset=Delta*(Correction/L);
            A.P-=A.InverseMass*Offset;B.P+=B.InverseMass*Offset;
        }
        for(auto& Node:Points)
        {
            if(Node.InverseMass==0.)continue;
            if(Type==EServiceWeave::Foil)Node.P.Z=FMath::Max(.501,Node.P.Z);
            if(Contact.IsSet())
            {
                const FVector Offset=Node.P-Contact.GetValue();const double Length=Offset.Size();
                if(Length>1.e-7 && Length<.18)Node.P=Contact.GetValue()+Offset*(.18/Length);
            }
        }
    }
    for(auto& Node:Points)Node.V=(Node.P-Node.Previous)/H;
}

double FLiquidSightGlass::FrequencySquared(double Gravity)
{
    const double K=UE_DOUBLE_PI/LengthM;
    return (FMath::Max(0.,Gravity)*K+SurfaceTension*K*K*K/Density)*FMath::Tanh(K*DepthM);
}
void FLiquidSightGlass::Advance(double Seconds,double Down,double Along)
{
    // First antisymmetric free-surface mode. The end heights sum to twice the fill depth.
    const double W2=FrequencySquared(Down);
    const double GravityTerm=FMath::Max(0.,Down)+SurfaceTension*FMath::Square(UE_DOUBLE_PI/LengthM)/Density;
    const double Target=FMath::Clamp(.5*LengthM*Along/GravityTerm,-.041,.041);
    for(double Remaining=FMath::Clamp(Seconds,0.,.4);Remaining>1.e-10;)
    {
        const double H=FMath::Min(Remaining,1./180.);Remaining-=H;
        Velocity+=(W2*(Target-Amplitude)-.46*FMath::Sqrt(W2)*Velocity)*H;
        Amplitude+=Velocity*H;
        if(FMath::Abs(Amplitude)>.043){Amplitude=FMath::Clamp(Amplitude,-.043,.043);Velocity=0.;}
    }
}
double FLiquidSightGlass::Level(double X) const
{
    return DepthM+Amplitude*FMath::Cos(UE_DOUBLE_PI*FMath::Clamp(X/LengthM,0.,1.));
}
