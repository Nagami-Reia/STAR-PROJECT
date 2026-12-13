#include "AcceptanceTransaction.h"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace
{
struct AllocationStats
{
    std::size_t live = 0;
    std::size_t peak = 0;
    std::size_t calls = 0;
    std::size_t allocated = 0;
};

AllocationStats memory;

template <class T>
struct MeasuredAllocator
{
    using value_type = T;
    using is_always_equal = std::true_type;

    MeasuredAllocator() = default;
    template <class U> MeasuredAllocator(const MeasuredAllocator<U>&) noexcept {}

    T* allocate(std::size_t count)
    {
        auto* result = std::allocator<T>{}.allocate(count);
        const auto bytes = count * sizeof(T);
        memory.live += bytes;
        memory.peak = std::max(memory.peak, memory.live);
        memory.allocated += bytes;
        ++memory.calls;
        return result;
    }

    void deallocate(T* ptr, std::size_t count) noexcept
    {
        memory.live -= count * sizeof(T);
        std::allocator<T>{}.deallocate(ptr, count);
    }
};

template <class T, class U>
constexpr bool operator==(const MeasuredAllocator<T>&, const MeasuredAllocator<U>&) noexcept { return true; }
template <class T, class U>
constexpr bool operator!=(const MeasuredAllocator<T>&, const MeasuredAllocator<U>&) noexcept { return false; }

template <class T>
using List = std::vector<T, MeasuredAllocator<T>>;
using Text = std::basic_string<char, std::char_traits<char>, MeasuredAllocator<char>>;
struct TextHash
{
    std::size_t operator()(const Text& text) const noexcept
    {
        return std::hash<std::string_view>{}(std::string_view(text.data(), text.size()));
    }
};
using Stock = std::unordered_map<Text, int, TextHash, std::equal_to<Text>,
                                 MeasuredAllocator<std::pair<const Text, int>>>;

struct Custody
{
    Text source;
    Text destination;
    double worldTime = 0;
};

struct Cargo
{
    Text id;
    Text holder;
    List<Custody> transfers;
};

using FreightAcceptance::Checkpoint;

struct Contract
{
    Text id;
    Text title;
    Text terms;
    List<int> history;
    List<Cargo> cargo;
};

struct LedgerRow
{
    Text key;
    std::int64_t amount = 0;
    std::int64_t balance = 0;
};

struct Receipt
{
    Text request;
    Text contract;
    Text assignment;
    Text vessel;
};

struct State
{
    List<Contract> contracts;
    List<LedgerRow> ledger;
    Stock stock;
    List<Receipt> receipts;
};

Text Identify(const char* prefix, std::size_t id)
{
    const auto suffix = std::to_string(id);
    return Text(prefix) + Text(suffix.data(), suffix.size());
}

constexpr int Available = 1;
constexpr int Accepted = 2;
constexpr int Reserved = 3;
constexpr int Settled = 8;
constexpr int CargoPerContract = 4;
constexpr const char* Pickup = "MERIDIAN/RF-01/FREIGHT/PICKUP-001";
constexpr const char* Mine = "MERIDIAN/R01-D1-S001/FREIGHT/DELIVERY-001";
constexpr const char* Ship = "PLAYER/FREIGHT/SURVEY-VESSEL-001";

// Each state has n retained contracts, 4n inventory keys, and 2n historical ledger rows.
// Historical contracts have distinct identifiers, four packages, and two custody moves per package.
State Fixture(std::size_t count)
{
    State state;
    state.contracts.reserve(count);
    state.stock.reserve(count * 4);
    state.ledger.reserve(count * 2);
    state.receipts.reserve(count);
    for (std::size_t i = 0; i < count * 4; ++i)
        state.stock.emplace(Identify("MERIDIAN/INVENTORY/NODE/STOCK-ITEM-", i), 200);
    for (std::size_t i = 0; i < count - 1; ++i)
    {
        Contract job{Identify("MERIDIAN/FREIGHT/CONTRACT-", i), "Aster regional supply shipment", "Frozen route, cargo, insurance, and quote terms", {0, Available, Accepted, Reserved, 4, 5, 6, 7, Settled}, {}};
        for (std::size_t cargo = 0; cargo < CargoPerContract; ++cargo)
        {
            job.cargo.push_back({Identify("MERIDIAN/FREIGHT/PACKAGE-", i * CargoPerContract + cargo), Mine,
                {{Pickup, Ship, 12}, {Ship, Mine, 24}}});
        }
        state.ledger.push_back({job.id + "/pickup", -500, 100000});
        state.ledger.push_back({job.id + "/settlement", 12000, 112000});
        state.receipts.push_back({job.id + "/request", job.id, job.id + "/assignment", Ship});
        state.contracts.push_back(std::move(job));
    }
    state.ledger.push_back({"MERIDIAN/FREIGHT/OPENING/BALANCE", 100000, 100000});
    state.ledger.push_back({"MERIDIAN/FREIGHT/OPENING/TRANSPORT", 0, 100000});
    state.contracts.push_back({"MERIDIAN/FREIGHT/CANDIDATE/000001", "Aster regional supply shipment",
        "Frozen route, cargo, insurance, and quote terms", {0, Available}, {}});
    return state;
}

using Clock = std::chrono::steady_clock;
double Milliseconds(Clock::duration elapsed)
{
    return std::chrono::duration<double, std::milli>(elapsed).count();
}

struct Sample
{
    double copy = 0;
    double commit = 0;
    double total = 0;
    std::size_t allocations = 0;
    std::size_t bytesAllocated = 0;
    std::size_t baseLive = 0;
    std::size_t peakAdditional = 0;
};

Sample Accept(State& state)
{
    Sample sample;
    sample.baseLive = memory.live;
    memory.peak = memory.live;
    memory.calls = 0;
    memory.allocated = 0;
    const auto started = Clock::now();
    const auto prepare = [&](State& candidate, Checkpoint step)
    {
        auto& job = candidate.contracts.back();
        switch (step)
        {
            case Checkpoint::Validated:
                sample.copy = Milliseconds(Clock::now() - started);
                return job.history.back() == Available;
            case Checkpoint::Inventory:
                candidate.stock.begin()->second -= CargoPerContract;
                return true;
            case Checkpoint::Demand:
                job.history.push_back(Accepted);
                job.history.push_back(Reserved);
                return true;
            case Checkpoint::Snapshot:
                for (std::size_t i = 0; i < CargoPerContract; ++i)
                    job.cargo.push_back({Identify("MERIDIAN/FREIGHT/NEW-PACKAGE-", i), Pickup, {}});
                return true;
            case Checkpoint::Registration:
                candidate.receipts.push_back({job.id + "/request", job.id, job.id + "/assignment", Ship});
                return true;
            case Checkpoint::BeforeCommit:
                return candidate.stock.begin()->second == 200 - CargoPerContract &&
                    job.history.back() == Reserved && job.cargo.size() == CargoPerContract;
            default:
                return true;
        }
    };
    const auto publish = [&](State& target, State&& candidate)
    {
        const auto publishStart = Clock::now();
        target = std::move(candidate);
        sample.commit = Milliseconds(Clock::now() - publishStart);
    };
    const auto outcome = FreightAcceptance::CommitAcceptance(state, prepare, publish);
    sample.total = Milliseconds(Clock::now() - started);
    sample.allocations = memory.calls;
    sample.bytesAllocated = memory.allocated;
    sample.peakAdditional = memory.peak - sample.baseLive;
    if (outcome != FreightAcceptance::CommitOutcome::Committed || state.contracts.back().history.back() != Reserved ||
        state.contracts.back().cargo.size() != CargoPerContract || state.ledger.size() != state.contracts.size() * 2)
        throw std::runtime_error("Portable acceptance fixture violated state conservation.");
    return sample;
}

double Percentile(const std::vector<Sample>& samples, double Sample::*field, std::size_t numerator)
{
    std::vector<double> values;
    for (const auto& sample : samples)
        values.push_back(sample.*field);
    std::sort(values.begin(), values.end());
    return values[(values.size() * numerator + 99) / 100 - 1];
}

double MiB(std::size_t bytes) { return static_cast<double>(bytes) / (1024 * 1024); }

void Run(std::size_t count)
{
    constexpr std::size_t Repetitions = 31;
    const State baseline = Fixture(count);
    const auto fixtureBytes = memory.live;
    std::vector<Sample> samples;
    for (std::size_t i = 0; i <= Repetitions; ++i)
    {
        State candidate = baseline;
        const auto sample = Accept(candidate);
        if (i != 0)
            samples.push_back(sample);
    }
    const auto& memorySample = samples.back();
    std::cout << count << ',' << Repetitions << ',' << Percentile(samples, &Sample::total, 50)
              << ',' << Percentile(samples, &Sample::total, 95) << ',' << Percentile(samples, &Sample::copy, 50)
              << ',' << Percentile(samples, &Sample::commit, 50) << ',' << memorySample.allocations
              << ',' << MiB(memorySample.bytesAllocated) << ',' << MiB(fixtureBytes)
              << ',' << MiB(memorySample.peakAdditional)
              << ',' << MiB(memorySample.baseLive - fixtureBytes + memorySample.peakAdditional) << '\n';
}
}

int main()
{
    std::cout << std::fixed << std::setprecision(3);
    std::cout << "contracts,samples,total_p50_ms,total_p95_ms,copy_p50_ms,publish_p50_ms,allocations,allocated_mib,"
                 "single_fixture_mib,peak_extra_mib,single_fixture_peak_mib\n";
    for (std::size_t count : {100, 1000, 10000})
        Run(count);
}
