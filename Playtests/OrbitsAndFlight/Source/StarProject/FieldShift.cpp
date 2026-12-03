#include "FieldShift.h"
#include "CivilShiftCrew.h"
#include "ServiceMediumComponent.h"
#include "SurveyArt.h"
#include "Components/StaticMeshComponent.h"

bool FieldShift::Dress(AActor& District,ESurveyBody Body,TFunctionRef<double(double,double)> Ground)
{
    auto Point=[&](double X,double Y,double Above=0.){return FVector(X,Y,Ground(X,Y)+Above);};
    auto Place=[&](const TCHAR* Mesh,double X,double Y,double Yaw,FVector Scale=FVector::OneVector,double Above=0.)
    {
        auto* Part=SurveyArt::Attach(District,TEXT("Architecture/FieldShift"),Mesh,Point(X,Y,Above)*100.,Scale,Yaw);
        if(Part)
        {
            Part->ComponentTags.Add(TEXT("FieldShift"));
            Part->SetCullDistance(48000.);
            Part->SetCollisionProfileName(TEXT("BlockAll"));
            Part->SetCollisionResponseToChannel(ECC_GameTraceChannel1,ECR_Block);
        }
        return Part;
    };
    auto* Terminal=Place(TEXT("DistrictBoard"),24.,8.,0.);
    auto* Mine=Place(TEXT("DistrictBoard"),144.,22.,0.,FVector(.96,.62,1.));
    if(Body==ESurveyBody::Ferrum)
    {
        Place(TEXT("PumpChangeout"),43.6,-5.3,-9.);
        SurveyArt::Attach(District,TEXT("Workshop"),TEXT("Spanner"),Point(43.95,-5.78,.218)*100.,FVector::OneVector,-23.f);
        UServiceMediumComponent::AddCable(Place(TEXT("MusterLamps"),79.9,-.49,6.),Body,
            FVector(-1.,.076,1.61),FVector(1.,.076,1.61),.29);
        Place(TEXT("OreSkip"),151.6,19.4,34.);
        UCivilShiftCrew::Install(District,Body,Point(42.98,-6.19),46.,ECivilWork::Repair,3.);
        UCivilShiftCrew::Install(District,Body,Point(80.23,-1.28),83.,ECivilWork::Transit,7.);
    }
    else if(Body==ESurveyBody::Rime)
    {
        Place(TEXT("SplintedSledge"),43.5,-5.55,-17.);
        UServiceMediumComponent::AddCable(Place(TEXT("JacketSplice"),45.7,-8.67,16.),Body,
            FVector(-1.11,-.319,.65),FVector(1.13,-.319,.65),.27);
        Place(TEXT("CoreCradle"),157.5,17.3,-12.);
        UCivilShiftCrew::Install(District,Body,Point(45.56,-9.28),74.,ECivilWork::Repair,1.);
        UCivilShiftCrew::Install(District,Body,Point(157.37,16.69),84.,ECivilWork::Lamps,3.);
    }
    else
    {
        Place(TEXT("CrucibleCradle"),44.7,-5.02,-34.);
        UServiceMediumComponent::AddFoil(Place(TEXT("ScreenCart"),58.64,15.42,12.),Body);
        Place(TEXT("CooledSpill"),151.4,17.9,37.);
        UCivilShiftCrew::Install(District,Body,Point(44.10,-5.68),54.,ECivilWork::Repair,5.);
        UCivilShiftCrew::Install(District,Body,Point(58.28,14.60),80.,ECivilWork::Transit,4.);
    }
    return Terminal && Mine;
}
