#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "../Logistics/ContractRuntime.h"
#include "../Logistics/LogisticsQuotes.h"
#include "Dom/JsonObject.h"

namespace
{
const FString Hub = TEXT("RF-01");
const FString Starter = TEXT("SP-0001");
const FString Pickup = TEXT("RF-01/PICKUP/01");

TArray<FFreightSite> ReservationSites()
{
    TArray<FFreightSite> Sites;
    auto& Origin = Sites.AddDefaulted_GetRef();
    Origin.Code = Hub;
    Origin.Scale = EFreightScale::Hub;
    Origin.Up = FRotator::ZeroRotator.Vector();
    auto& Destination = Sites.AddDefaulted_GetRef();
    Destination.Code = TEXT("R01-D1-S001");
    Destination.Scale = EFreightScale::Small;
    Destination.Up = FRotator(0., 17., 0.).Vector();
    return Sites;
}

int32 StockAt(const FContractRuntime& Runtime, const FString& StockKey)
{
    return Runtime.Get().Stock.FindRef(StockKey);
}

int32 HeldAt(const FContractInstance& Job, const FString& Holder)
{
    int32 Units = 0;
    for (const auto& Cargo : Job.Cargo)
        if (Cargo.Holder == Holder) Units += Cargo.Units;
    return Units;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAsterAcceptanceEconomy, "StarProject.Logistics.AcceptanceEconomy",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FAsterAcceptanceEconomy::RunTest(const FString&)
{
    auto Config = LogisticsQuotes::Load();
    const auto Sites = ReservationSites();
    FString Message;
    FContractRuntime Runtime;
    if (!TestTrue(TEXT("Initialize the Aster route"), Config.IsValid() && Runtime.Initialize(Sites, Config))) return false;
    const auto* Initial = Runtime.Find(Starter);
    if (!TestNotNull(TEXT("Find the starter offer"), Initial)) return false;

    const auto Terms = Initial->Terms;
    const FString StockKey = Hub + TEXT("/") + Terms.CargoId;
    const int32 StartingStock = StockAt(Runtime, StockKey);
    const int64 StartingBalance = Runtime.Get().Balance;
    if (!TestTrue(TEXT("Accept the Aster shipment"), Runtime.Act(EFreightAction::Accept, Starter, Hub, true, {}, Message))) return false;
    const auto& Accepted = *Runtime.Find(Starter);
    TestEqual(TEXT("Free stock debited once"), StockAt(Runtime, StockKey), StartingStock - Terms.Units);
    TestEqual(TEXT("All accepted units remain at the pickup point"), HeldAt(Accepted, Pickup), Terms.Units);
    TestEqual(TEXT("Physical stock is unchanged"), StockAt(Runtime, StockKey) + HeldAt(Accepted, Pickup), StartingStock);
    TestEqual(TEXT("Acceptance does not load the vessel"), Runtime.LoadedKg(), 0.);
    TestEqual(TEXT("Acceptance leaves wallet unchanged"), Runtime.Get().Balance, StartingBalance);
    TestTrue(TEXT("No acceptance debit or payout"), Runtime.Get().Ledger.IsEmpty());
    TestTrue(TEXT("Acceptance creates a valid reserve state"), Accepted.StockReserved && Runtime.Get().Valid());

    FContractRuntime Resumed;
    Resumed.Restore(Runtime.Get(), {});
    if (!TestTrue(TEXT("Resume the reserved order"), Resumed.Initialize(Sites, Config))) return false;
    Resumed.Act(EFreightAction::Accept, Starter, Hub, true, {}, Message);
    TestEqual(TEXT("Resubmission does not reserve the stock twice"), StockAt(Resumed, StockKey), StartingStock - Terms.Units);
    TestEqual(TEXT("Accepted terms survive reload"), Resumed.Find(Starter)->Terms.Reward, Terms.Reward);
    if (!TestTrue(TEXT("Cancel before pickup"), Resumed.Act(EFreightAction::Cancel, Starter, Hub, true, {}, Message))) return false;
    const auto& Cancelled = *Resumed.Find(Starter);
    TestTrue(TEXT("Cancellation closes the job and clears its reservation"),
        Cancelled.Stage() == EContractStage::Cancelled && !Cancelled.StockReserved);
    TestFalse(TEXT("Repeating a cancellation cannot release more units"),
        Resumed.Act(EFreightAction::Cancel, Starter, Hub, true, {}, Message));
    TestEqual(TEXT("Cancellation restores free stock exactly once"), StockAt(Resumed, StockKey), StartingStock);
    TestTrue(TEXT("No wallet or ledger changes before pickup"),
        Resumed.Get().Valid() && Resumed.Get().Balance == StartingBalance && Resumed.Get().Ledger.IsEmpty());

    const auto& Packages = Runtime.Find(Starter)->Cargo;
    if (!TestTrue(TEXT("Starter exposes multiple packages for partial pickup"), Packages.Num() > 1)) return false;
    const FString First = Packages[0].Id;
    const int32 FirstUnits = Packages[0].Units;
    if (!TestTrue(TEXT("Collect one package"), Runtime.Act(EFreightAction::Collect, Starter, Hub, true, {First}, Message))) return false;
    TestEqual(TEXT("Pickup changes custody with no second deduction"), StockAt(Runtime, StockKey), StartingStock - Terms.Units);
    if (!TestEqual(TEXT("Pickup is the first debit"), Runtime.Get().Ledger.Num(), 1)) return false;
    TestEqual(TEXT("Pickup debits the agreed handling and insurance once"), Runtime.Get().Ledger[0].Amount,
        -(Terms.Handling + Terms.MassCost + Terms.InsurancePremium));
    if (!TestTrue(TEXT("Cancel after partial pickup"), Runtime.Act(EFreightAction::Cancel, Starter, Hub, true, {}, Message))) return false;
    const auto& Returning = *Runtime.Find(Starter);
    TestEqual(TEXT("Cancellation releases only uncollected packages"), StockAt(Runtime, StockKey), StartingStock - FirstUnits);
    TestTrue(TEXT("Loaded package stays onboard until returned"), Returning.Stage() == EContractStage::Returning &&
        HeldAt(Returning, Runtime.VesselId()) == FirstUnits);
    TestTrue(TEXT("Return the physical package"), Runtime.Act(EFreightAction::Return, Starter, Hub, true, {First}, Message));
    TestEqual(TEXT("Return restores the last reserved units"), StockAt(Runtime, StockKey), StartingStock);
    TestTrue(TEXT("Final custody and money reconcile"), Runtime.Get().Valid() && Runtime.Get().Deliveries == 0);
    return true;
}

#endif
