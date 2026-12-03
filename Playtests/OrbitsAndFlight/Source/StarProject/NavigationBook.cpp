#include "SurveyMode.h"
#include "SurveyOrbitalStation.h"
#include "SurveyFieldDistrict.h"
#include "SurveyTerrain.h"
#include "SurveyAtmosphereModel.h"
#include "Engine/GameViewportClient.h"
#include "GameFramework/PlayerController.h"
#include "Framework/Application/SlateApplication.h"
#include "Styling/CoreStyle.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
TSharedRef<SWidget> NavigationChoice(FText Label,TFunction<bool()> Selected,TFunction<void()> Select,bool bPlanet=false)
{
    return SNew(SOverlay)
        +SOverlay::Slot()
        [SNew(SButton).Text(Label).OnClicked_Lambda([Select=MoveTemp(Select)] { Select(); return FReply::Handled(); })]
        +SOverlay::Slot().HAlign(bPlanet ? HAlign_Fill : HAlign_Left).VAlign(bPlanet ? VAlign_Bottom : VAlign_Fill)
        .Padding(bPlanet ? FMargin(3,0) : FMargin(0,2))
        [
            SNew(SBox).WidthOverride(bPlanet ? FOptionalSize() : FOptionalSize(3.f))
            .HeightOverride(bPlanet ? FOptionalSize(2.f) : FOptionalSize())
            .Visibility_Lambda([Selected=MoveTemp(Selected)] { return Selected() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
            [SNew(SBorder).Padding(0).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(.42f,.88f,1.f))]
        ];
}

class SNavigationBook : public SCompoundWidget
{
public:
    SLATE_BEGIN_ARGS(SNavigationBook){} SLATE_ARGUMENT(ASurveyPawn*,Pilot) SLATE_END_ARGS()
    void Construct(const FArguments& Args)
    {
        Pilot=Args._Pilot;
        auto Form=SNew(SVerticalBox);
        Form->AddSlot().AutoHeight().Padding(0,3)
        [SNew(STextBlock).Text(Pilot->IsFlying() ? FText::FromString(TEXT("FLIGHT NAVIGATION")) : ASurveyPawn::PlanetText(TEXT("Nav.SurfaceTitle")))];
        Form->AddSlot().AutoHeight().Padding(0,4)[SNew(STextBlock).ColorAndOpacity(FLinearColor(.42,.88,1)).Text_Lambda([this]{
            return FText::FromString(TEXT("Active   ")+Pilot->ActiveNavigationLabel());})];
        if(Pilot->HasFieldAtlas())
            Form->AddSlot().AutoHeight().Padding(0,0,0,4)
            [
                SNew(SButton).Text(ASurveyFieldDistrict::Text(TEXT("Atlas.Open")))
                .OnClicked_Lambda([this] { Pilot->OpenFieldAtlas(); return FReply::Handled(); })
            ];
        else if (Pilot->GetQuarryCommission().IsFiled())
            Form->AddSlot().AutoHeight().Padding(0, 0, 0, 4)
            [
                SNew(SButton).Text(ASurveyPawn::ExpeditionText(TEXT("Nav.Atlas")))
                .OnClicked_Lambda([this] { Pilot->OpenQuarryReport(); return FReply::Handled(); })
            ];
        if (Pilot->IsFlying())
        {
            auto Courses = SNew(SHorizontalBox);
            Courses->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,8,0)
                [SNew(STextBlock).Text(ASurveyPawn::FlightText(TEXT("Nav.Course")))];
            for (int32 I=0; I<SurveySystem::LandableBodies; ++I)
            {
                const auto Body=static_cast<ESurveyBody>(I);
                Courses->AddSlot().AutoWidth()
                [
                    NavigationChoice(FText::FromString(SurveyAtmosphere::GetPlanet(I).Name),
                        [this,Body] { return !Pilot->IsStationCourse() && Pilot->CoordinateBody()==Body; },[this,Body] { Pilot->SelectSystemCourse(Body); },true)
                ];
            }
            Form->AddSlot().AutoHeight().Padding(0,0,0,4)[Courses];
            if(Pilot->ArchiveUnlocked()) Form->AddSlot().AutoHeight().Padding(0,0,0,4)
                [NavigationChoice(ASurveyOrbitalStation::Text(TEXT("Nav.Station")),
                    [this]{return Pilot->IsStationCourse();},[this]{Pilot->SelectStationCourse();})];
        }
        Form->AddSlot().AutoHeight()[SNew(SBox).HeightOverride(150)[SAssignNew(List,SScrollBox)]];
        Form->AddSlot().AutoHeight().Padding(0,6)[SAssignNew(Name,SEditableTextBox).HintText(FText::FromString(TEXT("Waypoint name")))];
        auto Row=SNew(SHorizontalBox);
        auto Button=[](const TCHAR* Label,TFunction<FReply()> Fn){return SNew(SButton).Text(FText::FromString(Label)).OnClicked_Lambda(MoveTemp(Fn));};
        Row->AddSlot().AutoWidth()[Button(TEXT("Mark here"),[this]{const bool OK=Pilot->MarkPosition(Name->GetText().ToString(),Pilot->GetActorLocation(),TEXT(""));Set(OK,TEXT("Marked"),TEXT("Enter a name"));return FReply::Handled();})];
        Row->AddSlot().AutoWidth()
        [
            SNew(SButton).Text(FText::FromString(TEXT("Rename selected")))
            .IsEnabled_Lambda([this] { return Pilot->CanRenameSelection(Name->GetText().ToString()); })
            .OnClicked_Lambda([this] { Set(Pilot->RenameSelected(Name->GetText().ToString()),TEXT("Renamed"),TEXT("Select a journal entry and enter a name")); return FReply::Handled(); })
        ];
        if (Pilot->IsFlying())
            Row->AddSlot().AutoWidth()
            [
                SNew(SButton).Text(ASurveyPawn::PlanetText(TEXT("Nav.FlyToMark")))
                .IsEnabled_Lambda([this] { return Pilot->CanPlotSelectedMark(); })
                .OnClicked_Lambda([this] { Pilot->PlotSelectedMark(); return FReply::Handled(); })
            ];
        Form->AddSlot().AutoHeight()[Row];
        Form->AddSlot().AutoHeight().Padding(0,5,0,0)
        [
            SNew(STextBlock).Text_Lambda([this]
            {
                FFormatNamedArguments Values;
                Values.Add(TEXT("body"),FText::FromString(SurveyAtmosphere::GetPlanet(uint8(Pilot->CoordinateBody())).Name));
                return FText::Format(ASurveyPawn::PlanetText(TEXT("Nav.CoordinatesOn")),Values);
            })
        ];
        auto Coords=SNew(SHorizontalBox);
        Coords->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,4,0)[SNew(STextBlock).Text(FText::FromString(TEXT("Latitude")))];
        Coords->AddSlot().FillWidth(1)[SAssignNew(Lat,SEditableTextBox).HintText(FText::FromString(TEXT("-90 to 90")))];
        Coords->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(6,0,4,0)[SNew(STextBlock).Text(FText::FromString(TEXT("Longitude")))];
        Coords->AddSlot().FillWidth(1)[SAssignNew(Lon,SEditableTextBox).HintText(FText::FromString(TEXT("-180 to 180")))];
        Coords->AddSlot().AutoWidth()[Button(TEXT("Plot"),[this]{
            const bool Recorded=Pilot->EnterCoordinates(Name->GetText().ToString(),Lat->GetText().ToString(),Lon->GetText().ToString());
            Set(Recorded,Pilot->IsFlying()?TEXT("Course plotted"):TEXT("Marked"),TEXT("Enter valid decimal degrees"));return FReply::Handled();})];
        Form->AddSlot().AutoHeight().Padding(0,6)[Coords];
        Form->AddSlot().AutoHeight()[SAssignNew(Status,STextBlock)];
        Form->AddSlot().AutoHeight().Padding(0,5)[Button(TEXT("Return to view   [Esc]"),[this]{Pilot->CloseNavigation();return FReply::Handled();})];
        Form->AddSlot().AutoHeight()[Button(TEXT("Save and quit"),[this]{
            if(!Pilot->SaveAndQuit()) Status->SetText(FText::FromString(TEXT("Could not save. Game is still open.")));
            return FReply::Handled();})];
        ChildSlot
        [
            SNew(SScaleBox).Stretch(EStretch::ScaleToFit)
            [
                SNew(SBox).WidthOverride(960).HeightOverride(540).HAlign(HAlign_Center).VAlign(VAlign_Center)
                [
                    SNew(SBox).WidthOverride(480)
                    [
                        SNew(SBorder).BorderBackgroundColor(FLinearColor(.035,.065,.09,.99)).Padding(18)[Form]
                    ]
                ]
            ]
        ];
        Refresh();
    }
    bool SupportsKeyboardFocus() const override{return true;}
    FReply OnPreviewKeyDown(const FGeometry& G,const FKeyEvent& E) override{
        if(E.GetKey()==EKeys::Escape){Pilot->CloseNavigation();return FReply::Handled();}
        return SCompoundWidget::OnPreviewKeyDown(G,E);
    }
private:
    void Set(bool OK,const TCHAR* A,const TCHAR* B){Status->SetText(FText::FromString(OK?A:B));if(OK) Refresh();}
    void Refresh()
    {
        List->ClearChildren();
        auto Add=[this](int I){
            FString Label=Pilot->TargetLabel(I);
            if(I>=20){
                const auto& Fix=Pilot->Marks[I-20].Fix;
                if (Fix.Body == ESurveyBody::DeepSpace)
                {
                    const FVector Km = Fix.SpacePositionM * .001;
                    Label+=FString::Printf(TEXT("   X %.2f  Y %.2f  Z %.2f km"),Km.X,Km.Y,Km.Z);
                }
                else
                {
                    if (Pilot->IsFlying() || Pilot->ReferenceBody()!=ESurveyBody::Meridian || Fix.Body!=ESurveyBody::Meridian)
                        Label+=FString(TEXT("   "))+SurveyAtmosphere::GetPlanet(uint8(Fix.Body)).Name;
                    const auto N=Fix.Direction;
                    Label+=FString::Printf(TEXT("   %.5f, %.5f"),FMath::RadiansToDegrees(FMath::Asin(N.Z)),FMath::RadiansToDegrees(FMath::Atan2(N.Y,N.X)));
                }
            }
            List->AddSlot()[NavigationChoice(FText::FromString(Label),
                [this,I] { return Pilot->Destination==I && !Pilot->IsLocatingShip(); },[this,I] {
                    Pilot->SelectLocalDestination(I);
                    if(I>=20) Name->SetText(FText::FromString(Pilot->Marks[I-20].Name));
                })];
        };
        const bool bMeridianDestinations=Pilot->IsFlying() || Pilot->ReferenceBody()==ESurveyBody::Meridian;
        if(bMeridianDestinations) { Add(0); Add(1); }
        if(!Pilot->IsFlying() && !Pilot->IsOnExpress())
            List->AddSlot()
            [
                NavigationChoice(ASurveyPawn::FlightText(TEXT("Target.ParkedShip")),
                    [this] { return Pilot->IsLocatingShip(); },[this] { Pilot->LocateShip(); })
            ];
        for(int I=Pilot->Marks.Num()-1;I>=0;--I)Add(20+I);
        if(bMeridianDestinations) for(int I=2;I<20;++I)Add(I);
    }
    TWeakObjectPtr<ASurveyPawn> Pilot;
    TSharedPtr<SScrollBox> List;
    TSharedPtr<SEditableTextBox> Name,Lat,Lon;
    TSharedPtr<STextBlock> Status;
};
}
void ASurveyPawn::OpenNavigation()
{
    auto* PC=Cast<APlayerController>(GetController());
    auto* V=GetWorld()->GetGameViewport();
    if(!PC || !V || NavigationPanel.IsValid())return;
    NavigationPanel=SNew(SNavigationBook).Pilot(this);
    V->AddViewportWidgetContent(NavigationPanel.ToSharedRef(),20);
    FInputModeUIOnly Mode;Mode.SetWidgetToFocus(NavigationPanel);PC->SetInputMode(Mode);PC->bShowMouseCursor=true;
}
void ASurveyPawn::CloseNavigation()
{
    if(!NavigationPanel.IsValid())return;
    if(auto* V=GetWorld()->GetGameViewport())V->RemoveViewportWidgetContent(NavigationPanel.ToSharedRef());
    NavigationPanel.Reset();
    if(auto* PC=Cast<APlayerController>(GetController())){PC->SetInputMode(FInputModeGameOnly());PC->bShowMouseCursor=false;}
}
