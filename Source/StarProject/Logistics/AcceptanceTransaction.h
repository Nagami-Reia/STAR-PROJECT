#pragma once

#include <utility>

namespace FreightAcceptance
{
enum class Checkpoint { None, Validated, Inventory, Demand, Finance, Snapshot, Registration, BeforeCommit, AfterCommit };
enum class CommitOutcome { Committed, Aborted, ResponseLost };

// Preparation works on a private candidate. The owner serializes requests and
// publishes the candidate once. A failed stage cannot leave a partial update.
template<class State, class Prepare, class Publish>
CommitOutcome CommitAcceptance(State& state, Prepare&& prepare, Publish&& publish,
    Checkpoint failAt = Checkpoint::None)
{
    State staged = state;
    constexpr Checkpoint steps[] = { Checkpoint::Validated, Checkpoint::Inventory,
        Checkpoint::Demand, Checkpoint::Finance, Checkpoint::Snapshot,
        Checkpoint::Registration, Checkpoint::BeforeCommit };
    for (const Checkpoint step : steps)
    {
        if (!prepare(staged, step) || failAt == step)
            return CommitOutcome::Aborted;
    }
    publish(state, std::move(staged));
    return failAt == Checkpoint::AfterCommit ? CommitOutcome::ResponseLost : CommitOutcome::Committed;
}
}
