#include "SurveyMode.h"
#include "SurveyPort.h"
#include "CivicInterchange.h"
#include "Engine/GameViewportClient.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
class SLiftDirectory final : public SCompoundWidget
{
public:
    SLATE_BEGIN_ARGS(SLiftDirectory){}
        SLATE_ARGUMENT(ASurveyPawn*,Pilot)
        SLATE_ARGUMENT(ASurveyPort*,Port)
        SLATE_ARGUMENT(TArray<int>,Stops)
        SLATE_ARGUMENT(int,Here)
    SLATE_END_ARGS()
    void Construct(const FArguments& Args){
        Pilot=Args._Pilot;Stops=Args._Stops;
        const FName Network=Args._Port->Stops()[Stops[0]].Network;
        const bool City=MeridianCivic::IsBank(Network);
        const bool East=Network=="AirEast" || Network==MeridianCivic::Network(true);
        const auto* Solid=FCoreStyle::Get().GetBrush("WhiteBrush");
        const FLinearColor Accent=East?FLinearColor(.40f,.95f,.83f):FLinearColor(.73f,.62f,1.f);
        auto Rows=SNew(SVerticalBox);
        Rows->AddSlot().AutoHeight().Padding(5,3,5,12)[SNew(STextBlock)
            .Font(FCoreStyle::GetDefaultFontStyle("Bold",20)).ColorAndOpacity(Accent)
            .Text(FText::FromString(City?(East?TEXT("E    /    CIVIC EAST"):TEXT("W    /    CIVIC WEST")):
                (East?TEXT("E    /    EAST TRANSFER"):TEXT("W    /    WEST TRANSFER"))))];
        for(int I=0;I<Stops.Num();++I){
            const bool Here=Stops[I]==Args._Here;
            const FString Name=City?Args._Port->Stops()[Stops[I]].Label:
                (I?FString::Printf(TEXT("Hangar %02d"),I+(East?6:0)):TEXT("Terminal   /   City express"));
            const FString Line=FString::Printf(TEXT("%d      %s%s"),I+1,*Name,Here?TEXT("     /   here"):TEXT(""));
            Rows->AddSlot().AutoHeight().Padding(3)[SNew(SButton).IsEnabled(!Here)
                .Tag(*FString::Printf(TEXT("TransferLift%d"),I)).ContentPadding(FMargin(16,8))
                .ButtonColorAndOpacity(FLinearColor(.18f,.33f,.39f))
                .OnClicked_Lambda([this,I]{return Choose(I);})
                [SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Regular",16)).Text(FText::FromString(Line))]];
        }
        Rows->AddSlot().AutoHeight().Padding(3,10,3,3)[SNew(SButton).Text(FText::FromString(TEXT("Return    [Esc]")))
            .OnClicked_Lambda([this]{Pilot->CloseNavigation();return FReply::Handled();})];
        ChildSlot.HAlign(HAlign_Center).VAlign(VAlign_Center)[SNew(SBox).WidthOverride(City?570:470)
            [SNew(SBorder).BorderImage(Solid).BorderBackgroundColor(Accent).Padding(2)
                [SNew(SBorder).BorderImage(Solid).BorderBackgroundColor(FLinearColor(.014f,.034f,.045f,.99f)).Padding(18)[Rows]]]];
    }
    bool SupportsKeyboardFocus() const override{return true;}
    FReply OnKeyDown(const FGeometry& G,const FKeyEvent& Event) override{
        if(Event.GetKey()==EKeys::Escape){Pilot->CloseNavigation();return FReply::Handled();}
        const FKey Keys[]={EKeys::One,EKeys::Two,EKeys::Three,EKeys::Four,EKeys::Five,EKeys::Six,EKeys::Seven};
        for(int I=0;I<UE_ARRAY_COUNT(Keys);++I)if(Event.GetKey()==Keys[I])return Choose(I);
        return SCompoundWidget::OnKeyDown(G,Event);
    }
private:
    FReply Choose(int I){
        if(Stops.IsValidIndex(I) && Pilot->StartInteriorTrip(Stops[I]))Pilot->CloseNavigation();
        return FReply::Handled();
    }
    ASurveyPawn* Pilot=nullptr;
    TArray<int> Stops;
};
}

void ASurveyPawn::OpenLiftDirectory()
{
    auto* PC=Cast<APlayerController>(GetController());
    auto* V=GetWorld()->GetGameViewport();
    if(LiftBank==INDEX_NONE || !PC || !V || NavigationPanel)return;
    const auto& Lift=Port->TransferLifts[LiftBank];
    NavigationPanel=SNew(SLiftDirectory).Pilot(this).Port(Port).Stops(Lift.Stops).Here(Lift.Here);
    V->AddViewportWidgetContent(NavigationPanel.ToSharedRef(),21);
    FInputModeUIOnly Mode;Mode.SetWidgetToFocus(NavigationPanel);PC->SetInputMode(Mode);PC->bShowMouseCursor=true;
}

bool ASurveyPawn::UseTransferLift(int Stop)
{
    for(const auto& Lift:Port->TransferLifts){
        if(!Lift.Stops.Contains(Stop))continue;
        const FVector At=(Port->LiftLanding(Stop)*Port->GetActorTransform()).InverseTransformPosition(GetActorLocation());
        if(At.X>=185. && FVector::Dist(At,FVector(256,168,142))<=262.)
            Port->RequestTransferLift(Stop);
        return true;
    }
    return false;
}

FString ASurveyPawn::TransferHint(int Stop) const
{
    using EPhase=ASurveyPort::ETransferPhase;
    if(LiftBank!=INDEX_NONE){
        const auto& Lift=Port->TransferLifts[LiftBank];
        const FString& Name=Port->Stops()[Lift.Target].Label;
        if(Lift.Phase==EPhase::Closing)return TEXT("Doors closing   /   ")+Name;
        if(Lift.Phase==EPhase::Travel)return TEXT("In transit   /   ")+Name;
        if(Lift.Phase==EPhase::Opening)return TEXT("Doors opening   /   ")+Name;
        return Name+(FVector::Dist(DeckEye,FVector(-162,0,152))<219.?
            TEXT("   |   F  Select destination   /   Walk out"):TEXT("   |   Walk to the rear panel or leave through the open door"));
    }
    for(const auto& Lift:Port->TransferLifts){
        if(!Lift.Stops.Contains(Stop))continue;
        const FString& Name=Port->Stops()[Stop].Label;
        if(Lift.Phase==EPhase::Open && Lift.Here==Stop)return Name+TEXT("   |   Lift open   /   Walk inside");
        if(Lift.Phase!=EPhase::Open)return Name+(Lift.Target==Stop?TEXT("   |   Lift arriving"):TEXT("   |   Lift in service"));
        const FVector At=(Port->LiftLanding(Stop)*Port->GetActorTransform()).InverseTransformPosition(GetActorLocation());
        return Name+(At.X>=185. && FVector::Dist(At,FVector(256,168,142))<=262.?
            TEXT("   |   F  Call lift"):TEXT("   |   Approach the amber call plate"));
    }
    return {};
}
