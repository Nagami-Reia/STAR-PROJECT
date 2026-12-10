#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "../StationCity.h"
#include "../StationResidence.h"
#include "../SurveyMode.h"
#include "../SurveyOrbitalStation.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "InputKeyEventArgs.h"
#include "Misc/FileHelper.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStationCitySystems,"StarProject.Orbit.StationCitySystems",
    EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FStationCitySystems::RunTest(const FString&)
{
    using namespace MeridianCity;
    auto* W=GEngine->GameViewport->GetWorld();TActorIterator<ASurveyOrbitalStation> It(W);if(!It)return false;
    auto& S=**It;auto& City=*S.City;
    TestTrue(TEXT("Live chart contains actual system bodies and local transponder signals"),City.LiveAtlasBodies()>1 && City.LiveSignals()>0);
    double Area=0.;int Plots=0;
    FString CSV=TEXT("mesh,x_axis_cm,y_wheel_cm,z_wheel_cm,roof_m2\n");
    for(const auto& G:City.Districts) {
        UStaticMesh* Model=G->GetStaticMesh();if(!TestNotNull(TEXT("Cooked street module"),Model))continue;
        const auto Size=Model->GetBoundingBox().GetSize()*.01;
        for(int I=0;I<G->GetInstanceCount();++I) {
            FTransform T;if(!G->GetInstanceTransform(I,T))continue;
            T=T*G->GetRelativeTransform();
            // The separately authored eave projects at most 1 cm beyond the
            // continuous roof. Subtract it from both sides and both ends.
            const auto Scale=T.GetScale3D().GetAbs();
            const double A=(Size.X-.02)*(Size.Y-.02)*Scale.X*Scale.Y;
            const auto P=T.GetLocation();Area+=A;++Plots;
            CSV+=FString::Printf(TEXT("%s,%.2f,%.2f,%.2f,%.4f\n"),*Model->GetName(),P.X,P.Y,P.Z,A);
        }
    }
    const double Habitat=2.*MeridianHabitat::FloorRadius*FMath::DegreesToRadians(2.*MeridianHabitat::HalfArc)*2.*MeridianHabitat::WindowX;
    // 15,000 m² conservatively includes the receiving/duty rooms, transfer
    // galleries, mezzanines, coach, platforms and public assembly walkways.
    const double Gross=Habitat+15000.;
    AddInfo(FString::Printf(TEXT("Covered non-overlapping built plots: %d, %.2f m2 / %.2f m2 = %.3f percent"),Plots,Area,Gross,100.*Area/Gross));
    TestTrue(TEXT("Built plots alone occupy more than 80 percent of the gross station interior"),Area/Gross>.80 && Area<=City.DistrictFootprint && Plots>0);
    FString Dir;FParse::Value(FCommandLine::Get(),TEXT("HabitatOutput="),Dir);FFileHelper::SaveStringToFile(CSV,*(Dir/TEXT("built-plots.csv")));
    City.RestoreTrain(StopId(1));const FTransform A=City.TrainFrame();
    City.Advance(DwellSeconds+.1);City.Advance(GateSeconds+.1);
    TestTrue(TEXT("A missed train closes the boarding threshold and leaves"),City.Phase==ERailPhase::Running && !City.OpenAt(1));
    City.Advance(RideSeconds*.50);
    TestTrue(TEXT("Train physically travels around the gap between the halves"),FVector::Dist(A.GetLocation(),City.TrainFrame().GetLocation())>100000.);
    City.Call(1);City.Advance(RideSeconds);City.Advance(GateSeconds+.1);
    TestTrue(TEXT("Coach opens at the opposite named station"),City.OpenAt(2));
    City.Advance(14.25);City.Advance(GateSeconds+.1);City.Advance(RideSeconds+.1);City.Advance(GateSeconds+.1);
    TestTrue(TEXT("Calling after missing a train returns a boardable coach"),City.OpenAt(1) && A.Equals(City.TrainFrame(),.02));
    City.Depart();City.Call(1);City.Advance(GateSeconds+.1);
    TestTrue(TEXT("Leaving before departure and calling again reopens the correct platform"),City.OpenAt(1));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStationCitySave,"StarProject.Orbit.StationCitySave",
    EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FStationCitySave::RunTest(const FString&)
{
    auto* W=GEngine->GameViewport->GetWorld();TActorIterator<ASurveyOrbitalStation> It(W);
    auto* P=Cast<ASurveyPawn>(W->GetFirstPlayerController()->GetPawn());
    FString Site,File;
    if(!It||!P||!FParse::Value(FCommandLine::Get(),TEXT("CitySave="),Site)||!FParse::Value(FCommandLine::Get(),TEXT("CityStateFile="),File))return false;
    auto* S=*It;const auto Wheel=S->WheelFrame();
    if(Site==TEXT("Garden")) {
        const auto* D=S->Residence->Layout().Find(TEXT("A22E/GARDEN01"));if(!D)return false;
        P->TeleportDeveloper(Wheel.TransformPosition(D->Approach),Wheel.TransformVectorNoScale(D->Facing));
        P->BoardStationFrame(1);FString Reply;
        if(!TestTrue(TEXT("Enter the physical garden seat"),S->Residence->Use(*D,D->Approach,Reply)))return false;
        P->WheelEye=D->Seated;P->WheelHeading=D->Facing;
    } else if(Site==TEXT("Train")) {
        auto& C=*S->City;C.RestoreTrain(MeridianCity::StopId(1));C.Depart();C.Advance(1.5);C.Advance(32.);
        const auto Train=C.TrainFrame();
        P->TeleportDeveloper(Train.TransformPosition({35,-240,175}),-Train.GetUnitAxis(EAxis::X));
        P->BoardStationFrame(MeridianCity::PassengerRegion);
        TestTrue(TEXT("Saved during genuine motion toward Kiln Market"),C.Phase==MeridianCity::ERailPhase::Running && C.Fraction>.15 && C.Fraction<.8);
    } else if(Site==TEXT("Yard")) {
        const auto Yard=MeridianCity::YardFrame()*Wheel;
        P->TeleportDeveloper(Yard.TransformPosition(FVector(177.,10.,1.75)*100.),Yard.GetUnitAxis(EAxis::X));
        P->BoardStationFrame(2);
    } else return false;
    P->Pitch=8.;P->PublishStationEye();
    const auto E=P->WheelEye,H=P->WheelHeading;
    const auto Result=FString::Printf(TEXT("%.9f %.9f %.9f %.9f %.9f %.9f %.9f"),E.X,E.Y,E.Z,H.X,H.Y,H.Z,P->Pitch);
    TestTrue(TEXT("Wrote named route checkpoint through the player's save system"),P->WriteCheckpoint());
    TestTrue(TEXT("Recorded actual local eye and free-look orientation"),FFileHelper::SaveStringToFile(Result,*File));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStationCityRestart,"StarProject.Orbit.StationCityRestart",
    EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FStationCityRestart::RunTest(const FString&)
{
    auto* W=GEngine->GameViewport->GetWorld();TActorIterator<ASurveyOrbitalStation> It(W);auto* PC=W->GetFirstPlayerController();
    auto* P=Cast<ASurveyPawn>(PC->GetPawn());FString Site,File,Row;
    if(!P||!It||!FParse::Value(FCommandLine::Get(),TEXT("CitySave="),Site)||!FParse::Value(FCommandLine::Get(),TEXT("CityStateFile="),File)||
       !FFileHelper::LoadFileToString(Row,*File))return false;
    TArray<FString> Field;Row.ParseIntoArrayWS(Field);if(Field.Num()!=7)return false;
    const FVector Eye(FCString::Atod(*Field[0]),FCString::Atod(*Field[1]),FCString::Atod(*Field[2]));
    const FVector Heading(FCString::Atod(*Field[3]),FCString::Atod(*Field[4]),FCString::Atod(*Field[5]));
    auto* S=*It;
    for(int Pass=0;Pass<2;++Pass) {
        TestTrue(TEXT("Explicit reload selects a valid checkpoint generation"),P->ContinueCheckpoint());
        TestTrue(TEXT("Local eye and view survive the process restart"),(Eye-P->WheelEye).Length()<.20 && P->WheelHeading.Dot(Heading)>.99999 && FMath::Abs(P->Pitch-FCString::Atod(*Field[6]))<.01);
        if(Site==TEXT("Garden"))TestTrue(TEXT("Named reading seat restored in rotating Habitat A"),P->StationRegion()==1 && S->Residence->SavedState().Seat==TEXT("A22E/GARDEN01"));
        if(Site==TEXT("Train"))TestTrue(TEXT("En-route save consistently resolves to the destination, inside the open coach"),P->StationRegion()==3 && S->City->OpenAt(2));
        if(Site==TEXT("Yard"))TestTrue(TEXT("Fixed bay address resolves to the assembly gallery on B"),P->StationRegion()==2 &&
            (MeridianCity::YardFrame()*S->WheelFrame()).InverseTransformPosition(P->GetActorLocation()).Equals(FVector(177.,10.,1.75)*100.,1.));
    }
    if(Site==TEXT("Garden")){
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::F,IE_Pressed,1.));
        FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FDelayedFunctionLatentCommand>([this,S,P,PC]{
            PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::F,IE_Released,0.));
            TestTrue(TEXT("Real interaction stands from the restored seat"),S->Residence->SavedState().Seat.IsNone() && P->StationRegion()==1);
        },.20f));
    }
    return true;
}
#endif
