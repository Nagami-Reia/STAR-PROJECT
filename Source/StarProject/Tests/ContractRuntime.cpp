#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "../Logistics/ContractRuntime.h"
#include "../Logistics/LogisticsQuotes.h"
#include "../SurveyJournal.h"
#include "Dom/JsonObject.h"
#include "Kismet/GameplayStatics.h"

namespace
{
using Stage = EContractStage;

TArray<FFreightSite> Route()
{
    TArray<FFreightSite> Sites;
    for (int32 I = 0; I <= 5; ++I)
    {
        auto& Site = Sites.AddDefaulted_GetRef();
        Site.Code = I == 0 ? TEXT("RF-01") : FString::Printf(TEXT("R01-D1-S%03d"), I);
        Site.Scale = I == 0 ? EFreightScale::Hub : EFreightScale::Small;
        Site.Up = FRotator(0., I * 17., 0.).Vector();
    }
    return Sites;
}

const FString Hub = TEXT("RF-01");
const FString Starter = TEXT("SP-0001");
const FString FirstMine = TEXT("R01-D1-S001");

TArray<FString> PackagesAt(const FContractInstance& Job, const FString& Holder)
{
    TArray<FString> Result;
    for (const auto& Cargo : Job.Cargo)
        if (Cargo.Holder == Holder) Result.Add(Cargo.Id);
    return Result;
}

TSharedPtr<FJsonObject> StandardMarket()
{
    auto Config = LogisticsQuotes::Load();
    if (!Config.IsValid()) return {};
    TArray<TSharedPtr<FJsonValue>> Services;
    for (const auto& Service : Config->GetArrayField(TEXT("services")))
    {
        const auto Entry = MakeShared<FJsonObject>(*Service->AsObject());
        Entry->SetNumberField(TEXT("weight"), Entry->GetStringField(TEXT("id")) == TEXT("Standard") ? 100. : 0.);
        Services.Add(MakeShared<FJsonValueObject>(Entry));
    }
    Config->SetArrayField(TEXT("services"), MoveTemp(Services));
    return Config;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLogisticsContractRegistry, "StarProject.Logistics.ContractRegistry",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FLogisticsContractRegistry::RunTest(const FString&)
{
    FContractRuntime Runtime;
    FString Message;
    if (!TestTrue(TEXT("Registered the live catalog"), Runtime.Initialize(Route(), StandardMarket()))) return false;
    TestEqual(TEXT("Only supplied catalog sites become nodes"), Runtime.Nodes().Num(), 6);
    TestTrue(TEXT("Pickup and delivery points retain stable identifiers"),
        Runtime.Points().Contains(TEXT("RF-01/PICKUP/01")) && Runtime.Points().Contains(TEXT("R01-D1-S001/DELIVERY/01")));

    const auto& Point = Runtime.Points().FindChecked(TEXT("RF-01/PICKUP/01"));
    const FVector Offset = FVector(1000., 2000., 3000.);
    TestTrue(TEXT("A reference frame moves the registered point with its parent"),
        (Point.Resolve(FTransform(Offset)).GetLocation() - Point.Resolve(FTransform::Identity).GetLocation()).Equals(Offset));
    FContractInstance Invalid;
    TestFalse(TEXT("Generated cannot jump directly to settled"), Invalid.Advance(Stage::Settled));
    Runtime.OpenMarket(Hub);
    const int32 Count = Runtime.Get().Contracts.Num();
    if (!TestTrue(TEXT("Market generates multiple contracts"), Count >= 4)) return false;
    FContractRuntime Replay;
    Replay.Initialize(Route(), StandardMarket());
    Replay.OpenMarket(Hub);
    TestEqual(TEXT("Repeat seed generates the same market size"), Replay.Get().Contracts.Num(), Count);
    for (const auto& Job : Runtime.Get().Contracts)
    {
        const auto* Copy = Replay.Find(Job.Terms.Id);
        TestTrue(TEXT("Repeat seed generates the same cargo, destination and reward"), Copy &&
            Copy->Terms.CargoId == Job.Terms.CargoId && Copy->Terms.Destination == Job.Terms.Destination && Copy->Terms.Reward == Job.Terms.Reward);
    }
    Runtime.OpenMarket(Hub);
    TestEqual(TEXT("Reopening a terminal cannot duplicate offers"), Runtime.Get().Contracts.Num(), Count);

    if (!TestTrue(TEXT("Accept Aster through the shared runtime"), Runtime.Act(EFreightAction::Accept, Starter, Hub, true, {}, Message)))
        return false;
    TestFalse(TEXT("Duplicate acceptance cannot allocate cargo"), Runtime.Act(EFreightAction::Accept, Starter, Hub, true, {}, Message));
    const auto Cargo = PackagesAt(*Runtime.Find(Starter), TEXT("RF-01/PICKUP/01"));
    TestEqual(TEXT("The starter shipment is represented by two packages"), Cargo.Num(), 2);
    TestFalse(TEXT("An unparked vessel cannot pick up"), Runtime.Act(EFreightAction::Collect, Starter, Hub, false, Cargo, Message));
    TestTrue(TEXT("Collect one explicit package"), Runtime.Act(EFreightAction::Collect, Starter, Hub, true, {Cargo[0]}, Message));
    TestFalse(TEXT("Replaying a single package does not pick up its neighbor"),
        Runtime.Act(EFreightAction::Collect, Starter, Hub, true, {Cargo[0]}, Message));
    TestTrue(TEXT("Collect the second package"), Runtime.Act(EFreightAction::Collect, Starter, Hub, true, {Cargo[1]}, Message));
    TestFalse(TEXT("A different station cannot take the cargo"), Runtime.Act(EFreightAction::Deliver, Starter, Hub, true, Cargo, Message));
    TestTrue(TEXT("First package can be dropped"), Runtime.Act(EFreightAction::Deliver, Starter, FirstMine, true, {Cargo[0]}, Message));
    TestEqual(TEXT("No payout for partial handover"), Runtime.Get().Ledger.Num(), 1);
    TestTrue(TEXT("Inspect and settle the complete order"), Runtime.Act(EFreightAction::Deliver, Starter, FirstMine, true, {Cargo[1]}, Message));
    TestFalse(TEXT("Settlement is idempotent"), Runtime.Act(EFreightAction::Deliver, Starter, FirstMine, true, Cargo, Message));
    const FString Next = Runtime.Get().Contracts[1].Terms.Id;
    TestTrue(TEXT("Accept another order after completing the first"), Runtime.Act(EFreightAction::Accept, Next, Hub, true, {}, Message));
    TestTrue(TEXT("Cancel releases a reserved order"), Runtime.Act(EFreightAction::Cancel, Next, Hub, true, {}, Message));
    TestTrue(TEXT("Ledger and custody validate"), Runtime.Get().Valid());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLogisticsSharedCost, "StarProject.Logistics.SharedTripCost",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FLogisticsSharedCost::RunTest(const FString&)
{
    FContractRuntime Runtime;
    FString Message;
    const auto Sites = Route();
    auto Config = StandardMarket();
    if (!Config.IsValid()) return false;
    TArray<TSharedPtr<FJsonValue>> CargoCatalog;
    for (const auto& Row : Config->GetArrayField(TEXT("cargo")))
        if (Row->AsObject()->GetStringField(TEXT("id")) == TEXT("MEC02")) CargoCatalog.Add(Row);
    Config->SetArrayField(TEXT("cargo"), MoveTemp(CargoCatalog));
    if (!Runtime.Initialize(Sites, Config)) return false;
    Runtime.OpenMarket(Hub);
    TArray<FString> Ids;
    TSet<FString> Destinations;
    for (const auto& Job : Runtime.Get().Contracts)
    {
        if (Destinations.Contains(Job.Terms.Destination) || Job.Terms.MassKg > 240. || Job.Terms.VolumeM3 > 1.) continue;
        Ids.Add(Job.Terms.Id);
        Destinations.Add(Job.Terms.Destination);
        if (Ids.Num() == 3) break;
    }
    if (!TestEqual(TEXT("Three usable contracts to distinct destinations"), Ids.Num(), 3)) return false;
    for (const FString& Id : Ids)
    {
        if (!Runtime.Act(EFreightAction::Accept, Id, Hub, true, {}, Message)) return false;
        const auto Cargo = PackagesAt(*Runtime.Find(Id), TEXT("RF-01/PICKUP/01"));
        if (!Runtime.Act(EFreightAction::Collect, Id, Hub, true, Cargo, Message)) return false;
    }
    Runtime.Observe(10., 10., true, 0., true, true, false);
    Runtime.Observe(4., 4., true, 2., false, false, false);
    TestTrue(TEXT("In-flight checkpoint contains one leg and all three contracts"),
        Runtime.Get().Valid() && Runtime.Get().ActiveTrip.Shares.Num() == 3);
    auto* Journal = NewObject<USurveyJournal>();
    Journal->FreightEconomy = Runtime.Get();
    TArray<uint8> Bytes;
    if (!UGameplayStatics::SaveGameToMemory(Journal, Bytes)) return false;
    const auto* Loaded = Cast<USurveyJournal>(UGameplayStatics::LoadGameFromMemory(Bytes));
    if (!TestTrue(TEXT("Serialized multi-contract cargo and trip survive"), Loaded && Loaded->FreightEconomy.Valid())) return false;
    FContractRuntime Resumed;
    Resumed.Restore(Loaded->FreightEconomy, {});
    Resumed.Initialize(Sites, Config);
    Resumed.Observe(1., 1., false, 0., false, false, false, true);
    if (!TestEqual(TEXT("A single quantum leg was recorded"), Resumed.Get().Trips.Num(), 1)) return false;
    const auto& Trip = Resumed.Get().Trips[0];
    int64 Sum = 0;
    for (const auto& Share : Trip.Shares) Sum += Share.Cents;
    TestEqual(TEXT("All shares sum to one rounded leg cost"), Sum, Trip.Cost);
    for (const FString& Id : Ids)
    {
        const auto* Job = Resumed.Find(Id);
        const auto Cargo = PackagesAt(*Job, Resumed.VesselId());
        TestTrue(TEXT("Settle at each distinct destination"),
            Resumed.Act(EFreightAction::Deliver, Id, Job->Terms.Destination, true, Cargo, Message));
    }
    TestTrue(TEXT("All three contracts settle without duplicating trip cost"), Resumed.Get().Valid() && Resumed.Get().Deliveries == 3);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLogisticsSaveMigration, "StarProject.Logistics.SaveMigration",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FLogisticsSaveMigration::RunTest(const FString&)
{
    auto Config = LogisticsQuotes::Load();
    if (!Config.IsValid()) return false;
    FLogisticsSaveData Old;
    Old.Schema = 1;
    Old.Stage = EDeliveryStage::InTransit;
    if (!LogisticsQuotes::Build(*Config, *Config->GetObjectField(TEXT("starter")), 447., true, 1., Old.Terms)) return false;
    Old.OpeningBalance = 200000;
    const int64 Fee = Old.Terms.Handling + Old.Terms.MassCost + Old.Terms.InsurancePremium;
    Old.Balance = Old.OpeningBalance - Fee;
    Old.CargoInstanceId = TEXT("SP-0001/CARGO/01");
    Old.CargoHolder = TEXT("SurveyVessel");
    auto& Transfer = Old.Transfers.AddDefaulted_GetRef();
    Transfer.PreviousHolder = TEXT("RF-01/PICKUP/01");
    Transfer.NewHolder = Old.CargoHolder;
    auto& Debit = Old.Ledger.AddDefaulted_GetRef();
    Debit.Key = TEXT("SP-0001/pickup");
    Debit.Amount = -Fee;
    Debit.BalanceAfter = Old.Balance;
    Old.ElapsedSeconds = 120.;
    Old.FlightSeconds = 100.;
    Old.ManualKm = 14.;
    Old.LocalJumps = 1;
    if (!TestTrue(TEXT("Legacy save matches the Phase I schema"), Old.Valid())) return false;
    FContractRuntime Migrated;
    Migrated.Restore({}, Old);
    Migrated.Initialize(Route(), Config);
    TestTrue(TEXT("Migration preserves the original credit balance and cargo identity"), Migrated.Get().Valid() &&
        Migrated.Get().Balance == Old.Balance && Migrated.Find(Starter)->Cargo[0].Id == Old.CargoInstanceId);
    const auto& Job = *Migrated.Find(Starter);
    FString Message;
    TestTrue(TEXT("A migrated loaded contract can still be settled"),
        Migrated.Act(EFreightAction::Deliver, Starter, FirstMine, true, {Job.Cargo[0].Id}, Message));
    TestTrue(TEXT("Legacy flight cost was charged once"), Migrated.Get().Valid() && Migrated.Get().Ledger.Num() == 2);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLogisticsHandoverChecks, "StarProject.Logistics.Handover",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FLogisticsHandoverChecks::RunTest(const FString&)
{
    auto Config = StandardMarket();
    if (!Config.IsValid()) return false;
    FContractRuntime Runtime;
    FString Message;
    if (!Runtime.Initialize(Route(), Config) || !Runtime.Act(EFreightAction::Accept, Starter, Hub, true, {}, Message)) return false;
    const auto Cargo = PackagesAt(*Runtime.Find(Starter), TEXT("RF-01/PICKUP/01"));
    TestFalse(TEXT("Reject a batch containing the same package twice"),
        Runtime.Act(EFreightAction::Collect, Starter, Hub, true, {Cargo[0], Cargo[0]}, Message));
    if (!Runtime.Act(EFreightAction::Collect, Starter, Hub, true, Cargo, Message)) return false;
    TestTrue(TEXT("Capture a simulated damage event"), Runtime.RecordDamage(Starter, Cargo[0], 1., TEXT("Test impact")));
    Runtime.Observe(30., 30., false, 0., false, false, false);
    TestEqual(TEXT("An open navigation panel can advance the deadline with no operating time"), Runtime.Get().WorldSeconds, 30.);
    TestEqual(TEXT("No observation after pause leaves the deadline unchanged"), Runtime.Find(Starter)->OperatingSeconds, 0.);
    TestTrue(TEXT("Inspection sends rejected cargo back to its origin"),
        Runtime.Act(EFreightAction::Deliver, Starter, FirstMine, true, Cargo, Message) &&
        Runtime.Find(Starter)->Stage() == Stage::Returning && Runtime.Get().Ledger.Num() == 1);
    TestTrue(TEXT("The return closes the order, posts liability, and validates"),
        Runtime.Act(EFreightAction::Return, Starter, Hub, true, Cargo, Message) && Runtime.Get().Valid() &&
        Runtime.Find(Starter)->DamageDeduction > 0 && Runtime.Find(Starter)->InsuranceCompensation > 0);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLogisticsCapacity, "StarProject.Logistics.CargoCapacity",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FLogisticsCapacity::RunTest(const FString&)
{
    auto Config = StandardMarket();
    if (!Config.IsValid()) return false;
    auto ShipProfile = Config->GetObjectField(TEXT("ship"));
    ShipProfile->SetNumberField(TEXT("massKg"), 40.);
    ShipProfile->SetNumberField(TEXT("volumeM3"), .18);
    FContractRuntime Runtime;
    FString Message;
    if (!Runtime.Initialize(Route(), Config) || !Runtime.Act(EFreightAction::Accept, Starter, Hub, true, {}, Message)) return false;
    const auto Cargo = PackagesAt(*Runtime.Find(Starter), TEXT("RF-01/PICKUP/01"));
    TestFalse(TEXT("Reject a load above mass and volume capacity without charging"),
        Runtime.Act(EFreightAction::Collect, Starter, Hub, true, Cargo, Message));
    TestTrue(TEXT("No changes after rejecting the load"), Runtime.Get().Ledger.IsEmpty() && Runtime.LoadedKg() == 0.);
    TestTrue(TEXT("A partial pickup fits"), Runtime.Act(EFreightAction::Collect, Starter, Hub, true, {Cargo[0]}, Message));
    TestFalse(TEXT("Existing cargo counts toward capacity"),
        Runtime.Act(EFreightAction::Collect, Starter, Hub, true, {Cargo[1]}, Message));
    TestTrue(TEXT("The first package remains on board and pickup was charged once"),
        Runtime.Get().Valid() && Runtime.LoadedKg() == 30. && Runtime.Get().Ledger.Num() == 1);
    return true;
}

#endif
