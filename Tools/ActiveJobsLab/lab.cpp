#include "../../Source/StarProject/Logistics/ActiveJobObjectives.h"
#include "../../Source/StarProject/Logistics/ActiveJobPlanning.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <fstream>
#include <cassert>
#include <iomanip>
#include <iostream>
#include <random>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace ActiveJobsLab
{
using namespace ActiveJobs;

constexpr const char* Nodes[] = {"Aster Transfer", "North Ridge Mine", "Meridian Processing", "Basin Depot"};
constexpr double Distances[4][4] = {{0., 447., 693., 762.}, {447., 0., 471., 920.},
    {693., 471., 0., 274.}, {762., 920., 274., 0.}};
constexpr std::array<const char*, 13> Scenarios{"Single contract", "Shared origin", "Return freight",
    "Capacity conflict", "Sequential feasibility", "Deadline conflict", "Dedicated shipment", "Partial delivery",
    "Cancellation", "Route failure", "Save and restore", "Duplicate evidence", "Market isolation"};
constexpr double MaxKg = 200.;
constexpr double MaxM3 = 1.4;

int NodeIndex(std::string_view node)
{
    const auto found = std::find(std::begin(Nodes),std::end(Nodes),node);
    return static_cast<int>(found - std::begin(Nodes));
}

RouteEstimate Route(std::string_view origin,std::string_view destination,bool available)
{
    const int from = NodeIndex(origin), to = NodeIndex(destination);
    RouteEstimate result{};
    result.status = RouteStatus::Unreachable;
    if (from == 4 || to == 4 || (!available && from != to)) return result;
    result.status = RouteStatus::Reachable;
    result.distanceKm = Distances[from][to];
    result.manualKm = from == to ? 0. : 14.;
    result.travelSeconds = from == to ? 0. : 300. + result.distanceKm / 4.;
    result.handlingSeconds = 0.;
    result.costCents = from == to ? 0 : static_cast<int>(5000. + result.distanceKm * 12.);
    result.mode = "Surface quantum flight";
    result.reference = std::to_string(from+1) + "/" + std::to_string(to+1);
    return result;
}

enum class Custody { Origin, Aboard, Delivered, Returned };

struct Job
{
    std::string id;
    int origin = 0, destination = 1;
    double unitKg = 30., unitM3 = .2;
    double deadline = 3400.;
    int quote = 2, rewardCents = 33793;
    bool partial = true, dedicated = false;
    Stage stage = Stage::Reserved;
    std::vector<Custody> cargo{3,Custody::Origin};
    auto Count(Custody where) const { return static_cast<int>(std::count(cargo.begin(),cargo.end(),where)); }
};

struct Event
{
    int id = 0, units = 0;
    std::string action;
    std::string job;
    double observedAt = 0.;
};

struct State
{
    char scenario = 'A';
    double now = 0.;
    int node = 0, marketQuote = 2, nextEventId = 1, selected = 0;
    bool route = true, vehicle = true;
    std::vector<Job> jobs;
    std::vector<Event> events;
    std::vector<PlanAction> draft;
    std::string outcome = "Ready";
    std::string debug;
};

bool Active(const Job& job)
{
    return job.stage == Stage::Reserved || job.stage == Stage::InTransit || job.stage == Stage::Returning;
}

const char* Name(ActionType action)
{
    switch (action)
    {
        case ActionType::Pickup: return "Pickup";
        case ActionType::Deliver: return "Delivery";
        case ActionType::Return: return "Return";
    }
    return "Unknown";
}

auto RouteAdapter(const State& state)
{
    return [available=state.route](std::string_view a,std::string_view b) { return Route(a,b,available); };
}

Job& AddJob(State& state,int origin,int destination,int units=3,double kg=30.,double m3=.2,double allowance=3400.)
{
    Job job;
    job.id = "AJ-0" + std::to_string(state.jobs.size()+1);
    job.origin = origin;
    job.destination = destination;
    job.unitKg = kg;
    job.unitM3 = m3;
    job.deadline = state.now + allowance;
    job.rewardCents += static_cast<int>(state.jobs.size()) * 4000;
    job.cargo.assign(units,Custody::Origin);
    state.jobs.push_back(std::move(job));
    return state.jobs.back();
}

PlanAction Action(const Job& job,ActionType type,int units)
{
    const int node = type == ActionType::Deliver ? job.destination : job.origin;
    PlanAction action;
    action.jobId = job.id;
    action.node = Nodes[node];
    action.point = std::to_string(node+1) + "/" + Name(type);
    action.type = type;
    action.units = units;
    action.deadline = type == ActionType::Deliver ? job.deadline : 0.;
    action.handlingSeconds = 60.;
    return action;
}

std::vector<PlanAction> RemainingActions(const Job& job)
{
    if (!Active(job)) return {};
    const int waiting = job.Count(Custody::Origin), aboard = job.Count(Custody::Aboard);
    if (job.stage == Stage::Returning)
        return aboard ? std::vector<PlanAction>{Action(job,ActionType::Return,aboard)} : std::vector<PlanAction>{};
    std::vector<PlanAction> result;
    if (waiting) result.push_back(Action(job,ActionType::Pickup,waiting));
    if (waiting+aboard) result.push_back(Action(job,ActionType::Deliver,waiting+aboard));
    return result;
}

void RefreshDraft(State& state)
{
    state.draft.clear();
    for (const auto& job : state.jobs)
    {
        auto actions = RemainingActions(job);
        state.draft.insert(state.draft.end(),actions.begin(),actions.end());
    }
    if (state.scenario=='B'||state.scenario=='D'||state.scenario=='G')
        std::stable_partition(state.draft.begin(),state.draft.end(),[](const auto& action) { return action.type == ActionType::Pickup; });
}

State Fixture(char code)
{
    State state;
    state.scenario = code;
    switch (code)
    {
        case 'B': AddJob(state,0,1,2); AddJob(state,0,2,2); break;
        case 'C': AddJob(state,0,1); AddJob(state,1,0,2); break;
        case 'D': case 'E': AddJob(state,0,1,2,60.); AddJob(state,0,2,2,60.); break;
        case 'F': AddJob(state,0,1,2,30.,.2,690.); AddJob(state,0,2,2,30.,.2,690.); break;
        case 'G':
            AddJob(state,0,1,2).dedicated=true;
            AddJob(state,0,2,2);
            break;
        case 'H': AddJob(state,0,1,4,50.); break;
        default: AddJob(state,0,1); break;
    }
    if (code=='J') state.route=false;
    RefreshDraft(state);
    return state;
}

JobEvidence Evidence(const State& state,const Job& job)
{
    JobEvidence evidence;
    evidence.id = job.id;
    evidence.origin = Nodes[job.origin];
    evidence.destination = Nodes[job.destination];
    evidence.pickupPoint = std::to_string(job.origin+1) + "/Pickup";
    evidence.deliveryPoint = std::to_string(job.destination+1) + "/Delivery";
    evidence.stage = job.stage;
    evidence.total = static_cast<int>(job.cargo.size());
    evidence.delivered = job.Count(Custody::Delivered);
    evidence.aboard = job.Count(Custody::Aboard);
    evidence.waiting = job.Count(Custody::Origin);
    evidence.returned=job.Count(Custody::Returned);
    evidence.pickedUp = evidence.aboard + evidence.delivered + evidence.returned;
    evidence.vehicleAvailable = state.vehicle;
    evidence.pickupRouteAvailable = state.route || state.node == job.origin;
    evidence.deliveryRouteAvailable = state.route || state.node == job.destination;
    if (job.stage == Stage::Returning) evidence.returnReason = "Cancelled after pickup";
    evidence.partial = job.partial;
    evidence.atPickup = state.node == job.origin;
    evidence.atDelivery = state.node == job.destination;
    evidence.now = state.now;
    evidence.deliveryDeadline = job.deadline;
    for (std::size_t i=0;i<job.cargo.size();++i)
    {
        const auto reference=job.id+"/CARGO/"+std::to_string(i+1);
        if (job.cargo[i]==Custody::Origin) evidence.waitingCargo.push_back(reference);
        if (job.cargo[i]==Custody::Aboard) evidence.aboardCargo.push_back(reference);
        if (job.cargo[i]==Custody::Delivered) evidence.deliveredCargo.push_back(reference);
        if (job.cargo[i]==Custody::Returned) evidence.returnedCargo.push_back(reference);
    }
    return evidence;
}

PlanInput Inputs(const State& state)
{
    PlanInput input;
    input.startNode = Nodes[state.node];
    input.now = state.now;
    input.maxKg = MaxKg;
    input.maxM3 = MaxM3;
    input.actions = state.draft;
    for (const auto& job : state.jobs)
    {
        if (!Active(job)) continue;
        CargoSpec spec;
        spec.jobId = job.id;
        spec.pickupNode = Nodes[job.origin];
        spec.deliveryNode = Nodes[job.destination];
        spec.waitingUnits = job.stage == Stage::Returning ? 0 : job.Count(Custody::Origin);
        spec.aboardUnits = job.Count(Custody::Aboard);
        spec.unitKg = job.unitKg;
        spec.unitM3 = job.unitM3;
        spec.partial = job.partial;
        spec.dedicated = job.dedicated;
        spec.returning = job.stage == Stage::Returning;
        spec.compatible = state.vehicle;
        input.cargos.push_back(spec);
    }
    return input;
}

std::pair<double,double> Loaded(const State& state)
{
    double kg=0.,m3=0.;
    for (const auto& job : state.jobs)
    {
        kg+=job.Count(Custody::Aboard)*job.unitKg;
        m3+=job.Count(Custody::Aboard)*job.unitM3;
    }
    return {kg,m3};
}

bool Invariants(const State& state)
{
    const auto [kg,m3] = Loaded(state);
    if (kg > MaxKg+1.e-6 || m3 > MaxM3+1.e-6 || state.node<0 || state.node>=4 ||
        state.selected<0 || state.selected>=static_cast<int>(state.jobs.size())) return false;
    for (const auto& job : state.jobs)
    {
        if (job.cargo.empty() || !IsValidObjectiveGraph(ProjectJob(Evidence(state,job)).objectives)) return false;
        const int aboard = job.Count(Custody::Aboard), delivered = job.Count(Custody::Delivered);
        if (job.stage==Stage::Delivered && delivered!=static_cast<int>(job.cargo.size())) return false;
        if ((job.stage==Stage::Cancelled||job.stage==Stage::Reserved) && aboard>0) return false;
    }
    return true;
}

void Record(State& state,std::string action,const std::string& owner={},int units=0)
{
    if (state.events.size()==128) state.events.erase(state.events.begin());
    const int id = state.nextEventId++;
    state.events.push_back({id,units,std::move(action),owner,state.now});
}

bool Arrive(State& state,int next)
{
    if (next<0||next>=4) return false;
    const auto route = RouteAdapter(state)(Nodes[state.node],Nodes[next]);
    if (route.status!=RouteStatus::Reachable||!state.vehicle) return false;
    state.now += route.travelSeconds;
    state.node = next;
    Record(state,"arrival");
    return true;
}

bool Apply(State& state,ActionType action,int units,int evidenceId=0)
{
    if(evidenceId>0&&evidenceId!=state.nextEventId) return false;
    const int recordedUnits=units;
    if (!state.vehicle||units<=0) return false;
    auto& job = state.jobs.at(state.selected);
    if (!Active(job)) return false;
    Custody from, to;
    if (action == ActionType::Pickup)
    {
        if (state.node!=job.origin||job.stage==Stage::Returning) return false;
        from = Custody::Origin;
        to = Custody::Aboard;
        const auto [kg,m3] = Loaded(state);
        if (kg + units*job.unitKg > MaxKg+1.e-6 || m3 + units*job.unitM3 > MaxM3+1.e-6) return false;
        for (const auto& other : state.jobs)
            if (other.id!=job.id && (job.dedicated||other.dedicated) && other.Count(Custody::Aboard)>0) return false;
    }
    else if (action == ActionType::Deliver)
    {
        if (state.node!=job.destination||job.stage==Stage::Returning||(!job.partial&&units!=static_cast<int>(job.cargo.size()))) return false;
        from = Custody::Aboard;
        to = Custody::Delivered;
    }
    else
    {
        if (state.node!=job.origin||job.stage!=Stage::Returning) return false;
        from = Custody::Aboard;
        to = Custody::Returned;
    }
    if (job.Count(from)<units) return false;
    for (auto& holder : job.cargo)
    {
        if (holder != from) continue;
        holder=to;
        if (--units==0) break;
    }
    if (job.Count(Custody::Delivered)==static_cast<int>(job.cargo.size())) job.stage=Stage::Delivered;
    else if (job.stage==Stage::Returning)
    {
        if (job.Count(Custody::Aboard)==0) job.stage=Stage::Cancelled;
    }
    else job.stage=Stage::InTransit;
    state.now += 60.;
    Record(state,Name(action),job.id,recordedUnits);
    RefreshDraft(state);
    return true;
}

bool Cancel(State& state)
{
    auto& job = state.jobs.at(state.selected);
    if (!Active(job)||job.stage==Stage::Returning) return false;
    job.stage = job.Count(Custody::Aboard)>0 ? Stage::Returning : Stage::Cancelled;
    Record(state,job.stage==Stage::Returning ? "return-requested" : "cancelled",job.id);
    RefreshDraft(state);
    return true;
}

bool Replay(State& state)
{
    const auto event=std::find_if(state.events.rbegin(),state.events.rend(),[](const Event& item) {
        return item.action=="Pickup"||item.action=="Delivery"||item.action=="Return";
    });
    if(event==state.events.rend()) return false;
    const auto action=event->action=="Pickup"?ActionType::Pickup:event->action=="Delivery"?ActionType::Deliver:ActionType::Return;
    return !Apply(state,action,event->units,event->id);
}

void Optimize(State& state)
{
    PlanInput input = Inputs(state);
    input.actions.clear();
    std::vector<std::vector<PlanAction>> steps;
    for (const auto& job : state.jobs)
    {
        auto actions = RemainingActions(job);
        if (!actions.empty()) steps.push_back(std::move(actions));
    }
    const auto insertion = GreedyPlan(std::move(input),std::move(steps),RouteAdapter(state),Strategy::Balanced);
    if (insertion.found)
    {
        state.draft=std::move(insertion.plan.actions);
        state.outcome="Plan optimized";
        state.debug=std::to_string(insertion.evaluated)+" orders evaluated";
    }
    else state.outcome="No feasible complete order";
}

void TestCandidate(State& state)
{
    auto add = state;
    const auto& job = AddJob(add,0,3,2,70.);
    const auto actions = RemainingActions(job);
    const auto insertion = FindInsertion(Inputs(add),actions,RouteAdapter(state),Strategy::Balanced);
    state.outcome = insertion.found ? "Candidate fits" : "No feasible candidate insertion";
    std::ostringstream result;
    result << insertion.evaluated << " orders evaluated";
    if (insertion.found)
    {
        const auto current = EvaluatePlan(Inputs(state),RouteAdapter(state));
        result << std::fixed << std::setprecision(1) << " · distance " << std::showpos
            << insertion.result.distanceKm-current.distanceKm << std::noshowpos << " km · finish " << std::setprecision(0) << insertion.result.completionTime << " s · estimated cost "
            << std::setprecision(2) << insertion.result.costCents / 100. << " CR";
    }
    state.debug = result.str();
}

std::string Save(const State& state)
{
    std::ostringstream stream;
    stream << std::setprecision(17) << 1 << ' ' << state.scenario << ' ' << state.now << ' ' << state.node
        << ' ' << state.marketQuote << ' ' << state.nextEventId << ' ' << state.selected << ' ' << state.route
        << ' ' << state.vehicle << ' ' << state.jobs.size() << ' ' << state.events.size() << ' ' << state.draft.size();
    for (const auto& job : state.jobs)
    {
        stream << ' ' << job.id << ' ' << job.origin << ' ' << job.destination << ' ' << job.unitKg << ' ' << job.unitM3
            << ' ' << job.deadline << ' ' << job.quote << ' ' << job.rewardCents << ' ' << job.partial << ' ' << job.dedicated
            << ' ' << static_cast<int>(job.stage) << ' ' << job.cargo.size();
        for (auto holder : job.cargo) stream << ' ' << static_cast<int>(holder);
    }
    for (const auto& event : state.events)
        stream << ' ' << event.id << ' ' << event.action << ' ' << (event.job.empty()?"-":event.job) << ' ' << event.observedAt << ' ' << event.units;
    for (const auto& action : state.draft)
        stream << ' ' << action.jobId << ' ' << static_cast<int>(action.type) << ' ' << action.units;
    return stream.str();
}

bool Restore(State& state,const std::string& snapshot)
{
    State candidate;
    std::istringstream input(snapshot);
    int schema, jobs, events, stops;
    if (!(input >> schema >> candidate.scenario >> candidate.now >> candidate.node >> candidate.marketQuote
        >> candidate.nextEventId >> candidate.selected >> candidate.route >> candidate.vehicle >> jobs >> events >> stops) ||
        schema!=1||candidate.scenario<'A'||candidate.scenario>'M'||candidate.now<0.||candidate.now>10000000.||
        jobs<1||jobs>8||events<0||events>128||stops<0||stops>16||candidate.marketQuote<2||candidate.nextEventId<1)
        return false;
    for (int i=0;i<jobs;++i)
    {
        Job job;
        int stage, units;
        if (!(input >> job.id >> job.origin >> job.destination >> job.unitKg >> job.unitM3 >> job.deadline >> job.quote
            >> job.rewardCents >> job.partial >> job.dedicated >> stage >> units)||job.id!="AJ-0"+std::to_string(i+1)||
            job.origin<0||job.origin>=4||job.destination<0||job.destination>=4||job.origin==job.destination||
            job.unitKg<=0.||job.unitKg>MaxKg||job.unitM3<=0.||job.unitM3>MaxM3||job.deadline<0.||
            stage<0||stage>static_cast<int>(Stage::Failed)||units<1||units>20||job.quote<1||job.rewardCents<0)
            return false;
        job.stage=static_cast<Stage>(stage);
        job.cargo.clear();
        for(int j=0;j<units;++j)
        {
            int holder;
            if (!(input >> holder)||holder<0||holder>static_cast<int>(Custody::Returned)) return false;
            job.cargo.push_back(static_cast<Custody>(holder));
        }
        candidate.jobs.push_back(std::move(job));
    }
    int lastId=0;
    for(int i=0;i<events;++i)
    {
        Event item;
        if (!(input >> item.id >> item.action >> item.job >> item.observedAt >> item.units)||item.id<=lastId||
            item.id>=candidate.nextEventId||item.observedAt<0.||item.observedAt>candidate.now||item.units<0||item.units>20) return false;
        lastId=item.id;
        if(item.job=="-") item.job.clear();
        candidate.events.push_back(std::move(item));
    }
    for(int i=0;i<stops;++i)
    {
        std::string id;
        int type, units;
        if (!(input >> id >> type >> units)||type<0||type>static_cast<int>(ActionType::Return)||units<1||units>20)
            return false;
        const auto job=std::find_if(candidate.jobs.begin(),candidate.jobs.end(),[&](const Job& item) { return item.id==id; });
        if(job==candidate.jobs.end()) return false;
        candidate.draft.push_back(Action(*job,static_cast<ActionType>(type),units));
    }
    std::string extra;
    if ((input>>extra)||!Invariants(candidate)) return false;
    state=std::move(candidate);
    return true;
}

const char* Name(DeadlineRisk risk)
{
    switch (risk)
    {
        case DeadlineRisk::OnSchedule: return "On schedule";
        case DeadlineRisk::TightSchedule: return "Tight schedule";
        case DeadlineRisk::AtRisk: return "At risk";
        case DeadlineRisk::PredictedLate: return "Predicted late";
        case DeadlineRisk::Overdue: return "Overdue";
        default: return "Unknown";
    }
}

template<class Range,class Write>
void Array(std::ostream& out,const Range& items,Write write)
{
    out << '[';
    bool first=true;
    for (const auto& item : items)
    {
        if (!first) out << ',';
        first=false;
        write(out,item);
    }
    out << ']';
}

void Show(const State& state,std::ostream& out)
{
    const auto plan=EvaluatePlan(Inputs(state),RouteAdapter(state));
    const auto [kg,m3]=Loaded(state);
    out << "{\"snapshot\":" << std::quoted(Save(state)) << ",\"scenario\":" << std::quoted(std::string(1,state.scenario))
        << ",\"outcome\":" << std::quoted(state.outcome) << ",\"debug\":" << std::quoted(state.debug)
        << ",\"now\":" << state.now << ",\"facility\":" << std::quoted(Nodes[state.node]) << ",\"selected\":" << state.selected
        << ",\"routeAvailable\":" << state.route << ",\"vehicleAvailable\":" << state.vehicle << ",\"marketQuote\":" << state.marketQuote
        << ",\"capacity\":{\"kg\":" << kg << ",\"m3\":" << m3 << ",\"maxKg\":" << MaxKg << ",\"maxM3\":" << MaxM3
        << "},\"scenarios\":";
    Array(out,Scenarios,[](auto& sink,const auto& item) { sink << std::quoted(item); });
    out << ",\"facilities\":";
    Array(out,Nodes,[](auto& sink,const auto& item) { sink << std::quoted(item); });
    out << ",\"jobs\":";
    Array(out,state.jobs,[&](auto& sink,const Job& job) {
        const auto evidence=Evidence(state,job);
        const auto view=ProjectJob(evidence);
        sink << "{\"id\":" << std::quoted(job.id) << ",\"status\":" << std::quoted(MachineCode(view.lifecycle))
            << ",\"origin\":" << std::quoted(evidence.origin) << ",\"destination\":" << std::quoted(evidence.destination)
            << ",\"units\":" << evidence.total << ",\"waiting\":" << evidence.waiting << ",\"aboard\":" << evidence.aboard
            << ",\"delivered\":" << evidence.delivered << ",\"returned\":" << evidence.returned << ",\"rewardCents\":" << job.rewardCents
            << ",\"quote\":" << job.quote << ",\"deadline\":" << job.deadline << ",\"nextAction\":";
        if(view.nextAction)
            sink << "{\"type\":" << std::quoted(MachineCode(view.nextAction->type))
                << ",\"target\":" << std::quoted(view.nextAction->targetNode)
                << ",\"interaction\":" << std::quoted(view.nextAction->interaction) << '}';
        else sink << "null";
        sink << ",\"objectives\":";
        Array(sink,view.objectives,[](auto& target,const Objective& objective) {
            target << "{\"id\":" << std::quoted(objective.id) << ",\"type\":" << std::quoted(MachineCode(objective.type))
                << ",\"target\":" << std::quoted(objective.targetNode)
                << ",\"status\":" << std::quoted(MachineCode(objective.status)) << ",\"completed\":" << objective.completed
                << ",\"required\":" << objective.required << ",\"reason\":" << std::quoted(objective.reason)
                << ",\"evidence\":" << std::quoted(objective.evidence) << ",\"prerequisites\":";
            Array(target,objective.prerequisites,[](auto& stream,const auto& value) { stream << std::quoted(value); });
            target << '}';
        });
        sink << '}';
    });
    out << ",\"plan\":{\"feasible\":" << plan.feasible << ",\"complete\":" << plan.complete
        << ",\"completion\":" << plan.completionTime << ",\"distance\":" << plan.distanceKm << ",\"emptyDistance\":" << plan.emptyDistanceKm
        << ",\"loadedDistance\":" << plan.loadedDistanceKm << ",\"costCents\":" << plan.costCents << ",\"lateJobs\":" << plan.lateJobs
        << ",\"peak\":" << plan.peakUtilization << ",\"issues\":";
    Array(out,plan.issues,[](auto& sink,const PlanIssue& issue) {
        sink << "{\"step\":" << issue.actionIndex+1 << ",\"job\":" << std::quoted(issue.jobId)
             << ",\"code\":" << std::quoted(issue.code) << '}';
    });
    out << ",\"stops\":";
    Array(out,state.draft,[&,i=std::size_t{}](auto& sink,const PlanAction& action) mutable {
        sink << "{\"type\":" << std::quoted(Name(action.type)) << ",\"job\":" << std::quoted(action.jobId)
            << ",\"node\":" << std::quoted(action.node) << ",\"units\":" << action.units;
        if (i<plan.stops.size())
        {
            const auto& stop=plan.stops[i];
            sink << ",\"arrival\":" << stop.arrival << ",\"departure\":" << stop.departure << ",\"costCents\":" << stop.route.costCents
                << ",\"distance\":" << stop.route.distanceKm << ",\"kg\":" << stop.kgAfter << ",\"m3\":" << stop.m3After
                << ",\"kgBefore\":" << stop.kgBefore << ",\"m3Before\":" << stop.m3Before
                << ",\"slack\":" << stop.slack << ",\"risk\":" << std::quoted(Name(stop.risk))
                << ",\"deadline\":" << action.deadline << ",\"reference\":" << std::quoted(stop.route.reference);
        }
        sink << '}';
        ++i;
    });
    out << "},\"events\":";
    Array(out,state.events,[](auto& sink,const Event& event) {
        sink << "{\"id\":" << event.id << ",\"action\":" << std::quoted(event.action) << ",\"job\":" << std::quoted(event.job)
            << ",\"time\":" << event.observedAt << '}';
    });
    out << "}\n";
}

int Index(const std::string& value)
{
    int number=-1;
    std::istringstream input(value);
    std::string trailing;
    if ((input>>number)&&!(input>>trailing)) return number;
    return -1;
}

void Run(State& state,const std::string& line)
{
    std::istringstream input(line);
    std::string command, parameter;
    input>>command>>std::quoted(parameter);
    state.debug.clear();
    state.outcome="Ready";
    const int value=Index(parameter);
    if (command=="scenario"&&parameter.size()==1&&parameter[0]>='A'&&parameter[0]<='M')
    {
        state=Fixture(parameter[0]);
        state.outcome="Fixture loaded";
    }
    else if (command=="select"&&value>=0&&value<static_cast<int>(state.jobs.size())) state.selected=value;
    else if (command=="import" && state.jobs.size()<8)
    {
        AddJob(state,0,3,2);
        Record(state,"assignment-imported",state.jobs.back().id);
        RefreshDraft(state);
        state.outcome="Accepted assignment fixture imported";
    }
    else if (command=="up"||command=="down")
    {
        const int to=command=="up"?value-1:value+1;
        const int size=static_cast<int>(state.draft.size());
        if (value>=0&&value<size&&to>=0&&to<size)
        {
            std::swap(state.draft[value],state.draft[to]);
            state.outcome="Draft reordered";
        }
    }
    else if(command=="optimize") Optimize(state);
    else if(command=="candidate") TestCandidate(state);
    else if(command=="advance"&&state.now<=9999700.)
    {
        state.now+=300.;
        Record(state,"time-advanced");
        state.outcome="Fixture time advanced";
    }
    else if(command=="arrive") state.outcome=Arrive(state,value)?"Arrival recorded":"Arrival blocked";
    else if(command=="pickup"||command=="deliver"||command=="return")
    {
        const auto action=command=="pickup"?ActionType::Pickup:command=="deliver"?ActionType::Deliver:ActionType::Return;
        state.outcome=Apply(state,action,value)?std::string(Name(action))+" recorded":"Cargo action blocked";
    }
    else if(command=="inspect")
    {
        auto& job=state.jobs.at(state.selected);
        if (job.stage==Stage::Delivered)
        {
            job.stage=Stage::Inspected;
            Record(state,"inspection",job.id);
            state.outcome="Inspection recorded";
        }
        else state.outcome="Inspection blocked";
    }
    else if(command=="cancel") state.outcome=Cancel(state)?"Cancellation recorded":"Cancellation blocked";
    else if(command=="route")
    {
        state.route=!state.route;
        Record(state,state.route?"route-restored":"route-failed");
        state.outcome=state.route?"Route restored":"Route failure injected";
    }
    else if(command=="vehicle")
    {
        state.vehicle=!state.vehicle;
        Record(state,state.vehicle?"vehicle-restored":"vehicle-failed");
        state.outcome=state.vehicle?"Vehicle restored":"Vehicle failure injected";
    }
    else if(command=="replay") state.outcome=Replay(state)?"Duplicate evidence ignored":"No cargo evidence to replay";
    else if(command=="reprice")
    {
        ++state.marketQuote;
        Record(state,"market-quote-revised");
        state.outcome="Market quote revised";
    }
    else if(command=="restore") state.outcome=Restore(state,parameter)?"Fixture snapshot restored":"Invalid fixture snapshot";
}

PlanResult Preview(const State& state)
{
    return EvaluatePlan(Inputs(state),RouteAdapter(state));
}

void Verify()
{
    for (char code='A';code<='M';++code)
    {
        auto state=Fixture(code);
        assert(Invariants(state));
        const auto initial=Save(state);
        const auto plan=Preview(state);
        TestCandidate(state);
        assert(Save(state)==initial);
        assert(Restore(state,initial)&&Save(state)==initial);
        if(code=='D'||code=='F'||code=='G'||code=='J') assert(!plan.feasible);
        else assert(plan.feasible&&plan.complete);
    }
    auto single=Fixture('A');
    assert(!Apply(single,ActionType::Deliver,1));
    assert(Apply(single,ActionType::Pickup,3));
    const auto aboard=Save(single);
    assert(Replay(single)&&Save(single)==aboard&&single.jobs[0].Count(Custody::Aboard)==3);
    assert(Restore(single,aboard)&&Replay(single)&&Save(single)==aboard);
    assert(Arrive(single,1));
    assert(Apply(single,ActionType::Deliver,3));
    const auto delivered=Save(single);
    assert(Replay(single)&&Save(single)==delivered);
    assert(ProjectJob(Evidence(single,single.jobs[0])).lifecycle==Lifecycle::AwaitingInspection);
    Run(single,"inspect");
    assert(ProjectJob(Evidence(single,single.jobs[0])).lifecycle==Lifecycle::ReadyForSettlement);
    const auto inspected=Save(single);
    assert(Restore(single,inspected)&&Save(single)==inspected);
    assert(!Restore(single,"1 A 0")&&Save(single)==inspected);

    auto capacity=Fixture('D');
    Optimize(capacity);
    assert(Preview(capacity).feasible&&Preview(capacity).complete&&Loaded(capacity).first==0.);
    auto partial=Fixture('H');
    assert(Apply(partial,ActionType::Pickup,2)&&Arrive(partial,1)&&Apply(partial,ActionType::Deliver,1));
    assert(partial.jobs[0].Count(Custody::Delivered)==1&&partial.jobs[0].Count(Custody::Aboard)==1);
    assert(Restore(partial,Save(partial)));
    assert(Apply(partial,ActionType::Deliver,1)&&Arrive(partial,0)&&Apply(partial,ActionType::Pickup,2)&&Arrive(partial,1));
    assert(Apply(partial,ActionType::Deliver,2)&&partial.jobs[0].stage==Stage::Delivered&&Loaded(partial).first==0.);
    const auto completed=Save(partial);
    assert(Replay(partial)&&Save(partial)==completed);

    auto cancel=Fixture('I');
    assert(Cancel(cancel)&&cancel.jobs[0].stage==Stage::Cancelled&&Loaded(cancel).first==0.);
    cancel=Fixture('I');
    assert(Apply(cancel,ActionType::Pickup,2)&&Cancel(cancel));
    assert(cancel.jobs[0].stage==Stage::Returning&&Loaded(cancel).first==60.);
    assert(Restore(cancel,Save(cancel))&&Apply(cancel,ActionType::Return,2));
    assert(cancel.jobs[0].Count(Custody::Returned)==2&&Loaded(cancel).first==0.);
    auto unavailable=Fixture('J');
    assert(!Arrive(unavailable,1));
    Run(unavailable,"route");
    assert(Arrive(unavailable,1));
    Run(unavailable,"vehicle");
    assert(!Arrive(unavailable,0));
    auto isolation=Fixture('M');
    Run(isolation,"reprice");
    assert(isolation.marketQuote==3&&isolation.jobs[0].quote==2&&isolation.jobs[0].rewardCents==33793);
    assert(Invariants(isolation));
    const auto randomized = [] {
        std::mt19937 engine(710599u);
        auto state=Fixture('A');
        for (int i=0;i<1000;++i)
        {
            if (i%37==0) state=Fixture(static_cast<char>('A'+engine()%Scenarios.size()));
            state.selected=static_cast<int>(engine()%state.jobs.size());
            const int units=static_cast<int>(engine()%4)+1;
            switch(engine()%9)
            {
                case 0: Arrive(state,static_cast<int>(engine()%4)); break;
                case 1: Apply(state,ActionType::Pickup,units); break;
                case 2: Apply(state,ActionType::Deliver,units); break;
                case 3: Apply(state,ActionType::Return,units); break;
                case 4: Cancel(state); break;
                case 5: {
                    const auto before=Save(state);
                    Replay(state);
                    assert(Save(state)==before);
                    break;
                }
                case 6: assert(Restore(state,Save(state))); break;
                case 7: {
                    const auto before=Save(state);
                    Preview(state);
                    TestCandidate(state);
                    assert(Save(state)==before);
                    break;
                }
                case 8: Run(state,"reprice"); break;
            }
            assert(Invariants(state));
        }
        return Save(state);
    };
    assert(randomized()==randomized());
    std::cout << "Active Jobs Lab fixture verification passed, scenarios A–M and two deterministic 1,000-event replays.\n";
}
template<class Setup,class Operation>
void Measure(const char* label,Setup setup,Operation operation)
{
    using Clock=std::chrono::steady_clock;
    constexpr int repetitions=1000;
    double micros=0.;
    std::size_t checksum=0;
    for (int i=0;i<repetitions;++i)
    {
        auto prepared=setup();
        const auto started=Clock::now();
        const auto observed=operation(prepared);
        micros+=std::chrono::duration<double,std::micro>(Clock::now()-started).count();
        checksum+=static_cast<std::size_t>(observed);
    }
    std::cout << label << ',' << std::fixed << std::setprecision(3) << micros/repetitions << ',' << checksum << '\n';
}

void Benchmark()
{
    const auto fresh=[] { return Fixture('B'); };
    auto state=fresh();
    const auto evidence=Evidence(state,state.jobs[0]);
    const auto snapshot=Save(state);
    const auto empty=[] { return 0; };
    std::cout << "operation,mean_microseconds_1000_trials,observed_total\n";
    Measure("fixture_job_creation",empty,[](int&) { return Fixture('B').jobs.size(); });
    Measure("objective_projection",empty,[&](int&) { return ProjectJob(evidence).objectives.size(); });
    Measure("pickup_evidence_processing",fresh,[](State& item) { return Apply(item,ActionType::Pickup,1); });
    Measure("plan_with_capacity_profile",empty,[&](int&) { return Preview(state).stops.size(); });
    Measure("candidate_insertion",fresh,[](State& item) {
        TestCandidate(item);
        return item.debug.size();
    });
    Measure("fixture_save",empty,[&](int&) { return Save(state).size(); });
    Measure("fixture_restore",fresh,[&](State& item) { return Restore(item,snapshot); });
    std::ifstream proc("/proc/self/status");
    std::string line;
    while (std::getline(proc,line))
        if (line.rfind("VmHWM:",0)==0)
        {
            std::cout << "Linux fixture process peak RSS," << line.substr(6) << '\n';
            break;
        }
}
} // namespace ActiveJobsLab

int main(int argc,char** argv)
{
    if (argc==2)
    {
        const std::string_view argument(argv[1]);
        if (argument=="--verify")
        {
            ActiveJobsLab::Verify();
            return 0;
        }
        if (argument=="--benchmark")
        {
            ActiveJobsLab::Benchmark();
            return 0;
        }
    }
    auto state=ActiveJobsLab::Fixture('A');
    std::string line;
    while(std::getline(std::cin,line))
    {
        ActiveJobsLab::Run(state,line);
        ActiveJobsLab::Show(state,std::cout);
        std::cout.flush();
    }
}
