#include "ReleaseMenuView.h"
#include "Framework/Application/SlateApplication.h"
#include "InputCoreTypes.h"
#include "Styling/CoreStyle.h"
#include "Styling/SlateTypes.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
enum class EDeskPage { Home, Controls, Settings, Credits, Reset };

// Survey-service palette (linear). Paper is the existing panel tone, now opaque so the
// parked hull no longer ghosts through running text. Accent matches the HUD's cyan
// location line so the menu and the field instruments read as one service.
const FLinearColor Ink(.89f,.94f,.91f), Paper(.014f,.032f,.039f,1.f);
const FLinearColor Accent(.22f,.67f,.78f), Rule(.89f,.94f,.91f,.12f);
// Action fills: rest, hover/focus, pressed, disabled. Primary sits on the accent hue and
// keeps at least 4.5:1 against Ink in every state.
const FLinearColor PrimaryRest(.021f,.138f,.168f), PrimaryLift(.032f,.195f,.235f), PrimaryDown(.013f,.088f,.107f);
const FLinearColor SecondaryRest(.0052f,.0103f,.0123f), SecondaryLift(.0091f,.0452f,.0545f), SecondaryDown(.003f,.0052f,.006f);
const FLinearColor ActionDisabled(.008f,.0144f,.0176f);

const FSlateBrush* White()
{
    return FCoreStyle::Get().GetBrush("WhiteBrush");
}

// Flat white button so the state colours below render as specified instead of being
// multiplied down to near-black by the default rounded button brush.
const FButtonStyle& FlatButton()
{
    static const FButtonStyle Style = FButtonStyle()
        .SetNormal(*White()).SetHovered(*White()).SetPressed(*White()).SetDisabled(*White())
        .SetNormalPadding(FMargin(0)).SetPressedPadding(FMargin(0));
    return Style;
}

TSharedRef<STextBlock> TextLine(TAttribute<FText> Text, int32 Size, bool Bold=false, bool Wrap=true)
{
    return SNew(STextBlock).Text(Text).ColorAndOpacity(Ink).AutoWrapText(Wrap)
        .Font(FCoreStyle::GetDefaultFontStyle(Bold ? "Bold" : "Regular",Size));
}

class SReleaseMenu : public SCompoundWidget
{
public:
    SLATE_BEGIN_ARGS(SReleaseMenu) {}
        SLATE_ARGUMENT(FSurveyFrontDesk, Desk)
    SLATE_END_ARGS()

    void Construct(const FArguments& Args)
    {
        Desk=Args._Desk;
        Options=Desk.Options;
        Rebuild();
    }

    bool SupportsKeyboardFocus() const override {return true;}

    FReply OnPreviewKeyDown(const FGeometry& Geo,const FKeyEvent& Event) override
    {
        const FKey Key=Event.GetKey();
        if(Key==EKeys::Escape || Key==EKeys::Gamepad_FaceButton_Right)
        {
            if(Page!=EDeskPage::Home) OpenPage(EDeskPage::Home);
            else if(Desk.bPause) Desk.Play.ExecuteIfBound();
            return FReply::Handled();
        }
        if(Scroll && (Key==EKeys::PageDown || Key==EKeys::PageUp || Key==EKeys::Down || Key==EKeys::Up))
        {
            const float Delta=Key==EKeys::PageDown ? 230.f : Key==EKeys::PageUp ? -230.f : Key==EKeys::Down ? 44.f : -44.f;
            Scroll->SetScrollOffset(FMath::Clamp(Scroll->GetScrollOffset()+Delta,0.f,Scroll->GetScrollOffsetOfEnd()));
            return FReply::Handled();
        }
        return SCompoundWidget::OnPreviewKeyDown(Geo,Event);
    }

    FReply OnKeyDown(const FGeometry& Geo,const FKeyEvent& Event) override
    {
        const FKey Key=Event.GetKey();
        if(HasKeyboardFocus() && Page==EDeskPage::Home && Key==EKeys::Enter)
        {
            Desk.Play.ExecuteIfBound();
            return FReply::Handled();
        }
        if(HasKeyboardFocus() && First && (Key==EKeys::Tab || Key==EKeys::Down))
            return FReply::Handled().SetUserFocus(First.ToSharedRef(),EFocusCause::Navigation);
        return SCompoundWidget::OnKeyDown(Geo,Event);
    }

private:
    FSurveyFrontDesk Desk;
    FSurveyPlayerOptions Options;
    EDeskPage Page=EDeskPage::Home;
    TSharedPtr<SButton> First;
    TSharedPtr<SScrollBox> Scroll;

    FText T(FName Key) const
    {
        return Desk.Text ? Desk.Text(Key) : FText::GetEmpty();
    }

    void OpenPage(EDeskPage Next)
    {
        Page=Next;
        if(Next==EDeskPage::Settings) Options=Desk.Options;
        Rebuild();
        FSlateApplication::Get().SetKeyboardFocus(SharedThis(this),EFocusCause::SetDirectly);
    }

    TSharedRef<SButton> Action(TAttribute<FText> Label,TFunction<void()> Fn,bool Primary=false)
    {
        // The fill and the focus bar read live button state, so keyboard focus is visible
        // on the dark panel in addition to the engine's own navigation outline.
        TSharedRef<TWeakPtr<SButton>> Self=MakeShared<TWeakPtr<SButton>>();
        auto Fill=[Self,Primary]()->FSlateColor
        {
            const TSharedPtr<SButton> B=Self->Pin();
            if(B && !B->IsEnabled()) return ActionDisabled;
            if(B && B->IsPressed()) return Primary ? PrimaryDown : SecondaryDown;
            if(B && (B->IsHovered() || B->HasKeyboardFocus())) return Primary ? PrimaryLift : SecondaryLift;
            return Primary ? PrimaryRest : SecondaryRest;
        };
        auto Bar=[Self]()->FSlateColor
        {
            const TSharedPtr<SButton> B=Self->Pin();
            return B && B->IsEnabled() && B->HasKeyboardFocus() ? Accent : FLinearColor::Transparent;
        };
        auto Button=SNew(SButton).ButtonStyle(&FlatButton())
            .HAlign(HAlign_Fill).VAlign(VAlign_Fill).ContentPadding(FMargin(0))
            .ButtonColorAndOpacity_Lambda(Fill)
            .OnClicked_Lambda([Fn=MoveTemp(Fn)](){Fn();return FReply::Handled();})
            [
                SNew(SHorizontalBox)
                +SHorizontalBox::Slot().AutoWidth()
                    [SNew(SBox).WidthOverride(3)[SNew(SImage).Image(White()).ColorAndOpacity_Lambda(Bar)]]
                +SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center).Padding(9,6,12,6)
                    [TextLine(Label,13,Primary,false)]
            ];
        *Self=Button;
        if(!First) First=Button;
        return Button;
    }

    void Home(SVerticalBox& Body)
    {
        const auto Play=Desk.bPause ? TEXT("Menu.Resume") : Desk.bHasJournal ? TEXT("Menu.Continue") : TEXT("Menu.Begin");
        Body.AddSlot().AutoHeight().Padding(0,4)[Action(T(Play),[this]{Desk.Play.ExecuteIfBound();},true)];
        if(Desk.Recover.IsBound())
            Body.AddSlot().AutoHeight().Padding(0,3)[Action(T(TEXT("Menu.ReturnShip")),[this]{Desk.Recover.ExecuteIfBound();})];
        if(!Desk.RecoveryNotice.IsEmpty())
            Body.AddSlot().AutoHeight().Padding(1,3,0,7)[TextLine(Desk.RecoveryNotice,12)];
        Body.AddSlot().AutoHeight().Padding(0,3)[Action(T(TEXT("Menu.Controls")),[this]{OpenPage(EDeskPage::Controls);})];
        Body.AddSlot().AutoHeight().Padding(0,3)[Action(T(TEXT("Menu.Settings")),[this]{OpenPage(EDeskPage::Settings);})];
        Body.AddSlot().AutoHeight().Padding(0,3)[Action(T(TEXT("Menu.Credits")),[this]{OpenPage(EDeskPage::Credits);})];
        if(Desk.Reset.IsBound())
            Body.AddSlot().AutoHeight().Padding(0,3)[Action(T(TEXT("Menu.Reset")),[this]{OpenPage(EDeskPage::Reset);})];
        Body.AddSlot().AutoHeight().Padding(0,13,0,0)[Action(T(Desk.bPause?TEXT("Menu.SaveQuit"):TEXT("Menu.Quit")),
            [this]{Desk.Quit.ExecuteIfBound();})];
    }

    void ReadingPage(SVerticalBox& Body)
    {
        static const TArray<FName> Controls={TEXT("Keys.Move"),TEXT("Keys.Look"),TEXT("Keys.WalkAction"),TEXT("Keys.Board"),
            TEXT("Keys.Train"),TEXT("Keys.Pilot"),TEXT("Keys.Precision"),TEXT("Keys.Inertia"),TEXT("Keys.Scanner"),TEXT("Keys.Cruise"),TEXT("Keys.Dock"),TEXT("Keys.Navigation"),
            TEXT("Keys.Weather"),TEXT("Keys.Checkpoint"),TEXT("Keys.Menu")};
        static const TArray<FName> Credits={TEXT("Credits.Original"),TEXT("Credits.Engineering"),TEXT("Credits.Art"),
            TEXT("Credits.Writing"),TEXT("Credits.Voice"),TEXT("Credits.Tools"),TEXT("Credits.Type"),TEXT("Credits.Reference")};
        Body.AddSlot().FillHeight(1)[SAssignNew(Scroll,SScrollBox)];
        bool bFirstRow=true;
        for(const FName Key : Page==EDeskPage::Controls ? Controls : Credits)
        {
            // A hairline between entries keeps a wrapped second line attached to its own
            // entry instead of reading as the next one.
            if(!bFirstRow)
                Scroll->AddSlot().Padding(0,0,12,0)[SNew(SBox).HeightOverride(1)[SNew(SImage).Image(White()).ColorAndOpacity(Rule)]];
            bFirstRow=false;
            Scroll->AddSlot().Padding(0,7,12,7)[TextLine(T(Key),14)];
        }
    }

    void Setting(SVerticalBox& Body,FName Key,TSharedRef<SWidget> Control)
    {
        // Equal row height for button rows and slider rows.
        Body.AddSlot().AutoHeight().Padding(0,3)
        [
            SNew(SBox).MinDesiredHeight(38)
            [
                SNew(SHorizontalBox)
                +SHorizontalBox::Slot().FillWidth(.47f).VAlign(VAlign_Center)[TextLine(T(Key),14)]
                +SHorizontalBox::Slot().FillWidth(.53f).VAlign(VAlign_Center)[Control]
            ]
        ];
    }

    TSharedRef<SWidget> Volume(float FSurveyPlayerOptions::*Member)
    {
        TSharedRef<TWeakPtr<SSlider>> Self=MakeShared<TWeakPtr<SSlider>>();
        auto Slider=SNew(SSlider).StepSize(.05f).RequiresControllerLock(false)
            .SliderHandleColor_Lambda([Self]()->FSlateColor
            {
                const TSharedPtr<SSlider> S=Self->Pin();
                return S && S->HasKeyboardFocus() ? Accent : FLinearColor::White;
            })
            .Value_Lambda([this,Member]{return Options.*Member;})
            .OnValueChanged_Lambda([this,Member](float Value){Options.*Member=Value;});
        *Self=Slider;
        return SNew(SHorizontalBox)
            +SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[Slider]
            +SHorizontalBox::Slot().AutoWidth().Padding(10,0,0,0).VAlign(VAlign_Center)
                [SNew(SBox).WidthOverride(44).HAlign(HAlign_Right)
                    [TextLine(TAttribute<FText>::CreateLambda([this,Member]{return FText::AsPercent(Options.*Member);}),13)]];
    }

    void Settings(SVerticalBox& Body)
    {
        Setting(Body,TEXT("Display.Mode"),Action(TAttribute<FText>::CreateLambda([this]
            {return T(Options.bBorderless?TEXT("Display.Borderless"):TEXT("Display.Windowed"));}),
            [this]{Options.bBorderless=!Options.bBorderless;}));
        auto Resolution=Action(TAttribute<FText>::CreateLambda([this]
            {
                const FIntPoint Size=Options.bBorderless && Desk.DesktopResolution.X>0 ? Desk.DesktopResolution : Options.Resolution;
                return FText::FromString(FString::Printf(TEXT("%d × %d"),Size.X,Size.Y));
            }),[this]
            {
                if(!Desk.Resolutions.IsEmpty())
                    Options.Resolution=Desk.Resolutions[(Desk.Resolutions.IndexOfByKey(Options.Resolution)+1)%Desk.Resolutions.Num()];
            });
        Resolution->SetEnabled(TAttribute<bool>::CreateLambda([this]{return !Options.bBorderless && Desk.Resolutions.Num()>1;}));
        Setting(Body,TEXT("Display.Resolution"),Resolution);
        Setting(Body,TEXT("Audio.Master"),Volume(&FSurveyPlayerOptions::Master));
        Setting(Body,TEXT("Audio.Voice"),Volume(&FSurveyPlayerOptions::Voice));
    }

    void Rebuild()
    {
        First.Reset();
        Scroll.Reset();
        const bool Main=Page==EDeskPage::Home;
        const bool Reading=Page==EDeskPage::Controls || Page==EDeskPage::Credits;
        const FName Title=Main ? (Desk.bPause?TEXT("Menu.Paused"):TEXT("App.Title")) :
            Page==EDeskPage::Reset?TEXT("Menu.Reset"):Page==EDeskPage::Controls?TEXT("Menu.Controls"):Page==EDeskPage::Credits?TEXT("Menu.Credits"):TEXT("Menu.Settings");
        auto Body=SNew(SVerticalBox);
        Body->AddSlot().AutoHeight().Padding(0,0,0,14)[TextLine(T(Title),Main?26:23,true,false)];
        if(Main) Home(*Body);
        else
        {
            if(Page==EDeskPage::Settings) Settings(*Body);
            else if(Page==EDeskPage::Reset) Body->AddSlot().AutoHeight()[TextLine(T(TEXT("Reset.Detail")),14)];
            else ReadingPage(*Body);
            auto Footer=SNew(SHorizontalBox);
            Footer->AddSlot().AutoWidth()[Action(T(TEXT("Menu.Back")),[this]{OpenPage(EDeskPage::Home);})];
            if(Page==EDeskPage::Reset)
                Footer->AddSlot().AutoWidth().Padding(12,0,0,0)[Action(T(TEXT("Reset.Confirm")),[this]{Desk.Reset.ExecuteIfBound();})];
            if(Page==EDeskPage::Settings)
                Footer->AddSlot().AutoWidth().Padding(12,0,0,0)[Action(T(TEXT("Menu.Apply")),
                    [this]{Desk.Options=Options;if(Desk.Apply) Desk.Apply(Options);},true)];
            Body->AddSlot().AutoHeight().Padding(0,Reading?12:18,0,0)[Footer];
        }
        ChildSlot
        [
            SNew(SScaleBox).Stretch(EStretch::ScaleToFit)
            [
                SNew(SBox).WidthOverride(960).HeightOverride(540).Padding(FMargin(36,28))
                .HAlign(Main?HAlign_Left:HAlign_Center).VAlign(VAlign_Center)
                [
                    // Reading pages keep the tall scrollable surface; Settings closes up
                    // around its four rows so the footer is not stranded below empty panel.
                    SNew(SBox).WidthOverride(Main?330:670)
                    .HeightOverride(Reading?FOptionalSize(438):FOptionalSize())
                    [
                        SNew(SBorder).BorderImage(White())
                        .BorderBackgroundColor(Paper).Padding(FMargin(24,20))[Body]
                    ]
                ]
            ]
        ];
    }
};
}

TSharedRef<SWidget> MakeReleaseMenu(FSurveyFrontDesk Desk)
{
    return SNew(SReleaseMenu).Desk(MoveTemp(Desk));
}
