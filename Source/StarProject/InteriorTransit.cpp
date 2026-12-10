#include "SurveyMode.h"
#include "SurveyPort.h"
#include "CivicInterchange.h"
#include "Engine/GameViewportClient.h"
#include "Engine/StaticMesh.h"
#include "Components/StaticMeshComponent.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
class SCivicDirectory final : public SCompoundWidget
{
public:
    SLATE_BEGIN_ARGS(SCivicDirectory){}
        SLATE_ARGUMENT(ASurveyPawn*,Pilot)
        SLATE_ARGUMENT(ASurveyPort*,Port)
        SLATE_ARGUMENT(int,Origin)
    SLATE_END_ARGS()
    void Construct(const FArguments& Args){
        Pilot=Args._Pilot;
        const auto& Stops=Args._Port->Stops();
        const auto* Solid=FCoreStyle::Get().GetBrush("WhiteBrush");
        const FLinearColor Jade(.40f,.99f,.86f),Iris(.76f,.64f,1.f),Warm(1.f,.79f,.48f);
        const FLinearColor White(.93f,.97f,1.f);
        auto Label=[](FString Caption,FLinearColor Colour,int Size,bool Bold=false){
            return SNew(STextBlock).Text(FText::FromString(Caption)).ColorAndOpacity(Colour)
                .Font(FCoreStyle::GetDefaultFontStyle(Bold?"Bold":"Regular",Size));
        };
        auto Rows=SNew(SVerticalBox);
        auto Choices=SNew(SScrollBox);
        Rows->AddSlot().AutoHeight().Padding(6,2,6,5)[Label(TEXT("CIVIC CENTRAL     /     ALL FLOORS"),White,20,true)];
        Rows->AddSlot().AutoHeight().Padding(6,0,6,16)[Label(TEXT("YOU ARE HERE     /     ")+
            ASurveyPort::StopTitle(Stops[Args._Origin]),Jade,12)];
        auto Add=[&](FKey Key,FString Code,FString Stop,FString Title,FLinearColor Colour){
            const int Target=Stops.IndexOfByPredicate([&](const auto& S){return S.Network=="HubLift" && S.Label==Stop;});
            if(Target<0)return;
            const bool Here=FMath::Abs(Stops[Target].Local.Z-Stops[Args._Origin].Local.Z)<.1;
            if(!Here)Keys.Add(Key,Target);
            Choices->AddSlot().Padding(2,2)[SNew(SButton).IsEnabled(!Here)
                .ButtonColorAndOpacity(FLinearColor(.13f,.245f,.30f)).ContentPadding(FMargin(15,6))
                .OnClicked_Lambda([this,Target]{return Choose(Target);})[
                SNew(SHorizontalBox)
                +SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(110)[Label(Code,Colour,14,true)]]
                +SHorizontalBox::Slot().FillWidth(1)[Label(Title,White,14)]
                +SHorizontalBox::Slot().AutoWidth()[Label(Here?FString(TEXT("HERE")):TEXT("[ ")+Key.GetDisplayName().ToString()+TEXT(" ]"),Colour,12)]
            ]];
        };
        Add(EKeys::M,TEXT("MX"),TEXT("Civic station / lobby"),TEXT("Meridian Express   /   Spaceport"),Warm);
        Add(EKeys::G,TEXT("G"),TEXT("Civic street entrance"),TEXT("Civic street entrance"),Warm);
        Add(EKeys::One,TEXT("L01"),TEXT("Trade skywalk"),TEXT("Trade skywalk"),Warm);
        const FKey Digits[]={EKeys::Two,EKeys::Three,EKeys::Four,EKeys::Five,EKeys::Six,EKeys::Seven,EKeys::Eight,EKeys::Nine};
        for(int N=0;N<UE_ARRAY_COUNT(Digits);++N){
            const bool Rail=N<MeridianCivic::RailFloors;
            const FString Name=Rail?FString::Printf(TEXT("City rail interchange / %d"),N+1):
                FString::Printf(TEXT("Central hub / level %02d"),N+2);
            const FString Code=FString::Printf(TEXT("L%02d"),N+2);
            Add(Digits[N],Code,Name,Rail?FString(ASurveyPort::LineTitle(N)):Name,
                Rail?(N<MeridianCivic::WestLines?Iris:Jade):White);
        }
        Rows->AddSlot().FillHeight(1)[Choices];
        Rows->AddSlot().AutoHeight().Padding(5,12,5,8)[Label(TEXT("L01    /    MARKET HALL    +    GEOLOGICAL EXCHANGE"),Warm,11)];
        Rows->AddSlot().AutoHeight().Padding(2)[SNew(SButton).Text(FText::FromString(TEXT("Return     [Esc]")))
            .OnClicked_Lambda([this]{Pilot->CloseNavigation();return FReply::Handled();})];
        ChildSlot.HAlign(HAlign_Center).VAlign(VAlign_Center)[SNew(SBox).WidthOverride(628).HeightOverride(575)[
            SNew(SBorder).BorderImage(Solid).BorderBackgroundColor(Jade).Padding(2)[
                SNew(SBorder).BorderImage(Solid).BorderBackgroundColor(FLinearColor(.013f,.031f,.046f,.99f)).Padding(18)[Rows]]]];
    }
    bool SupportsKeyboardFocus() const override{return true;}
    FReply OnKeyDown(const FGeometry& G,const FKeyEvent& Event) override{
        if(Event.GetKey()==EKeys::Escape){Pilot->CloseNavigation();return FReply::Handled();}
        if(const int* Target=Keys.Find(Event.GetKey()))return Choose(*Target);
        return SCompoundWidget::OnKeyDown(G,Event);
    }
private:
    FReply Choose(int Target){
        if(Pilot->StartInteriorTrip(Target))Pilot->CloseNavigation();
        return FReply::Handled();
    }
    ASurveyPawn* Pilot=nullptr;
    TMap<FKey,int> Keys;
};
}

void ASurveyPawn::OpenTransitPanel(int Origin)
{
    auto* PC=Cast<APlayerController>(GetController());
    auto* V=GetWorld()->GetGameViewport();
    if(!PC || !V || NavigationPanel || !Port->Stops().IsValidIndex(Origin))return;
    const auto& Here=Port->Stops()[Origin];
    if(Here.Network=="AirWest" || Here.Network=="AirEast" || MeridianCivic::IsBank(Here.Network))return;
    if(Here.Network=="HubLift"){
        NavigationPanel=SNew(SCivicDirectory).Pilot(this).Port(Port).Origin(Origin);
        V->AddViewportWidgetContent(NavigationPanel.ToSharedRef(),21);
        FInputModeUIOnly Mode;Mode.SetWidgetToFocus(NavigationPanel);
        PC->SetInputMode(Mode);PC->bShowMouseCursor=true;
        return;
    }
    auto Form=SNew(SVerticalBox);
    Form->AddSlot().AutoHeight().Padding(4)[SNew(STextBlock).Text(FText::FromString(Port->StopTitle(Here)))];
    auto Dest=SNew(SScrollBox);
    TSharedPtr<SButton> FirstDestination;
    for(int I=0;I<Port->Stops().Num();++I){
        const auto& There=Port->Stops()[I];
        if(I==Origin || Here.Network!=There.Network)continue;
        auto Rows=SNew(SVerticalBox);
        Rows->AddSlot().AutoHeight()[SNew(STextBlock).Text(FText::FromString(Port->StopTitle(There)))];
        auto Button=SNew(SButton).ContentPadding(FMargin(8,3)).OnClicked_Lambda([this,I]{
            CloseNavigation();StartInteriorTrip(I);return FReply::Handled();})[Rows];
        Dest->AddSlot()[Button];
        if(!FirstDestination)FirstDestination=Button;
    }
    Form->AddSlot().FillHeight(1)[Dest];
    auto Return=SNew(SButton).Text(FText::FromString(TEXT("Return"))).OnClicked_Lambda([this]{CloseNavigation();return FReply::Handled();});
    Form->AddSlot().AutoHeight()[Return];
    NavigationPanel=SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Center)[SNew(SBox).WidthOverride(460).HeightOverride(400)
        [SNew(SBorder).Padding(14)[Form]]];
    V->AddViewportWidgetContent(NavigationPanel.ToSharedRef(),21);
    FInputModeUIOnly Mode;Mode.SetWidgetToFocus(FirstDestination?FirstDestination:Return.ToSharedPtr());PC->SetInputMode(Mode);PC->bShowMouseCursor=true;
}
bool ASurveyPawn::StartInteriorTrip(int Index)
{
    if(!Port || bFlying || bRiding || TravelTarget!=INDEX_NONE || !Port->Stops().IsValidIndex(Index))return false;
    if(LiftBank!=INDEX_NONE){
        const auto& Lift=Port->TransferLifts[LiftBank];
        return Lift.Stops.Contains(Index) && FVector::Dist(DeckEye,FVector(-162,0,152))<219. &&
            Port->RequestTransferLift(Index);
    }
    const int From=Port->NearbyInteriorStop(GetActorLocation());
    if(From<0 || From==Index || Port->Stops()[From].Network!=Port->Stops()[Index].Network)return false;
    const FName Net=Port->Stops()[From].Network;
    if(Net=="AirWest" || Net=="AirEast" || MeridianCivic::IsBank(Net))return false;
    if(Net.ToString().StartsWith(TEXT("Metro"))){
        if(Port->RequestMetro(From)!=Index)return false;
        BoardDeck(Port->CoachFrame(Index),{0,0,191.});
    }
    TravelTarget=Index;TravelTime=0.;
    Report(Port->Stops()[Index].Label);return true;
}
void ASurveyPawn::AdvanceInteriorTrip(float Dt)
{
    if(!Port || TravelTarget==INDEX_NONE)return;
    if(Port->Services.Contains(Port->Stops()[TravelTarget].Network)){
        if(auto* PC=Cast<APlayerController>(GetController()))TickTransitDeck(*PC,Dt);
        return;
    }
    TravelTime+=Dt;
    if(TravelTime<2.)return;
    SetActorLocation(Port->StopEye(TravelTarget));JumpSpeed=0.;VerticalSpeed=0.;
    Report(Port->Stops()[TravelTarget].Label);TravelTarget=INDEX_NONE;
}
