#include "SurveyMode.h"
#include "SurveyOrbitalStation.h"
#include "StationCity.h"
#include "MeridianHabitat.h"
#include "Camera/CameraComponent.h"
#include "Engine/GameViewportClient.h"
#include "ProceduralMeshComponent.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Text/STextBlock.h"

namespace Habitat = MeridianHabitat;

void ASurveyPawn::BoardStationFrame(int Region)
{
    bBootPlanted=false;
    auto Pose=[&](int Zone) {
        return Zone==MeridianCity::PassengerRegion?OrbitalStation->City->TrainFrame():
            Zone==0?OrbitalStation->CarFrame():OrbitalStation->WheelFrame();
    };
    // Open cars and their landings share the same carrier velocity at a door crossing.
    auto Carrier=[&](int Zone) {
        return Zone==0 && Habitat::FixedStop(OrbitalStation->LiftStop())?FVector::ZeroVector:
            OrbitalStation->WheelVelocityAt(GetActorLocation());
    };
    const FVector WorldVelocity=WheelRegion==INDEX_NONE?PersonVelocity:
        Pose(WheelRegion).TransformVectorNoScale(PersonVelocity)+Carrier(WheelRegion);
    WheelRegion=Region;
    const FTransform Frame=Pose(Region);
    WheelEye=Frame.InverseTransformPosition(GetActorLocation());
    WheelHeading=Frame.InverseTransformVectorNoScale(GetActorForwardVector());
    PersonVelocity=Frame.InverseTransformVectorNoScale(WorldVelocity-Carrier(Region));
    const FVector Up=Region==Habitat::HabitatA || Region==Habitat::HabitatB?
        -FVector(0,WheelEye.Y,WheelEye.Z).GetSafeNormal():FVector::ZAxisVector;
    JumpSpeed=PersonVelocity.Dot(Up);
    PublishStationEye();
}
void ASurveyPawn::PublishStationEye()
{
    if(!OrbitalStation || WheelRegion==INDEX_NONE) return;
    const bool Train=WheelRegion==MeridianCity::PassengerRegion;
    const bool Car=WheelRegion==0 || Train;
    const FTransform Frame=Train?OrbitalStation->City->TrainFrame():Car?OrbitalStation->CarFrame():OrbitalStation->WheelFrame();
    const FVector Up=Car?FVector::ZAxisVector:-FVector(0,WheelEye.Y,WheelEye.Z).GetSafeNormal();
    WheelHeading=FVector::VectorPlaneProject(WheelHeading,Up).GetSafeNormal(UE_SMALL_NUMBER,FVector::XAxisVector);
    Heading=Frame.TransformVectorNoScale(WheelHeading);
    PublishedStationEye=Frame.TransformPosition(WheelEye);
    SetActorLocationAndRotation(PublishedStationEye,Frame.GetRotation()*FRotationMatrix::MakeFromZX(Up,WheelHeading).ToQuat());
    Camera->SetRelativeRotation(FRotator(Pitch,0,0));
}
void ASurveyPawn::SetShaftView(bool Sealed)
{
    if(Sealed==bShaftView || !OrbitalStation) return;
    auto* PC=Cast<APlayerController>(GetController());
    if(!PC) return;
    // The car is opaque. Cull the shaft, its structural ribs and landing
    // signs from this passenger's view while traversing the rotary coupling.
    // Exterior observers still see the moving wheel and physical car.
    const auto* Car=FindObjectFast<UProceduralMeshComponent>(OrbitalStation,TEXT("TransferLiftCar"));
    TInlineComponentArray<UPrimitiveComponent*> Parts(OrbitalStation);
    for(auto* Part:Parts) if(Part!=Car && !Part->IsAttachedTo(Car)) {
        if(Sealed) PC->HiddenPrimitiveComponents.AddUnique(Part);
        else PC->HiddenPrimitiveComponents.Remove(Part);
    }
    bShaftView=Sealed;
}

FString ASurveyPawn::StationHint() const
{
    if(!OrbitalStation || bFlying || bInCabin) return {};
    if(WheelRegion==MeridianCity::PassengerRegion)
        return FString::Printf(TEXT("CROSSLINE   /   %s"),MeridianCity::StopName(OrbitalStation->City->Destination()));
    if(WheelRegion==0) {
        switch(OrbitalStation->LiftPhase()) {
        case EStationLiftPhase::Travelling: return FString::Printf(TEXT("In transit   /   %s"),Habitat::Name(OrbitalStation->LiftDestination()));
        case EStationLiftPhase::Closing:return TEXT("Doors closing");
        case EStationLiftPhase::Opening:return FString::Printf(TEXT("Doors opening   /   %s"),Habitat::Name(OrbitalStation->LiftStop()));
        default:return FVector::Dist(WheelEye,FVector(-162,0,152))<219.?
            TEXT("F   Select destination on the cabin panel"):TEXT("Walk to the control panel on the rear wall");
        }
    }
    if(WheelRegion==INDEX_NONE && OrbitalStation->AirlockZone(GetActorLocation())!=INDEX_NONE)
        return OrbitalStation->AirlockReadout();
    const int Stop=WheelRegion==INDEX_NONE?OrbitalStation->NearestFixedLanding(GetActorLocation()):WheelRegion;
    const FVector Here=OrbitalStation->LandingFrame(Stop).InverseTransformPosition(GetActorLocation())*.01;
    if(FVector::Dist(Here,FVector(2.39,1.61,1.58))<2.25 && Here.X>=Habitat::CarFront) {
        if(OrbitalStation->OpenAt(Stop)) return TEXT("Lift open   /   Walk inside");
        if(OrbitalStation->LiftDestination()==Stop && OrbitalStation->LiftPhase()!=EStationLiftPhase::Closed)
            return TEXT("Lift arriving   /   Stand clear of the doors");
        return TEXT("F   Call residential lift");
    }
    if(WheelRegion>0) return TEXT("1.00 g   /   Observation promenade   /   Return via Lift 01");
    if(Here.X>2. && Here.X<15. && FMath::Abs(Here.Y)<15. && FMath::Abs(Here.Z-Habitat::EyeM)<1.)
        return TEXT("Residential lift   /   Amber call plate beside the side door");
    return {};
}

class SStationLiftDirectory final : public SCompoundWidget
{
public:
    SLATE_BEGIN_ARGS(SStationLiftDirectory){} SLATE_ARGUMENT(ASurveyPawn*,Pilot) SLATE_ARGUMENT(int,Here) SLATE_END_ARGS()
    void Construct(const FArguments& Args) {
        Pilot=Args._Pilot;
        auto Rows=SNew(SVerticalBox);
        Rows->AddSlot().AutoHeight().Padding(5,3,5,14)[SNew(STextBlock)
            .Font(FCoreStyle::GetDefaultFontStyle("Bold",20)).ColorAndOpacity(FLinearColor(.95,.82,.59))
            .Text(FText::FromString(TEXT("TRANSFER 01  /  Select destination")))];
        for(int I=0;I<Habitat::StopCount;++I) {
            const FString Caption=FString::Printf(TEXT("%d    %s%s"),I+1,Habitat::Name(I),I==Args._Here?TEXT("   /   here"):TEXT(""));
            Rows->AddSlot().AutoHeight().Padding(3)[SNew(SButton).Tag(*FString::Printf(TEXT("StationLiftStop%d"),I))
                .IsEnabled(I!=Args._Here).ContentPadding(FMargin(16,10)).ButtonColorAndOpacity(FLinearColor(.21,.40,.43))
                .OnClicked_Lambda([this,I]{Pilot->SelectStationStop(I);return FReply::Handled();})
                [SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Regular",16)).Text(FText::FromString(Caption))]];
        }
        Rows->AddSlot().AutoHeight().Padding(3)[SNew(SButton).Text(FText::FromString(TEXT("Return   [Esc]")))
            .OnClicked_Lambda([this]{Pilot->CloseNavigation();return FReply::Handled();})];
        const auto* Solid=FCoreStyle::Get().GetBrush("WhiteBrush");
        ChildSlot.HAlign(HAlign_Center).VAlign(VAlign_Center)[SNew(SBox).WidthOverride(505)
            [SNew(SBorder).BorderImage(Solid).BorderBackgroundColor(FLinearColor(.21,.40,.43)).Padding(2)
                [SNew(SBorder).BorderImage(Solid).BorderBackgroundColor(FLinearColor(.014,.034,.045,.99)).Padding(20)[Rows]]]];
    }
    bool SupportsKeyboardFocus() const override {return true;}
    FReply OnKeyDown(const FGeometry& G,const FKeyEvent& E) override {
        if(E.GetKey()==EKeys::Escape) {Pilot->CloseNavigation();return FReply::Handled();}
        const FKey Keys[]={EKeys::One,EKeys::Two,EKeys::Three,EKeys::Four};
        for(int I=0;I<UE_ARRAY_COUNT(Keys);++I) if(E.GetKey()==Keys[I]) {Pilot->SelectStationStop(I);return FReply::Handled();}
        return SCompoundWidget::OnKeyDown(G,E);
    }
private:
    ASurveyPawn* Pilot=nullptr;
};

void ASurveyPawn::OpenStationDirectory()
{
    auto* PC=Cast<APlayerController>(GetController());
    auto* V=GetWorld()->GetGameViewport();
    if(!PC || !V || NavigationPanel || WheelRegion!=0) return;
    NavigationPanel=SNew(SStationLiftDirectory).Pilot(this).Here(OrbitalStation->LiftStop());
    V->AddViewportWidgetContent(NavigationPanel.ToSharedRef(),21);
    FInputModeUIOnly Mode;Mode.SetWidgetToFocus(NavigationPanel);PC->SetInputMode(Mode);PC->bShowMouseCursor=true;
}
bool ASurveyPawn::SelectStationStop(int Stop)
{
    if(!OrbitalStation || !NavigationPanel || WheelRegion!=0 || Stop==OrbitalStation->LiftStop() ||
       !OrbitalStation->OpenAt(OrbitalStation->LiftStop()) || !OrbitalStation->RequestLift(Stop)) return false;
    CloseNavigation();
    return true;
}
