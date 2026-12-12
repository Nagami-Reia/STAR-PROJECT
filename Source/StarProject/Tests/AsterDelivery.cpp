#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "../Logistics/AsterDelivery.h"
#include "../SurveyJournal.h"
#include "Dom/JsonObject.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAsterDeliveryAccounting, "StarProject.Logistics.AsterDelivery",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FAsterDeliveryAccounting::RunTest(const FString&)
{
    FString Text;
    const FString Path = FPaths::Combine(FPaths::ProjectConfigDir(), TEXT("LogisticsEconomy.json"));
    TSharedPtr<FJsonObject> Config;
    if (!TestTrue(TEXT("Read the staged economy configuration"), FFileHelper::LoadFileToString(Text, *Path) &&
        FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Config) && Config.IsValid())) return false;
    FAsterDelivery Delivery;
    if (!TestTrue(TEXT("Generate the Aster contract for a sample catalog route"), Delivery.Initialize(*Config, 140., true))) return false;

    const FString From = TEXT("RF-01"), To = TEXT("R01-D1-S001");
    FString Message;
    TestTrue(TEXT("Cargo catalog loads 60 kg of tools"), Delivery.Get().Terms.MassKg == 60.);
    TestFalse(TEXT("Wrong terminal cannot accept"), Delivery.Accept(To, Message));
    TestFalse(TEXT("Cargo cannot be delivered before acceptance"), Delivery.Deliver(To, true, Message));
    TestTrue(TEXT("Accept at dispatch"), Delivery.Accept(From, Message));
    const int64 LockedReward = Delivery.Get().Terms.Reward;
    const int64 OpeningBalance = Delivery.Get().Balance;
    TestFalse(TEXT("Delivery before collection is rejected"), Delivery.Deliver(To, true, Message));
    TestFalse(TEXT("Cargo cannot be picked up without landed ship nearby"), Delivery.Collect(From, false, Message));
    TestTrue(TEXT("Failed pickup keeps balance and custody"), Delivery.Get().Balance == OpeningBalance && Delivery.Get().Transfers.IsEmpty());

    const auto PoorConfig = MakeShared<FJsonObject>(*Config);
    PoorConfig->SetNumberField(TEXT("startingBalanceCR"), 0.);
    FAsterDelivery Poor;
    TestTrue(TEXT("Accept the offer with zero funds"), Poor.Initialize(*PoorConfig, 140., true) && Poor.Accept(From, Message));
    TestFalse(TEXT("Pickup with insufficient funds fails"), Poor.Collect(From, true, Message));
    TestTrue(TEXT("Failed debit leaves a valid accepted contract"), Poor.Get().Valid() && Poor.Get().Ledger.IsEmpty());

    TestTrue(TEXT("Collect at dispatch"), Delivery.Collect(From, true, Message));
    TestFalse(TEXT("Second pickup cannot duplicate cargo or debit"), Delivery.Collect(From, true, Message));
    TestFalse(TEXT("Wrong mine cannot accept cargo"), Delivery.Deliver(TEXT("R01-D2-S002"), true, Message));
    Delivery.Observe(30., 24., 7., 1);
    TestTrue(TEXT("Loaded state and pickup ledger are consistent"), Delivery.Get().Valid() && Delivery.Get().Ledger.Num() == 1);

    auto* Journal = NewObject<USurveyJournal>();
    Journal->Logistics = Delivery.Get();
    TArray<uint8> Bytes;
    if (!TestTrue(TEXT("Serialize the in-transit journal"), UGameplayStatics::SaveGameToMemory(Journal, Bytes))) return false;
    const auto* Loaded = Cast<USurveyJournal>(UGameplayStatics::LoadGameFromMemory(Bytes));
    if (!TestTrue(TEXT("Restore the in-transit journal with its ledger and clock"), Loaded && Loaded->Logistics.Valid() &&
        Loaded->Logistics.ElapsedSeconds == 30. && Loaded->Logistics.LocalJumps == 1)) return false;

    FAsterDelivery Resumed;
    Resumed.Restore(Loaded->Logistics);
    const auto PriceChange = MakeShared<FJsonObject>(*Config);
    PriceChange->SetNumberField(TEXT("version"), 200.);
    TestTrue(TEXT("Rebind restored shipment with edited economic configuration"), Resumed.Initialize(*PriceChange, 160., true));
    TestEqual(TEXT("Accepted reward stays locked"), Resumed.Get().Terms.Reward, LockedReward);
    TestEqual(TEXT("Accepted configuration version stays locked"), Resumed.Get().Terms.ConfigurationVersion,
        Delivery.Get().Terms.ConfigurationVersion);
    TestTrue(TEXT("Deliver at the correct terminal"), Resumed.Deliver(To, true, Message));
    const int64 SettledBalance = Resumed.Get().Balance;
    TestFalse(TEXT("Second settlement cannot pay again"), Resumed.Deliver(To, true, Message));
    TestTrue(TEXT("Settlement preserves custody, charged costs, and player progression"),
        Resumed.Get().Valid() && Resumed.Get().Balance == SettledBalance && Resumed.Get().Deliveries == 1 &&
        Resumed.Get().Transfers.Num() == 2 && Resumed.Get().Ledger.Num() == 2 && Resumed.Get().ActualTripCost > 0);
    FLogisticsSaveData Corrupt = Resumed.Get();
    Corrupt.Balance++;
    TestFalse(TEXT("Unbalanced settlement cannot replace an older checkpoint"), Corrupt.Valid());
    TestTrue(TEXT("Old journals default to a valid empty logistics state"), FLogisticsSaveData().Valid());
    return true;
}

#endif
