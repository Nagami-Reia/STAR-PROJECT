#include "../../Source/StarProject/Logistics/AcceptanceEligibility.h"
#include "../../Source/StarProject/Logistics/AcceptanceTransaction.h"

#include <algorithm>
#include <array>
#include <vector>
#include <cassert>
#include <chrono>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <random>
#include <sstream>
#include <string>
#include <string_view>

namespace Lab
{
using namespace FreightAcceptance;

enum class OfferStatus { Available, Assigned, Cancelled, Expired };

struct Offer
{
    const char* Cargo = "Mechanical spares";
    int Units = 3;
    int RewardCents = 33793;
    int ContractVersion = 1;
    int QuoteVersion = 2;
    int Expiry = 720;
    OfferStatus Status = OfferStatus::Available;
    bool RequiresEquipment = false;
};

struct Request
{
    int Id = 0;
    int ContractVersion = 0;
    int QuoteVersion = 0;
    int Key = 0;
    bool Npc = false;
};

bool operator==(const Request& a, const Request& b)
{
    return a.Id == b.Id && a.ContractVersion == b.ContractVersion && a.QuoteVersion == b.QuoteVersion &&
        a.Key == b.Key && a.Npc == b.Npc;
}

struct Receipt
{
    Request Accepted;
    int RewardCents = 0;
};

struct State
{
    int Time = 0;
    int Physical = 9;
    int Reserved = 0;
    int Demand = 12;
    int Committed = 0;
    std::int64_t Wallet = 1248060;
    int LoadedUnits = 0;
    bool Equipment = true;
    bool License = true;
    double PayloadKg = 200.;
    double VolumeM3 = 1.5;
    bool Route = true;
    bool Schedule = true;
    std::array<Offer, 4> Offers{{{}, {"Mechanical spares", 3, 46400}, {"Mechanical spares", 4, 68800},
        {"Mechanical spares", 2, 41000, 1, 2, 720, OfferStatus::Available, true}}};
    std::array<Receipt, 4> Receipts{};
};

constexpr std::array<Checkpoint, 8> Steps{Checkpoint::Validated, Checkpoint::Inventory, Checkpoint::Demand, Checkpoint::Finance,
    Checkpoint::Snapshot, Checkpoint::Registration, Checkpoint::BeforeCommit, Checkpoint::AfterCommit};
constexpr std::array<const char*, 8> StepNames{"Validated", "Inventory", "Demand", "Finance", "Snapshot", "Registration",
    "BeforeCommit", "AfterCommit"};

const char* Name(Checkpoint step)
{
    const auto found = std::find(Steps.begin(), Steps.end(), step);
    return found == Steps.end() ? "None" : StepNames[found - Steps.begin()];
}

Checkpoint ReadCheckpoint(std::string_view name)
{
    for (const auto step : Steps)
        if (name == Name(step)) return step;
    return Checkpoint::None;
}

const char* Name(OfferStatus status)
{
    switch (status)
    {
        case OfferStatus::Assigned: return "Assigned";
        case OfferStatus::Cancelled: return "Cancelled";
        case OfferStatus::Expired: return "Expired";
        default: return "Available";
    }
}

struct Action
{
    const char* Outcome = "Ready";
    std::array<const char*, 16> Timeline{};
    std::size_t Length = 0;
    void Note(const char* item) { Timeline[Length++] = item; }
};

Request Draft(const State& state, int id, int key, bool npc = false)
{
    const auto& offer = state.Offers.at(id);
    return {id, offer.ContractVersion, offer.QuoteVersion, key, npc};
}

int Active(const State& state)
{
    return static_cast<int>(std::count_if(state.Offers.begin(), state.Offers.end(), [](const Offer& offer) {
        return offer.Status == OfferStatus::Assigned;
    }));
}

int Exposure(const State& state)
{
    int result = 0;
    for (const auto& offer : state.Offers)
        if (offer.Status == OfferStatus::Available && offer.Expiry > state.Time) result += offer.Units;
    return result;
}

bool Invariants(const State& state)
{
    int reserved = 0;
    for (std::size_t i = 0; i < state.Offers.size(); ++i)
    {
        const auto& offer = state.Offers[i];
        const auto& receipt = state.Receipts[i];
        const bool finished = offer.Status == OfferStatus::Assigned || offer.Status == OfferStatus::Cancelled;
        if (finished != (receipt.Accepted.Key > 0) || receipt.RewardCents < 0 || receipt.Accepted.Key > 1000000000) return false;
        if (finished && (receipt.Accepted.Id != static_cast<int>(i) || receipt.Accepted.ContractVersion < 1 ||
            receipt.Accepted.QuoteVersion < 1 || receipt.Accepted.ContractVersion != offer.ContractVersion ||
            receipt.Accepted.QuoteVersion > offer.QuoteVersion)) return false;
        for (std::size_t prior = 0; prior < i; ++prior)
            if (finished && receipt.Accepted.Key == state.Receipts[prior].Accepted.Key) return false;
        if (offer.Status == OfferStatus::Assigned) reserved += offer.Units;
    }
    return state.Reserved == reserved && state.Committed == reserved && state.Physical >= reserved &&
        state.Demand >= reserved && state.Wallet >= 0 && state.LoadedUnits == 0;
}

// Version 1 is the lab's own portable fixture format. Unreal SaveGame migration lives in ContractRuntime.
std::string Save(const State& state, int schema = 2)
{
    std::ostringstream stream;
    stream << schema << ' ' << state.Time << ' ' << state.Physical << ' ' << state.Reserved << ' '
        << state.Demand << ' ' << state.Committed << ' ' << state.Wallet << ' ' << state.LoadedUnits << ' '
        << state.Equipment << ' ' << state.License << ' ' << state.PayloadKg << ' ' << state.VolumeM3 << ' ' << state.Route << ' ' << state.Schedule;
    for (const auto& offer : state.Offers)
        stream << ' ' << static_cast<int>(offer.Status) << ' ' << offer.ContractVersion << ' ' << offer.QuoteVersion << ' '
            << offer.Expiry << ' ' << offer.RewardCents;
    if (schema == 2)
        for (const auto& receipt : state.Receipts)
            stream << ' ' << receipt.Accepted.Id << ' ' << receipt.Accepted.ContractVersion << ' ' << receipt.Accepted.QuoteVersion
                << ' ' << receipt.Accepted.Key << ' ' << receipt.Accepted.Npc << ' ' << receipt.RewardCents;
    return stream.str();
}

bool Restore(State& state, const std::string& data)
{
    std::istringstream input(data);
    State candidate;
    int schema;
    if (!(input >> schema >> candidate.Time >> candidate.Physical >> candidate.Reserved >> candidate.Demand >>
        candidate.Committed >> candidate.Wallet >> candidate.LoadedUnits >> candidate.Equipment >> candidate.License >>
        candidate.PayloadKg >> candidate.VolumeM3 >> candidate.Route >> candidate.Schedule) || (schema != 1 && schema != 2)) return false;

    for (auto& offer : candidate.Offers)
    {
        int status;
        if (!(input >> status >> offer.ContractVersion >> offer.QuoteVersion >> offer.Expiry >> offer.RewardCents) ||
            status < 0 || status > 3 || offer.ContractVersion < 1 || offer.QuoteVersion < 1 || offer.Expiry < 0 ||
            offer.RewardCents < 0) return false;
        offer.Status = static_cast<OfferStatus>(status);
    }
    for (std::size_t i = 0; i < candidate.Receipts.size(); ++i)
    {
        auto& receipt = candidate.Receipts[i];
        if (schema == 2)
        {
            if (!(input >> receipt.Accepted.Id >> receipt.Accepted.ContractVersion >> receipt.Accepted.QuoteVersion
                >> receipt.Accepted.Key >> receipt.Accepted.Npc >> receipt.RewardCents)) return false;
        }
        else if (candidate.Offers[i].Status == OfferStatus::Assigned || candidate.Offers[i].Status == OfferStatus::Cancelled)
        {
            receipt.Accepted = Draft(candidate, static_cast<int>(i), 100000 + static_cast<int>(i));
            receipt.RewardCents = candidate.Offers[i].RewardCents;
        }
    }
    std::string trailing;
    if (candidate.Time < 0 || candidate.PayloadKg < 0. || candidate.VolumeM3 < 0. || (input >> trailing) ||
        !Invariants(candidate)) return false;
    state = candidate;
    return true;
}

EligibilityResult Preview(const State& state, const Request& request)
{
    const auto& offer = state.Offers.at(request.Id);
    EligibilityInput input;
    switch (offer.Status)
    {
        case OfferStatus::Available: input.offer = OfferState::Available; break;
        case OfferStatus::Expired: input.offer = OfferState::Expired; break;
        case OfferStatus::Assigned: input.offer = OfferState::Assigned; break;
        case OfferStatus::Cancelled: input.offer = OfferState::Withdrawn; break;
    }
    input.route = state.Route ? Check::Pass : Check::Fail;
    input.now = state.Time;
    input.offerExpiresAt = offer.Expiry;
    input.contractVersion = offer.ContractVersion;
    input.quoteVersion = offer.QuoteVersion;
    input.expectedContractVersion = request.ContractVersion;
    input.expectedQuoteVersion = request.QuoteVersion;
    input.carrierProfileVersion = 1;
    input.vehicleProfileVersion = 1;
    input.equipment = !offer.RequiresEquipment || state.Equipment;
    input.licenses = state.License;
    input.withinActiveLimit = Active(state) < 3;
    input.scheduleCompatible = state.Schedule;
    input.inventory = state.Physical - state.Reserved;
    input.demand = state.Demand - state.Committed;
    input.units = offer.Units;
    input.massKg = 35. * offer.Units;
    input.volumeM3 = .2 * offer.Units;
    input.maxKg = state.PayloadKg;
    input.maxM3 = state.VolumeM3;
    input.loadedKg = 35. * state.LoadedUnits;
    input.loadedM3 = .2 * state.LoadedUnits;
    input.committedKg = 35. * state.Reserved;
    input.committedM3 = .2 * state.Reserved;
    input.walletCents = state.Wallet;
    input.upfrontCents = 0;
    input.estimatedCostCents = 12020;
    input.rewardCents = offer.RewardCents;
    input.futurePaymentCents = 9000;
    input.secondsToPickup = 45.;
    input.secondsToDeliver = 520.;
    input.pickupDeadline = state.Time + 480.;
    input.deliveryDeadline = state.Time + 1800.;
    return EvaluateEligibility(input);
}

Action Accept(State& state, const Request& request, Checkpoint failAt = Checkpoint::None)
{
    Action log;
    log.Note(request.Npc ? "NpcRequest" : "PlayerRequest");
    const auto replay = std::find_if(state.Receipts.begin(), state.Receipts.end(), [&](const Receipt& receipt) {
        return request.Key > 0 && receipt.Accepted.Key == request.Key;
    });
    if (replay != state.Receipts.end())
    {
        log.Outcome = replay->Accepted == request ? "ReceiptReplayed" : "IdempotencyConflict";
        log.Note(log.Outcome);
        return log;
    }
    const auto proposal = Preview(state,request);
    if (!proposal.CanAccept())
    {
        const auto versionConflict = std::any_of(proposal.blocking.begin(), proposal.blocking.end(), [](Reason reason) {
            return reason == Reason::QuoteVersionMismatch || reason == Reason::ContractVersionMismatch;
        });
        log.Outcome = proposal.blocking.empty() ? "UnknownEligibility" :
            versionConflict ? "VersionConflict" : ReasonCode(proposal.blocking.front());
        log.Note(log.Outcome);
        return log;
    }

    const auto outcome = CommitAcceptance(state, [&](State& staged, Checkpoint step) {
        log.Note(Name(step));
        auto& offer = staged.Offers.at(request.Id);
        switch (step)
        {
            case Checkpoint::Inventory: staged.Reserved += offer.Units; break;
            case Checkpoint::Demand: staged.Committed += offer.Units; break;
            case Checkpoint::Snapshot: staged.Receipts.at(request.Id) = {request, offer.RewardCents}; break;
            case Checkpoint::Registration: offer.Status = OfferStatus::Assigned; break;
            default: break;
        }
        // The modeled Aster offer has no acceptance-time debit. Pickup and settlement are separate.
        return step != Checkpoint::BeforeCommit || Invariants(staged);
    }, [](State& target, State&& staged) {
        target = std::move(staged);
    }, failAt);

    if (outcome == CommitOutcome::Aborted)
    {
        log.Outcome = "Aborted";
        log.Note("CandidateDiscarded");
    }
    else
    {
        log.Note("Committed");
        log.Outcome = outcome == CommitOutcome::ResponseLost ? "ResponseLost" : "Committed";
        if (outcome == CommitOutcome::ResponseLost) log.Note("RetrySameRequest");
    }
    return log;
}

Action Cancel(State& state, int id)
{
    auto& offer = state.Offers.at(id);
    Action log;
    log.Outcome = "CancellationUnavailable";
    if (offer.Status != OfferStatus::Assigned || state.LoadedUnits > 0) return log;
    state.Reserved -= offer.Units;
    state.Committed -= offer.Units;
    offer.Status = OfferStatus::Cancelled;
    log.Outcome = "CancelledBeforePickup";
    log.Note("StockReleased");
    log.Note("DemandReleased");
    return log;
}

const char* Name(Status status)
{
    switch (status)
    {
        case Status::Eligible: return "Eligible";
        case Status::EligibleWithWarnings: return "EligibleWithWarnings";
        case Status::Ineligible: return "Ineligible";
        default: return "Unknown";
    }
}

template<class Range, class Value>
void Array(std::ostream& out, const Range& range, Value append)
{
    out << '[';
    bool first = true;
    for (const auto& entry : range)
    {
        if (!first) out << ',';
        append(out, entry);
        first = false;
    }
    out << ']';
}

void Show(std::ostream& out, const State& state, const Request& request, const Action& log)
{
    const auto preview = Preview(state, request);
    out << "{\"snapshot\":" << std::quoted(Save(state)) << ",\"outcome\":" << std::quoted(log.Outcome)
        << ",\"timeline\":";
    out << '[';
    for (std::size_t i = 0; i < log.Length; ++i)
    {
        if (i != 0) out << ',';
        out << std::quoted(log.Timeline[i]);
    }
    out << ']';
    out << ",\"time\":" << state.Time << ",\"stock\":{\"physical\":" << state.Physical
        << ",\"available\":" << state.Physical-state.Reserved << ",\"exposure\":" << Exposure(state)
        << ",\"reserved\":" << state.Reserved << ",\"demand\":" << state.Demand << ",\"committed\":" << state.Committed
        << "},\"carrier\":{\"walletCents\":" << state.Wallet << ",\"active\":" << Active(state) << ",\"equipment\":"
        << state.Equipment << ",\"license\":" << state.License << "},\"vehicle\":{\"maxKg\":" << state.PayloadKg
        << ",\"maxM3\":" << state.VolumeM3 << ",\"loadedUnits\":" << state.LoadedUnits
        << ",\"committedKg\":" << 35.*state.Reserved << ",\"committedM3\":" << .2*state.Reserved
        << "},\"offer\":" << request.Id << ",\"request\":{\"key\":" << request.Key
        << ",\"contractVersion\":" << request.ContractVersion << ",\"quoteVersion\":" << request.QuoteVersion
        << "},\"preview\":{\"status\":" << std::quoted(Name(preview.status)) << ",\"blocking\":";
    const auto reason = [](auto& sink, Reason code) { sink << std::quoted(ReasonCode(code)); };
    Array(out, preview.blocking, reason);
    out << ",\"warnings\":";
    Array(out, preview.warnings, reason);
    out << ",\"unknown\":";
    Array(out, preview.unknown, reason);
    out << ",\"remainingKg\":" << preview.remainingKg << ",\"remainingM3\":" << preview.remainingM3
        << ",\"upfrontCents\":" << preview.upfrontCents << ",\"estimatedCostCents\":" << preview.estimatedCostCents
        << "},\"offers\":";
    Array(out,state.Offers,[&, i=std::size_t{}](auto& sink, const auto& offer) mutable {
        const auto& receipt = state.Receipts[i];
        sink << "{\"id\":" << i << ",\"code\":\"LAB-0" << i+1 << "\",\"cargo\":" << std::quoted(offer.Cargo)
            << ",\"units\":" << offer.Units << ",\"rewardCents\":" << offer.RewardCents
            << ",\"contractVersion\":" << offer.ContractVersion << ",\"quoteVersion\":" << offer.QuoteVersion
            << ",\"expiry\":" << offer.Expiry << ",\"equipmentRequired\":" << offer.RequiresEquipment
            << ",\"status\":" << std::quoted(Name(offer.Status)) << ",\"assignment\":";
        if (receipt.Accepted.Key == 0) sink << "null";
        else sink << "{\"id\":\"LAB-0" << i+1 << "/A\",\"npc\":" << receipt.Accepted.Npc << ",\"frozenRewardCents\":"
            << receipt.RewardCents << ",\"quoteVersion\":" << receipt.Accepted.QuoteVersion << '}';
        sink << '}';
        ++i;
    });
    out << "}\n";
}

class Session
{
    State state;
    Request proposal = Draft(state,0,1);
    Request last{};
    int nextKey = 2;

public:
    void Run(const std::string& line, std::ostream& out)
    {
        std::istringstream input(line);
        std::string command, parameter;
        input >> command >> std::quoted(parameter);
        Action log;
        if (command == "preview")
        {
            if (parameter.size() != 1 || parameter[0] < '0' || parameter[0] > '3') log.Outcome = "InvalidOffer";
            else
            {
                proposal = Draft(state, parameter[0]-'0',nextKey++);
                log.Outcome = "Previewed";
                log.Note("ReadOnlyValidation");
            }
        }
        else if (command == "accept")
        {
            last = proposal;
            log = Accept(state,proposal,ReadCheckpoint(parameter));
        }
        else if (command == "repeat" && last.Key != 0) log = Accept(state,last);
        else if (command == "npc")
            log = Accept(state,Draft(state,proposal.Id,nextKey++,true),ReadCheckpoint(parameter));
        else if (command == "cancel") log = Cancel(state,proposal.Id);
        else if (command == "reprice")
        {
            auto& offer = state.Offers.at(proposal.Id);
            if (offer.Status == OfferStatus::Available && offer.QuoteVersion < 99999 && offer.RewardCents < 1000000000)
            {
                ++offer.QuoteVersion;
                offer.RewardCents += 5000;
                log.Outcome = "QuoteRevised";
            }
            else log.Outcome = "RevisionUnavailable";
        }
        else if (command == "expire")
        {
            auto& offer = state.Offers.at(proposal.Id);
            if (offer.Status == OfferStatus::Available)
            {
                offer.Status = OfferStatus::Expired;
                log.Outcome = "OfferExpired";
            }
            else log.Outcome = "ExpiryUnavailable";
        }
        else if (command == "inventory")
        {
            int amount;
            std::istringstream number(parameter);
            if (number >> amount && amount >= state.Reserved && amount <= 10000)
            {
                state.Physical = amount;
                log.Outcome = "InventoryUpdated";
            }
            else log.Outcome = "InvalidInventory";
        }
        else if (command == "equipment")
        {
            state.Equipment = !state.Equipment;
            log.Outcome = "EquipmentUpdated";
        }
        else if (command == "license")
        {
            state.License = !state.License;
            log.Outcome = "LicenseUpdated";
        }
        else if (command == "restore")
        {
            if (Restore(state,parameter))
            {
                for (const auto& receipt : state.Receipts)
                    nextKey = std::max(nextKey,receipt.Accepted.Key+1);
                log.Outcome = "SnapshotRestored";
                log.Note("InvariantsVerified");
            }
            else log.Outcome = "InvalidSnapshot";
        }
        else if (command == "reset")
        {
            state = State{};
            proposal = Draft(state,0,nextKey++);
            last = {};
            log.Outcome = "FixtureReset";
        }
        else if (command != "status") log.Outcome = "UnknownAction";
        Show(out,state,proposal,log);
    }
};

bool Includes(const EligibilityResult& result, Reason reason)
{
    return std::find(result.blocking.begin(),result.blocking.end(),reason) != result.blocking.end();
}

void Verify()
{
    State state;
    const auto request = Draft(state,0,1);
    const auto initial = Save(state);
    assert(Preview(state,request).CanAccept() && Save(state) == initial);
    assert(Exposure(state) == 12);
    for (const auto step : Steps)
    {
        State candidate = state;
        const auto result = Accept(candidate,request,step);
        if (step == Checkpoint::AfterCommit)
        {
            assert(std::string_view(result.Outcome) == "ResponseLost" && Active(candidate) == 1);
            const auto payload = Save(candidate);
            candidate = {};
            assert(Restore(candidate,payload));
            assert(std::string_view(Accept(candidate,request).Outcome) == "ReceiptReplayed");
            assert(Save(candidate) == payload);
        }
        else assert(std::string_view(result.Outcome) == "Aborted" && Save(candidate) == initial);
    }
    State modified = state;
    modified.Offers[0].QuoteVersion++;
    assert(Includes(Preview(modified,request),Reason::QuoteVersionMismatch));
    assert(std::string_view(Accept(modified,request).Outcome) == "VersionConflict");
    modified = state;
    modified.Offers[0].ContractVersion++;
    assert(Includes(Preview(modified,request),Reason::ContractVersionMismatch));
    modified = state;
    modified.Time = modified.Offers[0].Expiry;
    assert(Includes(Preview(modified,request),Reason::OfferExpired));
    modified = state;
    modified.Equipment = false;
    assert(Includes(Preview(modified,Draft(modified,3,7)),Reason::MissingEquipment));
    modified.License = false;
    assert(Includes(Preview(modified,request),Reason::MissingLicense));
    modified.PayloadKg = 55.;
    modified.VolumeM3 = .1;
    modified.Schedule = false;
    modified.Route = false;
    const auto compatibility = Preview(modified,request);
    assert(Includes(compatibility,Reason::InsufficientPayload) && Includes(compatibility,Reason::InsufficientVolume) &&
        Includes(compatibility,Reason::ScheduleConflict) && Includes(compatibility,Reason::UnreachableRoute));
    modified = state;
    modified.Wallet = 0;
    const auto warning = Preview(modified,request);
    assert(warning.CanAccept() && warning.status == Status::EligibleWithWarnings && warning.upfrontCents == 0);

    const auto result = Accept(state,request);
    assert(std::string_view(result.Outcome) == "Committed" && state.Reserved == 3 && state.Committed == 3 &&
        state.Physical == 9 && state.Demand == 12 && state.LoadedUnits == 0 && state.Wallet == 1248060);
    const auto saved = Save(state);
    assert(std::string_view(Accept(state,Draft(state,1,1)).Outcome) == "IdempotencyConflict");
    assert(std::string_view(Accept(state,Draft(state,0,2,true)).Outcome) == "AlreadyAssigned");
    assert(Includes(Preview(state,Draft(state,2,3)),Reason::InsufficientPayload));
    assert(Save(state) == saved);
    state.PayloadKg = 400.;
    state.VolumeM3 = 4.;
    const auto npc = Draft(state,1,4,true);
    assert(std::string_view(Accept(state,npc).Outcome) == "Committed");
    assert(std::string_view(Accept(state,Draft(state,1,5)).Outcome) == "AlreadyAssigned");
    const auto pending = Draft(state,3,7);
    const auto others = Save(state);
    assert(std::string_view(Accept(state,pending,Checkpoint::Snapshot).Outcome) == "Aborted" && Save(state) == others);
    assert(std::string_view(Accept(state,pending).Outcome) == "Committed");
    const auto exposure = Preview(state,Draft(state,2,8));
    assert(Includes(exposure,Reason::ActiveContractLimit) && Includes(exposure,Reason::InsufficientInventory));
    state.Offers[0].RewardCents += 20000;
    state.Offers[0].QuoteVersion++;
    const auto revised = Save(state);
    assert(!Restore(state, "2 0 0 0") && Save(state) == revised);
    assert(Restore(state, revised) && state.Receipts[0].RewardCents == 33793);
    assert(std::string_view(Cancel(state,0).Outcome) == "CancelledBeforePickup");
    assert(state.Committed == 5 && state.Reserved == 5 && state.Physical == 9 && state.Wallet == 1248060);
    assert(std::string_view(Accept(state,request).Outcome) == "ReceiptReplayed");
    State old;
    assert(Restore(old,Save(state,1)) && old.Offers[0].Status == OfferStatus::Cancelled && Invariants(old));
    assert(std::string_view(Accept(old,Draft(old,0,99)).Outcome) == "OfferWithdrawn");
    std::cout << "Acceptance fixture verification passed, including all eight checkpoints.\n";
}

double Average(const std::vector<double>& values)
{
    double sum = 0.;
    for (const auto value : values) sum += value;
    return values.empty() ? 0. : sum / static_cast<double>(values.size());
}

double Quantile(const std::vector<double>& samples,double p)
{
    if (samples.empty()) return 0.;
    auto sorted = samples;
    std::sort(sorted.begin(),sorted.end());
    auto index = static_cast<std::size_t>(std::ceil(p*sorted.size()));
    return sorted[index - 1];
}

std::uint64_t Stress(int n, bool report)
{
    using Clock = std::chrono::steady_clock;
    const auto Micros = [](Clock::time_point start) {
        return std::chrono::duration<double,std::micro>(Clock::now()-start).count();
    };
    State state;
    std::mt19937 engine(44391);
    std::vector<double> validation, acceptance, rollback, recovery;
    int conflicts = 0;
    int failures = 0;
    int committed = 0;
    int orphanReservations = 0;
    int largestSnapshot = 0;
    std::uint64_t checksum = 14695981039346656037ull;
    for (int i = 0; i < n; ++i)
    {
        if (i % 19 == 0) state = {};
        const int id = static_cast<int>(engine() % 4);
        const int choice = static_cast<int>(engine() % 12);
        const auto key = i+1;
        auto request = Draft(state,id,key,choice==3);
        if (choice == 0) state.Offers[id].QuoteVersion++;
        if (choice == 1) Cancel(state,id);
        if (choice == 2 && state.Receipts[id].Accepted.Key > 0) request = state.Receipts[id].Accepted;
        if (choice == 4) state.Physical = state.Reserved + static_cast<int>(engine() % 12);
        const auto step = choice >= 6 ? Steps[engine() % Steps.size()] : Checkpoint::None;
        const auto started = Clock::now();
        Preview(state,request);
        validation.push_back(Micros(started));
        const auto txnStart = Clock::now();
        const auto result = Accept(state,request,step);
        const auto elapsed = Micros(txnStart);
        acceptance.push_back(elapsed);
        const std::string_view outcome = result.Outcome;
        if (outcome == "Aborted") rollback.push_back(elapsed);
        if (outcome == "VersionConflict" || outcome == "AlreadyAssigned" || outcome == "IdempotencyConflict") ++conflicts;
        if (outcome == "Committed" || outcome == "ResponseLost") ++committed;
        if (outcome == "ResponseLost" || i % 9 == 0)
        {
            const auto recoverStart = Clock::now();
            const auto snapshot = Save(state);
            largestSnapshot = std::max(largestSnapshot,static_cast<int>(snapshot.size()));
            State reloaded;
            if (!Restore(reloaded,snapshot) || Save(reloaded) != snapshot) ++failures;
            state = reloaded;
            if (outcome == "ResponseLost" && std::string_view(Accept(state,request).Outcome) != "ReceiptReplayed") ++failures;
            recovery.push_back(Micros(recoverStart));
        }
        if (!Invariants(state)) ++failures;
        int expectedReservations = 0;
        for (const auto& offer : state.Offers) if (offer.Status == OfferStatus::Assigned) expectedReservations += offer.Units;
        if (state.Reserved != expectedReservations) ++orphanReservations;
        const auto serialized = Save(state);
        for (const unsigned char ch : serialized) checksum = (checksum ^ ch) * 1099511628211ull;
    }
    assert(failures == 0 && orphanReservations == 0 && committed > 0 && !rollback.empty() && !recovery.empty());
    if (report)
        std::cout << n << " attempts | committed " << committed << " | validation mean " << Average(validation)
                  << " us | acceptance mean " << Average(acceptance) << " us, P95 " << Quantile(acceptance,.95)
                  << " us, P99 " << Quantile(acceptance,.99) << " us | rollback mean " << Average(rollback)
                  << " us | recovery mean " << Average(recovery) << " us | max snapshot " << largestSnapshot
                  << " B | conflicts " << conflicts << " | orphans " << orphanReservations << " | violations " << failures << '\n';
    return checksum;
}
} // namespace Lab

int main(int argc, char** argv)
{
    if (argc == 2 && std::string_view(argv[1]) == "--verify")
    {
        Lab::Verify();
        for (const int count : {100,1000,10000})
        {
            const auto actual = Lab::Stress(count,true);
            assert(actual == Lab::Stress(count,false));
        }
        return 0;
    }
    Lab::Session session;
    std::string line;
    while (std::getline(std::cin,line))
    {
        session.Run(line,std::cout);
        std::cout.flush();
    }
}
