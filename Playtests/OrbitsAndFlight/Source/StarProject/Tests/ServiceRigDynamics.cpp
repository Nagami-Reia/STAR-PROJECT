#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "../ServiceMediumComponent.h"
#include "../SurveyPort.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFieldRigDynamics,"StarProject.Physics.ServiceCablesAndThermalFoil",
    EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)

bool FFieldRigDynamics::RunTest(const FString&)
{
    const FVector A(-1.,0.,1.8),B(1.,0.,1.8);
    FServiceWeave Cable;Cable.Cable(A,B,.18);
    FServiceWeave Dense=Cable,Thin=Cable,Unloaded=Cable;
    for(int I=0;I<180;++I)
    {
        Dense.Advance(1./60.,3.37,.57,FVector(0.,12.,0.));
        Thin.Advance(1./60.,3.37,.0017,FVector(0.,12.,0.));
        Unloaded.Advance(1./60.,3.37,0.,FVector::ZeroVector);
    }
    const int Middle=Cable.Width/2;
    TestTrue(TEXT("Both clamps remain at the installed fittings"),Dense.Points[0].P==A && Dense.Points.Last().P==B);
    TestTrue(TEXT("Low-density gas produces much less sideways deflection"),Dense.Points[Middle].P.Y>5.*Thin.Points[Middle].P.Y && Dense.Points[Middle].P.Y>.035);
    TestTrue(TEXT("The line hangs below its clamps under local gravity"),Unloaded.Points[Middle].P.Z<A.Z-.12);
    const FVector Glove=Unloaded.Points[Middle].P+FVector(0.,.045,0.);
    Unloaded.Advance(.04,3.37,0.,FVector::ZeroVector,Glove);
    TestTrue(TEXT("Loose hose clears the pressing glove"),FVector::Distance(Unloaded.Points[Middle].P,Glove)>.178);
    FServiceWeave Foil;Foil.Foil();
    const auto Initial=Foil.Points;const int Centre=Foil.Index(Foil.Width/2,Foil.Height/2);
    FServiceWeave Twin=Foil;
    for(int I=0;I<80;++I)
    {
        Foil.Advance(1./40.,3.37,.0017,FVector(1.,2.,-1.));
        Twin.Advance(1./80.,3.37,.0017,FVector(1.,2.,-1.));Twin.Advance(1./80.,3.37,.0017,FVector(1.,2.,-1.));
    }
    double MinZ=10.,MaxAnchorError=0.,Difference=0.;
    for(int I=0;I<Foil.Points.Num();++I)
    {
        MinZ=FMath::Min(MinZ,Foil.Points[I].P.Z);
        if(!Initial[I].InverseMass)MaxAnchorError=FMath::Max(MaxAnchorError,FVector::Dist(Initial[I].P,Foil.Points[I].P));
        Difference=FMath::Max(Difference,FVector::Dist(Twin.Points[I].P,Foil.Points[I].P));
    }
    TestTrue(TEXT("The canopy rests below the posts and clear of the cargo bed"),Foil.Points[Centre].P.Z<1.37 && MinZ>=.5009 && MaxAnchorError<1.e-8);
    TestTrue(TEXT("Forty and eighty rendered frames produce the same fixed-step rig"),Difference<1.e-7);
    AddInfo(FString::Printf(TEXT("Cable sideways %.5f / %.5f m, foil centre %.5f m, anchor %.8f m"),Dense.Points[Middle].P.Y,Thin.Points[Middle].P.Y,Foil.Points[Centre].P.Z,MaxAnchorError));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FServiceOilResponse,"StarProject.Physics.AcceleratingOilSightGlass",
    EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FServiceOilResponse::RunTest(const FString&)
{
    for(double G:{1.60,2.12,3.37,7.60})
    {
        FLiquidSightGlass Gauge;
        constexpr double Acceleration=.35;
        for(int I=0;I<600;++I)Gauge.Advance(1./60.,G,Acceleration);
        const double H=Gauge.Level(0.),K=Gauge.Level(Gauge.LengthM);
        TestTrue(TEXT("Oil rises towards the rear under forward acceleration"),H>K);
        TestTrue(TEXT("The end levels recover hydrostatic tilt within half a millimetre"),FMath::Abs((H-K)-Gauge.LengthM*Acceleration/G)<.0005);
        double Volume=0.;
        for(int J=0;J<100;++J)Volume+=Gauge.Level(Gauge.LengthM*(J+.5)/100.)/100.;
        TestTrue(TEXT("Acceleration preserves total oil volume"),FMath::Abs(Volume-Gauge.DepthM)<1.e-8);
        for(int I=0;I<600;++I)Gauge.Advance(1./60.,G,0.);
        TestTrue(TEXT("Oil eventually settles in an unaccelerated carriage"),FMath::Abs(Gauge.Amplitude)<.00010);
        AddInfo(FString::Printf(TEXT("g %.2f m/s2, mode %.5f rad/s, end difference %.5f m"),G,FMath::Sqrt(Gauge.FrequencySquared(G)),H-K));
    }
    auto* World=GEngine->GameViewport->GetWorld();
    TActorIterator<ASurveyPort> Port(World);
    if(!TestTrue(TEXT("Live Express is present"),bool(Port)))return false;
    TArray<UServiceMediumComponent*> Installed;Port->GetComponents(Installed);
    auto Found=Installed.FindByPredicate([](auto* Medium){return Medium->IsGlass() && Medium->GetProcMeshSection(0) && Medium->GetMaterial(0);});
    TestTrue(TEXT("A rendered level surface is attached to the moving Express oil housing"),Found && (*Found)->GetAttachParent() && (*Found)->GetAttachParent()->GetAttachParent() && (*Found)->GetAttachParent()->GetAttachParent()->GetFName()==TEXT("ExpressCar"));
    return true;
}
#endif
