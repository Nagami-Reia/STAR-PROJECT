#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace ActiveJobs
{
enum class Stage { Reserved, InTransit, Returning, Delivered, Inspected, Settled, Cancelled, Failed };
enum class Lifecycle
{
    AwaitingPickup, PartiallyPickedUp, InTransit, PartiallyDelivered, AwaitingInspection,
    ReadyForSettlement, Completed, Cancelled, Failed, RecoveryRequired
};
enum class ObjectiveType
{
    TravelToPickup, PickUpCargo, TravelToDestination, DeliverCargo, CompleteInspection,
    AwaitSettlement, TravelToReturn, ReturnRejectedCargo, RecoverJob
};
enum class ObjectiveStatus { Locked, Available, Active, Completed, Blocked, Failed, Cancelled };

inline const char* MachineCode(Stage value)
{
    switch (value)
    {
        case Stage::Reserved: return "Reserved";
        case Stage::InTransit: return "InTransit";
        case Stage::Returning: return "Returning";
        case Stage::Delivered: return "Delivered";
        case Stage::Inspected: return "Inspected";
        case Stage::Settled: return "Settled";
        case Stage::Cancelled: return "Cancelled";
        case Stage::Failed: return "Failed";
    }
    return "Unknown";
}

inline const char* MachineCode(Lifecycle value)
{
    switch (value)
    {
        case Lifecycle::AwaitingPickup: return "AwaitingPickup";
        case Lifecycle::PartiallyPickedUp: return "PartiallyPickedUp";
        case Lifecycle::InTransit: return "InTransit";
        case Lifecycle::PartiallyDelivered: return "PartiallyDelivered";
        case Lifecycle::AwaitingInspection: return "AwaitingInspection";
        case Lifecycle::ReadyForSettlement: return "ReadyForSettlement";
        case Lifecycle::Completed: return "Completed";
        case Lifecycle::Cancelled: return "Cancelled";
        case Lifecycle::Failed: return "Failed";
        case Lifecycle::RecoveryRequired: return "RecoveryRequired";
    }
    return "Unknown";
}

inline const char* MachineCode(ObjectiveType value)
{
    switch (value)
    {
        case ObjectiveType::TravelToPickup: return "TravelToPickup";
        case ObjectiveType::PickUpCargo: return "PickUpCargo";
        case ObjectiveType::TravelToDestination: return "TravelToDestination";
        case ObjectiveType::DeliverCargo: return "DeliverCargo";
        case ObjectiveType::CompleteInspection: return "CompleteInspection";
        case ObjectiveType::AwaitSettlement: return "AwaitSettlement";
        case ObjectiveType::TravelToReturn: return "TravelToReturn";
        case ObjectiveType::ReturnRejectedCargo: return "ReturnRejectedCargo";
        case ObjectiveType::RecoverJob: return "RecoverJob";
    }
    return "Unknown";
}

inline const char* MachineCode(ObjectiveStatus value)
{
    switch (value)
    {
        case ObjectiveStatus::Locked: return "Locked";
        case ObjectiveStatus::Available: return "Available";
        case ObjectiveStatus::Active: return "Active";
        case ObjectiveStatus::Completed: return "Completed";
        case ObjectiveStatus::Blocked: return "Blocked";
        case ObjectiveStatus::Failed: return "Failed";
        case ObjectiveStatus::Cancelled: return "Cancelled";
    }
    return "Unknown";
}

struct JobEvidence
{
    std::string id;
    std::string origin;
    std::string destination;
    std::string pickupPoint;
    std::string deliveryPoint;
    Stage stage = Stage::Reserved;
    int total = 0;
    int waiting = 0;
    int aboard = 0;
    int delivered = 0;
    int pickedUp = 0;
    int returned = 0;
    bool atPickup = false;
    bool atDelivery = false;
    bool partial = true;
    bool pickupRouteAvailable = true;
    bool deliveryRouteAvailable = true;
    bool vehicleAvailable = true;
    double now = 0.;
    double pickupDeadline = 0.;
    double deliveryDeadline = 0.;
    double earliestDelivery = 0.;
    std::string settlementReference;
    std::string returnReason;
    std::vector<std::string> waitingCargo;
    std::vector<std::string> aboardCargo;
    std::vector<std::string> deliveredCargo;
    std::vector<std::string> returnedCargo;
};

struct Objective
{
    std::string id;
    ObjectiveType type = ObjectiveType::RecoverJob;
    ObjectiveStatus status = ObjectiveStatus::Locked;
    std::string targetNode;
    std::string targetPoint;
    int required = 1;
    int completed = 0;
    std::vector<std::string> prerequisites;
    // A positive threshold admits partial evidence. Zero requires completion.
    std::vector<int> prerequisiteMinimums;
    std::vector<std::string> cargoReferences;
    std::vector<std::string> completionReferences;
    double earliestStart = 0.;
    double deadline = 0.;
    std::string evidence;
    std::string reason;
};

struct NextAction
{
    std::string objectiveId;
    ObjectiveType type = ObjectiveType::RecoverJob;
    std::string targetNode;
    std::string targetPoint;
    std::string descriptionKey;
    std::string interaction;
    double deadline = 0.;
    double earliestStart = 0.;
    std::vector<std::string> blocking;
    std::vector<std::string> warnings;
};

struct JobView
{
    Lifecycle lifecycle = Lifecycle::RecoveryRequired;
    std::vector<Objective> objectives;
    std::optional<NextAction> nextAction;
};

inline bool IsValidObjectiveGraph(const std::vector<Objective>& objectives)
{
    std::unordered_map<std::string, std::size_t> index;
    for (std::size_t i = 0; i < objectives.size(); ++i)
    {
        const auto& objective = objectives[i];
        if (objective.id.empty() || !index.emplace(objective.id, i).second ||
            objective.required <= 0 || objective.completed < 0 || objective.completed > objective.required ||
            (!objective.prerequisiteMinimums.empty() &&
                objective.prerequisiteMinimums.size() != objective.prerequisites.size())) return false;
    }

    std::vector<std::vector<std::size_t>> dependents(objectives.size());
    std::vector<std::size_t> indegree(objectives.size());
    std::vector<std::size_t> ready;
    for (std::size_t i = 0; i < objectives.size(); ++i)
    {
        const auto& objective = objectives[i];
        std::unordered_set<std::string> seen;
        for (std::size_t j = 0; j < objective.prerequisites.size(); ++j)
        {
            const auto& prerequisite = objective.prerequisites[j];
            const auto found = index.find(prerequisite);
            if (found == index.end() || !seen.insert(prerequisite).second) return false;
            if (!objective.prerequisiteMinimums.empty() &&
                (objective.prerequisiteMinimums[j] < 0 ||
                    objective.prerequisiteMinimums[j] > objectives[found->second].required)) return false;
            dependents[found->second].push_back(i);
            ++indegree[i];
        }
        if (indegree[i] == 0) ready.push_back(i);
    }

    // Keep insertion order deterministic while testing for a cycle.
    for (std::size_t i = 0; i < ready.size(); ++i)
        for (const auto dependent : dependents[ready[i]])
            if (--indegree[dependent] == 0) ready.push_back(dependent);
    return ready.size() == objectives.size();
}

inline bool ObjectivePrerequisitesMet(const Objective& objective, const std::vector<Objective>& objectives)
{
    if (!objective.prerequisiteMinimums.empty() && objective.prerequisiteMinimums.size() != objective.prerequisites.size())
        return false;
    for (std::size_t i = 0; i < objective.prerequisites.size(); ++i)
    {
        const auto prerequisite = std::find_if(objectives.begin(), objectives.end(),
            [&](const Objective& item) { return item.id == objective.prerequisites[i]; });
        if (prerequisite == objectives.end()) return false;
        const int minimum = objective.prerequisiteMinimums.empty() ? 0 : objective.prerequisiteMinimums[i];
        if (minimum > 0 ? prerequisite->completed < minimum : prerequisite->status != ObjectiveStatus::Completed)
            return false;
    }
    return true;
}

inline bool IsActionable(const Objective& objective, const std::vector<Objective>& objectives)
{
    return (objective.status == ObjectiveStatus::Available || objective.status == ObjectiveStatus::Active) &&
        ObjectivePrerequisitesMet(objective, objectives);
}

namespace ObjectiveDetail
{
inline std::string Id(const JobEvidence& job, ObjectiveType type)
{
    return job.id + "/objective/" + MachineCode(type);
}

inline Objective Make(const JobEvidence& job, ObjectiveType type, bool destination, int quantity = 1)
{
    Objective result;
    result.id = Id(job, type);
    result.type = type;
    result.targetNode = destination ? job.destination : job.origin;
    result.targetPoint = destination ? job.deliveryPoint : job.pickupPoint;
    result.required = quantity;
    result.deadline = destination ? job.deliveryDeadline : job.pickupDeadline;
    return result;
}

inline void Require(Objective& action, const Objective& prior, int units = 0)
{
    action.prerequisites.push_back(prior.id);
    action.prerequisiteMinimums.push_back(units);
}

inline void Complete(Objective& action, std::string evidence)
{
    action.status = ObjectiveStatus::Completed;
    action.completed = action.required;
    action.evidence = std::move(evidence);
}

inline void Block(Objective& action, std::string reason)
{
    action.status = ObjectiveStatus::Blocked;
    action.reason = std::move(reason);
}

inline void Route(Objective& action, bool arrived, bool routeAvailable, bool vehicleAvailable)
{
    if (arrived) Complete(action, "VerifiedFacilityArrival");
    else if (!vehicleAvailable) Block(action, "VehicleUnavailable");
    else if (!routeAvailable) Block(action, "RouteUnavailable");
    else action.status = ObjectiveStatus::Available;
}

inline NextAction Action(const Objective& objective, double clock)
{
    NextAction result;
    result.objectiveId = objective.id;
    result.type = objective.type;
    result.targetNode = objective.targetNode;
    result.targetPoint = objective.targetPoint;
    result.descriptionKey = std::string("ActiveJobs.") + MachineCode(objective.type);
    result.deadline = objective.deadline;
    result.earliestStart = objective.earliestStart;
    switch (objective.type)
    {
        case ObjectiveType::TravelToPickup:
        case ObjectiveType::TravelToDestination:
        case ObjectiveType::TravelToReturn: result.interaction = "NavigateToFacility"; break;
        case ObjectiveType::PickUpCargo: result.interaction = "CollectCargo"; break;
        case ObjectiveType::DeliverCargo: result.interaction = objective.reason == "DeliveryWindowNotOpen"
            ? "AwaitDeliveryWindow" : "DeliverCargo"; break;
        case ObjectiveType::CompleteInspection: result.interaction = "AwaitInspection"; break;
        case ObjectiveType::AwaitSettlement: result.interaction = "AwaitSettlement"; break;
        case ObjectiveType::ReturnRejectedCargo: result.interaction = "ReturnCargo"; break;
        case ObjectiveType::RecoverJob: result.interaction = "ReviewOperationalException"; break;
    }
    if (!objective.reason.empty() && objective.status == ObjectiveStatus::Blocked)
        result.blocking.push_back(objective.reason);
    if (result.deadline > 0. && clock > result.deadline) result.warnings.push_back("Overdue");
    return result;
}

inline bool Valid(const JobEvidence& job)
{
    const auto validClock = [](double value) { return std::isfinite(value) && value >= 0.; };
    if (job.id.empty() || job.origin.empty() || job.destination.empty() || job.total <= 0 ||
        job.waiting < 0 || job.aboard < 0 || job.delivered < 0 || job.pickedUp < 0 || job.returned < 0 ||
        job.total < job.pickedUp || static_cast<std::int64_t>(job.waiting) + job.aboard + job.delivered > job.total ||
        static_cast<std::int64_t>(job.aboard) + job.delivered + job.returned > job.pickedUp ||
        !validClock(job.now) || !validClock(job.pickupDeadline) || !validClock(job.deliveryDeadline) ||
        !validClock(job.earliestDelivery)) return false;
    switch (job.stage)
    {
        case Stage::Reserved: return job.waiting == job.total && job.pickedUp == 0;
        case Stage::InTransit: return job.pickedUp > 0 && job.returned == 0 &&
            job.waiting + job.aboard + job.delivered == job.total && job.pickedUp == job.aboard + job.delivered;
        case Stage::Returning: return job.aboard > 0 && job.pickedUp == job.aboard + job.delivered + job.returned;
        case Stage::Delivered:
        case Stage::Inspected:
        case Stage::Settled:
        case Stage::Failed: return job.delivered == job.total;
        case Stage::Cancelled: return job.aboard == 0;
        default: return true;
    }
}
} // namespace ObjectiveDetail

inline JobView ProjectJob(const JobEvidence& job)
{
    using namespace ObjectiveDetail;
    using Type = ObjectiveType;
    using Status = ObjectiveStatus;
    JobView view;
    if (!Valid(job))
    {
        auto recovery = Make(job, Type::RecoverJob, false);
        Block(recovery, "InvalidCargoOrJobReference");
        recovery.deadline = 0.;
        view.nextAction = Action(recovery, job.now);
        view.objectives.push_back(std::move(recovery));
        return view;
    }

    const bool returning = job.stage == Stage::Returning;
    const bool cancelled = job.stage == Stage::Cancelled;
    const bool normalExecution = job.stage == Stage::Reserved || job.stage == Stage::InTransit;
    const bool allDelivered = job.delivered == job.total;
    const bool deliveryPossible = job.aboard > 0 &&
        (job.partial || job.aboard + job.delivered == job.total);

    switch (job.stage)
    {
        case Stage::Reserved: view.lifecycle = Lifecycle::AwaitingPickup; break;
        case Stage::InTransit:
            view.lifecycle = job.delivered > 0 ? Lifecycle::PartiallyDelivered :
                job.waiting > 0 && job.pickedUp > 0 ? Lifecycle::PartiallyPickedUp : Lifecycle::InTransit;
            break;
        case Stage::Returning: view.lifecycle = Lifecycle::RecoveryRequired; break;
        case Stage::Delivered: view.lifecycle = Lifecycle::AwaitingInspection; break;
        case Stage::Inspected: view.lifecycle = Lifecycle::ReadyForSettlement; break;
        case Stage::Settled: view.lifecycle = Lifecycle::Completed; break;
        case Stage::Cancelled: view.lifecycle = Lifecycle::Cancelled; break;
        case Stage::Failed: view.lifecycle = Lifecycle::Failed; break;
    }

    auto toPickup = Make(job, Type::TravelToPickup, false);
    auto pickup = Make(job, Type::PickUpCargo, false, job.total);
    Require(pickup, toPickup);
    pickup.completed = job.pickedUp;
    pickup.cargoReferences = job.waitingCargo;
    pickup.completionReferences = job.aboardCargo;
    pickup.completionReferences.insert(pickup.completionReferences.end(), job.deliveredCargo.begin(), job.deliveredCargo.end());
    pickup.completionReferences.insert(pickup.completionReferences.end(), job.returnedCargo.begin(), job.returnedCargo.end());
    if (job.pickedUp == job.total)
    {
        Complete(toPickup, "ConfirmedPickupCustody");
        Complete(pickup, "ConfirmedPickupCustody");
    }
    else if (normalExecution)
    {
        Route(toPickup, job.atPickup, job.pickupRouteAvailable, job.vehicleAvailable);
        if (job.atPickup && job.waiting > 0)
        {
            if (job.vehicleAvailable) pickup.status = job.pickedUp > 0 ? Status::Active : Status::Available;
            else Block(pickup, "VehicleUnavailable");
        }
        if (job.pickedUp > 0) pickup.evidence = "ConfirmedPartialPickupCustody";
    }

    auto toDelivery = Make(job, Type::TravelToDestination, true);
    auto deliver = Make(job, Type::DeliverCargo, true, job.total);
    Require(toDelivery, pickup, job.partial ? 1 : job.total);
    Require(deliver, toDelivery);
    deliver.earliestStart = job.earliestDelivery;
    deliver.completed = job.delivered;
    deliver.cargoReferences = job.aboardCargo;
    deliver.completionReferences = job.deliveredCargo;
    if (allDelivered)
    {
        Complete(toDelivery, "ConfirmedDeliveryCustody");
        Complete(deliver, "ConfirmedDeliveryCustody");
    }
    else if (normalExecution && deliveryPossible)
    {
        Route(toDelivery, job.atDelivery, job.deliveryRouteAvailable, job.vehicleAvailable);
        if (job.atDelivery)
        {
            if (!job.vehicleAvailable) Block(deliver, "VehicleUnavailable");
            else if (job.now < job.earliestDelivery) Block(deliver, "DeliveryWindowNotOpen");
            else deliver.status = job.delivered > 0 ? Status::Active : Status::Available;
        }
    }
    if (!allDelivered && job.delivered > 0) deliver.evidence = "ConfirmedPartialDeliveryCustody";

    auto inspection = Make(job, Type::CompleteInspection, true);
    Require(inspection, deliver);
    auto settlement = Make(job, Type::AwaitSettlement, true);
    settlement.deadline = 0.;
    Require(settlement, inspection);
    if (job.stage == Stage::Delivered) inspection.status = Status::Available;
    if (job.stage == Stage::Inspected || job.stage == Stage::Settled || job.stage == Stage::Failed)
    {
        Complete(inspection, "InspectionRecorded");
        settlement.status = Status::Available;
    }
    if (job.stage == Stage::Settled)
        Complete(settlement, job.settlementReference.empty() ? "SettlementRecorded" : job.settlementReference);
    if (job.stage == Stage::Failed)
    {
        settlement.status = Status::Failed;
        settlement.evidence = job.settlementReference;
        settlement.reason = "ContractFailed";
    }

    view.objectives = {std::move(toPickup), std::move(pickup), std::move(toDelivery),
        std::move(deliver), std::move(inspection), std::move(settlement)};

    if (returning || cancelled)
    {
        for (auto& objective : view.objectives)
            if (objective.status != Status::Completed) objective.status = Status::Cancelled;
        if (returning || job.returned > 0)
        {
            auto toReturn = Make(job, Type::TravelToReturn, false);
            auto discharge = Make(job, Type::ReturnRejectedCargo, false, std::max(1, job.aboard + job.returned));
            toReturn.deadline = discharge.deadline = 0.;
            discharge.completed = job.returned;
            discharge.cargoReferences = job.aboardCargo;
            discharge.completionReferences = job.returnedCargo;
            discharge.evidence = job.returned > 0 ? "ConfirmedReturnCustody" : std::string{};
            Require(discharge, toReturn);
            if (cancelled)
            {
                Complete(toReturn, "ConfirmedReturnCustody");
                Complete(discharge, "ConfirmedReturnCustody");
            }
            else
            {
                Route(toReturn, job.atPickup, job.pickupRouteAvailable, job.vehicleAvailable);
                if (job.atPickup && job.aboard > 0)
                {
                    if (job.vehicleAvailable) discharge.status = job.returned > 0 ? Status::Active : Status::Available;
                    else Block(discharge, "VehicleUnavailable");
                }
            }
            view.objectives.push_back(std::move(toReturn));
            view.objectives.push_back(std::move(discharge));
        }
    }

    // Deliver an available load first to free capacity. If it is blocked,
    // a viable pickup may still make progress on another leg of this job.
    static constexpr Type priority[] = {Type::ReturnRejectedCargo, Type::TravelToReturn,
        Type::DeliverCargo, Type::TravelToDestination, Type::PickUpCargo, Type::TravelToPickup,
        Type::CompleteInspection, Type::AwaitSettlement};

    const auto select = [&](bool blocked) -> const Objective*
    {
        for (const auto type : priority)
            for (const auto& objective : view.objectives)
                if (objective.type == type && (blocked
                    ? objective.status == Status::Blocked && ObjectivePrerequisitesMet(objective, view.objectives)
                    : IsActionable(objective, view.objectives)))
                    return &objective;
        return nullptr;
    };
    if (const auto* action = select(false))
        view.nextAction = Action(*action, job.now);
    else if (const auto* blocked = select(true))
        view.nextAction = Action(*blocked, job.now);
    else if (view.lifecycle == Lifecycle::RecoveryRequired || normalExecution)
    {
        auto recovery = Make(job, Type::RecoverJob, false);
        recovery.deadline = 0.;
        Block(recovery, "NoActionableCustody");
        view.nextAction = Action(recovery, job.now);
        view.objectives.push_back(std::move(recovery));
        view.lifecycle = Lifecycle::RecoveryRequired;
    }
    if (returning && view.nextAction && !job.returnReason.empty())
        view.nextAction->warnings.push_back(job.returnReason);
    return view;
}
} // namespace ActiveJobs
