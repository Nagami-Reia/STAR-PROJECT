#include "PortFlightOperations.h"
#include "SurveyArt.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"

void APortFlightOperations::FitFieldEquipment()
{
    for(UStaticMeshComponent* Part:FieldEquipment)if(Part)Part->DestroyComponent();
    FieldEquipment.Reset();Rod.Reset();RodGroundCm.Reset();Carrier=nullptr;CarrierWindow=nullptr;HaulSkip=nullptr;
    auto Place=[&](const TCHAR* Family,const TCHAR* Name,FVector2D At,float Yaw,bool Solid)
    {
        const FVector Point(At.X,At.Y,GroundZ(At.X,At.Y));
        auto* Mesh=SurveyArt::Attach(*this,Family,Name,Point*100.,FVector::OneVector,Yaw);
        if(Mesh)
        {
            Mesh->ComponentTags.Add(TEXT("FieldFlightEquipment"));FieldEquipment.Add(Mesh);
            if(Solid){Mesh->SetCollisionProfileName(TEXT("BlockAll"));Mesh->SetCollisionResponseToChannel(ECC_GameTraceChannel1,ECR_Block);}
        }
        return Mesh;
    };
    if(SurfaceBody==ESurveyBody::Rime)
    {
        const auto Bench=PortFlight::GateM(EPortContract::ColdChain,1,1);
        Place(TEXT("SettlementArt"),TEXT("ColdstepColdTrap"),FVector2D(Bench)+FVector2D(10.,2.5),33.f,true);
        Place(TEXT("Architecture/FieldShift"),TEXT("JacketSplice"),FVector2D(Bench)+FVector2D(4.2,2.),-24.f,true);
        Carrier=Place(TEXT("Architecture/FieldInstruments"),TEXT("CoreCarrier"),FVector2D(40.9,12.95),-17.f,true);
        if(Carrier)
        {
            const int Index=Carrier->GetMaterialIndex(TEXT("InspectionWindow"));
            if(Index!=INDEX_NONE)CarrierWindow=Carrier->CreateDynamicMaterialInstance(Index);
        }
    }
    else if(SurfaceBody==ESurveyBody::Cinder)
    {
        for(int I=0;I<3;++I)
        {
            const FVector2D At=FVector2D(PortFlight::GateM(EPortContract::ShelfSurvey,I,1))+FVector2D(1.27,-1.10);
            const float Yaw=I==0?-31.f:I==1?23.f:71.f;
            Place(TEXT("Architecture/FieldInstruments"),TEXT("SoundingStand"),At,Yaw,true);
            Rod.Add(Place(TEXT("Architecture/FieldInstruments"),TEXT("SoundingRod"),At,Yaw,false));
            RodGroundCm.Add(GroundZ(At.X,At.Y)*100.);
        }
        HaulSkip=Place(TEXT("Architecture/FieldShift"),TEXT("OreSkip"),FVector2D(44.,18.),-24.f,true);
    }
}

void APortFlightOperations::SetWindowDeposit(double Ice,double Water) const
{
    if(!CarrierWindow)return;
    CarrierWindow->SetScalarParameterValue(TEXT("FrostFraction"),float(Ice));
    CarrierWindow->SetScalarParameterValue(TEXT("WaterFraction"),float(Water));
}

void APortFlightOperations::PlaceFieldCargo(const FPortFlightLog* Flight,int32 Completed)
{
    if(Carrier)
    {
        const bool Flying=Flight && Flight->Contract==EPortContract::ColdChain && Flight->InFlight() && Flight->Leg>0;
        if(Flying)
        {
            Carrier->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            // The Wisp has an external sample rail beneath the port wing root.
            const FTransform Installed(FRotator::ZeroRotator,FVector(-48.,-69.,-27.));
            Carrier->SetRelativeTransform(Installed*PlayerRig->GetRelativeTransform());
        }
        else
        {
            const int Shelf=!(Flight && Flight->InFlight()) && (Completed&(1<<uint8(EPortContract::ColdChain)))?2:0;
            const FVector At=PortFlight::GateM(EPortContract::ColdChain,Shelf,1)+FVector(1.4,0.,0.);
            Carrier->SetRelativeLocationAndRotation(FVector(At.X,At.Y,GroundZ(At.X,At.Y)+.008)*100.,FRotator(0.,Shelf==2?-12.:-17.,0.));
            Carrier->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
        }
    }
    if(HaulSkip)
    {
        const bool Clear=!(Flight && Flight->InFlight()) && (Completed&(1<<uint8(EPortContract::ShelfSurvey)))!=0;
        const FVector2D At=Clear?FVector2D(-531.,1259.):FVector2D(44.,18.);
        HaulSkip->SetRelativeLocationAndRotation(FVector(At.X,At.Y,GroundZ(At.X,At.Y))*100.,FRotator(0.,Clear?-41.:-24.,0.));
    }
}

void APortFlightOperations::PoseFieldInstruments(const FPortFlightLog& Flight)
{
    if(Flight.Contract==EPortContract::ColdChain && Flight.Leg>0 && Flight.InFlight())
    {
        PlaceFieldCargo(&Flight,Flight.Completed);
        const auto& Glass=Flight.Samples.Window;
        SetWindowDeposit(Glass.Fraction(),Glass.LiquidKg/Glass.WaterKg);
    }
    if(Flight.Contract!=EPortContract::ShelfSurvey)return;
    for(int I=0;I<Rod.Num();++I)
    {
        if(!Rod[I])continue;
        const FVector At=Rod[I]->GetRelativeLocation();
        const bool Press=Flight.Leg==I && Flight.Samples.ProbeSeconds>0.;
        // Unloaded tips clear the surface by 25 mm. The moving tip follows the measured penetration.
        const double Offset=Press?-Flight.Samples.PenetrationM:.025;
        const double Target=RodGroundCm[I]+Offset*100.;
        if(FMath::Abs(At.Z-Target)>.0001)Rod[I]->SetRelativeLocation(FVector(At.X,At.Y,Target));
    }
}
