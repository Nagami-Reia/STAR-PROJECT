#include "../../../Source/StarProject/Logistics/AcceptanceEligibility.h"

#include <cassert>
#include <limits>
#include <string_view>

using namespace FreightAcceptance;

static bool Contains(const std::vector<Reason>& Reasons, Reason Value)
{
    return std::find(Reasons.begin(), Reasons.end(), Value) != Reasons.end();
}

int main()
{
    EligibilityInput Offer;
    Offer.offer = OfferState::Available;
    Offer.route = Check::Pass;
    Offer.now = 1200.;
    Offer.offerExpiresAt = 1300.;
    Offer.contractVersion = Offer.expectedContractVersion = 2;
    Offer.quoteVersion = Offer.expectedQuoteVersion = 8;
    Offer.carrierProfileVersion = 4;
    Offer.vehicleProfileVersion = 7;
    Offer.units = 5;
    Offer.inventory = 8;
    Offer.demand = 5;
    Offer.massKg = 200.;
    Offer.volumeM3 = 2.;
    Offer.maxKg = 750.;
    Offer.maxM3 = 5.;
    Offer.secondsToPickup = 80.;
    Offer.secondsToDeliver = 170.;
    Offer.pickupDeadline = 1310.;
    Offer.deliveryDeadline = 1800.;
    Offer.scheduledDeliveryStart = 1500.;
    Offer.rewardCents = 52000;
    Offer.estimatedCostCents = 44000;
    Offer.walletCents = 100000;

    const auto Baseline = EvaluateEligibility(Offer);
    assert(Baseline.status == Status::Eligible);
    assert(Baseline.CanAccept() && Baseline.remainingKg == 550. && Baseline.remainingM3 == 3.);
    assert(Baseline.contractVersion == 2 && Baseline.quoteVersion == 8);
    assert(Baseline.evaluatedAt == 1200. && Baseline.carrierProfileVersion == 4 && Baseline.vehicleProfileVersion == 7);

    auto Candidate = Offer;
    Candidate.now = Candidate.offerExpiresAt;
    auto Result = EvaluateEligibility(Candidate);
    assert(!Result.CanAccept() && Contains(Result.blocking, Reason::OfferExpired));
    Candidate = Offer;
    Candidate.offer = OfferState::Withdrawn;
    assert(Contains(EvaluateEligibility(Candidate).blocking, Reason::OfferWithdrawn));
    Candidate.offer = OfferState::Assigned;
    assert(Contains(EvaluateEligibility(Candidate).blocking, Reason::AlreadyAssigned));
    Candidate.offer = OfferState::Missing;
    assert(Contains(EvaluateEligibility(Candidate).blocking, Reason::OfferMissing));

    Candidate = Offer;
    Candidate.expectedContractVersion = 1;
    Candidate.expectedQuoteVersion = 7;
    Candidate.equipment = false;
    Candidate.licenses = false;
    Candidate.career = false;
    Candidate.transportMode = false;
    Candidate.withinActiveLimit = false;
    Candidate.facilities = false;
    Candidate.scheduleCompatible = false;
    Candidate.insurance = false;
    Candidate.route = Check::Fail;
    Candidate.inventory = Candidate.demand = 4;
    Candidate.upfrontCents = Candidate.walletCents + 1;
    Result = EvaluateEligibility(Candidate);
    assert(!Result.CanAccept());
    for (const Reason Value : {Reason::ContractVersionMismatch, Reason::QuoteVersionMismatch,
        Reason::MissingEquipment, Reason::MissingLicense, Reason::CareerRequirement, Reason::UnsupportedTransportMode,
        Reason::ActiveContractLimit, Reason::FacilityUnavailable, Reason::ScheduleConflict,
        Reason::UnsupportedInsurancePlan, Reason::UnreachableRoute, Reason::InsufficientInventory,
        Reason::InsufficientDemand, Reason::InsufficientFunds})
        assert(Contains(Result.blocking, Value));
    assert(std::string_view(ReasonCode(Reason::QuoteVersionMismatch)) == "QuoteVersionMismatch");

    Candidate = Offer;
    Candidate.loadedKg = 450.;
    Candidate.committedKg = 200.;
    Candidate.loadedM3 = 3.5;
    Candidate.committedM3 = 1.;
    Result = EvaluateEligibility(Candidate);
    assert(Contains(Result.blocking, Reason::InsufficientPayload));
    assert(Contains(Result.blocking, Reason::InsufficientVolume));
    Candidate.partial = true;
    Result = EvaluateEligibility(Candidate);
    assert(Result.CanAccept() && std::abs(Result.remainingKg - 60.) < 1.e-6);
    assert(std::abs(Result.remainingM3 - .1) < 1.e-6);
    Candidate.committedKg = 270.;
    assert(Contains(EvaluateEligibility(Candidate).blocking, Reason::InsufficientPayload));

    Candidate = Offer;
    Candidate.secondsToPickup = 110.;
    Candidate.secondsToDeliver = 200.;
    Candidate.scheduledDeliveryStart = 1799.;
    Candidate.estimatedCostCents = 80000;
    Candidate.walletCents = -100;
    Candidate.futurePaymentCents = 10000;
    Result = EvaluateEligibility(Candidate);
    assert(Result.status == Status::EligibleWithWarnings && Result.CanAccept());
    assert(Contains(Result.warnings, Reason::TightDeadline));
    assert(Contains(Result.warnings, Reason::LowExpectedProfit));
    assert(Contains(Result.warnings, Reason::FuturePaymentExceedsBalance));
    Candidate.scheduledDeliveryStart = 1801.;
    Candidate.secondsToPickup = 115.;
    Result = EvaluateEligibility(Candidate);
    assert(Contains(Result.blocking, Reason::PickupDeadline));
    assert(Contains(Result.blocking, Reason::DeliveryDeadline));

    Candidate = Offer;
    Candidate.route = Check::Unknown;
    Candidate.secondsToPickup = -1.;
    Candidate.secondsToDeliver = -1.;
    Candidate.maxKg = std::numeric_limits<double>::quiet_NaN();
    Result = EvaluateEligibility(Candidate);
    assert(Result.status == Status::Unknown && !Result.CanAccept());
    for (const Reason Value : {Reason::RouteUnknown, Reason::PickupEstimateUnknown, Reason::DeliveryEstimateUnknown, Reason::CapacityUnknown})
        assert(Contains(Result.unknown, Value));
    Candidate.units = 0;
    assert(Contains(EvaluateEligibility(Candidate).blocking, Reason::InvalidTerms));

    // Exact capacity and wallet boundaries remain usable.
    Candidate = Offer;
    Candidate.maxKg = Offer.massKg;
    Candidate.maxM3 = Offer.volumeM3;
    Candidate.walletCents = Candidate.upfrontCents = 21000;
    Result = EvaluateEligibility(Candidate);
    assert(Result.CanAccept() && Result.remainingKg == 0. && Result.remainingM3 == 0.);
}
