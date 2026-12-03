#include "ExpeditionDeskView.h"
#include "SurveyMode.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
const FLinearColor Ink(.028f,.048f,.043f),Muted(.075f,.14f,.12f),Paper(.82f,.81f,.70f),PaperEdge(.67f,.67f,.56f);
TSharedRef<STextBlock> Type(FText Value,int Size,FLinearColor Color,bool Bold=false)
{
    return SNew(STextBlock).Text(Value).ColorAndOpacity(Color).AutoWrapText(true)
        .Font(FCoreStyle::GetDefaultFontStyle(Bold?"Bold":"Regular",Size));
}
class SDispatchBook : public SCompoundWidget
{
public:
    SLATE_BEGIN_ARGS(SDispatchBook){} SLATE_END_ARGS()
    void Construct(const FArguments&,const TArray<FExpeditionAssignment>& Entries,int32 Initial,FText Summary,
        TFunction<void(int32)> Track,FSimpleDelegate Close)
    {
        Items=Entries; Selected=FMath::Clamp(Initial,0,Items.Num()-1);
        OnTrack=MoveTemp(Track); OnClose=Close;
        auto List=SNew(SVerticalBox);
        for(int I=0;I<Items.Num();++I)
        {
            TSharedRef<STextBlock> Name=Type(Items[I].Name,13,Ink,true);
            Name->SetColorAndOpacity(TAttribute<FSlateColor>::CreateLambda([this,I]{return FSlateColor(I==Selected?Paper:Ink);}));
            List->AddSlot().AutoHeight().Padding(0,1)[SNew(SButton)
                .ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).IsFocusable(false)
                .ContentPadding(0).OnClicked_Lambda([this,I]{Select(I); return FReply::Handled();})
                [SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
                    .BorderBackgroundColor_Lambda([this,I]{return I==Selected?Muted:PaperEdge;}).Padding(12,10)[Name]]];
        }
        auto Details=SNew(SVerticalBox);
        Details->AddSlot().AutoHeight().Padding(0,0,0,16)[SAssignNew(Site,STextBlock).ColorAndOpacity(Ink)
            .Font(FCoreStyle::GetDefaultFontStyle("Bold",24)).AutoWrapText(true)];
        Details->AddSlot().AutoHeight()[SAssignNew(Step,STextBlock).ColorAndOpacity(Ink)
            .Font(FCoreStyle::GetDefaultFontStyle("Regular",15)).AutoWrapText(true)];
        Details->AddSlot().AutoHeight().Padding(0,17,0,0)[SAssignNew(Status,STextBlock).ColorAndOpacity(Muted)
            .Font(FCoreStyle::GetDefaultFontStyle("Regular",12)).AutoWrapText(true)];
        auto Footer=SNew(SHorizontalBox);
        auto Action=[&](FName Key,bool Primary,FOnClicked Callback)
        {
            return SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder"))
                .ContentPadding(0).OnClicked(Callback)
                [SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
                .BorderBackgroundColor(Primary?Ink:PaperEdge).Padding(FMargin(22,8))
                [Type(ASurveyPawn::LogText(Key),14,Primary?Paper:Ink,Primary)]];
        };
        auto TrackButton=Action(TEXT("Dispatch.Track"),true,FOnClicked::CreateLambda([this]{OnTrack(Selected);return FReply::Handled();}));
        TrackButton->SetEnabled(TAttribute<bool>::CreateLambda([this]{return Items[Selected].bCanTrack;}));
        Footer->AddSlot().AutoWidth()[TrackButton];
        Footer->AddSlot().AutoWidth().Padding(8,0)[Action(TEXT("Dispatch.Close"),false,FOnClicked::CreateLambda([this]{OnClose.ExecuteIfBound();return FReply::Handled();}))];
        ChildSlot[SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(.012f,.021f,.021f,.78f)).Padding(0)
            [SNew(SScaleBox).Stretch(EStretch::ScaleToFit)[SNew(SBox).WidthOverride(960).HeightOverride(540).HAlign(HAlign_Center).VAlign(VAlign_Center)
              [SNew(SBox).WidthOverride(830).MinDesiredHeight(395).MaxDesiredHeight(475)
                [SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(Paper).Padding(26)
                    [SNew(SVerticalBox)
                        +SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
                            +SHorizontalBox::Slot().FillWidth(1)[Type(ASurveyPawn::LogText(TEXT("Dispatch.Title")),26,Ink,true)]
                            +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Type(Summary,12,Muted)]]
                        +SVerticalBox::Slot().AutoHeight().Padding(0,8,0,14)[SNew(SBox).HeightOverride(1)
                            [SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(Muted)]]
                        +SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
                            +SHorizontalBox::Slot().FillWidth(.43f)[List]
                            +SHorizontalBox::Slot().FillWidth(.57f).Padding(22,3,0,0)[SNew(SScrollBox)+SScrollBox::Slot()[Details]]]
                        +SVerticalBox::Slot().FillHeight(1).VAlign(VAlign_Bottom).HAlign(HAlign_Right).Padding(0,15,0,0)[Footer]]]]]]];
        Select(Selected);
    }
    virtual bool SupportsKeyboardFocus() const override {return true;}
    virtual FReply OnPreviewKeyDown(const FGeometry&,const FKeyEvent& E) override
    {
        const FKey K=E.GetKey();
        if(K==EKeys::Down || K==EKeys::Up) Select(FMath::Clamp(Selected+(K==EKeys::Down?1:-1),0,Items.Num()-1));
        else if(K==EKeys::Enter){if(!E.IsRepeat() && Items[Selected].bCanTrack) OnTrack(Selected);}
        else if(K==EKeys::Escape || K==EKeys::Tab){if(!E.IsRepeat()) OnClose.ExecuteIfBound();}
        else return FReply::Unhandled();
        return FReply::Handled();
    }
private:
    void Select(int I)
    {
        Selected=I;
        Site->SetText(Items[I].Site);
        Step->SetText(Items[I].Objective); Status->SetText(Items[I].Status);
    }
    TArray<FExpeditionAssignment> Items;
    int32 Selected=0;
    TFunction<void(int32)> OnTrack;
    FSimpleDelegate OnClose;
    TSharedPtr<STextBlock> Site,Step,Status;
};
}
TSharedRef<SWidget> MakeExpeditionDesk(const TArray<FExpeditionAssignment>& Items,int32 Initial,FText Summary,
    TFunction<void(int32)> Track,FSimpleDelegate Close)
{
    return SNew(SDispatchBook,Items,Initial,Summary,MoveTemp(Track),Close);
}
