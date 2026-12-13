#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace FreightAcceptance
{
enum class OfferState { Missing, Available, Expired, Withdrawn, Assigned };
enum class Check { Pass, Fail, Unknown };
enum class Status { Eligible, EligibleWithWarnings, Ineligible, Unknown };
enum class Reason
{
    OfferMissing, OfferExpired, OfferWithdrawn, AlreadyAssigned, ContractVersionMismatch,
    QuoteVersionMismatch, InvalidCarrier, InvalidVehicle, InsufficientPayload, InsufficientVolume,
    MissingEquipment, MissingLicense, CareerRequirement, UnsupportedTransportMode, FacilityUnavailable,
    UnreachableRoute, RouteUnknown, InsufficientInventory, InsufficientDemand, InsufficientFunds,
    ActiveContractLimit, UnsupportedInsurancePlan, ScheduleConflict, PickupDeadline, DeliveryDeadline, PickupEstimateUnknown,
    DeliveryEstimateUnknown, CapacityUnknown, InvalidTerms, TightDeadline, LowExpectedProfit,
    EstimatedCapacityNearLimit, FuturePaymentExceedsBalance, LongEmptyRepositioning,
    LimitedRouteAlternatives, HighFinancialExposure
};

inline const char* ReasonCode(Reason Value)
{
    switch (Value)
    {
        case Reason::OfferMissing: return "OfferMissing";
        case Reason::OfferExpired: return "OfferExpired";
        case Reason::OfferWithdrawn: return "OfferWithdrawn";
        case Reason::AlreadyAssigned: return "AlreadyAssigned";
        case Reason::ContractVersionMismatch: return "ContractVersionMismatch";
        case Reason::QuoteVersionMismatch: return "QuoteVersionMismatch";
        case Reason::InvalidCarrier: return "InvalidCarrier";
        case Reason::InvalidVehicle: return "InvalidVehicle";
        case Reason::InsufficientPayload: return "InsufficientPayload";
        case Reason::InsufficientVolume: return "InsufficientVolume";
        case Reason::MissingEquipment: return "MissingEquipment";
        case Reason::MissingLicense: return "MissingLicense";
        case Reason::CareerRequirement: return "CareerRequirement";
        case Reason::UnsupportedTransportMode: return "UnsupportedTransportMode";
        case Reason::FacilityUnavailable: return "FacilityUnavailable";
        case Reason::UnreachableRoute: return "UnreachableRoute";
        case Reason::RouteUnknown: return "RouteUnknown";
        case Reason::InsufficientInventory: return "InsufficientInventory";
        case Reason::InsufficientDemand: return "InsufficientDemand";
        case Reason::InsufficientFunds: return "InsufficientFunds";
        case Reason::ActiveContractLimit: return "ActiveContractLimit";
        case Reason::UnsupportedInsurancePlan: return "UnsupportedInsurancePlan";
        case Reason::ScheduleConflict: return "ScheduleConflict";
        case Reason::PickupDeadline: return "PickupDeadline";
        case Reason::DeliveryDeadline: return "DeliveryDeadline";
        case Reason::PickupEstimateUnknown: return "PickupEstimateUnknown";
        case Reason::DeliveryEstimateUnknown: return "DeliveryEstimateUnknown";
        case Reason::CapacityUnknown: return "CapacityUnknown";
        case Reason::InvalidTerms: return "InvalidTerms";
        case Reason::TightDeadline: return "TightDeadline";
        case Reason::LowExpectedProfit: return "LowExpectedProfit";
        case Reason::EstimatedCapacityNearLimit: return "EstimatedCapacityNearLimit";
        case Reason::FuturePaymentExceedsBalance: return "FuturePaymentExceedsBalance";
        case Reason::LongEmptyRepositioning: return "LongEmptyRepositioning";
        case Reason::LimitedRouteAlternatives: return "LimitedRouteAlternatives";
        case Reason::HighFinancialExposure: return "HighFinancialExposure";
    }
    return "Unknown";
}

struct EligibilityInput
{
    OfferState offer = OfferState::Missing;
    Check route = Check::Unknown;
    double now = 0.;
    double offerExpiresAt = 0.;
    std::int32_t contractVersion = 0;
    std::int32_t quoteVersion = 0;
    std::int32_t expectedContractVersion = 0;
    std::int32_t expectedQuoteVersion = 0;
    std::int32_t carrierProfileVersion = 0;
    std::int32_t vehicleProfileVersion = 0;
    bool validCarrier = true;
    bool validVehicle = true;
    bool equipment = true;
    bool licenses = true;
    bool career = true;
    bool withinActiveLimit = true;
    bool transportMode = true;
    bool facilities = true;
    bool scheduleCompatible = true;
    bool insurance = true;
    std::int32_t inventory = 0;
    std::int32_t demand = 0;
    std::int32_t units = 0;
    bool partial = false;
    double massKg = 0.;
    double volumeM3 = 0.;
    double maxKg = 0.;
    double maxM3 = 0.;
    double loadedKg = 0.;
    double loadedM3 = 0.;
    double committedKg = 0.;
    double committedM3 = 0.;
    // Route estimates are elapsed from now. Deadlines are absolute world-clock seconds.
    double secondsToPickup = -1.;
    double secondsToDeliver = -1.;
    double pickupDeadline = 0.;
    double deliveryDeadline = 0.;
    double scheduledDeliveryStart = 0.;
    std::int64_t walletCents = 0;
    std::int64_t upfrontCents = 0;
    std::int64_t estimatedCostCents = 0;
    std::int64_t rewardCents = 0;
    std::int64_t futurePaymentCents = 0;
    bool longEmptyRepositioning = false;
    bool limitedRouteAlternatives = false;
    bool highFinancialExposure = false;
};

struct EligibilityResult
{
    Status status = Status::Unknown;
    std::vector<Reason> blocking;
    std::vector<Reason> warnings;
    std::vector<Reason> unknown;
    double evaluatedAt = 0.;
    std::int32_t contractVersion = 0;
    std::int32_t quoteVersion = 0;
    std::int32_t carrierProfileVersion = 0;
    std::int32_t vehicleProfileVersion = 0;
    double remainingKg = 0.;
    double remainingM3 = 0.;
    std::int64_t estimatedCostCents = 0;
    std::int64_t upfrontCents = 0;

    bool CanAccept() const { return status == Status::Eligible || status == Status::EligibleWithWarnings; }
};

inline EligibilityResult EvaluateEligibility(const EligibilityInput& Input)
{
    EligibilityResult Result;
    Result.evaluatedAt = Input.now;
    Result.contractVersion = Input.contractVersion;
    Result.quoteVersion = Input.quoteVersion;
    Result.carrierProfileVersion = Input.carrierProfileVersion;
    Result.vehicleProfileVersion = Input.vehicleProfileVersion;
    Result.estimatedCostCents = Input.estimatedCostCents;
    Result.upfrontCents = Input.upfrontCents;

    switch (Input.offer)
    {
        case OfferState::Missing: Result.blocking.push_back(Reason::OfferMissing); break;
        case OfferState::Expired: Result.blocking.push_back(Reason::OfferExpired); break;
        case OfferState::Withdrawn: Result.blocking.push_back(Reason::OfferWithdrawn); break;
        case OfferState::Assigned: Result.blocking.push_back(Reason::AlreadyAssigned); break;
        case OfferState::Available:
            if (Input.offerExpiresAt > 0. && Input.now >= Input.offerExpiresAt)
                Result.blocking.push_back(Reason::OfferExpired);
            break;
    }
    if (!Result.blocking.empty())
    {
        Result.status = Status::Ineligible;
        return Result;
    }

    const auto Nonnegative = [](double Value) { return std::isfinite(Value) && Value >= 0.; };
    if (Input.units <= 0 || !Nonnegative(Input.now) || !Nonnegative(Input.offerExpiresAt) ||
        !Nonnegative(Input.massKg) || !Nonnegative(Input.volumeM3) ||
        !Nonnegative(Input.pickupDeadline) || !Nonnegative(Input.deliveryDeadline) ||
        !Nonnegative(Input.scheduledDeliveryStart) || Input.upfrontCents < 0 ||
        Input.estimatedCostCents < 0 || Input.futurePaymentCents < 0)
    {
        Result.blocking.push_back(Reason::InvalidTerms);
        Result.status = Status::Ineligible;
        return Result;
    }

    const auto Require = [&](bool Satisfied, Reason Why)
    {
        if (!Satisfied) Result.blocking.push_back(Why);
    };
    Require(Input.expectedContractVersion == Input.contractVersion, Reason::ContractVersionMismatch);
    Require(Input.expectedQuoteVersion == Input.quoteVersion, Reason::QuoteVersionMismatch);
    Require(Input.validCarrier, Reason::InvalidCarrier);
    Require(Input.validVehicle, Reason::InvalidVehicle);
    Require(Input.equipment, Reason::MissingEquipment);
    Require(Input.licenses, Reason::MissingLicense);
    Require(Input.career, Reason::CareerRequirement);
    Require(Input.withinActiveLimit, Reason::ActiveContractLimit);
    Require(Input.transportMode, Reason::UnsupportedTransportMode);
    Require(Input.facilities, Reason::FacilityUnavailable);
    Require(Input.scheduleCompatible, Reason::ScheduleConflict);
    Require(Input.insurance, Reason::UnsupportedInsurancePlan);
    Require(Input.inventory >= Input.units, Reason::InsufficientInventory);
    Require(Input.demand >= Input.units, Reason::InsufficientDemand);
    if (Input.upfrontCents > 0)
        Require(Input.walletCents >= Input.upfrontCents, Reason::InsufficientFunds);
    if (Input.route == Check::Fail) Result.blocking.push_back(Reason::UnreachableRoute);
    if (Input.route == Check::Unknown) Result.unknown.push_back(Reason::RouteUnknown);

    if (Nonnegative(Input.maxKg) && Nonnegative(Input.maxM3) &&
        Nonnegative(Input.loadedKg) && Nonnegative(Input.loadedM3) &&
        Nonnegative(Input.committedKg) && Nonnegative(Input.committedM3))
    {
        // Uncollected freight is counted only in the adapter's overlapping-leg commitment.
        const double RequiredKg = Input.partial ? Input.massKg / Input.units : Input.massKg;
        const double RequiredM3 = Input.partial ? Input.volumeM3 / Input.units : Input.volumeM3;
        const double AvailableKg = Input.maxKg - Input.loadedKg - Input.committedKg;
        const double AvailableM3 = Input.maxM3 - Input.loadedM3 - Input.committedM3;
        Require(RequiredKg <= AvailableKg + 1.e-6, Reason::InsufficientPayload);
        Require(RequiredM3 <= AvailableM3 + 1.e-6, Reason::InsufficientVolume);
        Result.remainingKg = std::max(0., AvailableKg - RequiredKg);
        Result.remainingM3 = std::max(0., AvailableM3 - RequiredM3);
        if ((Input.maxKg > 0. && Result.remainingKg < .1 * Input.maxKg) ||
            (Input.maxM3 > 0. && Result.remainingM3 < .1 * Input.maxM3))
            Result.warnings.push_back(Reason::EstimatedCapacityNearLimit);
    }
    else Result.unknown.push_back(Reason::CapacityUnknown);

    bool Tight = false;
    const auto CheckTime = [&](double Deadline, double Estimate, Reason Missed, Reason Unknown)
    {
        if (Deadline <= 0.) return;
        const double TimeLeft = Deadline - Input.now;
        if (TimeLeft < 0.) Result.blocking.push_back(Missed);
        else if (!Nonnegative(Estimate)) Result.unknown.push_back(Unknown);
        else if (Estimate > TimeLeft) Result.blocking.push_back(Missed);
        else if (Estimate > .75 * TimeLeft) Tight = true;
    };
    CheckTime(Input.pickupDeadline, Input.secondsToPickup, Reason::PickupDeadline, Reason::PickupEstimateUnknown);
    const double EarliestDelivery = Nonnegative(Input.secondsToDeliver)
        ? std::max(Input.secondsToDeliver, Input.scheduledDeliveryStart - Input.now) : Input.secondsToDeliver;
    if (Input.deliveryDeadline > 0. && Input.scheduledDeliveryStart > Input.deliveryDeadline)
        Result.blocking.push_back(Reason::DeliveryDeadline);
    else CheckTime(Input.deliveryDeadline, EarliestDelivery, Reason::DeliveryDeadline, Reason::DeliveryEstimateUnknown);
    if (Tight) Result.warnings.push_back(Reason::TightDeadline);
    if (Input.rewardCents < Input.estimatedCostCents) Result.warnings.push_back(Reason::LowExpectedProfit);
    if (Input.futurePaymentCents > 0 && Input.futurePaymentCents > Input.walletCents)
        Result.warnings.push_back(Reason::FuturePaymentExceedsBalance);
    if (Input.longEmptyRepositioning) Result.warnings.push_back(Reason::LongEmptyRepositioning);
    if (Input.limitedRouteAlternatives) Result.warnings.push_back(Reason::LimitedRouteAlternatives);
    if (Input.highFinancialExposure) Result.warnings.push_back(Reason::HighFinancialExposure);

    if (!Result.blocking.empty()) Result.status = Status::Ineligible;
    else if (!Result.unknown.empty()) Result.status = Status::Unknown;
    else if (!Result.warnings.empty()) Result.status = Status::EligibleWithWarnings;
    else Result.status = Status::Eligible;
    return Result;
}
} // namespace FreightAcceptance
