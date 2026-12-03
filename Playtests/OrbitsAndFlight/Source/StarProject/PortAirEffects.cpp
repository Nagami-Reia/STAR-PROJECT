#include "PortFlightOperations.h"
#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "ProceduralMeshComponent.h"

namespace
{
struct FAirQuads
{
    TArray<FVector> Points,Normals;
    TArray<FVector2D> UV;
    TArray<FLinearColor> Colours;
    TArray<int32> Indices;
    void Add(FVector Centre,FVector Width,FVector Height,FLinearColor Colour)
    {
        const int32 N=Points.Num();
        const FVector Normal=FVector::CrossProduct(Width,Height).GetSafeNormal();
        for(const FVector2D Corner:{FVector2D(-1.,-1.),FVector2D(1.,-1.),FVector2D(1.,1.),FVector2D(-1.,1.)})
        {
            Points.Add((Centre+Width*Corner.X+Height*Corner.Y)*100.);
            UV.Add((Corner+FVector2D(1.,1.))*.5);Normals.Add(Normal);Colours.Add(Colour);
        }
        Indices.Append({N,N+1,N+2,N,N+2,N+3});
    }
    void Submit(UProceduralMeshComponent& Mesh,int32 Section)
    {
        if(Points.IsEmpty()){Mesh.ClearMeshSection(Section);return;}
        Mesh.CreateMeshSection_LinearColor(Section,Points,Indices,Normals,UV,Colours,{},false);
    }
};
}

void APortFlightOperations::PaintAir(FPortFlightLog& F,double Dt)
{
    if(!AirEffects)return;
    auto& Air=F.Air;
    SmokeClock-=Dt;HitFlash=FMath::Max(0.,HitFlash-Dt);
    const bool Smoke=SmokeClock<=0.;
    if(Smoke)SmokeClock=.06;
    const FVector Right=FlightCamera->GetRelativeRotation().Quaternion().GetRightVector();
    const FVector Up=FlightCamera->GetRelativeRotation().Quaternion().GetUpVector();
    const FVector Eye=FlightCamera->GetRelativeLocation()*.01;
    FAirQuads Soft,Foil,Bright;
    TArray<TPair<FVector,FVector>,TInlineAllocator<8>> FlareWakes;
    TSet<int32> Visible;
    for(const auto& Shot:Air.Shots)
    {
        const bool Radar=Shot.Store==EAirStore::ActiveRadar;
        int32 Slot=Radar?0:1;
        while(Visible.Contains(Slot))Slot+=2;
        if(!AirborneStores.IsValidIndex(Slot))continue;
        Visible.Add(Slot);
        const FVector At=Shot.Position(Shot.Age),Previous=Shot.Position(Shot.Age-Dt);
        AirborneStores[Slot]->SetRelativeLocationAndRotation(At*100.,(Shot.EndM-Shot.FromM).Rotation());
        Bright.Add(At,Right*.59,Up*.59,FLinearColor(1.f,.77f,.35f,.94f));
        EmitAir(EAirEffect::Ribbon,Previous,At-Previous,FLinearColor(.68f,.53f,.40f,.30f),Radar?.39:.31,Radar?1.95:1.45);
        if(Smoke)EmitAir(EAirEffect::Smoke,At,PortWind*.10+FVector(0.,0.,.34),
            FLinearColor(.62f,.51f,.41f,.15f),.48,1.4);
    }
    for(int32 I=0;I<AirborneStores.Num();++I)AirborneStores[I]->SetVisibility(Visible.Contains(I));
    if(Air.Warning!=EAirWarning::Clear)
    {
        const double U=1.-Air.WarningLeft/(5.6-F.Difficulty*.65);
        const FVector At=FMath::Lerp(ThreatStartM,F.PositionM,FMath::Clamp(U,0.,1.));
        Bright.Add(At,Right*.68,Up*.68,FLinearColor(1.f,.62f,.23f,.94f));
        const double Last=FMath::Max(0.,U-Dt/(5.6-F.Difficulty*.65));
        const FVector Behind=FMath::Lerp(ThreatStartM,F.PositionM,Last);
        EmitAir(EAirEffect::Ribbon,Behind,At-Behind,FLinearColor(.57f,.46f,.37f,.27f),.26,1.10);
    }
    if(Smoke && Air.Condition<8 && Air.Defeated<3)
    {
        const FVector Aft=Opponents[F.Leg]->GetRelativeRotation().Vector()*-4.;
        const FVector Prior=AirContact(F,F.LegSeconds-.067)+Aft;
        EmitAir(EAirEffect::Ribbon,Prior,ContactM+Aft-Prior,FLinearColor(.20f,.16f,.135f,.36f),.51,2.1);
        EmitAir(EAirEffect::Smoke,ContactM+Aft,Aft*.17+PortWind*.10,FLinearColor(.20f,.16f,.135f,.18f),.66,1.65);
    }
    for(int32 I=AirParticles.Num()-1;I>=0;--I)
    {
        auto& E=AirParticles[I];E.Age+=Dt;
        if(E.Age>=E.Life){AirParticles.RemoveAtSwap(I);continue;}
        const double U=E.Age/E.Life;
        FLinearColor C=E.Colour;
        C.A*=float(1.-U*U);
        if(E.Type==EAirEffect::Ribbon)
        {
            const FVector Across=FVector::CrossProduct(E.Travel,(Eye-E.Start)).GetSafeNormal();
            const FVector Drift=PortWind*(.13*E.Age)+FVector(0.,.09*FMath::Sin(E.Seed+E.Age),.25)*E.Age;
            const double Radius=E.Size*(1.+1.8*U);
            Soft.Add(E.Start+E.Travel*.5+Drift,E.Travel*.97,Across*Radius,C);
        }
        else if(E.Type==EAirEffect::Streak)
        {
            const FVector Delta=E.Travel.GetSafeNormal(),At=E.Start+E.Travel*U;
            const FVector Cross=FVector::CrossProduct(Delta,(Eye-At).GetSafeNormal()).GetSafeNormal();
            const FVector Long=E.Travel*.105;
            Bright.Add(At,Long,Cross*E.Size*1.8,C);
            Soft.Add(At,Long*.8,Cross*E.Size*.70,FLinearColor(1.f,.89f,.67f,C.A));
        }
        else if(E.Type==EAirEffect::Foil)
        {
            const FVector At=E.Start+E.Travel*(1.-FMath::Exp(-E.Age))-
                FVector::UpVector*(1.6*E.Age*E.Age);
            const FQuat Twist=FRotator(E.Seed*53.+E.Age*156.,E.Seed*87.+E.Age*57.,E.Seed*91.).Quaternion();
            Foil.Add(At,Twist.GetRightVector()*(E.Size*2.5),Twist.GetUpVector()*E.Size,C);
            if(FMath::Sin(E.Seed+10.*E.Age)>.58)Bright.Add(At,Right*.23,Up*.16,FLinearColor(.92f,.95f,1.f,C.A));
        }
        else
        {
            FVector At=E.Start+E.Travel*E.Age;
            const bool Cloud=E.Type==EAirEffect::Smoke;
            if(Cloud)At+=FVector(0.,.38*FMath::Sin(E.Seed+3.*E.Age),.24*FMath::Cos(E.Seed+2.*E.Age))*U;
            else if(E.Life>1.)At.Z-=1.7*E.Age*E.Age;
            const double Size=E.Size*(Cloud?1.+3.*U:1.-.25*U);
            (Cloud?Soft:Bright).Add(At,Right*Size,Up*Size,C);
            if(!Cloud)
            {
                Bright.Add(At,Right*Size*.46,Up*Size*.46,FLinearColor(1.f,.92f,.68f,C.A));
                if(E.Life>1.)
                {
                    Bright.Add(At-E.Travel*.033,E.Travel*.047,Up*Size*.36,C);
                    if(Smoke)
                    {
                        const double Last=FMath::Max(0.,E.Age-.065);
                        const FVector Previous=E.Start+E.Travel*Last-FVector::UpVector*(1.7*Last*Last);
                        FlareWakes.Emplace(Previous,At-Previous);
                    }
                }
            }
        }
    }
    for(const auto& Wake:FlareWakes)EmitAir(EAirEffect::Ribbon,Wake.Key,Wake.Value,FLinearColor(.52f,.40f,.30f,.32f),.20,1.5);
    Soft.Submit(*AirEffects,0);Foil.Submit(*AirEffects,1);Bright.Submit(*AirEffects,2);
}
