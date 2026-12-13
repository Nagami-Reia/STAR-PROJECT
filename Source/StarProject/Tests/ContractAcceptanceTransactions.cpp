#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "../Logistics/ContractRuntime.h"
#include "../Logistics/LogisticsQuotes.h"
#include "../SurveyJournal.h"
#include "Kismet/GameplayStatics.h"

namespace
{
TArray<FFreightSite> AcceptanceRoute()
{
    TArray<FFreightSite> Sites;
    auto& Hub = Sites.AddDefaulted_GetRef();
    Hub.Code = TEXT("RF-01");
    Hub.Scale = EFreightScale::Hub;
    Hub.Up = FRotator::ZeroRotator.Vector();
    auto& Mine = Sites.AddDefaulted_GetRef();
    Mine.Code = TEXT("R01-D1-S001");
    Mine.Scale = EFreightScale::Small;
    Mine.Up = FRotator(0., 17., 0.).Vector();
    return Sites;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFreightAcceptanceTransactions, "StarProject.Logistics.AcceptanceTransactions",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FFreightAcceptanceTransactions::RunTest(const FString&)
{
    using FreightAcceptance::Checkpoint;
    const auto Sites = AcceptanceRoute();
    const auto Config = LogisticsQuotes::Load();
    const FString Origin = TEXT("RF-01");
    const FString Contract = TEXT("SP-0001");
    FContractRuntime Runtime;
    if (!TestTrue(TEXT("Initialize freight runtime"), Config.IsValid() && Runtime.Initialize(Sites, Config))) return false;
    const auto Request = Runtime.MakeAcceptanceRequest(Contract);
    const auto* Offer = Runtime.Find(Contract);
    if (!TestNotNull(TEXT("Starter available"), Offer)) return false;
    const int64 Reward = Offer->Terms.Reward;
    const int32 Revision = Runtime.Get().MarketRegistry.Revision;
    const auto Preview = Runtime.PreviewAcceptance(Request, Origin);
    TestTrue(TEXT("Preview is compatible without changing market or wallet"), Preview.CanAccept() &&
        Runtime.Get().MarketRegistry.Revision == Revision && Runtime.Get().AcceptanceRecords.IsEmpty() &&
        Runtime.Get().Ledger.IsEmpty() && Runtime.Find(Contract)->Cargo.IsEmpty());

    auto Stale = Request;
    ++Stale.ExpectedQuoteVersion;
    TestTrue(TEXT("A stale quote requires a new confirmation"),
        Runtime.SubmitAcceptanceRequest(Stale, Origin).Outcome == EFreightAcceptanceOutcome::VersionConflict);
    Stale = Request;
    ++Stale.ExpectedContractVersion;
    TestTrue(TEXT("A stale contract version is rejected"),
        Runtime.SubmitAcceptanceRequest(Stale, Origin).Outcome == EFreightAcceptanceOutcome::VersionConflict);
    const auto Original = Runtime.Get();
    for (const Checkpoint Point : {Checkpoint::Validated, Checkpoint::Inventory, Checkpoint::Demand, Checkpoint::Finance,
        Checkpoint::Snapshot, Checkpoint::Registration, Checkpoint::BeforeCommit})
    {
        const auto Aborted = Runtime.SubmitAcceptanceRequest(Request, Origin, Point);
        TestTrue(TEXT("Every pre-commit failure keeps the visible offer and balances"),
            Aborted.Outcome == EFreightAcceptanceOutcome::Aborted &&
            Runtime.Find(Contract)->Stage() == EContractStage::Available && Runtime.Find(Contract)->Cargo.IsEmpty() &&
            Runtime.Get().Stock.OrderIndependentCompareEqual(Original.Stock) && Runtime.Get().Balance == Original.Balance &&
            Runtime.Get().MarketRegistry.Revision == Revision && Runtime.Get().AcceptanceRecords.IsEmpty());
    }

    const auto Lost = Runtime.SubmitAcceptanceRequest(Request, Origin, Checkpoint::AfterCommit);
    if (!TestTrue(TEXT("Final assignment survives lost response"), Lost.Outcome == EFreightAcceptanceOutcome::ResponseLost &&
        Runtime.Get().AcceptanceRecords.Num() == 1 && Runtime.Get().Valid())) return false;
    auto Legacy = Original;
    Legacy.Schema = 2;
    FContractRuntime Migrated;
    Migrated.Restore(Legacy, {});
    TestTrue(TEXT("Prior schema restores without fabricating a receipt"),
        Migrated.Get().Schema == 3 && Migrated.Get().AcceptanceRecords.IsEmpty() && Migrated.Get().Valid());

    auto* Journal = NewObject<USurveyJournal>();
    Journal->FreightEconomy = Runtime.Get();
    TArray<uint8> Bytes;
    if (!TestTrue(TEXT("Serialize the accepted assignment"), UGameplayStatics::SaveGameToMemory(Journal, Bytes))) return false;
    const auto* Saved = Cast<USurveyJournal>(UGameplayStatics::LoadGameFromMemory(Bytes));
    if (!TestNotNull(TEXT("Load the journal with the receipt"), Saved)) return false;
    FContractRuntime Resumed;
    Resumed.Restore(Saved->FreightEconomy, {});
    if (!TestTrue(TEXT("Restore records with active reserved contract"), Resumed.Initialize(Sites, Config))) return false;
    const auto Replay = Resumed.SubmitAcceptanceRequest(Request, Origin);
    TestTrue(TEXT("Retry returns the saved assignment and the same frozen reward"), Replay.Outcome == EFreightAcceptanceOutcome::Replayed &&
        Replay.AcceptedContractId == Contract && Resumed.Find(Contract)->Terms.Reward == Reward);
    auto Competing = Request;
    Competing.IdempotencyKey += TEXT("/other");
    TestTrue(TEXT("New request cannot win an assigned offer"),
        Resumed.SubmitAcceptanceRequest(Competing, Origin).Outcome == EFreightAcceptanceOutcome::AlreadyAssigned);
    Competing = Request;
    Competing.RequestId += TEXT("/changed");
    TestTrue(TEXT("Reusing a key with a different request is rejected"),
        Resumed.SubmitAcceptanceRequest(Competing, Origin).Outcome == EFreightAcceptanceOutcome::IdempotencyConflict);
    TestTrue(TEXT("Original receipt is still valid"), Resumed.Get().Valid() && Resumed.Get().AcceptanceRecords.Num() == 1);
    return true;
}

#endif
