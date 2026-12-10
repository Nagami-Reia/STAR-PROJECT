#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "../MeridianHabitat.h"
#include "../SurveyMode.h"
#include "../SurveyOrbitalStation.h"
#include "../StationResidence.h"
#include "../StationCity.h"
#include "Components/TextRenderComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "ContentStreaming.h"
#include "Engine/StaticMesh.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "ImageUtils.h"
#include "Misc/FileHelper.h"
#include "InputKeyEventArgs.h"

namespace
{
namespace Hab = MeridianHabitat;

// Match the diffuser and the edges of its housing. Normalized correlation
// is insensitive to the change in daylight as the disc turns past the sun.
struct FLampImage
{
    TArray<double> Reference;
    double Energy=0.;
    int HalfWidth=0,HalfHeight=0;

    bool Track(const TArray<FColor>& Pixels,int W,int H,FVector2D Prediction,double LampWidth,FVector2D& Measured,bool Corner=false) {
        constexpr int Search=18;
        const FIntPoint Center(FMath::RoundToInt(Prediction.X),FMath::RoundToInt(Prediction.Y));
        if(Reference.IsEmpty()) {
            HalfWidth=FMath::Max(8,FMath::RoundToInt(LampWidth*.5)+8);
            // At a cabinet corner both edges are needed. A thin horizontal
            // sample can match the vertical seam in several different places.
            HalfHeight=Corner?HalfWidth:FMath::Max(6,FMath::RoundToInt(LampWidth*.11));
        }
        if(Center.X<HalfWidth+Search+2 || Center.X>=W-HalfWidth-Search-2 ||
           Center.Y<HalfHeight+Search+2 || Center.Y>=H-HalfHeight-Search-2) return false;
        auto Luma=[&](int X,int Y) {
            const FColor C=Pixels[(Center.Y+Y)*W+Center.X+X];
            return double(54*C.R+183*C.G+19*C.B)/256.;
        };
        if(Reference.IsEmpty()) {
            double Sum=0.;
            for(int Y=-HalfHeight;Y<=HalfHeight;Y+=2) for(int X=-HalfWidth;X<=HalfWidth;X+=3) {
                const double Value=Luma(X,Y); Reference.Add(Value);Sum+=Value;
            }
            for(double& V:Reference) {V-=Sum/Reference.Num();Energy+=V*V;}
        }
        auto Score=[&](int Dx,int Dy) {
            int N=0;
            double Sum=0.,Squared=0.,Cross=0.;
            for(int Y=-HalfHeight;Y<=HalfHeight;Y+=2) for(int X=-HalfWidth;X<=HalfWidth;X+=3) {
                const double V=Luma(X+Dx,Y+Dy);
                Sum+=V; Squared+=V*V; Cross+=V*Reference[N++];
            }
            return Cross/FMath::Sqrt(FMath::Max(1.,Energy*(Squared-Sum*Sum/N)));
        };
        FIntPoint Best(0,0);
        double Peak=Score(0,0);
        auto Try=[&](int X,int Y) {
            const double S=Score(X,Y);
            if(S>Peak) {Peak=S;Best=FIntPoint(X,Y);}
        };
        for(int Y=-Search;Y<=Search;Y+=2) for(int X=-Search;X<=Search;X+=2) Try(X,Y);
        const FIntPoint Coarse=Best;
        for(int Y=-1;Y<=1;++Y) for(int X=-1;X<=1;++X) Try(Coarse.X+X,Coarse.Y+Y);
        if(Peak<.82 || FMath::Abs(Best.X)>=Search || FMath::Abs(Best.Y)>=Search) return false;
        auto Subpixel=[Peak](double Low,double High) {
            const double Curvature=2.*Peak-Low-High;
            return Curvature>1.e-8?FMath::Clamp(.5*(High-Low)/Curvature,-.5,.5):0.;
        };
        Measured=FVector2D(Center+Best)+FVector2D(
            Subpixel(Score(Best.X-1,Best.Y),Score(Best.X+1,Best.Y)),
            Subpixel(Score(Best.X,Best.Y-1),Score(Best.X,Best.Y+1)));
        return true;
    }
};

// Measure the actual rendered bedside diffuser against its game-thread projection.
// Both endpoints of an eight-second pose check can agree while the image judders in between.
class FHabitatStabilityRun final : public IAutomationLatentCommand
{
    FAutomationTestBase& Test;
    ASurveyOrbitalStation& Station;
    ASurveyPawn& Pawn;
    APlayerController& PC;
    TFunction<void(int)> Place;
    FDelegateHandle Hook;
    FString Output;
    int Stop=Hab::HabitatA,Frame=0,Good=0;
    bool First=true,Measuring=false,Walk=false;
    FVector2D LastResidual;
    FVector StartEye,StartCamera;
    FLampImage Lamp;
    TArray<double> Steps;
    double Age=0.,MaxFoot=0.,MaxCamera=0.,Turn=0.,LastAngle=0.,MaxStrideError=0.;
    FVector LastEye;
    bool FullTurn() const {return !Walk && Stop==Hab::HabitatA && FParse::Param(FCommandLine::Get(),TEXT("HabitatCycle"));}
    void Key(bool Down) {
        PC.InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::A,Down?IE_Pressed:IE_Released,Down?1.:0.));
    }
    void Capture(int32 W,int32 H,const TArray<FColor>& Pixels) {
        if(!Measuring) return;
        const double Angle=Station.SpinRadians();
        Turn+=FMath::Abs(FMath::FindDeltaAngleRadians(LastAngle,Angle));LastAngle=Angle;
        const auto Wheel=Station.WheelFrame();
        const int Bay=Stop==Hab::HabitatA?0:2;
        const auto Berth=Hab::DeckFrame(Hab::RoomX,Stop==Hab::HabitatA?0.:186.)*Wheel;
        auto Project=[&](double Y,FVector2D& At) {
            return PC.ProjectWorldLocationToScreen(Berth.TransformPosition(FVector(.405,Y,Hab::ReadingLightZ)*100.),At);
        };
        FVector2D Left,Right;
        const double Y=Hab::BayOffset(Bay)+.66;
        if(!Project(Y-.43,Left) || !Project(Y+.43,Right)) {++Frame;return;}
        const FVector2D Center=(Left+Right)*.5;
        FVector2D Measured;
        if(Lamp.Track(Pixels,W,H,Center,FVector2D::Distance(Left,Right),Measured)) {
            const FVector2D Residual=Measured-Center;
            if(Good>0) Steps.Add(FVector2D::Distance(Residual,LastResidual));
            LastResidual=Residual;++Good;
        }
        const FVector Eye=Wheel.InverseTransformPosition(Pawn.GetActorLocation());
        const FVector Camera=Wheel.InverseTransformPosition(PC.PlayerCameraManager->GetCameraLocation());
        if(!Frame) {StartEye=Eye;StartCamera=Camera;}
        if(Walk && Frame) {
            const double Step=FVector::Distance(LastEye,Eye);
            MaxStrideError=FMath::Max(MaxStrideError,FMath::Abs(Step-560.*Station.GetWorld()->GetDeltaSeconds()));
        }
        LastEye=Eye;
        if(!Walk) {
            MaxFoot=FMath::Max(MaxFoot,FVector::Dist(Eye,StartEye));
            MaxCamera=FMath::Max(MaxCamera,FVector::Dist(Camera,StartCamera));
        }
        if(Frame==12 || (FParse::Param(FCommandLine::Get(),TEXT("HabitatFilm")) && Stop==Hab::HabitatA)) {
            const FString Kind=Walk?TEXT("walk"):TEXT("idle");
            const FString Prefix=FString::Printf(TEXT("%s-%s"),Stop==Hab::HabitatA?TEXT("A"):TEXT("B"),*Kind);
            const FImageView Image(Pixels.GetData(),W,H);
            if(Frame==12) FImageUtils::SaveImageByExtension(*(Output/(Prefix+TEXT(".jpg"))),Image,95);
            if(FParse::Param(FCommandLine::Get(),TEXT("HabitatFilm")) && Stop==Hab::HabitatA)
                FImageUtils::SaveImageByExtension(*(Output/Prefix/FString::Printf(TEXT("%04d.jpg"),Frame)),Image,94);
        }
        ++Frame;
    }
    void BeginSample() {
        Steps.Reset();Lamp={};Good=0;Frame=0;MaxFoot=MaxCamera=Turn=MaxStrideError=0.;LastAngle=Station.SpinRadians();Measuring=true;
        if(Walk) Key(true);
        if(FParse::Param(FCommandLine::Get(),TEXT("HabitatFilm")) && Stop==Hab::HabitatA)
            IFileManager::Get().MakeDirectory(*(Output/(Walk?TEXT("A-walk"):TEXT("A-idle"))),true);
    }
public:
    FHabitatStabilityRun(FAutomationTestBase& T,ASurveyPawn& P,ASurveyOrbitalStation& S,TFunction<void(int)> Move)
        :Test(T),Station(S),Pawn(P),PC(*CastChecked<APlayerController>(P.GetController())),Place(Move) {
        Output=FPaths::ProjectSavedDir()/TEXT("HabitatStability");
        FParse::Value(FCommandLine::Get(),TEXT("HabitatOutput="),Output);
        IFileManager::Get().MakeDirectory(*Output,true);
        Hook=UGameViewportClient::OnScreenshotCaptured().AddRaw(this,&FHabitatStabilityRun::Capture);
    }
    ~FHabitatStabilityRun(){UGameViewportClient::OnScreenshotCaptured().Remove(Hook);}
    bool Update() override {
        if(First) {
            First=false;
            Place(Stop);
        }
        Age+=Station.GetWorld()->GetDeltaSeconds();
        if(!Measuring && Age>.65) {Age=0.;BeginSample();}
        if(Measuring) {
            // Walk the same 2.8 m aisle at every simulation rate. Beyond the
            // aisle the next privacy curtain occludes the original lamp.
            const bool Enough=FullTurn()?Turn>=2.*UE_DOUBLE_PI:Walk?Age>=.5-1.e-5:Frame>=96;
            if(Enough || Age>(FullTurn()?100.:8.)) {
                if(Walk) Key(false);
                Steps.Sort();
                const double P95=Steps.IsEmpty()?999.:Steps[FMath::FloorToInt((Steps.Num()-1)*.95)];
                const double Peak=Steps.IsEmpty()?999.:Steps.Last();
                Test.AddInfo(FString::Printf(TEXT("Habitat %d %s: %d/%d visible samples, P95 %.3f px, peak %.3f px, boot %.3f cm, camera %.3f cm"),
                    Stop,Walk?TEXT("walk"):TEXT("idle"),Good,Frame,P95,Peak,MaxFoot,MaxCamera));
                Test.TestTrue(TEXT("Rendered reading light follows its projected position every frame"),
                    Enough && Good>=Frame-1 && Good>=2 && P95<1. && Peak<1.75);
                if(!Walk) Test.TestTrue(TEXT("Feet and cached view stay fixed in the wheel"),MaxFoot<.35 && MaxCamera<.35);
                else {
                    Test.AddInfo(FString::Printf(TEXT("Habitat %d maximum walking step error %.4f cm"),Stop,MaxStrideError));
                    Test.TestTrue(TEXT("Walking follows the rotating floor without skips"),MaxStrideError<.35);
                }
                if(!Walk) Walk=true;
                else if(Stop==Hab::HabitatA) {Walk=false;Stop=Hab::HabitatB;Place(Stop);}
                else {Pawn.ResetDeveloperPosition();return true;}
                Measuring=false;Age=0.;return false;
            }
            FScreenshotRequest::RequestScreenshot(false);
        }
        return false;
    }
};

class FHandStabilityRun final : public IAutomationLatentCommand
{
    FAutomationTestBase& Test;ASurveyPawn& Pawn;ASurveyOrbitalStation& S;APlayerController& PC;
    TFunction<void()> Place;
    FDelegateHandle Hook;
    FLampImage Tracker[2];
    TArray<double> Steps[2];FVector2D Last[2];
    int Count=0,Good[2]={};double Age=0.;
    bool Placed=false;
    UTextRenderComponent* Label=nullptr;
    FVector CabinetLocal;
    FString Dir,Points=TEXT("frame,feature,pred_x,pred_y,meas_x,meas_y\n");
    void Capture(int32 W,int32 H,const TArray<FColor>& Pixels) {
        if(!Label || !Label->IsVisible())return;
        const FVector World[]={Label->GetComponentLocation(),S.WheelFrame().TransformPosition(CabinetLocal)};
        for(int I=0;I<2;++I) {
            FVector2D Prediction,At;
            At=FVector2D(-1,-1);
            if(PC.ProjectWorldLocationToScreen(World[I],Prediction) && Tracker[I].Track(Pixels,W,H,Prediction,.042*W,At)) {
                const auto R=At-Prediction;if(Good[I])Steps[I].Add((R-Last[I]).Size());Last[I]=R;++Good[I];
            }
            if(!Dir.IsEmpty())Points+=FString::Printf(TEXT("%d,%d,%.3f,%.3f,%.3f,%.3f\n"),Count,I,Prediction.X,Prediction.Y,At.X,At.Y);
        }
        if(!Dir.IsEmpty())FImageUtils::SaveImageByExtension(*(Dir/FString::Printf(TEXT("%04d.jpg"),Count)),FImageView(Pixels.GetData(),W,H),95);
        ++Count;
    }
public:
    FHandStabilityRun(FAutomationTestBase& T,ASurveyPawn& P,ASurveyOrbitalStation& Station,TFunction<void()> Position):
        Test(T),Pawn(P),S(Station),PC(*CastChecked<APlayerController>(P.GetController())),Place(MoveTemp(Position)) {
        Hook=UGameViewportClient::OnScreenshotCaptured().AddRaw(this,&FHandStabilityRun::Capture);
        if(FParse::Param(FCommandLine::Get(),TEXT("HabitatTrack")) && FParse::Value(FCommandLine::Get(),TEXT("HabitatOutput="),Dir)){
            Dir=Dir/TEXT("basin-tracking");IFileManager::Get().MakeDirectory(*Dir,true);
        }
    }
    ~FHandStabilityRun(){UGameViewportClient::OnScreenshotCaptured().Remove(Hook);
        if(!Dir.IsEmpty())FFileHelper::SaveStringToFile(Points,*(Dir/TEXT("projection.csv")));}
    bool Update()override {
        if(!Placed){Place();Placed=true;}
        Age+=Pawn.GetWorld()->GetDeltaSeconds();
        if(Age>.8 && !Label) {
            TInlineComponentArray<UTextRenderComponent*> All(&S);
            for(auto* T:All)if(T->IsVisible() && T->Text.ToString()==TEXT("F  Wash hands")){Label=T;break;}
            const auto* Basin=S.Residence->Layout().Find(TEXT("A22E/BASIN01"));
            const auto Bay=StationLife::FBay{1,0,1}.Frame();
            // Use the upper corner of the display. Its long horizontal centre
            // alone cannot constrain image motion along the other axis.
            if(Basin)CabinetLocal=Bay.TransformPosition(FVector(1.47,-8.235,.7575)*100.);
        }
        if(Count>=96 || Age>8.) {
            for(int I=0;I<2;++I) {
                Steps[I].Sort();
                const double P95=Steps[I].Num()?Steps[I][int((Steps[I].Num()-1)*.95)]:999.;
                Test.AddInfo(FString::Printf(TEXT("%s: %d/%d captured, P95 %.3f px"),I?TEXT("Instanced sink"):TEXT("Hand prompt"),Good[I],Count,P95));
                Test.TestTrue(TEXT("Resident furniture and its hand prompt stay registered with their projections"),Count>=96 && Good[I]>=Count-1 && P95<1.);
            }
            Pawn.ResetDeveloperPosition();return true;
        }
        if(Label)FScreenshotRequest::RequestScreenshot(false);return false;
    }
};
}

// A furniture corner at arm's length exposes angular packing errors that
// cannot be resolved in a wide shot of the promenade or a distant label.
class FNearViewRun final : public IAutomationLatentCommand
{
    FAutomationTestBase& Test;
    ASurveyPawn& Pawn;
    ASurveyOrbitalStation& Station;
    APlayerController& PC;
    TFunction<void()> Place;
    FVector Feature;
    FLampImage Tracker;
    FString Name,Dir,Rows=TEXT("frame,pred_x,pred_y,pixel_x,pixel_y,eye_local_cm\n");
    FDelegateHandle Hook;
    FVector StartEye;
    FVector2D Last;
    TArray<double> Steps;
    int Frames=0,Good=0,Warmup=0;
    double Age=0.,MaxEye=0.;
    bool Placed=false;
    void Capture(int32 W,int32 H,const TArray<FColor>& Data) {
        const auto Wheel=Station.WheelFrame();
        FVector2D Pred,At(-1,-1);
        const FVector Eye=Wheel.InverseTransformPosition(PC.PlayerCameraManager->GetCameraLocation());
        if(!Frames)StartEye=Eye;
        MaxEye=FMath::Max(MaxEye,(Eye-StartEye).Length());
        if(PC.ProjectWorldLocationToScreen(Wheel.TransformPosition(Feature),Pred) &&
            Tracker.Track(Data,W,H,Pred,W*.055,At,true)) {
            const FVector2D Error=At-Pred;
            if(Good)Steps.Add((Error-Last).Length());Last=Error;++Good;
        }
        Rows+=FString::Printf(TEXT("%d,%.4f,%.4f,%.4f,%.4f,%.5f\n"),Frames,Pred.X,Pred.Y,At.X,At.Y,(Eye-StartEye).Length());
        if(Frames==15)FImageUtils::SaveImageByExtension(*(Dir/(Name+TEXT(".jpg"))),FImageView(Data.GetData(),W,H),95);
        if((Frames==0 || Frames==65 || Frames==119) && FParse::Param(FCommandLine::Get(),TEXT("HabitatTrack")))
            FImageUtils::SaveImageByExtension(*(Dir/FString::Printf(TEXT("%s-%03d.jpg"),*Name,Frames)),FImageView(Data.GetData(),W,H),95);
        ++Frames;
    }
public:
    FNearViewRun(FAutomationTestBase& T,ASurveyPawn& P,ASurveyOrbitalStation& S,FString Site,FVector Point,TFunction<void()> Setup)
        :Test(T),Pawn(P),Station(S),PC(*CastChecked<APlayerController>(P.GetController())),Place(MoveTemp(Setup)),Feature(Point),Name(Site){}
    ~FNearViewRun(){UGameViewportClient::OnScreenshotCaptured().Remove(Hook);}
    bool Update() override {
        if(!Placed) {
            Placed=true;Place();FParse::Value(FCommandLine::Get(),TEXT("HabitatOutput="),Dir);
            Hook=UGameViewportClient::OnScreenshotCaptured().AddRaw(this,&FNearViewRun::Capture);
        }
        Age+=Pawn.GetWorld()->GetDeltaSeconds();
        if(Frames>=120 || Age>FMath::Max(8.,165.*Pawn.GetWorld()->GetDeltaSeconds()+1.)) {
            Steps.Sort();const double P95=Steps.Num()?Steps[int((Steps.Num()-1)*.95)]:999.;
            Test.AddInfo(FString::Printf(TEXT("%s: %d/%d rendered corners, P95 %.3f px, peak %.3f px, camera %.5f cm"),
                *Name,Good,Frames,P95,Steps.Num()?Steps.Last():999.,MaxEye));
            Test.TestTrue(Name+TEXT(" stays registered at arm's length"),Good>=118 && P95<.8 && MaxEye<.35);
            FFileHelper::SaveStringToFile(Rows,*(Dir/(Name+TEXT(".csv"))));return true;
        }
        // Do not use a blurred streaming mip as a reference for full-resolution
        // seams. Give streaming the new viewpoint before taking the first sample.
        ++Warmup;
        if(Warmup==12)IStreamingManager::Get().StreamAllResources(2.f);
        if(Warmup>=45 && Age>.85)FScreenshotRequest::RequestScreenshot(false);
        return false;
    }
};

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHabitatNearViewTest,"StarProject.Orbit.HabitatNearView",
    EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FHabitatNearViewTest::RunTest(const FString&)
{
    auto* W=GEngine->GameViewport->GetWorld();TActorIterator<ASurveyOrbitalStation> It(W);
    auto* P=Cast<ASurveyPawn>(W->GetFirstPlayerController()->GetPawn());if(!It || !P)return false;
    auto* S=*It;
    auto Site=[this,P,S](FString Name,int Zone,double Angle,FVector Where,FVector Corner,bool Sit=false) {
        const FTransform Deck=MeridianHabitat::DeckFrame(0.,Angle);
        const FVector Eye=Deck.TransformPosition(Where*100.),Point=Deck.TransformPosition(Corner*100.);
        auto Position=[this,P,S,Zone,Eye,Point,Sit] {
            const FVector Up=-FVector(0,Eye.Y,Eye.Z).GetSafeNormal(),Dir=(Point-Eye).GetSafeNormal();
            const auto Wheel=S->WheelFrame();
            P->TeleportDeveloper(Wheel.TransformPosition(Eye),Wheel.TransformVectorNoScale(Dir));
            P->BoardStationFrame(Zone);
            if(Sit) {
                const auto* D=S->Residence->Layout().Find(TEXT("A22E/GARDEN01"));
                FString Reply;if(!TestTrue(TEXT("Occupied reading seat during rendered tracking"),D && S->Residence->Use(*D,D->Approach,Reply)))return;
                P->WheelEye=D->Seated;
            }
            P->WheelHeading=FVector::VectorPlaneProject(Dir,Up).GetSafeNormal();
            P->Pitch=FMath::RadiansToDegrees(FMath::Asin(Dir.Dot(Up)));P->PublishStationEye();
        };
        FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FNearViewRun>(*this,*P,*S,Name,Point,Position));
    };
    Site(TEXT("garden-cabinet"),1,1.2,{MeridianCity::IrrigationX+2.08,6.62,1.75},{MeridianCity::IrrigationX+1.25,7.,1.24});
    Site(TEXT("market-counter"),2,183.,{89.36,-29.84,1.75},{88.225,-30.25,2.});
    Site(TEXT("seated-reading-light"),1,1.2,{99.82,3.3,1.62},{99.36,4.455,2.56},true);
    // Select the real imported street fixtures at their instanced transforms, including mirrored loggias.
    for(int Zone:{1,2}) {
        const bool Loggia=Zone==1;
        const auto Deck=MeridianHabitat::DeckFrame(0,Loggia?18.75:198.75);
        const FVector Near=Deck.TransformPosition(FVector(Loggia?83.:38.,-12.,2.)*100.);
        const UStationCity::FParcelLamp* Best=nullptr;double D2=DBL_MAX;
        for(const auto& F:S->City->DistrictLamps) {
            const double D=FVector::DistSquared(F.Pose.GetLocation(),Near);
            if(D<D2 && F.Kind==(Loggia?UStationCity::EParcelLamp::Loggia:UStationCity::EParcelLamp::Entrance)){D2=D;Best=&F;}
        }
        if(!TestNotNull(TEXT("Mounted district task light"),Best))return false;
        auto Corner=Deck.InverseTransformPosition(Best->Pose.GetLocation())*.01;
        Corner.Y+=Loggia?1.92:.37;
        const double Side=FMath::Sign(Best->Pose.GetUnitAxis(EAxis::X).Dot(Deck.GetUnitAxis(EAxis::X)));
        const FVector Eye(Corner.X+Side*(Loggia?4.3:1.55),Corner.Y+.35,1.82);
        Site(Loggia?TEXT("loggia-diffuser"):TEXT("doorway-lamp"),Zone,Loggia?18.75:198.75,Eye,Corner);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHabitatStabilityTest,"StarProject.Orbit.HabitatStability",
    EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FHabitatStabilityTest::RunTest(const FString&)
{
    auto* World=GEngine->GameViewport->GetWorld();
    TActorIterator<ASurveyOrbitalStation> It(World);
    auto* Pilot=Cast<ASurveyPawn>(World->GetFirstPlayerController()->GetPawn());
    if(!Pilot || !It) return false;
    auto* Station=*It;
    auto Place=[Pilot,Station](int Stop) {
        const bool A=Stop==MeridianHabitat::HabitatA;
        const auto Deck=MeridianHabitat::DeckFrame(91.,A?0.:186.)*Station->WheelFrame();
        Pilot->TeleportDeveloper(Deck.TransformPosition({0,(MeridianHabitat::BayOffset(A?0:2)-1.3)*100.,175}),-Deck.GetUnitAxis(EAxis::X));
        Pilot->BoardStationFrame(Stop);
        Pilot->WheelHeading=-FVector::XAxisVector;Pilot->Pitch=0.;Pilot->PublishStationEye();
    };
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FHabitatStabilityRun>(*this,*Pilot,*Station,Place));
    auto AtSink=[Pilot,Station] {
        const auto* D=Station->Residence->Layout().Find(TEXT("A22E/BASIN01"));if(!D)return;
        const auto Frame=Station->WheelFrame();const FVector Look=(D->Touch-D->Approach).GetSafeNormal();
        const FVector Up=-FVector(0,D->Approach.Y,D->Approach.Z).GetSafeNormal();
        Pilot->TeleportDeveloper(Frame.TransformPosition(D->Approach),Frame.TransformVectorNoScale(Look));
        Pilot->BoardStationFrame(1);Pilot->WheelHeading=FVector::VectorPlaneProject(Look,Up).GetSafeNormal();
        Pilot->Pitch=FMath::RadiansToDegrees(FMath::Asin(Look.Dot(Up)));Pilot->PublishStationEye();
    };
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FHandStabilityRun>(*this,*Pilot,*Station,AtSink));
    // Walk across multiple 17 m plate joints with the real input and collision
    // path. Compare the foot against the actual plane, independently of a ray.
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FFunctionLatentCommand>(
        [this,Pilot,Station,Age=0.,Travel=0.,Worst=0.,Joints=0,LastCell=int(INDEX_NONE),Previous=FVector::ZeroVector]() mutable {
            auto* PC=CastChecked<APlayerController>(Pilot->GetController());
            if(Age==0.) {
                const FTransform Start=Hab::DeckFrame(102.33,35.72)*Station->WheelFrame();
                Pilot->TeleportDeveloper(Start.TransformPosition({0,0,175}),Start.GetUnitAxis(EAxis::Y));
                Pilot->BoardStationFrame(Hab::HabitatA);
                Pilot->WheelHeading=Hab::DeckFrame(0,35.72).GetUnitAxis(EAxis::Y);
                Pilot->Pitch=0.;Pilot->PublishStationEye();
                PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::W,IE_Pressed,1.f));
            }
            Age+=Station->GetWorld()->GetDeltaSeconds();
            const FVector Eye=Pilot->WheelEye;
            if(Age>.5) {
                if(!Previous.IsZero())Travel+=FVector::Distance(Eye,Previous);
                const int Cell=FMath::FloorToInt(FMath::RadiansToDegrees(FMath::Atan2(Eye.Z,Eye.Y))/Hab::FloorStep);
                const FVector Normal=Hab::Radial((Cell+.5)*Hab::FloorStep);
                const FVector Ground=Hab::Radial(Cell*Hab::FloorStep)*(Hab::FloorRadius*100.);
                const FVector Foot=Eye+FVector(0,Eye.Y,Eye.Z).GetSafeNormal()*(Hab::EyeM*100.);
                Worst=FMath::Max(Worst,FMath::Abs((Foot-Ground).Dot(Normal)));
                if(LastCell!=INDEX_NONE && Cell!=LastCell)++Joints;
                LastCell=Cell;Previous=Eye;
            }
            if(Travel<3950. && Age<11.)return false;
            PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::W,IE_Released,0.f));
            AddInfo(FString::Printf(TEXT("Rotating deck: %.2f m, %d plate joints, max foot-plane error %.6f cm"),Travel*.01,Joints,Worst));
            TestTrue(TEXT("Stable walking across at least two plate joints"),Joints>=2 && Travel>=3950. && Worst<.005);
            Pilot->ResetDeveloperPosition();return true;
        }));
    return true;
}
#endif
