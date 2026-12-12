# Active jobs persistence and recovery

## Save ownership

`FFreightEconomySave` remains the freight checkpoint inside `USurveyJournal`. The contract instance holds the frozen terms, lifecycle transitions, and cargo custody. The acceptance receipt holds the associated assignment and vessel IDs when the contract was accepted through Step 04. Job queries derive objective evidence, counts per holder, deadline flags, and capacity from those records and the current world clock. This keeps the job board, market, and economy on the same ledger and stock balance.

`FActiveJobMetadataSave` adds four pieces of operator state to that checkpoint.

| Data | Saved representation |
| --- | --- |
| Operational plan | Stable plan and vessel IDs, revision, creation time, and ordered actions with contract ID, action kind, and quantity. |
| Priorities | Job IDs mapped to the player's selected priorities. |
| Archived jobs | Terminal job IDs hidden from the default board. The underlying contract, receipts, and ledger remain queryable. |
| Recent events | Up to 128 accepted-job events with sequence, contract ID, kind, reason, world time, and referenced cargo IDs. |

An operational plan describes intended work. Plan updates validate their actions against the current contracts, custody, and available route and capacity inputs. Physical cargo moves only through the existing transport execution actions. Remaining work and plan feasibility can change as a result of a handover, a cancellation, a capacity change, or elapsed world time. Queries use current execution evidence when evaluating stored intent.

## Events and recovery

The event sequence advances within a save timeline. A retained window supports inspection and replay by consumers, and the next sequence is saved with the window. Progress continues to come from contract history and cargo custody. Re-reading an event or loading a checkpoint does not apply its stock or ledger effects again. Two real handovers at the same simulation time can carry distinct sequence numbers, so time alone is insufficient to identify an event.

Before pickup, cancellation uses the existing reservation-release transaction. After pickup, the loaded packages retain their custody records until the player completes a valid return or delivery. Rejected cargo follows the existing recovery path. Administrative priority and archive operations affect the board only. The history window has a fixed length, so older journal entries may age out while the underlying contract and custody history still establish progress.

## Restore and migration

The game restores the newest valid checkpoint by default. Job metadata, stock, cargo, and acceptance receipts come from that same checkpoint generation. A previous generation has its own event sequence and plan revision. A consumer resuming from another generation should refresh its snapshot before requesting subsequent event sequences.

Older checkpoints deserialize the new metadata with an empty plan, priority and archive collections, an empty event window, and the initial sequence. The existing freight migration reconstructs earlier contract stages and custody. Active job queries use the accepted contract history, including accepted jobs from saves that predate idempotency receipts. Loading those saves leaves the agreed terms, reservations, wallet, and ledger in the existing freight migration path.

The validation boundary is `FFreightEconomySave::Valid()`. Structural validation can use the existing contract and cargo-owner indexes to check action references, cargo ownership, archive eligibility, sequence order, and bounds on revision, event count, time, and action quantity. Derived schedule and capacity calculations can be rebuilt after the world, vessel, and network load. A structurally valid saved plan can need revision if it has become infeasible since it was created.
