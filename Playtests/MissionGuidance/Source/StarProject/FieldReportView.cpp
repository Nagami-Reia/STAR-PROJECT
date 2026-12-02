#include "FieldReportView.h"
#include "SurveyAtmosphereModel.h"
#include "SurveyFieldDistrict.h"
#include "SurveyMode.h"
#include "Input/Events.h"
#include "InputCoreTypes.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
using District=ASurveyFieldDistrict;
const FLinearColor Ink(.88f,.92f,.91f),Muted(.54f,.67f,.68f),Highlight(.61f,.88f,.85f);

FText Number(double Value) {return FText::FromString(FString::Printf(TEXT("%.1f"),Value));}
FText Coords(const FSurveyFix& Site)
{
    const double Lat=FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(Site.Direction.Z,-1.,1.)));
    const double Lon=FMath::RadiansToDegrees(FMath::Atan2(Site.Direction.Y,Site.Direction.X));
    return FText::FromString(FString::Printf(TEXT("%.5f° %s    %.5f° %s"),FMath::Abs(Lat),Lat<0.?TEXT("S"):TEXT("N"),
        FMath::Abs(Lon),Lon<0.?TEXT("W"):TEXT("E")));
}

TSharedRef<STextBlock> Line(FText Value,int32 Size,FLinearColor Color=Ink,bool Heading=false)
{
    return SNew(STextBlock).Text(Value).Font(FCoreStyle::GetDefaultFontStyle(Heading?"Bold":"Regular",Size))
        .ColorAndOpacity(Color).AutoWrapText(true);
}

FText FindingText(const FFieldInvestigation& File)
{
    FFormatNamedArguments Args;
    if(File.Body==ESurveyBody::Ferrum)
    {
        const bool A=File.Finding==EFieldFinding::ProspectA;
        Args.Add(TEXT("cut"),District::Copy(File.Body,A?TEXT("CutA"):TEXT("CutB")));
        Args.Add(TEXT("rich"),Number(File.Reading(A?EFieldExposure::CutA:EFieldExposure::CutB)->IronMassPercent));
        Args.Add(TEXT("lean"),Number(File.Reading(A?EFieldExposure::CutB:EFieldExposure::CutA)->IronMassPercent));
    }
    else return District::Copy(File.Body,TEXT("Finding"));
    return FText::Format(District::Copy(File.Body,TEXT("Finding")),Args);
}

class SFieldSheet : public SCompoundWidget
{
public:
    SLATE_BEGIN_ARGS(SFieldSheet) {}
        SLATE_DEFAULT_SLOT(FArguments,Content)
        SLATE_EVENT(FSimpleDelegate,Close)
    SLATE_END_ARGS()
    void Construct(const FArguments& Args)
    {
        Close=Args._Close;
        ChildSlot
        [
            SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
            .BorderBackgroundColor(FLinearColor(.003f,.006f,.009f,.62f)).Padding(0)
            [
                SNew(SScaleBox).Stretch(EStretch::ScaleToFit)
                [
                    SNew(SBox).WidthOverride(960).HeightOverride(540).HAlign(HAlign_Center).VAlign(VAlign_Center)
                    [
                        SNew(SBox).WidthOverride(840).HeightOverride(470)
                        [
                        SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
                        .BorderBackgroundColor(FLinearColor(.027f,.043f,.048f,1.f)).Padding(FMargin(30,21))
                        [Args._Content.Widget]
                        ]
                    ]
                ]
            ]
        ];
    }
    virtual bool SupportsKeyboardFocus() const override {return true;}
    virtual FReply OnPreviewKeyDown(const FGeometry& Geometry,const FKeyEvent& Event) override
    {
        if(Event.GetKey()==EKeys::Escape || Event.GetKey()==EKeys::Gamepad_FaceButton_Right)
        {
            Close.ExecuteIfBound();
            return FReply::Handled();
        }
        return SCompoundWidget::OnPreviewKeyDown(Geometry,Event);
    }
private:
    FSimpleDelegate Close;
};

class SContactPlan : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(SContactPlan) {}
        SLATE_ARGUMENT(FVector2D,OffsetM)
    SLATE_END_ARGS()
    void Construct(const FArguments& Args) {Offset=Args._OffsetM;}
    FVector2D ComputeDesiredSize(float) const override {return FVector2D(258.,106.);}
    int32 OnPaint(const FPaintArgs&,const FGeometry& Geometry,const FSlateRect&,FSlateWindowElementList& Out,
        int32 Layer,const FWidgetStyle&,bool) const override
    {
        const FVector2f Size(Geometry.GetLocalSize());
        auto LineAt=[&](FVector2f A,FVector2f B,FLinearColor Color,float Weight)
        {
            TArray<FVector2f> Points={A,B};
            FSlateDrawElement::MakeLines(Out,Layer+1,Geometry.ToPaintGeometry(),Points,ESlateDrawEffect::None,Color,true,Weight);
        };
        auto Mark=[&](FVector2f P,float Half,FLinearColor Color)
        {
            FSlateDrawElement::MakeBox(Out,Layer+2,Geometry.ToPaintGeometry(FVector2f(2.f*Half),FSlateLayoutTransform(P-FVector2f(Half))),
                FCoreStyle::Get().GetBrush("WhiteBrush"),ESlateDrawEffect::None,Color);
        };
        auto Label=[&](FVector2f P,const FString& Value)
        {
            FSlateDrawElement::MakeText(Out,Layer+3,Geometry.ToPaintGeometry(FVector2f(48,17),FSlateLayoutTransform(P)),
                Value,FCoreStyle::GetDefaultFontStyle("Regular",11),ESlateDrawEffect::None,Ink);
        };
        const float Scale=FMath::Min((Size.X-96.f)/FMath::Max(1.f,float(FMath::Abs(Offset.X))),
            (Size.Y-43.f)/FMath::Max(1.f,float(FMath::Abs(Offset.Y))));
        const FVector2f Center(Size.X*.48f,Size.Y*.44f);
        const FVector2f Half(float(Offset.X)*Scale*.5f,-float(Offset.Y)*Scale*.5f);
        const FVector2f A=Center-Half,B=Center+Half;
        LineAt(A,B,Highlight,2.f);
        Mark(A,4.f,Ink); Mark(A,2.f,FLinearColor(.027f,.043f,.048f));
        Mark(B,4.f,Highlight);
        Label(A+FVector2f(-8,3),TEXT("1")); Label(B+FVector2f(3,-16),TEXT("2"));
        const FVector2f Arrow(Size.X-19.f,24.f);
        LineAt(Arrow+FVector2f(0,14),Arrow,Muted,1.4f);
        LineAt(Arrow+FVector2f(-3,4),Arrow,Muted,1.4f);
        LineAt(Arrow+FVector2f(3,4),Arrow,Muted,1.4f);
        Label(Arrow+FVector2f(-4,-16),District::Text(TEXT("Map.North")).ToString());
        const FVector2f Bar(16.f,Size.Y-9.f),End=Bar+FVector2f(5.f*Scale,0);
        LineAt(Bar,End,Muted,1.4f); LineAt(Bar,Bar-FVector2f(0,4),Muted,1.4f); LineAt(End,End-FVector2f(0,4),Muted,1.4f);
        FFormatNamedArguments ScaleLabel;
        ScaleLabel.Add(TEXT("distance"),FText::AsNumber(5));
        Label(Bar-FVector2f(0,19),FText::Format(District::Text(TEXT("Map.Scale")),ScaleLabel).ToString());
        return Layer+3;
    }
private:
    FVector2D Offset=FVector2D::ZeroVector;
};

class SInvestigationBody : public SCompoundWidget
{
public:
    SLATE_BEGIN_ARGS(SInvestigationBody) {}
        SLATE_ARGUMENT(FFieldInvestigation,File)
        SLATE_ARGUMENT(bool,FromAtlas)
        SLATE_ARGUMENT(TFunction<bool(EFieldFinding)>,Submit)
        SLATE_EVENT(FSimpleDelegate,Close)
    SLATE_END_ARGS()
    void Construct(const FArguments& Args)
    {
        File=Args._File; FromAtlas=Args._FromAtlas; Submit=Args._Submit; Close=Args._Close;
        Rebuild();
    }
private:
    FFieldInvestigation File;
    bool FromAtlas=false;
    TFunction<bool(EFieldFinding)> Submit;
    FSimpleDelegate Close;
    EFieldFinding Selected=EFieldFinding::Open;
    TSharedPtr<STextBlock> Feedback;

    void Evidence(SVerticalBox& Rows)
    {
        Rows.AddSlot().AutoHeight().Padding(0,10,0,2)[Line(District::Text(TEXT("Atlas.Evidence")),13,Muted,true)];
        if(File.Body==ESurveyBody::Ferrum)
        {
            for(auto Kind : {EFieldExposure::CutA,EFieldExposure::CutB})
                if(const auto* O=File.Reading(Kind))
                {
                    FFormatNamedArguments Args;
                    Args.Add(TEXT("cut"),District::Copy(File.Body,Kind==EFieldExposure::CutA?TEXT("CutA"):TEXT("CutB")));
                    Args.Add(TEXT("value"),Number(O->IronMassPercent));
                    Rows.AddSlot().AutoHeight()[Line(FText::Format(District::Copy(File.Body,TEXT("Recorded")),Args),15)];
                }
        }
        else if(File.Body==ESurveyBody::Rime)
        {
            FFormatNamedArguments Args;
            Args.Add(TEXT("distance"),Number(File.ContactDistanceM()));
            Rows.AddSlot().AutoHeight()[Line(FText::Format(District::Copy(File.Body,TEXT("Pair")),Args),15)];
        }
        else Rows.AddSlot().AutoHeight()[Line(District::Copy(File.Body,TEXT("Recorded")),15)];
        Rows.AddSlot().AutoHeight().Padding(0,10,0,2)[Line(District::Text(TEXT("Atlas.Coordinates")),13,Muted,true)];
        auto Positions=SNew(SVerticalBox);
        for(int32 I=0; I<File.Observations.Num(); ++I)
        {
            const auto& O=File.Observations[I];
            FText Label=Coords(O.Site);
            if(File.Body==ESurveyBody::Ferrum)
                Label=FText::FromString(District::Copy(File.Body,O.Exposure==EFieldExposure::CutA?TEXT("CutA"):TEXT("CutB")).ToString()+
                    TEXT("    ")+Label.ToString());
            if(File.Body==ESurveyBody::Rime)
                Label=FText::FromString(FString::FromInt(I+1)+TEXT("    ")+Label.ToString());
            Positions->AddSlot().AutoHeight()[Line(Label,14,Highlight)];
        }
        if(File.Body==ESurveyBody::Rime)
        {
            const FVector First=File.Observations[0].Site.Direction;
            const FVector East=FVector::CrossProduct(FVector::ZAxisVector,First).GetSafeNormal();
            const FVector North=FVector::CrossProduct(First,East);
            const FVector Delta=(File.Observations[1].Site.Direction-First)*SurveySystem::RadiusM(File.Body);
            Rows.AddSlot().AutoHeight()[SNew(SHorizontalBox)
                +SHorizontalBox::Slot().AutoWidth().Padding(0,0,19,0)[SNew(SBox).WidthOverride(258).HeightOverride(106)
                    [SNew(SContactPlan).OffsetM(FVector2D(Delta.Dot(East),Delta.Dot(North)))]]
                +SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[Positions]];
        }
        else Rows.AddSlot().AutoHeight()[Positions];
    }
    void Choice(SVerticalBox& Rows,EFieldFinding Finding,const TCHAR* Key)
    {
        Rows.AddSlot().AutoHeight().Padding(0,2)
        [
            SNew(SCheckBox).IsChecked_Lambda([this,Finding]{return Selected==Finding?ECheckBoxState::Checked:ECheckBoxState::Unchecked;})
            .OnCheckStateChanged_Lambda([this,Finding](ECheckBoxState Value)
            {
                Selected=Value==ECheckBoxState::Checked?Finding:EFieldFinding::Open;
                if(Feedback.IsValid()) Feedback->SetText(FText::GetEmpty());
            })
            [SNew(STextBlock).Text(District::Copy(File.Body,Key)).Font(FCoreStyle::GetDefaultFontStyle("Regular",15))
                .ColorAndOpacity(Ink)]
        ];
    }
    void Rebuild()
    {
        auto Sheet=SNew(SVerticalBox);
        const FString Place=FString(SurveyAtmosphere::GetPlanet(uint8(File.Body)).Name)+TEXT("  /  ")+District::Copy(File.Body,TEXT("Hall")).ToString();
        Sheet->AddSlot().AutoHeight()[Line(FText::FromString(Place),14,Muted)];
        Sheet->AddSlot().AutoHeight().Padding(0,3,0,10)
            [Line(District::Copy(File.Body,File.IsFiled()?TEXT("Atlas"):TEXT("Report")),26,Ink,true)];
        auto Rows=SNew(SVerticalBox);
        Sheet->AddSlot().FillHeight(1)[SNew(SScrollBox)+SScrollBox::Slot()[Rows]];
        if(!File.EvidenceComplete())
        {
            Rows->AddSlot().AutoHeight()[Line(District::Copy(File.Body,TEXT("Offer")),18)];
            Rows->AddSlot().AutoHeight().Padding(0,14,0,0)[Line(District::Copy(File.Body,TEXT("Route")),16,Highlight)];
        }
        else
        {
            if(File.IsFiled()) Rows->AddSlot().AutoHeight()[Line(FindingText(File),17)];
            Evidence(*Rows);
            if(!File.IsFiled() && File.Body!=ESurveyBody::Rime)
            {
                Rows->AddSlot().AutoHeight().Padding(0,12,0,3)[Line(District::Copy(File.Body,TEXT("Decision")),16,Ink,true)];
                if(File.Body==ESurveyBody::Ferrum)
                {
                    Choice(*Rows,EFieldFinding::ProspectA,TEXT("CutA"));
                    Choice(*Rows,EFieldFinding::ProspectB,TEXT("CutB"));
                }
                else
                {
                    Choice(*Rows,EFieldFinding::RidgedFlowFirst,TEXT("Ridged"));
                    Choice(*Rows,EFieldFinding::SmoothFlowFirst,TEXT("Smooth"));
                }
            }
            Rows->AddSlot().AutoHeight().Padding(0,5)
                [SAssignNew(Feedback,STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Regular",14)).AutoWrapText(true)
                 .ColorAndOpacity(FLinearColor(.99f,.77f,.42f))];
        }
        auto Actions=SNew(SHorizontalBox);
        if(File.EvidenceComplete() && !File.IsFiled())
        {
            const bool Map=File.Body==ESurveyBody::Rime;
            Actions->AddSlot().AutoWidth().Padding(0,0,14,0)
            [
                SNew(SButton).Text(Map?District::Copy(File.Body,TEXT("Confirm")):District::Text(TEXT("Atlas.File")))
                .IsEnabled_Lambda([this,Map]{return Map || Selected!=EFieldFinding::Open;})
                .OnClicked_Lambda([this,Map]
                {
                    const auto Decision=Map?EFieldFinding::MappedContact:Selected;
                    if(Submit(Decision)) { File.Finding=Decision; Rebuild(); }
                    else if(Feedback.IsValid() && !Map) Feedback->SetText(District::Copy(File.Body,TEXT("Retry")));
                    return FReply::Handled();
                })
            ];
        }
        Actions->AddSlot().AutoWidth()[SNew(SButton).Text(FromAtlas?District::Text(TEXT("Atlas.Back")):ASurveyPawn::ExpeditionText(TEXT("Report.Close")))
            .OnClicked_Lambda([this]{Close.ExecuteIfBound(); return FReply::Handled();})];
        Sheet->AddSlot().AutoHeight().Padding(0,10,0,0)[Actions];
        ChildSlot[Sheet];
    }
};
}

TSharedRef<SWidget> MakeFieldReport(const FFieldInvestigation& File,bool FromAtlas,TFunction<bool(EFieldFinding)> Submit,FSimpleDelegate Close)
{
    return SNew(SFieldSheet).Close(Close)[SNew(SInvestigationBody).File(File).FromAtlas(FromAtlas).Submit(MoveTemp(Submit)).Close(Close)];
}

TSharedRef<SWidget> MakeFieldAtlas(const TArray<ESurveyBody>& Filed,TFunction<void(ESurveyBody)> Open,FSimpleDelegate Close,
    FText Empty,FSimpleDelegate CounterAction,bool bHasReceipt)
{
    auto Shelf=SNew(SVerticalBox);
    Shelf->AddSlot().AutoHeight().Padding(0,0,0,19)[Line(District::Text(TEXT("Atlas.Title")),27,Ink,true)];
    if(Filed.IsEmpty() && !Empty.IsEmpty() && !CounterAction.IsBound()) Shelf->AddSlot().AutoHeight()[Line(Empty,17)];
    for(ESurveyBody Body : Filed)
    {
        const FText Title=Body==ESurveyBody::Meridian?ASurveyPawn::ExpeditionText(TEXT("Report.AtlasTitle")):District::Copy(Body,TEXT("Atlas"));
        const FString Label=FString(SurveyAtmosphere::GetPlanet(uint8(Body)).Name)+TEXT("     ")+Title.ToString();
        Shelf->AddSlot().AutoHeight().Padding(0,2)
        [SNew(SButton).ContentPadding(FMargin(12,6)).Text(FText::FromString(Label))
         .OnClicked_Lambda([Open,Body]{Open(Body);return FReply::Handled();})];
    }
    Shelf->AddSlot().FillHeight(1)[SNullWidget::NullWidget];
    if(CounterAction.IsBound())
    {
        if(Filed.Num()<SurveyAtmosphere::PlanetCount)
        {
            Shelf->AddSlot().AutoHeight()[Line(ASurveyPawn::WeatherText(TEXT("Archive.Outstanding")),15,Muted,true)];
            TArray<FString> Missing;
            for(int B=0;B<SurveyAtmosphere::PlanetCount;++B)
                if(!Filed.Contains(ESurveyBody(B))) Missing.Add(SurveyAtmosphere::GetPlanet(B).Name);
            Shelf->AddSlot().AutoHeight().Padding(0,4,0,12)[Line(FText::FromString(FString::Join(Missing,TEXT("   ·   "))),16)];
        }
        else Shelf->AddSlot().AutoHeight().HAlign(HAlign_Left).Padding(0,0,0,8)
            [SNew(SButton).Text(ASurveyPawn::WeatherText(bHasReceipt?TEXT("Archive.Received"):TEXT("Archive.Submit")))
             .OnClicked_Lambda([CounterAction]{CounterAction.ExecuteIfBound();return FReply::Handled();})];
    }
    Shelf->AddSlot().AutoHeight().HAlign(HAlign_Left)
        [SNew(SButton).Text(ASurveyPawn::ExpeditionText(TEXT("Report.Close")))
         .OnClicked_Lambda([Close]{Close.ExecuteIfBound();return FReply::Handled();})];
    return SNew(SFieldSheet).Close(Close)[Shelf];
}

TSharedRef<SWidget> MakeAtlasReceipt(FSimpleDelegate Return)
{
    auto Sheet=SNew(SVerticalBox);
    Sheet->AddSlot().AutoHeight()[Line(ASurveyPawn::WeatherText(TEXT("Archive.Received")),16,Highlight)];
    Sheet->AddSlot().AutoHeight().Padding(0,5,0,23)[Line(ASurveyPawn::WeatherText(TEXT("Ending.Title")),29,Ink,true)];
    Sheet->AddSlot().AutoHeight().Padding(0,0,0,13)[Line(ASurveyPawn::WeatherText(TEXT("Ending.Archivist1")),19)];
    Sheet->AddSlot().AutoHeight()[Line(ASurveyPawn::WeatherText(TEXT("Ending.Archivist2")),19)];
    Sheet->AddSlot().FillHeight(1)[SNullWidget::NullWidget];
    Sheet->AddSlot().AutoHeight().Padding(0,0,0,13)[Line(ASurveyPawn::WeatherText(TEXT("Archive.Copy")),14,Muted)];
    Sheet->AddSlot().AutoHeight().HAlign(HAlign_Left)[SNew(SButton).ContentPadding(FMargin(12,6))
        .Text(ASurveyPawn::WeatherText(TEXT("Ending.Explore")))
        .OnClicked_Lambda([Return]{Return.ExecuteIfBound();return FReply::Handled();})];
    return SNew(SFieldSheet).Close(Return)[Sheet];
}
