#include "PortCraftPerformance.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/Csv/CsvParser.h"

const FPortCraftPerformance& FPortCraftPerformance::Get(int Rig)
{
    static const auto Fleet=[] {
        TArray<FPortCraftPerformance> Ratings={{3180.,64800.,2.85,73.,168.,1300.,360.,24.8,.30},
            {1580.,35900.,1.15,87.,181.,570.,365.,9.2,.34},{6420.,91400.,5.80,50.,112.,2480.,345.,38.5,.32}};
        FString File;
        if(FFileHelper::LoadFileToString(File,*(FPaths::ProjectContentDir()/TEXT("SurveyData/PortCraft.csv"))))
        {
            FCsvParser Csv(MoveTemp(File));const auto& Rows=Csv.GetRows();
            for(int I=0;I<Ratings.Num() && I+1<Rows.Num();++I)
            {
                const auto& R=Rows[I+1];
                if(R.Num()<10) continue;
                FPortCraftPerformance Card={FCString::Atod(R[1]),FCString::Atod(R[2]),FCString::Atod(R[3]),
                    FCString::Atod(R[4]),FCString::Atod(R[5]),FCString::Atod(R[6]),FCString::Atod(R[7]),
                    FCString::Atod(R[8]),FCString::Atod(R[9])};
                if(Card.MassKg>0. && Card.ThrustN>0. && Card.DragAreaM2>0. && Card.CorridorMS>=Card.ApronMS && Card.ApronMS>0. &&
                    Card.TankKg>0. && Card.TankKg<Card.MassKg && Card.SpecificImpulseS>0. && Card.WingAreaM2>0. && Card.TrimLiftCoefficient>=0.)
                    Ratings[I]=Card;
            }
        }
        return Ratings;
    }();
    return Fleet[FMath::Clamp(Rig,0,2)];
}

void FPortCraftPerformance::Advance(FVector& PositionM,FVector& VelocityMS,FVector RequestedMS,FVector WindMS,
    double Gravity,double Density,double Dt,double& FuelKg) const
{
    const FVector Weight(0.,0.,-Gravity);
    const double ExhaustSpeed=9.80665*SpecificImpulseS;
    FuelKg=FMath::Clamp(FuelKg,0.,TankKg);
    for(double Left=Dt;Left>UE_DOUBLE_SMALL_NUMBER;)
    {
        const double Step=FMath::Min(Left,1./90.);Left-=Step;
        const FVector Relative=VelocityMS-WindMS;
        const double Speed=Relative.Size(),WetMass=MassAt(FuelKg);
        const double DynamicPressure=.5*FMath::Max(0.,Density)*Speed*Speed;
        const FVector Stream=Relative.GetSafeNormal();
        const FVector LiftAxis=FVector::VectorPlaneProject(FVector::UpVector,Stream).GetSafeNormal();
        const double LiftN=FMath::Min(DynamicPressure*WingAreaM2*TrimLiftCoefficient,WetMass*Gravity*.84);
        const FVector Aero=(LiftAxis*LiftN-Stream*DynamicPressure*DragAreaM2)/WetMass;
        const FVector Demand=(RequestedMS-VelocityMS)*1.45;
        const FVector JetN=((Demand-Weight-Aero)*WetMass).GetClampedToMaxSize(ThrustN);
        const double Needed=JetN.Size()*Step/ExhaustSpeed;
        const double Burn=FMath::Min(FuelKg,Needed);
        const FVector Before=VelocityMS;
        // Midpoint mass recovers the rocket impulse to second order across a finite burn.
        const double Fraction=Needed>0.?Burn/Needed:0.;
        VelocityMS+=(Weight+Aero+JetN*(Fraction/(WetMass-.5*Burn)))*Step;
        FuelKg-=Burn;
        PositionM+=(Before+VelocityMS)*(.5*Step);
    }
}
