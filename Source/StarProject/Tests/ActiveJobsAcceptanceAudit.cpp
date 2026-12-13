#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "../Logistics/ActiveJobPlanning.h"
#include "../Logistics/ContractRuntime.h"
#include "../Logistics/LogisticsQuotes.h"
#include "../SurveyJournal.h"
#include "Dom/JsonObject.h"
#include "Kismet/GameplayStatics.h"

namespace
{
const FString Hub = TEXT("RF-01");
const FString Mine = TEXT("R01-D1-S001");
const FString Starter = TEXT("SP-0001");

TArray<FFreightSite> ActiveJobsRoute()
{
    TArray<FFreightSite> Sites;
    auto& Origin = Sites.AddDefaulted_GetRef();
    Origin.Code = Hub;
    Origin.Scale = EFreightScale::Hub;
    Origin.Up = FRotator::ZeroRotator.Vector();
    auto& Destination = Sites.AddDefaulted_GetRef();
    Destination.Code = Mine;
    Destination.Scale = EFreightScale::Small;
    Destination.Up = FRotator(0., 17., 0.).Vector();
    return Sites;
}

int32 ActiveJobCount(const FContractRuntime& Runtime)
{
    const auto Snapshot = Runtime.GetActiveJobsSnapshot(Hub);
    const TArray<TSharedPtr<FJsonValue>>* Rows = nullptr;
    return Snapshot.IsValid() && Snapshot->TryGetArrayField(TEXT("jobs"), Rows) && Rows ? Rows->Num() : INDEX_NONE;
}

bool HasProgress(const FContractRuntime& Runtime, const FString& At, int32 Waiting, int32 Aboard, int32 Delivered, int32 Picked)
{
    const auto Job = Runtime.GetJob(Starter, At);
    const TSharedPtr<FJsonObject>* Progress = nullptr;
    return Job.IsValid() && Job->TryGetObjectField(TEXT("progress"), Progress) && Progress && Progress->IsValid() &&
        (*Progress)->GetIntegerField(TEXT("total")) == Waiting + Aboard + Delivered &&
        (*Progress)->GetIntegerField(TEXT("waiting")) == Waiting &&
        (*Progress)->GetIntegerField(TEXT("aboard")) == Aboard &&
        (*Progress)->GetIntegerField(TEXT("delivered")) == Delivered &&
        (*Progress)->GetIntegerField(TEXT("pickedUp")) == Picked;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FActiveJobsAcceptanceAudit, "StarProject.Logistics.ActiveJobsAcceptanceAudit",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FActiveJobsAcceptanceAudit::RunTest(const FString&)
{
    const auto Sites = ActiveJobsRoute();
    const auto Config = LogisticsQuotes::Load();
    FContractRuntime Runtime;
    if (!TestTrue(TEXT("Initialize the Aster route fixture"), Config.IsValid() && Runtime.Initialize(Sites, Config))) return false;
    const auto* Offer = Runtime.Find(Starter);
    if (!TestNotNull(TEXT("Starter exists as a market offer"), Offer)) return false;
    const int32 Units = Offer->Terms.Units;
    const int64 Reward = Offer->Terms.Reward;
    const FString StockKey = Hub + TEXT("/") + Offer->Terms.CargoId;
    const int32 StartStock = Runtime.Get().Stock.FindRef(StockKey);
    const int64 StartBalance = Runtime.Get().Balance;
    const int32 MarketRevision = Runtime.Get().MarketRegistry.Revision;
    TestEqual(TEXT("An open market offer is not an active job"), ActiveJobCount(Runtime), 0);
    TestEqual(TEXT("Reading jobs does not advance market revision"), Runtime.Get().MarketRegistry.Revision, MarketRevision);

    const auto Request = Runtime.MakeAcceptanceRequest(Starter);
    const auto Accepted = Runtime.SubmitAcceptanceRequest(Request, Hub);
    if (!TestTrue(TEXT("Accept using the existing transaction"), Accepted.Outcome == EFreightAcceptanceOutcome::Accepted)) return false;
    TestEqual(TEXT("One assignment gives one active job"), ActiveJobCount(Runtime), 1);
    TestTrue(TEXT("All reserved packages await pickup"), HasProgress(Runtime, Hub, Units, 0, 0, 0));
    const auto AtHub = Runtime.GetJob(Starter, Hub);
    const TSharedPtr<FJsonObject>* Next = nullptr;
    TestTrue(TEXT("Next action targets the existing Aster pickup point"),
        AtHub.IsValid() && AtHub->TryGetObjectField(TEXT("nextAction"), Next) && Next && Next->IsValid() &&
        (*Next)->GetStringField(TEXT("targetNode")) == Hub &&
        (*Next)->GetStringField(TEXT("targetPoint")) == Hub + TEXT("/PICKUP/01"));
    TestEqual(TEXT("Acceptance reserves stock once"), Runtime.Get().Stock.FindRef(StockKey), StartStock - Units);
    TestEqual(TEXT("Acceptance does not charge before pickup"), Runtime.Get().Balance, StartBalance);
    TestTrue(TEXT("Exact retry replays the assignment"), Runtime.SubmitAcceptanceRequest(Request, Hub).Outcome == EFreightAcceptanceOutcome::Replayed);
    TestEqual(TEXT("Replay does not duplicate the job"), ActiveJobCount(Runtime), 1);

    FString Message;
    const auto Suggested = Runtime.SuggestActiveJobPlan(Hub);
    const auto Evaluation = Runtime.EvaluateActiveJobPlan(Hub, Suggested);
    if (!TestTrue(TEXT("The actual route provider evaluates a feasible pickup and delivery"),
        Evaluation.feasible && Evaluation.complete && Suggested.Actions.Num() >= 2)) return false;
    TestTrue(TEXT("Evaluating a plan leaves actual cargo at the facility"), HasProgress(Runtime, Hub, Units, 0, 0, 0));
    if (!TestTrue(TEXT("Accept the first operational plan revision"), Runtime.UpdateActiveJobPlan(Hub, Suggested, 0, Message)))
        return false;
    TestFalse(TEXT("Reject a stale plan update"), Runtime.UpdateActiveJobPlan(Hub, Suggested, 0, Message));
    const auto* Instance = Runtime.Find(Starter);
    if (!TestTrue(TEXT("Fixture has two or more cargo packages"), Instance && Instance->Cargo.Num() > 1)) return false;
    const FString First = Instance->Cargo[0].Id;
    const int32 FirstUnits = Instance->Cargo[0].Units;
    TArray<FString> Remaining;
    for (int32 I = 1; I < Instance->Cargo.Num(); ++I) Remaining.Add(Instance->Cargo[I].Id);
    if (!TestTrue(TEXT("The real handover path collects one package"), Runtime.Act(EFreightAction::Collect, Starter, Hub, true, {First}, Message))) return false;
    TestTrue(TEXT("Partial pickup updates projection from custody"), HasProgress(Runtime, Hub, Units - FirstUnits, FirstUnits, 0, FirstUnits));
    const int64 SequenceAfterPickup = Runtime.Get().Jobs.NextEventSequence;
    const int32 PlanRevisionAfterPickup = Runtime.Get().Jobs.Plan.Revision;
    const int32 LedgerAfterPickup = Runtime.Get().Ledger.Num();
    TestFalse(TEXT("Duplicate pickup cannot move the same package again"), Runtime.Act(EFreightAction::Collect, Starter, Hub, true, {First}, Message));
    TestEqual(TEXT("Duplicate pickup emits no new job event"), Runtime.Get().Jobs.NextEventSequence, SequenceAfterPickup);
    TestEqual(TEXT("Duplicate pickup posts no ledger row"), Runtime.Get().Ledger.Num(), LedgerAfterPickup);

    auto* Journal = NewObject<USurveyJournal>();
    Journal->FreightEconomy = Runtime.Get();
    TArray<uint8> Bytes;
    if (!TestTrue(TEXT("Serialize freight state with a partially loaded job"), UGameplayStatics::SaveGameToMemory(Journal, Bytes))) return false;
    const auto* Saved = Cast<USurveyJournal>(UGameplayStatics::LoadGameFromMemory(Bytes));
    if (!TestNotNull(TEXT("Deserialize freight job checkpoint"), Saved)) return false;
    FContractRuntime Restored;
    Restored.Restore(Saved->FreightEconomy, {});
    if (!TestTrue(TEXT("Rehydrate vessel and route catalog"), Restored.Initialize(Sites, Config))) return false;
    TestTrue(TEXT("Restore preserves partial cargo"), HasProgress(Restored, Hub, Units - FirstUnits, FirstUnits, 0, FirstUnits));
    TestEqual(TEXT("Restore does not replay job events"), Restored.Get().Jobs.NextEventSequence, SequenceAfterPickup);
    TestEqual(TEXT("Restore keeps the revised plan"), Restored.Get().Jobs.Plan.Revision, PlanRevisionAfterPickup);
    TestEqual(TEXT("Restore does not post money"), Restored.Get().Ledger.Num(), LedgerAfterPickup);
    TestEqual(TEXT("Restore preserves accepted terms"), Restored.Find(Starter)->Terms.Reward, Reward);

    if (!TestTrue(TEXT("Collect the remaining packages"), Restored.Act(EFreightAction::Collect, Starter, Hub, true, Remaining, Message))) return false;
    TestEqual(TEXT("Second pickup reuses the first pickup fee"), Restored.Get().Ledger.Num(), LedgerAfterPickup);
    if (!TestTrue(TEXT("Deliver the first package"), Restored.Act(EFreightAction::Deliver, Starter, Mine, true, {First}, Message))) return false;
    TestTrue(TEXT("Partial delivery leaves the job live"), HasProgress(Restored, Mine, 0, Units - FirstUnits, FirstUnits, Units));
    const int64 SequenceAfterDelivery = Restored.Get().Jobs.NextEventSequence;
    TestFalse(TEXT("Duplicate delivery cannot move the same package again"), Restored.Act(EFreightAction::Deliver, Starter, Mine, true, {First}, Message));
    TestEqual(TEXT("Duplicate delivery emits no new job event"), Restored.Get().Jobs.NextEventSequence, SequenceAfterDelivery);
    if (!TestTrue(TEXT("Deliver the remaining packages"), Restored.Act(EFreightAction::Deliver, Starter, Mine, true, Remaining, Message))) return false;
    TestEqual(TEXT("A settled contract disappears from the active list"), ActiveJobCount(Restored), 0);
    TestTrue(TEXT("Settlement is recorded by the existing freight runtime"), Restored.Find(Starter)->Stage() == EContractStage::Settled &&
        Restored.Get().Ledger.Num() == LedgerAfterPickup + 1 && Restored.Get().Valid());
    if (!TestTrue(TEXT("Prepare a second branch with all cargo aboard"),
        Runtime.Act(EFreightAction::Collect, Starter, Hub, true, Remaining, Message))) return false;
    if (!TestTrue(TEXT("Cancellation keeps loaded cargo in recovery"),
        Runtime.Act(EFreightAction::Cancel, Starter, Hub, true, {}, Message))) return false;
    const auto FirstReturn = Runtime.Act(EFreightAction::Return, Starter, Hub, true, {First}, Message);
    const auto Recovering = Runtime.GetJob(Starter, Hub);
    const TSharedPtr<FJsonObject>* ReturnProgress = nullptr;
    const TSharedPtr<FJsonObject>* ReturnAction = nullptr;
    TestTrue(TEXT("One confirmed return preserves the remaining recovery objective"),
        FirstReturn && Recovering.IsValid() && Recovering->TryGetObjectField(TEXT("progress"), ReturnProgress) &&
        ReturnProgress && ReturnProgress->IsValid() && (*ReturnProgress)->GetIntegerField(TEXT("returned")) == FirstUnits &&
        (*ReturnProgress)->GetIntegerField(TEXT("aboard")) == Units - FirstUnits &&
        Recovering->TryGetObjectField(TEXT("nextAction"), ReturnAction) && ReturnAction && ReturnAction->IsValid() &&
        (*ReturnAction)->GetStringField(TEXT("type")) == TEXT("ReturnRejectedCargo"));
    TestTrue(TEXT("Remaining return settles the cancellation without losing stock"),
        Runtime.Act(EFreightAction::Return, Starter, Hub, true, Remaining, Message) &&
        Runtime.Get().Stock.FindRef(StockKey) == StartStock &&
        Runtime.Find(Starter)->Stage() == EContractStage::Cancelled && Runtime.Get().Valid());
    return true;
}

#endif
