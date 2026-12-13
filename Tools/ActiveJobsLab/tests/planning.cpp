#include "../../../Source/StarProject/Logistics/ActiveJobPlanning.h"
#include "../../../Source/StarProject/Logistics/EconomyModel.h"

#include <array>
#include <cassert>
#include <chrono>
#include <iomanip>
#include <iostream>

namespace
{
using namespace ActiveJobs;

RouteEstimate Route(std::string_view from, std::string_view to)
{
    // Deterministic node coordinates, with the current portable economy model
    // used for surface-flight duration and cost. This is not a native export.
    constexpr std::array<std::pair<int, int>, 8> coordinates{{
        {0, 0}, {62, 16}, {10, 87}, {-62, 25}, {145, 104}, {31, -88}, {-84, -67}, {110, -31}
    }};
    const auto get = [&](std::string_view node)
    {
        if (node.size() != 1 || node[0] < 'A' || node[0] > 'H') return coordinates.size();
        return static_cast<std::size_t>(node[0] - 'A');
    };
    const auto a = get(from), b = get(to);
    if (a == coordinates.size() || b == coordinates.size()) return {};
    RouteEstimate result;
    result.status = RouteStatus::Reachable;
    if (a == b) return result;
    const auto& start = coordinates[a];
    const auto& end = coordinates[b];
    result.distanceKm = std::hypot(start.first - end.first, start.second - end.second);
    const bool quantum = result.distanceKm > 90.;
    const auto estimate = LogisticsEconomy::EstimateRoute({result.distanceKm, .25, 14., 5., 2.75, 2.2, 15., 4., quantum});
    result.manualKm = estimate.Flight.ManualKm;
    result.travelSeconds = estimate.Flight.Minutes * 60.;
    result.handlingSeconds = (estimate.TotalMinutes - estimate.Flight.Minutes) * 60.;
    result.costCents = LogisticsEconomy::Cents(LogisticsEconomy::TripCost(
        {15., 4., .8, 35., 180., 0.}, estimate.Flight));
    result.mode = quantum ? "SurfaceQuantumFlight" : "SurfaceManualFlight";
    result.reference = std::string(from) + "/" + std::string(to);
    return result;
}

PlanAction Pickup(const CargoSpec& cargo, int units)
{
    return {cargo.jobId, cargo.pickupNode, cargo.pickupNode + "/PICKUP", ActionType::Pickup, units, 0., 0., 10.};
}
PlanAction Delivery(const CargoSpec& cargo, int units, double deadline = 0.)
{
    return {cargo.jobId, cargo.deliveryNode, cargo.deliveryNode + "/DELIVERY", ActionType::Deliver, units, 0., deadline, 10.};
}
void CheckIssue(const PlanResult& result, std::string_view code)
{
    assert(!result.feasible);
    assert(std::any_of(result.issues.begin(), result.issues.end(), [&](const auto& issue) { return issue.code == code; }));
}

void Verify()
{
    const CargoSpec alpha{"Job/A", "A", "B", 2, 0, 60., .25};
    const CargoSpec beta{"Job/B", "A", "C", 2, 0, 50., .25};
    PlanInput test{"A", 100., 200., .8, {alpha, beta}, {}};
    test.actions = {Pickup(alpha, 2), Pickup(beta, 2), Delivery(alpha, 2), Delivery(beta, 2)};
    CheckIssue(EvaluatePlan(test, Route), "CapacityExceeded");
    test.actions = {Pickup(alpha, 2), Delivery(alpha, 2), Pickup(beta, 2), Delivery(beta, 2)};
    const auto sequential = EvaluatePlan(test, Route);
    assert(sequential.feasible && sequential.complete);
    assert(sequential.stops[0].kgBefore == 0. && sequential.stops[0].kgAfter == 120.);
    assert(sequential.stops[1].kgBefore == 120. && sequential.stops[1].kgAfter == 0.);
    assert(std::abs(sequential.distanceKm - sequential.emptyDistanceKm - sequential.loadedDistanceKm) < 1.e-6);
    assert(test.cargos[0].waitingUnits == 2 && test.cargos[1].aboardUnits == 0);

    const double late = sequential.stops[1].departure - 1.;
    test.actions[1].deadline = late;
    const auto missed = EvaluatePlan(test, Route);
    CheckIssue(missed, "DeadlineConflict");
    assert(missed.stops[1].risk == DeadlineRisk::PredictedLate && missed.lateJobs == 1 && missed.totalLateness == 1.);
    test.actions[1].deadline = 0.;
    const auto unknown = [](std::string_view from, std::string_view to) {
        if (to == "B") { RouteEstimate edge; edge.status = RouteStatus::Unsupported; return edge; }
        return Route(from, to);
    };
    CheckIssue(EvaluatePlan(test, unknown), "RouteUnsupported");

    test.actions = {Delivery(alpha, 1)};
    CheckIssue(EvaluatePlan(test, Route), "DeliveryBeforePickupOrDuplicate");
    test.actions = {Pickup(alpha, 2)};
    const auto incomplete = EvaluatePlan(test, Route);
    assert(incomplete.feasible && !incomplete.complete);

    test.cargos[0].dedicated = true;
    test.maxKg = 1000.;
    test.maxM3 = 10.;
    test.actions = {Pickup(alpha, 2), Pickup(beta, 1), Delivery(alpha, 2)};
    CheckIssue(EvaluatePlan(test, Route), "DedicatedConsolidationConflict");

    test.cargos = {alpha};
    test.actions = {Pickup(alpha, 1), Delivery(alpha, 1), Pickup(alpha, 1), Delivery(alpha, 1)};
    assert(EvaluatePlan(test, Route).complete);
    test.actions[1].deadline = 100.;
    test.actions[3].deadline = 100.;
    const auto lateParts = EvaluatePlan(test, Route);
    assert(lateParts.lateJobs == 1 && lateParts.totalLateness == -lateParts.stops[3].slack);
    test.actions[1].deadline = test.actions[3].deadline = 0.;
    test.cargos[0].partial = false;
    CheckIssue(EvaluatePlan(test, Route), "WholeDeliveryRequired");
    test.actions = {Pickup(alpha, 1), Pickup(alpha, 1), Delivery(alpha, 2)};
    assert(EvaluatePlan(test, Route).complete);

    test.startNode = "B";
    test.actions = {{alpha.jobId, alpha.pickupNode, "A/PICKUP", ActionType::Return, 1, 0., 0., 1.}};
    test.cargos[0].returning = true;
    test.cargos[0].waitingUnits = 0;
    test.cargos[0].aboardUnits = 1;
    const auto returned = EvaluatePlan(test, Route);
    assert(returned.complete && returned.stops.front().kgBefore == 60. && returned.stops.front().kgAfter == 0.);

    test = {"A", 100., 200., .8, {alpha, beta}, {Pickup(alpha, 2), Delivery(alpha, 2)}};
    const auto insertion = FindInsertion(test, {Pickup(beta, 2), Delivery(beta, 2)}, Route, Strategy::MinimumDistance);
    assert(insertion.found && insertion.result.complete && insertion.evaluated == 6);
    assert(test.actions.size() == 2 && test.cargos[0].aboardUnits == 0);
    const auto limited = FindInsertion(test, {Pickup(beta, 2), Delivery(beta, 2)}, Route, Strategy::Balanced, 1);
    assert(limited.found && limited.result.complete && limited.evaluated == 1);

    // Check deterministic and immutable decisions across a fixed generated sequence.
    for (int seed = 0; seed < 80; ++seed)
    {
        test.maxKg = 120. + seed;
        test.maxM3 = .5 + .01 * seed;
        const auto first = FindInsertion(test, {Pickup(beta, 2), Delivery(beta, 2)}, Route, Strategy::Balanced);
        const auto again = FindInsertion(test, {Pickup(beta, 2), Delivery(beta, 2)}, Route, Strategy::Balanced);
        assert(first.found == again.found && first.result.costCents == again.result.costCents);
        if (!first.found) continue;
        assert(first.result.complete && first.result.peakUtilization <= 1.00001);
        for (const auto& stop : first.result.stops)
            assert(stop.departure >= stop.arrival && stop.kgAfter <= test.maxKg && stop.m3After <= test.maxM3 + 1.e-6);
    }

    assert(AssessDeadline(100., 1000., 901., {200., 100.}) == DeadlineRisk::AtRisk);
    assert(AssessDeadline(100., 1000., 800., {200., 100.}) == DeadlineRisk::TightSchedule);
    assert(AssessDeadline(1001., 1000., 1100.) == DeadlineRisk::Overdue);
    assert(AssessDeadline(100., 1000., -1.) == DeadlineRisk::Unknown);
}

using Steps = std::vector<std::vector<PlanAction>>;
std::pair<PlanInput, Steps> Board(int size)
{
    PlanInput input{"A", 100., 200., 1.35, {}, {}};
    Steps steps;
    for (int i = 0; i < size; ++i)
    {
        const int from = (i * 3) % 8;
        const int to = (from + 1 + (i % 7)) % 8;
        const CargoSpec job{"Job/" + std::to_string(i), std::string(1, char('A' + from)),
            std::string(1, char('A' + to)), 1 + i % 2, 0, 47. + i % 7, .15 + (i % 4) * .04};
        input.cargos.push_back(job);
        // Deliberately configurable workload. A few contracts have tight deadlines.
        const double deadline = i == size - 1 && size > 1 ? 2500. + 140. * size : 5000. + 1950. * size;
        steps.push_back({Pickup(job, job.waitingUnits), Delivery(job, job.waitingUnits, deadline)});
    }
    return {std::move(input), std::move(steps)};
}

PlanResult Manual(PlanInput input, const Steps& steps)
{
    for (std::size_t phase = 0; phase < 2; ++phase)
        for (const auto& job : steps) input.actions.push_back(job[phase]);
    return EvaluatePlan(input, Route);
}

PlanResult Serial(PlanInput input, Steps steps, bool earliestDeadline)
{
    if (earliestDeadline)
        std::stable_sort(steps.begin(), steps.end(), [](const auto& left, const auto& right)
            { return left.back().deadline < right.back().deadline; });
    for (const auto& actions : steps) input.actions.insert(input.actions.end(), actions.begin(), actions.end());
    return EvaluatePlan(input, Route);
}

PlanResult Nearest(PlanInput input, const Steps& steps)
{
    std::vector<std::size_t> next(steps.size(), 0);
    std::string position = input.startNode;
    for (std::size_t count = 0; count < steps.size() * 2; ++count)
    {
        std::vector<std::pair<double, std::size_t>> candidates;
        for (std::size_t job = 0; job < steps.size(); ++job)
            if (next[job] < steps[job].size())
                candidates.emplace_back(Route(position, steps[job][next[job]].node).distanceKm, job);
        std::sort(candidates.begin(), candidates.end());
        bool selected = false;
        for (const auto& option : candidates)
        {
            const std::size_t job = option.second;
            input.actions.push_back(steps[job][next[job]]);
            if (EvaluatePlan(input, Route).feasible)
            {
                position = input.actions.back().node;
                ++next[job];
                selected = true;
                break;
            }
            input.actions.pop_back();
        }
        if (!selected) break;
    }
    return EvaluatePlan(input, Route);
}

PlanResult Local(PlanInput input, const Steps& steps)
{
    auto greedy = GreedyPlan(std::move(input), steps, Route, Strategy::DeadlinePriority);
    if (!greedy.found) return greedy.result;
    bool improved = true;
    for (int pass = 0; pass < 3 && improved; ++pass)
    {
        improved = false;
        for (std::size_t i = 1; i < greedy.plan.actions.size(); ++i)
        {
            std::swap(greedy.plan.actions[i-1], greedy.plan.actions[i]);
            auto candidate = EvaluatePlan(greedy.plan, Route);
            if (candidate.feasible && candidate.complete && candidate.distanceKm < greedy.result.distanceKm)
            {
                greedy.result = std::move(candidate);
                improved = true;
            }
            else std::swap(greedy.plan.actions[i-1], greedy.plan.actions[i]);
        }
    }
    return greedy.result;
}

PlanResult Exact(PlanInput input, const Steps& steps)
{
    PlanResult best;
    std::vector<std::size_t> next(steps.size(), 0);
    const auto enumerate = [&](const auto& self) -> void
    {
        if (input.actions.size() == 2 * steps.size())
        {
            auto candidate = EvaluatePlan(input, Route);
            if (candidate.feasible && candidate.complete && (!best.feasible || candidate.distanceKm < best.distanceKm))
                best = std::move(candidate);
            return;
        }
        for (std::size_t index = 0; index < steps.size(); ++index)
        {
            if (next[index] == 2) continue;
            input.actions.push_back(steps[index][next[index]++]);
            self(self);
            input.actions.pop_back();
            --next[index];
        }
    };
    enumerate(enumerate);
    return best;
}

template<class Planner>
void Measure(int count, std::string_view algorithm, Planner planner)
{
    const auto start = std::chrono::steady_clock::now();
    const auto result = planner();
    const auto duration = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - start).count();
    std::cout << count << ',' << algorithm << ',' << (result.feasible && result.complete ? 1 : 0) << ',' <<
        result.distanceKm << ',' << result.emptyDistanceKm << ',' << result.loadedDistanceKm << ',' <<
        result.costCents << ',' << result.completionTime << ',' << result.lateJobs << ',' <<
        result.peakUtilization * 100. << ',' << duration << '\n';
}

void Benchmark()
{
    std::cout << "jobs,algorithm,feasible,km,empty_km,loaded_km,cost_cents,finish_world_seconds,late_jobs,peak_percent,microseconds\n";
    std::cout << std::fixed << std::setprecision(2);
    for (const int count : {1, 3, 5, 10, 20})
    {
        const auto board = Board(count);
        const auto& input = board.first;
        const auto& steps = board.second;
        Measure(count, "manual", [&] { return Manual(input, steps); });
        Measure(count, "first-accepted-first-served", [&] { return Serial(input, steps, false); });
        Measure(count, "nearest-feasible", [&] { return Nearest(input, steps); });
        Measure(count, "earliest-deadline-first", [&] { return Serial(input, steps, true); });
        Measure(count, "greedy-insertion", [&] { return GreedyPlan(input, steps, Route, Strategy::DeadlinePriority).result; });
        Measure(count, "local-search", [&] { return Local(input, steps); });
        if (count <= 3) Measure(count, "exact-minimum-distance", [&] { return Exact(input, steps); });
    }
}
}

int main(int argc, char** argv)
{
    Verify();
    std::cout << "Active job planning checks passed.\n";
    if (argc > 1 && std::string_view(argv[1]) == "--benchmark") Benchmark();
}
