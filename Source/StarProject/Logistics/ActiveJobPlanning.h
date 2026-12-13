#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ActiveJobs
{
enum class ActionType { Pickup, Deliver, Return };
enum class RouteStatus { Reachable, Unreachable, Unsupported, Unknown };
enum class Strategy { MinimumDistance, MinimumCost, MinimumTime, DeadlinePriority, Balanced };
enum class DeadlineRisk { OnSchedule, TightSchedule, AtRisk, PredictedLate, Overdue, Unknown };

struct DeadlineThresholds
{
    double tightSeconds = 900.;
    double atRiskSeconds = 300.;
};

inline DeadlineRisk AssessDeadline(double now, double deadline, double completion, DeadlineThresholds thresholds = {})
{
    if (!std::isfinite(now) || !std::isfinite(deadline) || deadline <= 0.) return DeadlineRisk::Unknown;
    if (now > deadline) return DeadlineRisk::Overdue;
    if (!std::isfinite(completion) || completion < now) return DeadlineRisk::Unknown;
    const double slack = deadline - completion;
    if (slack < 0.) return DeadlineRisk::PredictedLate;
    if (slack <= thresholds.atRiskSeconds) return DeadlineRisk::AtRisk;
    if (slack <= thresholds.tightSeconds) return DeadlineRisk::TightSchedule;
    return DeadlineRisk::OnSchedule;
}

struct RouteEstimate
{
    RouteStatus status = RouteStatus::Unknown;
    double distanceKm = 0.;
    double manualKm = 0.;
    double travelSeconds = 0.;
    double handlingSeconds = 0.;
    std::int64_t costCents = 0;
    std::string mode;
    std::string reference;
};

struct CargoSpec
{
    std::string jobId;
    std::string pickupNode;
    std::string deliveryNode;
    int waitingUnits = 0;
    int aboardUnits = 0;
    double unitKg = 0.;
    double unitM3 = 0.;
    bool partial = true;
    bool dedicated = false;
    bool returning = false;
    bool compatible = true;
};

struct PlanAction
{
    std::string jobId;
    std::string node;
    std::string point;
    ActionType type = ActionType::Pickup;
    int units = 0;
    double earliest = 0.;
    double deadline = 0.;
    double handlingSeconds = 0.;
};

struct PlanInput
{
    std::string startNode;
    double now = 0.;
    double maxKg = 0.;
    double maxM3 = 0.;
    std::vector<CargoSpec> cargos;
    std::vector<PlanAction> actions;
    double otherKg = 0.;
    double otherM3 = 0.;
};

struct PlanStop
{
    PlanAction action;
    RouteEstimate route;
    double arrival = 0.;
    double departure = 0.;
    double waitingSeconds = 0.;
    double kgBefore = 0.;
    double m3Before = 0.;
    double kgAfter = 0.;
    double m3After = 0.;
    double remainingKg = 0.;
    double remainingM3 = 0.;
    double slack = 0.;
    DeadlineRisk risk = DeadlineRisk::Unknown;
};

struct PlanIssue
{
    std::size_t actionIndex = 0;
    std::string jobId;
    std::string code;
};

struct PlanResult
{
    bool feasible = false;
    bool complete = false;
    double completionTime = 0.;
    double distanceKm = 0.;
    double manualKm = 0.;
    double travelSeconds = 0.;
    double handlingSeconds = 0.;
    double waitingSeconds = 0.;
    double totalLateness = 0.;
    std::int64_t costCents = 0;
    std::vector<PlanStop> stops;
    std::vector<PlanIssue> issues;
    double emptyDistanceKm = 0.;
    double loadedDistanceKm = 0.;
    double peakUtilization = 0.;
    std::size_t lateJobs = 0;
};

struct InsertionResult
{
    bool found = false;
    std::size_t evaluated = 0;
    PlanInput plan;
    PlanResult result;
    bool comparable = false;
    double additionalDistanceKm = 0.;
    double additionalSeconds = 0.;
    std::int64_t additionalCostCents = 0;
};

namespace PlanningDetail
{
inline bool Nonnegative(double value) { return std::isfinite(value) && value >= 0.; }

struct CargoBalance
{
    const CargoSpec* spec = nullptr;
    int waiting = 0;
    int aboard = 0;
};

inline const char* RouteIssue(RouteStatus status)
{
    switch (status)
    {
        case RouteStatus::Unreachable: return "RouteUnreachable";
        case RouteStatus::Unsupported: return "RouteUnsupported";
        default: return "RouteUnknown";
    }
}

inline double MinimumSlack(const PlanResult& result)
{
    double minimum = std::numeric_limits<double>::infinity();
    for (const auto& stop : result.stops)
        if (stop.action.deadline > 0.) minimum = std::min(minimum, stop.slack);
    return minimum;
}

inline bool Better(const PlanResult& candidate, const PlanResult& incumbent, Strategy strategy)
{
    switch (strategy)
    {
        case Strategy::MinimumDistance:
            if (candidate.distanceKm != incumbent.distanceKm) return candidate.distanceKm < incumbent.distanceKm;
            break;
        case Strategy::MinimumCost:
        case Strategy::Balanced:
            if (candidate.costCents != incumbent.costCents) return candidate.costCents < incumbent.costCents;
            break;
        case Strategy::MinimumTime:
            if (candidate.completionTime != incumbent.completionTime) return candidate.completionTime < incumbent.completionTime;
            break;
        case Strategy::DeadlinePriority:
            if (MinimumSlack(candidate) != MinimumSlack(incumbent)) return MinimumSlack(candidate) > MinimumSlack(incumbent);
            break;
    }
    if (candidate.completionTime != incumbent.completionTime) return candidate.completionTime < incumbent.completionTime;
    if (candidate.distanceKm != incumbent.distanceKm) return candidate.distanceKm < incumbent.distanceKm;
    return candidate.costCents < incumbent.costCents;
}
}

// The plan evaluates immutable evidence. Route lookups return estimates from an adapter.
// Each step uses absolute world seconds for its earliest time and deadline, with zero meaning absent.
template<class RouteLookup>
PlanResult EvaluatePlan(const PlanInput& input, const RouteLookup& lookup, DeadlineThresholds thresholds = {})
{
    using namespace PlanningDetail;
    constexpr double tolerance = 1.e-6;
    PlanResult result;
    result.completionTime = input.now;
    if (input.startNode.empty() || !Nonnegative(input.now) || !Nonnegative(input.maxKg) || !Nonnegative(input.maxM3) ||
        !Nonnegative(input.otherKg) || !Nonnegative(input.otherM3))
    {
        result.issues.push_back({0, {}, "InvalidVehicleOrStart"});
        return result;
    }

    std::map<std::string_view, CargoBalance> balances;
    double kg = input.otherKg, m3 = input.otherM3;
    int occupiedJobs = 0;
    const CargoSpec* dedicated = nullptr;
    const bool externalLoad = input.otherKg > 0. || input.otherM3 > 0.;
    for (const auto& cargo : input.cargos)
    {
        if (cargo.jobId.empty() || cargo.pickupNode.empty() || cargo.deliveryNode.empty() ||
            cargo.waitingUnits < 0 || cargo.aboardUnits < 0 || (cargo.returning && cargo.waitingUnits > 0) ||
            !Nonnegative(cargo.unitKg) || !Nonnegative(cargo.unitM3) ||
            !balances.emplace(cargo.jobId, CargoBalance{&cargo, cargo.waitingUnits, cargo.aboardUnits}).second)
        {
            result.issues.push_back({0, cargo.jobId, "InvalidCargoSpecification"});
            return result;
        }
        kg += cargo.unitKg * cargo.aboardUnits;
        m3 += cargo.unitM3 * cargo.aboardUnits;
        if (cargo.aboardUnits > 0)
        {
            ++occupiedJobs;
            if (cargo.dedicated && !cargo.returning) dedicated = &cargo;
        }
    }

    const auto readCapacity = [&]()
    {
        if (kg > input.maxKg + tolerance || m3 > input.maxM3 + tolerance) return false;
        const double massUse = input.maxKg > 0. ? kg / input.maxKg : 0.;
        const double volumeUse = input.maxM3 > 0. ? m3 / input.maxM3 : 0.;
        result.peakUtilization = std::max({result.peakUtilization, massUse, volumeUse});
        return true;
    };
    if (!readCapacity()) result.issues.push_back({0, {}, "InitialCapacityExceeded"});
    if (dedicated && (occupiedJobs > 1 || externalLoad)) result.issues.push_back({0, dedicated->jobId, "InitialDedicatedConflict"});
    if (!result.issues.empty()) return result;

    std::string_view node = input.startNode;
    std::map<std::string_view, double> late;
    result.stops.reserve(input.actions.size());
    for (std::size_t index = 0; index < input.actions.size(); ++index)
    {
        const auto& action = input.actions[index];
        const auto issue = [&](const char* code) { result.issues.push_back({index, action.jobId, code}); };
        const auto found = balances.find(action.jobId);
        if (found == balances.end())
        {
            issue("UnknownJob");
            return result;
        }
        auto& current = found->second;
        const auto& cargo = *current.spec;
        const bool loading = action.type == ActionType::Pickup;
        const bool returning = action.type == ActionType::Return;
        if (action.units <= 0 || action.node != (action.type == ActionType::Deliver ? cargo.deliveryNode : cargo.pickupNode) ||
            !Nonnegative(action.earliest) || !Nonnegative(action.deadline) || !Nonnegative(action.handlingSeconds) ||
            returning != cargo.returning || (!returning && !cargo.compatible))
        {
            issue("InvalidActionOrIncompatible");
            return result;
        }
        if (loading && (action.units > current.waiting || current.aboard > std::numeric_limits<int>::max() - action.units))
        {
            issue("PickupUnitsUnavailable");
            return result;
        }
        if (!loading && action.units > current.aboard)
        {
            issue("DeliveryBeforePickupOrDuplicate");
            return result;
        }
        // Native freight allows serial pickup even for an all-at-once delivery.
        if (!loading && !returning && !cargo.partial && (current.waiting > 0 || action.units != current.aboard))
        {
            issue("WholeDeliveryRequired");
            return result;
        }
        if (loading && ((dedicated && dedicated != &cargo) ||
            (cargo.dedicated && (occupiedJobs > (current.aboard > 0 ? 1 : 0) || externalLoad))))
        {
            issue("DedicatedConsolidationConflict");
            return result;
        }

        RouteEstimate route;
        if (node == action.node) route.status = RouteStatus::Reachable;
        else route = lookup(node, action.node);
        if (route.status != RouteStatus::Reachable)
        {
            issue(RouteIssue(route.status));
            return result;
        }
        if (!Nonnegative(route.distanceKm) || !Nonnegative(route.manualKm) || !Nonnegative(route.travelSeconds) ||
            !Nonnegative(route.handlingSeconds) || route.costCents < 0 ||
            result.costCents > std::numeric_limits<std::int64_t>::max() - route.costCents)
        {
            issue("InvalidRouteEstimate");
            return result;
        }

        PlanStop stop;
        stop.action = action;
        stop.route = std::move(route);
        stop.arrival = result.completionTime + stop.route.travelSeconds;
        stop.waitingSeconds = std::max(0., action.earliest - stop.arrival);
        stop.departure = stop.arrival + stop.waitingSeconds + stop.route.handlingSeconds + action.handlingSeconds;
        stop.kgBefore = kg;
        stop.m3Before = m3;
        const bool loadedLeg = occupiedJobs > 0 || externalLoad;
        if (loading)
        {
            if (current.aboard == 0) ++occupiedJobs;
            current.aboard += action.units;
            current.waiting -= action.units;
            kg += cargo.unitKg * action.units;
            m3 += cargo.unitM3 * action.units;
            if (cargo.dedicated) dedicated = &cargo;
        }
        else
        {
            current.aboard -= action.units;
            kg = std::max(0., kg - cargo.unitKg * action.units);
            m3 = std::max(0., m3 - cargo.unitM3 * action.units);
            if (current.aboard == 0)
            {
                --occupiedJobs;
                if (dedicated == &cargo) dedicated = nullptr;
            }
        }
        stop.kgAfter = kg;
        stop.m3After = m3;
        stop.remainingKg = std::max(0., input.maxKg - kg);
        stop.remainingM3 = std::max(0., input.maxM3 - m3);
        stop.risk = AssessDeadline(input.now, action.deadline, stop.departure, thresholds);
        if (action.deadline > 0.)
        {
            stop.slack = action.deadline - stop.departure;
            if (stop.slack < 0.)
            {
                issue("DeadlineConflict");
                auto& jobLateness = late[action.jobId];
                const double excess = -stop.slack;
                result.totalLateness += std::max(0., excess - jobLateness);
                jobLateness = std::max(jobLateness, excess);
                result.lateJobs = late.size();
            }
        }

        result.completionTime = stop.departure;
        result.distanceKm += stop.route.distanceKm;
        result.manualKm += stop.route.manualKm;
        result.travelSeconds += stop.route.travelSeconds;
        result.handlingSeconds += stop.route.handlingSeconds + action.handlingSeconds;
        result.waitingSeconds += stop.waitingSeconds;
        result.costCents += stop.route.costCents;
        (loadedLeg ? result.loadedDistanceKm : result.emptyDistanceKm) += stop.route.distanceKm;
        result.stops.push_back(std::move(stop));
        if (!Nonnegative(result.completionTime) || !Nonnegative(result.distanceKm) || !Nonnegative(result.manualKm))
        {
            issue("PlanOverflow");
            return result;
        }
        if (!readCapacity())
        {
            issue("CapacityExceeded");
            return result;
        }
        node = action.node;
    }

    result.feasible = result.issues.empty();
    result.complete = std::all_of(balances.begin(), balances.end(), [](const auto& entry)
        { return entry.second.waiting == 0 && entry.second.aboard == 0; });
    return result;
}

// Preserve the order of incumbent steps and of new steps. Test sequential
// execution first; bounded interleaving then explores opportunities to share legs.
template<class RouteLookup>
InsertionResult FindInsertion(const PlanInput& base, const std::vector<PlanAction>& steps, const RouteLookup& lookup,
    Strategy strategy = Strategy::Balanced, std::size_t maxEvaluations = 4000)
{
    InsertionResult output;
    if (steps.empty() || maxEvaluations == 0) return output;
    std::map<std::pair<std::string, std::string>, RouteEstimate> routes;
    PlanInput candidate = base;
    candidate.actions.reserve(base.actions.size() + steps.size());
    const auto cached = [&](std::string_view from, std::string_view to)
    {
        auto [it, inserted] = routes.try_emplace(std::make_pair(std::string(from), std::string(to)));
        if (inserted) it->second = lookup(from, to);
        return it->second;
    };
    const auto evaluate = [&](const std::vector<std::size_t>& positions)
    {
        candidate.actions.clear();
        std::size_t inserted = 0;
        for (std::size_t index = 0; index <= base.actions.size(); ++index)
        {
            while (inserted < positions.size() && positions[inserted] == index)
                candidate.actions.push_back(steps[inserted++]);
            if (index < base.actions.size()) candidate.actions.push_back(base.actions[index]);
        }
        ++output.evaluated;
        auto result = EvaluatePlan(candidate, cached);
        if ((result.feasible && (!output.found || PlanningDetail::Better(result, output.result, strategy))) ||
            (!output.found && output.evaluated == 1))
        {
            output.found = result.feasible;
            output.plan = candidate;
            output.result = std::move(result);
        }
    };

    const std::size_t tail = base.actions.size();
    evaluate(std::vector<std::size_t>(steps.size(), tail));
    std::vector<std::size_t> positions(steps.size(), 0);
    while (positions.front() != tail && output.evaluated < maxEvaluations)
    {
        evaluate(positions);
        auto last = std::find_if(positions.rbegin(), positions.rend(), [tail](std::size_t i) { return i < tail; });
        if (last == positions.rend()) break;
        const std::size_t next = *last + 1;
        std::fill(last.base() - 1, positions.end(), next);
    }
    return output;
}

template<class RouteLookup>
InsertionResult GreedyPlan(PlanInput input, std::vector<std::vector<PlanAction>> candidates, const RouteLookup& lookup,
    Strategy strategy = Strategy::Balanced, std::size_t maxEvaluations = 4000)
{
    if (strategy == Strategy::DeadlinePriority)
    {
        const auto deadline = [](const auto& steps)
        {
            double earliest = std::numeric_limits<double>::infinity();
            for (const auto& action : steps) if (action.deadline > 0.) earliest = std::min(earliest, action.deadline);
            return earliest;
        };
        std::stable_sort(candidates.begin(), candidates.end(),
            [&](const auto& left, const auto& right) { return deadline(left) < deadline(right); });
    }
    InsertionResult output;
    output.plan = std::move(input);
    for (std::size_t index = 0; index < candidates.size(); ++index)
    {
        if (candidates[index].empty()) continue;
        const std::size_t remaining = maxEvaluations - output.evaluated;
        // Reserve budget for later jobs, including the sequential fallback for each.
        const std::size_t allowance = remaining == 0 ? 0 :
            std::max<std::size_t>(1, remaining / (candidates.size() - index));
        auto inserted = FindInsertion(output.plan, candidates[index], lookup, strategy, allowance);
        output.evaluated += inserted.evaluated;
        if (inserted.found) output.plan = std::move(inserted.plan);
    }
    output.result = EvaluatePlan(output.plan, lookup);
    output.found = output.result.feasible && output.result.complete;
    return output;
}
}
