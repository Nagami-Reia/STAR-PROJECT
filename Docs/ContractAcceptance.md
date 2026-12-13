# Contract acceptance

Use the existing Aster freight terminal. Select an available quote, review the
acceptance preview and compatibility, then confirm. The terminal submits the
offer ID and the two versions displayed in the preview. The response identifies
the accepted contract and the next step, collection at the origin. The existing
pickup, delivery, returns, and settlement actions continue to own cargo custody.

## Runtime API

| API | Contract |
| --- | --- |
| `MakeAcceptanceRequest` | Captures stable request, offer, carrier and vessel IDs and the expected contract and quote versions. |
| `PreviewAcceptance` | Reads authoritative terms and current eligibility without mutating state. Returns blocking reasons, warnings and unknowns. |
| `SubmitAcceptanceRequest` | Revalidates, stages, and publishes one complete assignment on the game thread. |
| `GetAssignmentResult` | Recovers a successful assignment receipt by idempotency key. |
| `Act(Cancel)` | Releases uncollected stock once. Before pickup it closes the assignment; after pickup it preserves the existing cargo return workflow. |

An offer's stored `ContractVersion` and `ConfigurationVersion` identify the contract
and quote. The market revision alone does not invalidate a quote. Submitting a
stale request requires a new review. The runtime reads the cargo, reward, rates,
route and deadlines from the contract. The agreed terms remain in the existing
`FContractInstance` once the offer leaves Available. Each committed request records
one assignment ID and one receipt. A retry of that successful request returns its
receipt. Reusing the key with a different committed request returns a conflict.

The portable transaction header makes one candidate copy of the owner's state.
Each pre-commit stage may fail without publishing changes. An interrupted response
after publication leaves the committed record available for replay. The native
owner serializes on the game thread, and the lab serializes requests at its
localhost bridge. See [persistence](ContractAcceptancePersistence.md) and
[economy](ContractAcceptanceEconomy.md) for the actual save and reservation model.

## Eligibility and scope

Native freight acceptance uses the existing player and Survey Vessel identities.
It checks both quote versions, facilities, stock, committed demand, equipment,
licenses, reputation, route modes and a reference-time delivery estimate. Existing
quotes support a single agreed insurance plan. There is no separate pickup
deadline or binding choice of a particular flight leg. A shipment that can use
partial delivery requires a package to fit; the player may clear the hold before
collection. The existing pickup path checks physical payload and volume with cargo
already aboard. The native pre-collection path does not add a new charge. Under
existing policy the pickup fee is charged on collection and the reward on
settlement. Available-credit and tight-time concerns can be returned as warnings.

The portable evaluator also supports explicit committed capacity, active-contract
limits, a schedule conflict check and an upfront amount. The native simulation
has no authoritative policy for those fields today. The Lab fixtures exercise
those inputs. The actual regional NPC flow remains a stock/demand competitor
through the existing economic simulator. Player/NPC contention for the same
offer is exercised in the Lab. Connecting an actual NPC offer claimant requires
NPC carrier identity and cargo execution ownership in the native game.

## UI handoff

The native terminal previews the same eligibility evaluator that is used when
confirming. The browser snapshot displays the exported results, versions, and
any quoted pickup fees. Imported JSON is a static read-only snapshot. The
Contract Acceptance Lab can submit controlled requests through a local C++
fixture backend using the same portable evaluator and transaction coordinator.
It does not connect to a player save.

## Verification and ownership

The lead implemented the runtime API, the native terminal integration, and the
transaction coordinator. Separate work packages authored the portable evaluator
and its tests, audited freight accounting and added the native reservation test,
defined the saved receipt and reviewed recovery, and built and exercised the Lab
and deterministic stress cases. Shared runtime and terminal files were integrated
by the lead. The previous freight browser was tested before layering the
acceptance API on top.

The native tests `StarProject.Logistics.AcceptanceTransactions` and
`StarProject.Logistics.AcceptanceEconomy` cover versions, pre-commit faults, lost
responses, restore, one-winner semantics, custody, cancellation, and ledger
behavior. These Unreal tests and a playable acceptance have not been run in this
environment. The project requires Unreal Engine 5.8.4. The portable and browser
results are listed in the [Lab instructions](../Tools/ContractAcceptanceLab/README.md)
and [Freight Market UI](FreightMarketUI.md).

### Portable benchmark

The numbers below are microseconds measured in the C++ fixture process. Save
sizes are the text representation of that fixture. They are separate from Unreal
SaveGame file sizes and timing. The fixed-seed tests repeated each workload and
compared the final results.

| Attempts | Commits | Conflicts | Validation mean | Acceptance mean | P95 | P99 | Rollback mean | Recovery mean | Max save | Orphans / invariant violations |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 100 | 11 | 33 | 0.091 | 0.104 | 0.191 | 0.211 | 0.137 | 6.231 | 165 B | 0 / 0 |
| 1,000 | 87 | 301 | 0.083 | 0.095 | 0.171 | 0.221 | 0.108 | 6.526 | 169 B | 0 / 0 |
| 10,000 | 964 | 2,977 | 0.082 | 0.089 | 0.151 | 0.190 | 0.104 | 6.375 | 179 B | 0 / 0 |

The Chromium Lab smoke test passed an acceptance version conflict, inventory
rollback, response loss and replay, cancellation, save/restore, NPC competition
and missing equipment. The existing Contract Generator and Economy Lab portable
suites also passed.
