#include "Logistics/ActiveJobPlanning.h"
#include "Dom/JsonObject.h"
#include "SurveyMode.h"
#include "SurveyFreight.h"
#include "SurveyOrbitalStation.h"
#include "SurveyPort.h"
#include "SurveyTerrain.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Engine/GameViewportClient.h"
#include "GameFramework/PlayerController.h"
#include "Framework/Application/SlateApplication.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SComboBox.h"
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
        const bool Aboard=Pilot->IsFlying() || Pilot->InCabin();
        const FVector2D Shadow=Aboard?FVector2D(1,1):FVector2D::ZeroVector;
        auto Form=SNew(SVerticalBox);
        auto Text=[&](const TCHAR* S){Form->AddSlot().AutoHeight().Padding(0,3)[SNew(STextBlock).ShadowOffset(Shadow).Text(FText::FromString(S))];};
        Text(TEXT("FLIGHT NAVIGATION"));
        Form->AddSlot().AutoHeight().Padding(0,4)[SNew(STextBlock).ShadowOffset(Shadow).ColorAndOpacity(FLinearColor(.42,.88,1)).Text_Lambda([this]{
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
        Form->AddSlot().AutoHeight()[SAssignNew(Status,STextBlock).ShadowOffset(Shadow)];
        Form->AddSlot().AutoHeight().Padding(0,5)[Button(TEXT("Return to view   [Esc]"),[this]{Pilot->CloseNavigation();return FReply::Handled();})];
        Form->AddSlot().AutoHeight()[Button(TEXT("Save and quit"),[this]{
            if(!Pilot->SaveAndQuit()) Status->SetText(FText::FromString(TEXT("Could not save. Game is still open.")));
            return FReply::Handled();})];
        auto FreightForm=SNew(SVerticalBox);
        FreightForm->AddSlot().AutoHeight()[SAssignNew(FreightTitle,STextBlock).ShadowOffset(Shadow).ColorAndOpacity(FLinearColor(.98,.68,.37))];
        FreightForm->AddSlot().AutoHeight().Padding(0,6)[SAssignNew(Search,SEditableTextBox)
            .HintText(FText::FromString(TEXT("Find station by name or code")))
            .OnTextChanged_Lambda([this](const FText&){RefreshFreight();})];
        FreightForm->AddSlot().AutoHeight()[SNew(SBox).HeightOverride(230)[SAssignNew(FreightList,SScrollBox)]];
        FreightForm->AddSlot().AutoHeight().Padding(0,6)[Button(TEXT("Regional freight stations"),[this]{
            Region=INDEX_NONE;Pilot->FreightContext=INDEX_NONE;Search->SetText(FText::GetEmpty());RefreshFreight();return FReply::Handled();})];
        if (Pilot->Freight && Pilot->Freight->Sites().IsValidIndex(Pilot->FreightContext))
            TerminalCode = Pilot->Freight->Sites()[Pilot->FreightContext].Code;
        if (Pilot->Contracts().Get().Schema != 0)
        {
            for (const TCHAR* Label : {TEXT("Reward"), TEXT("Estimated profit"), TEXT("Profit per minute"), TEXT("Distance"),
                TEXT("Duration"), TEXT("Difficulty"), TEXT("Mass"), TEXT("Volume"), TEXT("Service"), TEXT("Deadline"), TEXT("Destination")})
                SortOptions.Add(MakeShared<FString>(Label));
            FreightForm->AddSlot().AutoHeight().Padding(0,6,0,2)[SAssignNew(LogisticsFilter, SEditableTextBox)
                .HintText(FText::FromString(TEXT("Filter contracts by cargo, service or destination")))
                .OnTextChanged_Lambda([this](const FText&) { RefreshDelivery(); })];
            FreightForm->AddSlot().AutoHeight().Padding(0,2)
            [
                SNew(SComboBox<TSharedPtr<FString>>)
                .OptionsSource(&SortOptions)
                .InitiallySelectedItem(SortOptions[0])
                .OnGenerateWidget_Lambda([](TSharedPtr<FString> Value)
                {
                    return SNew(STextBlock).Text(FText::FromString(*Value));
                })
                .OnSelectionChanged_Lambda([this](TSharedPtr<FString> Choice, ESelectInfo::Type)
                {
                    if (Choice.IsValid()) SortIndex = SortOptions.IndexOfByKey(Choice);
                    RefreshDelivery();
                })
                [
                    SNew(STextBlock).Text_Lambda([this] { return FText::FromString(TEXT("Order: ") + *SortOptions[SortIndex]); })
                ]
            ];
            FreightForm->AddSlot().AutoHeight().Padding(0,2)
            [
                SNew(SBox).MaxDesiredHeight(270)
                [
                    SNew(SScrollBox)
                    + SScrollBox::Slot()[SAssignNew(DeliveryForm, SVerticalBox)]
                ]
            ];
            RefreshDelivery();
        }
        auto Columns=SNew(SHorizontalBox);
        Columns->AddSlot().FillWidth(.9).Padding(0,0,16,0)[Form];
        Columns->AddSlot().FillWidth(1.1)[FreightForm];
        static const FSlateRoundedBoxBrush CockpitFrame(FLinearColor::Transparent,0.f,FLinearColor(.60f,.96f,1.f,.65f),1.f);
        ChildSlot.HAlign(HAlign_Center).VAlign(VAlign_Center)[SNew(SBox).WidthOverride(940)[SNew(SBorder)
            .BorderImage(Aboard?&CockpitFrame:FCoreStyle::Get().GetBrush("Border"))
            .BorderBackgroundColor(Aboard?FLinearColor::White:FLinearColor(.035,.065,.09,.99)).Padding(18)[Columns]]];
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
    FString SelectedContract;
    int32 SortIndex = 0;
    TArray<TSharedPtr<FString>> SortOptions;
    TSharedPtr<SEditableTextBox> LogisticsFilter;
    TSharedPtr<SVerticalBox> DeliveryForm;
    TArray<int> ListedSignals;
    TSharedPtr<SScrollBox> FreightList;
    TSharedPtr<STextBlock> FreightTitle;
    TSharedPtr<SEditableTextBox> Search;
    void RefreshDelivery()
    {
        if (!Pilot.IsValid() || !DeliveryForm) return;
        DeliveryForm->ClearChildren();
        const auto& Runtime = Pilot->Contracts();
        const auto& State = Runtime.Get();
        using Stage = EContractStage;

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
        auto SiteName = [this](const FString& Code)
        {
            if (!Pilot->Freight) return Code;
            const int32 Index = Pilot->Freight->ByCode(Code);
            return Index == INDEX_NONE ? Code : Pilot->Freight->Sites()[Index].Name;
        };

        TArray<const FContractInstance*> Visible;
        const FString Query = LogisticsFilter->GetText().ToString();
        for (const auto& Job : State.Contracts)
        {
            const auto& T = Job.Terms;
            if (Job.Stage() == Stage::Expired || (Job.OfferedUntil != 0. && Job.Stage() == Stage::Available &&
                Job.OfferedUntil <= State.WorldSeconds)) continue;
            const bool Local = !TerminalCode.IsEmpty() && (TerminalCode == T.Origin || TerminalCode == T.Destination);
            if (Job.Stage() == Stage::Available && (!Local || TerminalCode != T.Origin)) continue;
            if (!Query.IsEmpty() && !(T.Id + T.Title + T.CargoName + T.Service + T.Destination + SiteName(T.Destination)).Contains(Query))
                continue;
            Visible.Add(&Job);
        }
        Visible.StableSort([this](const FContractInstance& A, const FContractInstance& B)
        {
            const auto& X = A.Terms;
            const auto& Y = B.Terms;
            switch (SortIndex)
            {
                case 1: return (X.Reward - X.ReferenceCost) > (Y.Reward - Y.ReferenceCost);
                case 2: return (X.Reward - X.ReferenceCost) / X.ReferenceMinutes > (Y.Reward - Y.ReferenceCost) / Y.ReferenceMinutes;
                case 3: return X.PhysicalKm < Y.PhysicalKm;
                case 4: return X.ReferenceMinutes < Y.ReferenceMinutes;
                case 5: return X.Difficulty < Y.Difficulty;
                case 6: return X.MassKg < Y.MassKg;
                case 7: return X.VolumeM3 < Y.VolumeM3;
                case 8: return X.Service < Y.Service;
                case 9: return A.AcceptedAt + X.AllowedSeconds < B.AcceptedAt + Y.AllowedSeconds;
                case 10: return X.Destination < Y.Destination;
                default: return X.Reward > Y.Reward;
            }
        });

        const auto* Options = StaticEnum<EContractStage>();
        const FContractInstance* Selected = nullptr;
        for (const auto* Job : Visible)
            if (Job->Terms.Id == SelectedContract) Selected = Job;
        if (!Selected)
        {
            // Prefer a local handover, then the tracked job, then the registered
            // introductory offer, then the user's market sort.
            for (const auto* Job : Visible)
                if (Job->Active() && (Job->Terms.Origin == TerminalCode || Job->Terms.Destination == TerminalCode))
                { Selected = Job; break; }
            if (!Selected)
                for (const auto* Job : Visible)
                    if (Job->Terms.Id == State.Tracked || (Job->Stage() == Stage::Available && Job->OfferedUntil == 0.))
                    { Selected = Job; break; }
            if (!Selected && !Visible.IsEmpty()) Selected = Visible[0];
        }
        Line(FString::Printf(TEXT("Balance %.2f CR  |  %s  |  Deliveries %d  |  Reputation %d"),
            State.Balance / 100., *Runtime.ProgressTitle(), State.Deliveries, State.Reputation));
        Line(FString::Printf(TEXT("Hold %.1f / %.0f kg  |  %.3f / %.2f m3"),
            Runtime.LoadedKg(), Runtime.CapacityKg(), Runtime.LoadedM3(), Runtime.CapacityM3()));
        if (Selected)
        {
            const auto& Job = *Selected;
            const auto& T = Job.Terms;
            SelectedContract = T.Id;
            const bool AtOrigin = TerminalCode == T.Origin;
            const bool AtDestination = TerminalCode == T.Destination;
            const FString OriginHolder = T.Origin + TEXT("/PICKUP/01");
            const FString DestinationHolder = T.Destination + TEXT("/DELIVERY/01");
            TArray<FString> Waiting;
            TArray<FString> Loaded;
            int32 DeliveredUnits = 0;
            for (const auto& Cargo : Job.Cargo)
            {
                if (Cargo.Holder == OriginHolder) Waiting.Add(Cargo.Id);
                else if (Cargo.Holder == Runtime.VesselId()) Loaded.Add(Cargo.Id);
                else if (Cargo.Holder == DestinationHolder) DeliveredUnits += Cargo.Units;
            }
            Line(T.Title + TEXT("  /  ") + T.Id + TEXT("  /  ") + Options->GetNameStringByValue(static_cast<int64>(Job.Stage())));
            Line(SiteName(T.Origin) + TEXT(" -> ") + SiteName(T.Destination));
            Line(FString::Printf(TEXT("%s x%d  |  %.1f kg  |  %.3f m3  |  %s D%d"), *T.CargoName, T.Units,
                T.MassKg, T.VolumeM3, *T.Service, T.Difficulty));
            Line(FString::Printf(TEXT("%.1f km  |  Ref. %.1f min  |  Reward %.2f CR  |  Est. cost %.2f CR  |  Est. net %.2f CR"),
                T.PhysicalKm, T.ReferenceMinutes, T.Reward / 100., T.ReferenceCost / 100., (T.Reward - T.ReferenceCost) / 100.));
            if (!T.MarketReason.IsEmpty()) Line(T.MarketReason);
            if (T.DifficultyFactors.Num() == 5)
                Line(FString::Printf(TEXT("Difficulty %.0f/100 | Operations %.0f | Time %.0f | Financial %.0f | Planning %.0f | Handling %.0f"),
                    T.DifficultyScore, 100. * T.DifficultyFactors[0], 100. * T.DifficultyFactors[1], 100. * T.DifficultyFactors[2],
                    100. * T.DifficultyFactors[3], 100. * T.DifficultyFactors[4]));
            Line(FString::Printf(TEXT("Operating estimate %.2f CR | Pickup %.2f CR | %.2f CR/min"),
                (T.ReferenceCost - T.Handling - T.InsurancePremium - T.MassCost) / 100.,
                (T.Handling + T.InsurancePremium + T.MassCost) / 100.,
                (T.Reward - T.ReferenceCost) / (100. * T.ReferenceMinutes)));
            if (Job.Active())
            {
                if (const auto JobStatus = Runtime.GetJob(T.Id, TerminalCode))
                {
                    Line(TEXT("Active job  /  ") + JobStatus->GetStringField(TEXT("lifecycle")));
                    const TSharedPtr<FJsonObject>* Next = nullptr;
                    if (JobStatus->TryGetObjectField(TEXT("nextAction"), Next) && Next && Next->IsValid())
                    {
                        const FString Target = (*Next)->GetStringField(TEXT("targetNode"));
                        Line(TEXT("Next: ") + (*Next)->GetStringField(TEXT("type")) +
                            (Target.IsEmpty() ? FString() : TEXT("  /  ") + SiteName(Target)));
                    }
                }
                DeliveryForm->AddSlot().AutoHeight().Padding(0,2)[SNew(STextBlock).Text_Lambda([this, Id = T.Id]
                {
                    if (!Pilot.IsValid()) return FText::GetEmpty();
                    const auto& Contracts = Pilot->Contracts();
                    const auto* Current = Contracts.Find(Id);
                    if (!Current) return FText::GetEmpty();
                    const double Elapsed = Contracts.Get().WorldSeconds - Current->AcceptedAt;
                    const double Window = Current->Terms.EarliestSeconds - Elapsed;
                    const double Remaining = Current->Terms.AllowedSeconds - Elapsed;
                    return FText::FromString(Window > 0.
                        ? FString::Printf(TEXT("Delivery window opens in %.0f s"), Window)
                        : FString::Printf(TEXT("%.0f s %s"), FMath::Abs(Remaining), Remaining >= 0. ? TEXT("remaining") : TEXT("late")));
                })];
                Line(FString::Printf(TEXT("At origin %d  |  Aboard %d packages  |  Delivered %d units"),
                    Waiting.Num(), Loaded.Num(), DeliveredUnits));
                for (const auto& Package : Job.Cargo)
                    Line(FString::Printf(TEXT("%s  |  %d units · %.1f kg · %.3f m3  |  %s  |  Condition %.0f%%"),
                        *Package.Id, Package.Units, T.MassKg * Package.Units / T.Units, T.VolumeM3 * Package.Units / T.Units,
                        *Package.Holder, Package.Condition * 100.));
                if (!T.RequiredEquipment.IsEmpty()) Line(TEXT("Equipment: ") + FString::Join(T.RequiredEquipment, TEXT(", ")));
                if (!T.RequiredLicenses.IsEmpty()) Line(TEXT("Licenses: ") + FString::Join(T.RequiredLicenses, TEXT(", ")));
            }

            auto Request = [&, Id = T.Id](const FString& Label, EFreightAction Op, TArray<FString> Ids = {})
            {
                Action(Label, [this, Id, Op, Ids = MoveTemp(Ids)]
                {
                    FString Message;
                    if (Op == EFreightAction::Track) Pilot->TrackDelivery(Id, Message);
                    else Pilot->ConductDeliveryHandover(Op, Id, Ids, Message);
                    return Message;
                });
            };
            if (Job.Stage() == Stage::Available && AtOrigin)
            {
                const auto Acceptance = Runtime.MakeAcceptanceRequest(T.Id);
                const auto Preview = Runtime.PreviewAcceptance(Acceptance, TerminalCode);
                Line(FString::Printf(TEXT("Acceptance preview  |  Quote v%d  |  Upfront %.2f CR  |  Next: collect at origin"),
                    Acceptance.ExpectedQuoteVersion, Preview.upfrontCents / 100.));
                const auto ShowReasons = [&](const TCHAR* Name, const std::vector<FreightAcceptance::Reason>& Reasons)
                {
                    for (const auto Reason : Reasons)
                        Line(FString(Name) + UTF8_TO_TCHAR(FreightAcceptance::ReasonCode(Reason)));
                };
                ShowReasons(TEXT("Blocked: "), Preview.blocking);
                ShowReasons(TEXT("Warning: "), Preview.warnings);
                ShowReasons(TEXT("Unknown: "), Preview.unknown);
                if (Preview.CanAccept() && State.Contracts.ContainsByPredicate([](const auto& Item) { return Item.Active(); }))
                {
                    const auto Insertion = Runtime.EvaluateJobInsertion(TerminalCode, T.Id);
                    Line(Insertion.found ? TEXT("Fits an estimated operational plan.") :
                        TEXT("No feasible insertion found. Review capacity, timing, and route before accepting."));
                    if (Insertion.comparable)
                        Line(FString::Printf(TEXT("Estimated change: %+.1f km | %+.1f min | %+.2f CR"),
                            Insertion.additionalDistanceKm, Insertion.additionalSeconds / 60., Insertion.additionalCostCents / 100.));
                }
                if (Preview.CanAccept())
                    Action(TEXT("Accept ") + T.Title, [this, Acceptance]
                    {
                        FString Message;
                        Pilot->ConductFreightAcceptance(Acceptance, Message);
                        return Message;
                    });
            }
            if (Job.Active())
            {
                if (AtOrigin && Job.Stage() != Stage::Returning && !Waiting.IsEmpty())
                {
                    Line(FString::Printf(TEXT("Pickup fees %.2f CR  |  Service radius %.1f km"),
                        (T.Handling + T.InsurancePremium + T.MassCost) / 100., Runtime.Radius()));
                    Request(TEXT("Collect ") + T.CargoName, EFreightAction::Collect, Waiting);
                    if (Waiting.Num() > 1) Request(TEXT("Collect next package"), EFreightAction::Collect, {Waiting[0]});
                }
                if (AtDestination && Job.Stage() == Stage::InTransit && !Loaded.IsEmpty())
                {
                    Request(Waiting.IsEmpty() ? TEXT("Deliver and settle") : TEXT("Deliver loaded packages"), EFreightAction::Deliver, Loaded);
                    if (Job.PartialDelivery && Loaded.Num() > 1)
                        Request(TEXT("Deliver next package"), EFreightAction::Deliver, {Loaded[0]});
                }
                if (AtOrigin && Job.Stage() == Stage::Returning && !Loaded.IsEmpty())
                    Request(TEXT("Return cargo"), EFreightAction::Return, Loaded);
                if (AtOrigin && Job.Stage() != Stage::Returning)
                    Request(TEXT("Cancel contract"), EFreightAction::Cancel);
                Request(TEXT("Track contract"), EFreightAction::Track);
                const int32 Priority = State.Jobs.Priorities.FindRef(T.Id) > 0 ? 0 : 2;
                Action(Priority ? TEXT("Mark high priority") : TEXT("Reset priority"), [this, Id = T.Id, Priority]
                {
                    FString Message;
                    Pilot->PrioritizeFreightJob(Id, Priority, Message);
                    return Message;
                });
            }
            if (Job.Stage() == Stage::Settled || Job.Stage() == Stage::Failed)
            {
                const int64 Net = T.Reward - Job.AllocatedCost - Job.LateDeduction - Job.DamageDeduction -
                    T.Handling - T.InsurancePremium - T.MassCost;
                Line(FString::Printf(TEXT("Actual travel %.2f CR  |  Delay %.2f CR  |  Liability %.2f CR  |  Net %+.2f CR"),
                    Job.AllocatedCost / 100., Job.LateDeduction / 100., Job.DamageDeduction / 100., Net / 100.));
                int64 Unallocated = 0;
                for (const auto& Trip : State.Trips)
                    if (Trip.DirectDebit && Trip.Departure >= Job.AcceptedAt && Trip.Arrival <= Job.ClosedAt) Unallocated += Trip.UnallocatedCost;
                Line(FString::Printf(TEXT("Direct handling/load %.2f CR  |  Insurance %.2f CR  |  Unallocated legs during this order %.2f CR"),
                    (T.Handling + T.MassCost) / 100., T.InsurancePremium / 100., Unallocated / 100.));
                if (Job.WalletObserved)
                    Line(FString::Printf(TEXT("Wallet change during this order %+.2f CR (includes other activity)"),
                        (Job.ClosingWallet - Job.OpeningWallet) / 100.));
                Action(TEXT("Export delivery telemetry"), [this, Id = T.Id]
                {
                    return Pilot->Contracts().ExportTelemetry(Id).IsEmpty()
                        ? FString(TEXT("Telemetry export failed.")) : FString(TEXT("Telemetry saved under Saved/Logistics."));
                });
            }
        }
        if (!DeliveryStatus.IsEmpty()) Line(DeliveryStatus);
        for (const auto* Job : Visible)
        {
            const auto& T = Job->Terms;
            if (T.Id == SelectedContract) continue;
            Action(T.Title + TEXT("  /  ") + SiteName(T.Destination) + TEXT("  /  ") +
                Options->GetNameStringByValue(static_cast<int64>(Job->Stage())), [this, Id = T.Id]
            {
                SelectedContract = Id;
                return FString();
            });
        }
        if (!State.Ledger.IsEmpty())
        {
            Line(TEXT("Recent transactions"));
            for (int32 I = State.Ledger.Num() - 1; I >= FMath::Max(0, State.Ledger.Num() - 8); --I)
            {
                const auto& Entry = State.Ledger[I];
                Line(FString::Printf(TEXT("%s  |  %+.2f CR  |  %.2f CR"), *Entry.Key, Entry.Amount / 100., Entry.BalanceAfter / 100.));
            }
        }
        const auto* Terminal = Runtime.Nodes().Find(TerminalCode);
        if (Terminal && Terminal->Type == EFreightScale::Hub)
            for (const FString& Upgrade : Runtime.OfferedUpgrades())
                Action(FString::Printf(TEXT("Install %s  |  %.2f CR"), *Upgrade, Runtime.UpgradePrice(Upgrade) / 100.),
                    [this, Upgrade]
                {
                    FString Message;
                    Pilot->BuyFreightUpgrade(Upgrade, Message);
                    return Message;
                });
        if (Terminal)
        {
            Action(TEXT("Export market snapshot"), [this]
            {
                return Pilot->Contracts().ExportMarketSnapshot(TerminalCode).IsEmpty()
                    ? FString(TEXT("Market snapshot export failed."))
                    : FString(TEXT("Market snapshot saved to Saved/Logistics/market.json."));
            });
            Action(TEXT("Export logistics network"), [this]
            {
                return Pilot->Contracts().ExportNetwork().IsEmpty() ? FString(TEXT("Network export failed."))
                    : FString(TEXT("Network saved to Saved/Logistics/network.json."));
            });
            Action(TEXT("Export active jobs snapshot"), [this]
            {
                return Pilot->Contracts().ExportActiveJobs(TerminalCode).IsEmpty()
                    ? FString(TEXT("Active jobs export failed.")) : FString(TEXT("Active jobs saved to Saved/Logistics/active-jobs.json."));
            });
            if (State.Contracts.ContainsByPredicate([](const auto& Item) { return Item.Active(); }))
            {
                const auto Snapshot = Runtime.GetActiveJobsSnapshot(TerminalCode);
                const auto Plan = Snapshot->GetObjectField(TEXT("plan"));
                Line(Plan->GetBoolField(TEXT("saved")) ? TEXT("Saved operational plan") : TEXT("Suggested operational plan"));
                if (!Plan->GetBoolField(TEXT("feasible")) || !Plan->GetBoolField(TEXT("complete")))
                    Line(TEXT("The current plan needs review."));
                const auto& PlannedStops = Plan->GetArrayField(TEXT("stops"));
                const int32 PlanRevision = State.Jobs.Plan.Revision;
                for (int32 I = 0; I < PlannedStops.Num(); ++I)
                {
                    const auto Stop = PlannedStops[I]->AsObject();
                    Line(FString::Printf(TEXT("%s %d  /  %s  /  %s  /  %.0f kg after"),
                        *Stop->GetStringField(TEXT("kind")), static_cast<int32>(Stop->GetNumberField(TEXT("units"))),
                        *Stop->GetStringField(TEXT("jobId")), *SiteName(Stop->GetStringField(TEXT("node"))),
                        Stop->GetNumberField(TEXT("kgAfter"))));
                    if (I > 0 && Plan->GetBoolField(TEXT("saved")))
                        Action(FString::Printf(TEXT("Move stop %d earlier"), I + 1), [this, I, PlanRevision]
                        {
                            FString Message;
                            Pilot->MoveFreightPlanStop(I, I - 1, PlanRevision, Message);
                            return Message;
                        });
                }
                Action(TEXT("Save suggested operational plan"), [this]
                {
                    FString Message;
                    Pilot->SaveSuggestedFreightPlan(Message);
                    return Message;
                });
            }
        }
        Action(TEXT("Save checkpoint"), [this]
        {
            return Pilot->WriteCheckpoint() ? FString(TEXT("Checkpoint saved.")) : FString(TEXT("Checkpoint could not be saved."));
        });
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
