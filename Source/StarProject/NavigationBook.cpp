#include "SurveyMode.h"
#include "SurveyFreight.h"
#include "SurveyOrbitalStation.h"
#include "SurveyPort.h"
#include "SurveyTerrain.h"
#include "Engine/GameViewportClient.h"
#include "GameFramework/PlayerController.h"
#include "Framework/Application/SlateApplication.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
class SNavigationBook : public SCompoundWidget
{
public:
    SLATE_BEGIN_ARGS(SNavigationBook){} SLATE_ARGUMENT(ASurveyPawn*,Pilot) SLATE_END_ARGS()
    void Construct(const FArguments& Args)
    {
        Pilot=Args._Pilot;
        auto Form=SNew(SVerticalBox);
        auto Text=[&](const TCHAR* S){Form->AddSlot().AutoHeight().Padding(0,3)[SNew(STextBlock).Text(FText::FromString(S))];};
        Text(TEXT("FLIGHT NAVIGATION"));
        Form->AddSlot().AutoHeight().Padding(0,4)[SNew(STextBlock).ColorAndOpacity(FLinearColor(.42,.88,1)).Text_Lambda([this]{
            return FText::FromString(TEXT("Active   ")+Pilot->TargetLabel(Pilot->VisibleDestination()));})];
        Form->AddSlot().AutoHeight()[SNew(SBox).HeightOverride(150)[SAssignNew(List,SScrollBox)]];
        Form->AddSlot().AutoHeight().Padding(0,6)[SAssignNew(Name,SEditableTextBox).HintText(FText::FromString(TEXT("Waypoint name")))];
        auto Row=SNew(SHorizontalBox);
        auto Button=[](const TCHAR* Label,TFunction<FReply()> Fn){return SNew(SButton).Text(FText::FromString(Label)).OnClicked_Lambda(MoveTemp(Fn));};
        Row->AddSlot().AutoWidth()[Button(TEXT("Mark here"),[this]{const bool OK=Pilot->MarkPosition(Name->GetText().ToString(),Pilot->GetActorLocation(),TEXT(""));Set(OK,TEXT("Marked"),TEXT("Enter a name"));return FReply::Handled();})];
        Row->AddSlot().AutoWidth()[Button(TEXT("Rename selected"),[this]{Set(Pilot->RenameSelected(Name->GetText().ToString()),TEXT("Renamed"),TEXT("Select a journal entry and enter a name"));return FReply::Handled();})];
        Form->AddSlot().AutoHeight()[Row];
        auto Coords=SNew(SHorizontalBox);
        Coords->AddSlot().FillWidth(1)[SAssignNew(Lat,SEditableTextBox).HintText(FText::FromString(TEXT("Latitude -90 to 90")))];
        Coords->AddSlot().FillWidth(1)[SAssignNew(Lon,SEditableTextBox).HintText(FText::FromString(TEXT("Longitude -180 to 180")))];
        Coords->AddSlot().AutoWidth()[Button(TEXT("Plot"),[this]{
            Set(Pilot->EnterCoordinates(Name->GetText().ToString(),Lat->GetText().ToString(),Lon->GetText().ToString()),TEXT("Course plotted"),TEXT("Enter valid decimal degrees"));return FReply::Handled();})];
        Form->AddSlot().AutoHeight().Padding(0,6)[Coords];
        Form->AddSlot().AutoHeight()[SAssignNew(Status,STextBlock)];
        Form->AddSlot().AutoHeight().Padding(0,5)[Button(TEXT("Return to view   [Esc]"),[this]{Pilot->CloseNavigation();return FReply::Handled();})];
        Form->AddSlot().AutoHeight()[Button(TEXT("Save and quit"),[this]{
            if(!Pilot->SaveAndQuit()) Status->SetText(FText::FromString(TEXT("Could not save. Game is still open.")));
            return FReply::Handled();})];
        auto FreightForm=SNew(SVerticalBox);
        FreightForm->AddSlot().AutoHeight()[SAssignNew(FreightTitle,STextBlock).ColorAndOpacity(FLinearColor(.98,.68,.37))];
        FreightForm->AddSlot().AutoHeight().Padding(0,6)[SAssignNew(Search,SEditableTextBox)
            .HintText(FText::FromString(TEXT("Find station by name or code")))
            .OnTextChanged_Lambda([this](const FText&){RefreshFreight();})];
        FreightForm->AddSlot().AutoHeight()[SNew(SBox).HeightOverride(230)[SAssignNew(FreightList,SScrollBox)]];
        FreightForm->AddSlot().AutoHeight().Padding(0,6)[Button(TEXT("Regional freight stations"),[this]{
            Region=INDEX_NONE;Pilot->FreightContext=INDEX_NONE;Search->SetText(FText::GetEmpty());RefreshFreight();return FReply::Handled();})];
        if (Pilot->Freight && Pilot->Freight->Sites().IsValidIndex(Pilot->FreightContext))
        {
            const auto& Job = Pilot->AsterDelivery().Get();
            TerminalCode = Pilot->Freight->Sites()[Pilot->FreightContext].Code;
            if (TerminalCode == Job.Terms.Origin || TerminalCode == Job.Terms.Destination)
            {
                FreightForm->AddSlot().AutoHeight().Padding(0,8,0,2)
                [
                    SNew(SBox).MaxDesiredHeight(270)
                    [
                        SNew(SScrollBox)
                        + SScrollBox::Slot()[SAssignNew(DeliveryForm, SVerticalBox)]
                    ]
                ];
                RefreshDelivery();
            }
        }
        auto Columns=SNew(SHorizontalBox);
        Columns->AddSlot().FillWidth(.9).Padding(0,0,16,0)[Form];
        Columns->AddSlot().FillWidth(1.1)[FreightForm];
        ChildSlot.HAlign(HAlign_Center).VAlign(VAlign_Center)[SNew(SBox).WidthOverride(940)[SNew(SBorder)
            .BorderBackgroundColor(FLinearColor(.035,.065,.09,.99)).Padding(18)[Columns]]];
        if(Pilot->Freight && Pilot->Freight->Sites().IsValidIndex(Pilot->FreightContext))
            Region=Pilot->Freight->Sites()[Pilot->FreightContext].Region;
        RefreshFreight();
        Refresh();
    }
    bool SupportsKeyboardFocus() const override{return true;}
    void Tick(const FGeometry& Geometry,double Time,float Dt) override
    {
        SCompoundWidget::Tick(Geometry,Time,Dt);
        if(!Pilot.IsValid())return;
        TArray<int> Signals;Pilot->NavigationSignals(Signals);
        if(Signals!=ListedSignals){Refresh();RefreshFreight();}
    }
    FReply OnPreviewKeyDown(const FGeometry& G,const FKeyEvent& E) override{
        if(E.GetKey()==EKeys::Escape){Pilot->CloseNavigation();return FReply::Handled();}
        return SCompoundWidget::OnPreviewKeyDown(G,E);
    }
private:
    int Region=INDEX_NONE;
    FString TerminalCode;
    FString DeliveryStatus;
    TSharedPtr<SVerticalBox> DeliveryForm;
    TArray<int> ListedSignals;
    TSharedPtr<SScrollBox> FreightList;
    TSharedPtr<STextBlock> FreightTitle;
    TSharedPtr<SEditableTextBox> Search;
    void RefreshDelivery()
    {
        if (!Pilot.IsValid() || !DeliveryForm) return;
        DeliveryForm->ClearChildren();
        const auto& Delivery = Pilot->AsterDelivery();
        const auto& Job = Delivery.Get();
        const auto& T = Job.Terms;
        if (Job.Schema == 0 || (TerminalCode != T.Origin && TerminalCode != T.Destination)) return;

        auto Line = [this](const FString& Text)
        {
            DeliveryForm->AddSlot().AutoHeight().Padding(0,2)
                [SNew(STextBlock).Text(FText::FromString(Text)).AutoWrapText(true)];
        };
        auto Action = [this](const FString& Label, TFunction<FString()> Operation)
        {
            DeliveryForm->AddSlot().AutoHeight().Padding(0,2)[SNew(SButton).Text(FText::FromString(Label))
                .OnClicked_Lambda([this, Operation = MoveTemp(Operation)]
                {
                    if (Pilot.IsValid())
                    {
                        DeliveryStatus = Operation();
                        RefreshDelivery();
                        Refresh();
                    }
                    return FReply::Handled();
                })];
        };
        Line(T.Id + TEXT("  /  ") + T.Title);
        auto SiteName = [this](const FString& Code)
        {
            const int32 Index = Pilot->Freight->ByCode(Code);
            return Index == INDEX_NONE ? Code : Pilot->Freight->Sites()[Index].Name;
        };
        Line(SiteName(T.Origin) + TEXT(" -> ") + SiteName(T.Destination));
        Line(FString::Printf(TEXT("%s x%d  |  %.1f kg  |  %.3f m3  |  %s  D%d"),
            *T.CargoName, T.Units, T.MassKg, T.VolumeM3, *T.Service, T.Difficulty));
        switch (Job.Stage)
        {
            case EDeliveryStage::Available:
                if (TerminalCode == T.Origin)
                {
                    Line(FString::Printf(TEXT("%.1f km  |  Estimated %.1f min  |  Delivery due %.1f min after acceptance"),
                        T.PhysicalKm, T.ReferenceMinutes, T.AllowedSeconds / 60.));
                    Line(FString::Printf(TEXT("Reward %.2f CR  |  Estimated cost %.2f CR  |  Estimated profit %.2f CR"),
                        T.Reward / 100., T.ReferenceCost / 100., (T.Reward - T.ReferenceCost) / 100.));
                    Action(TEXT("Accept ") + T.Title, [this]
                    {
                        FString Message;
                        Pilot->ConductDeliveryHandover(Message);
                        return Message;
                    });
                }
                else Line(TEXT("Accept the contract and collect cargo at the origin terminal."));
                break;
            case EDeliveryStage::Accepted:
                Line(Delivery.Objective());
                if (TerminalCode == T.Origin)
                {
                    Line(FString::Printf(TEXT("Pickup charges %.2f CR  |  Park within %.1f km"),
                        (T.Handling + T.InsurancePremium + T.MassCost) / 100., Delivery.ServiceRadiusKm()));
                    Line(FString::Printf(TEXT("Vessel hold %.0f kg / %.2f m3"),
                        Delivery.CapacityKg(), Delivery.CapacityM3()));
                    Action(TEXT("Collect ") + T.CargoName, [this]
                    {
                        FString Message;
                        Pilot->ConductDeliveryHandover(Message);
                        return Message;
                    });
                }
                break;
            case EDeliveryStage::InTransit:
                Line(Delivery.Objective());
                Line(TEXT("Cargo loaded in the vessel."));
                if (TerminalCode == T.Destination)
                {
                    Action(TEXT("Deliver and settle"), [this]
                    {
                        FString Message;
                        Pilot->ConductDeliveryHandover(Message);
                        return Message;
                    });
                }
                break;
            case EDeliveryStage::Settled:
                Line(FString::Printf(TEXT("Reward %.2f CR  |  Trip %.2f CR  |  Late deduction %.2f CR"),
                    T.Reward / 100., Job.ActualTripCost / 100., Job.DelayDeduction / 100.));
                Line(FString::Printf(TEXT("Handling %.2f CR  |  %s insurance %.2f CR  |  Load fee %.2f CR"),
                    T.Handling / 100., *T.Insurance, T.InsurancePremium / 100., T.MassCost / 100.));
                Line(FString::Printf(TEXT("Net profit %+.2f CR  |  Deliveries %d  |  Reputation %d"),
                    (Job.Balance - Job.OpeningBalance) / 100., Job.Deliveries, Job.Reputation));
                Action(TEXT("Export delivery telemetry"), [this]
                {
                    const FString Path = Pilot->AsterDelivery().ExportTelemetry();
                    if (Path.IsEmpty()) return FString(TEXT("Telemetry export failed."));
                    return FString(TEXT("Telemetry saved under Saved/Logistics."));
                });
                break;
        }
        Line(FString::Printf(TEXT("Balance %.2f CR"), Job.Balance / 100.));
        if (Job.Stage != EDeliveryStage::Available)
            Action(TEXT("Save checkpoint"), [this]
            {
                return Pilot->WriteCheckpoint() ? FString(TEXT("Checkpoint saved.")) : FString(TEXT("Checkpoint could not be saved."));
            });
        if (!DeliveryStatus.IsEmpty()) Line(DeliveryStatus);
    }

    void RefreshFreight()
    {
        if(!FreightList || !Pilot->Freight)return;
        FreightList->ClearChildren();
        if(!Pilot->MeridianSignals()){FreightTitle->SetText(FText::FromString(TEXT("Regional signals out of range")));return;}
        const auto& Sites=Pilot->Freight->Sites();
        const int Context=Pilot->FreightContext;
        const bool Field=Sites.IsValidIndex(Context) && !Sites[Context].Hub();
        const FString Query=Search->GetText().ToString().TrimStartAndEnd();
        const int Hub=Pilot->Freight->RegionHub(Region);
        FString Title=Sites.IsValidIndex(Hub)?Sites[Hub].Code+TEXT("  /  ")+Sites[Hub].Name:TEXT("REGIONAL FREIGHT");
        if(Field)Title=Sites[Context].Code+TEXT("  /  ")+Sites[Context].Commodity+TEXT("\nConsigned to ")+Title;
        FreightTitle->SetText(FText::FromString(Title));
        for(int I=0;I<Sites.Num();++I){
            const auto& S=Sites[I];
            if(Field && I!=Hub)continue;
            if(Query.IsEmpty()){
                if(Region==INDEX_NONE && !S.Hub())continue;
                if(Region!=INDEX_NONE && S.Region!=Region)continue;
            }else if(!S.Code.Contains(Query) && !S.Name.Contains(Query))continue;
            const FVector P=Pilot->GetActorLocation();
            const FString Label=(Field?TEXT("Return to  "):FString())+S.Code+TEXT("   ")+S.Name+
                FString::Printf(TEXT("\n%s    %.1f km    %03.0f deg"),S.ScaleName(),FreightCatalog::DistanceKm(P,S.Up),FreightCatalog::Bearing(P,S.Up));
            FreightList->AddSlot()[SNew(SButton).Text(FText::FromString(Label)).OnClicked_Lambda([this,I]{
                const auto& Selected=Pilot->Freight->Sites()[I];
                Pilot->SelectFreight(I);
                Region=Selected.Region;
                if(Selected.Hub())Pilot->FreightContext=INDEX_NONE;
                Search->SetText(FText::GetEmpty());Refresh();RefreshFreight();FreightList->ScrollToStart();
                return FReply::Handled();})];
        }
    }
    void Set(bool OK,const TCHAR* A,const TCHAR* B){Status->SetText(FText::FromString(OK?A:B));if(OK) Refresh();}
    void Refresh()
    {
        List->ClearChildren();
        auto Add=[this](int I){
            FString Label=Pilot->TargetLabel(I);
            if(I>=20){
                const auto N=Pilot->Marks[I-20].Fix.Direction;
                Label+=FString::Printf(TEXT("   %.5f, %.5f"),FMath::RadiansToDegrees(FMath::Asin(N.Z)),FMath::RadiansToDegrees(FMath::Atan2(N.Y,N.X)));
            }
            List->AddSlot()[SNew(SButton).Text(FText::FromString(Label)).OnClicked_Lambda([this,I]{Pilot->Destination=I;
                if(I>=20) Name->SetText(FText::FromString(Pilot->Marks[I-20].Name));
                return FReply::Handled();})];
        };
        Pilot->NavigationSignals(ListedSignals);
        for(int Id:ListedSignals)Add(Id);
        if(Pilot->MeridianSignals()){
            Add(0);Add(1);Add(ASurveyOrbitalStation::DatumDestination);Add(ASurveyOrbitalStation::StationDestination);
            for(int I=2;I<=ASurveyPort::HangarCount;++I)Add(I);
        }
        for(int I=Pilot->Marks.Num()-1;I>=0;--I)
            if(Pilot->Marks[I].Source.IsEmpty()||Pilot->MeridianSignals())Add(20+I);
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
    FreightContext=INDEX_NONE;
    if(auto* PC=Cast<APlayerController>(GetController())){PC->SetInputMode(FInputModeGameOnly());PC->bShowMouseCursor=false;}
}
