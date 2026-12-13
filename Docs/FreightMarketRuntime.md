# Freight Market Runtime

Step 02 keeps the portable C++17 planner from Step 01 and gives published
offers a separate identity and lifecycle. The existing contract runtime
continues to own accepted contracts, mission tracking, stock reservations,
custody and settlements.

## Plan, quote and publication

| Record | Owner | Identity and content |
| --- | --- | --- |
| Shipment plan | Contract Generator | A reproducible `FR/<origin>/<epoch>/<ordinal>` planning ID, eligible lane, package quantity and service. |
| Quoted candidate | Existing `LogisticsQuotes` builder | The plan completed with locked terms, a reward, reference cost, difficulty and expiration. |
| Published offer | Market Registry | A monotonic `FMR/<serial>` contract ID and the existing Available state. The saved plan ID is for diagnostics. |

A second batch may repeat a planning ID inside one epoch. Registry IDs stay
unique across batches and saves. The serial is allocated after the quote
validates. The save validator checks that the next serial is beyond every
persisted registered contract. Legacy `FR/…` and Aster records keep their
identities and terms. Replacing an invalid available offer allocates a new
identity. A previously accepted offer keeps its exact saved quote and demand
revision.

## Market events and inventory

Terminal access opens a board immediately. The same scheduler processes
dirty boards after production, consumption, NPC dispatch or arrival, player
acceptance, cancellation, delivery, return, and explicit route notifications.
The periodic review remains a fallback within this scheduler. Background
reviews coalesce changes every two simulated seconds by default and process
previously visited origins in stable order. The registry persists its serial,
revision, dirty origins and next review time in the existing checkpoint.

Available offers consume soft listing budgets. Accepted orders and in-flight
NPC shipments count as commitments. An accepted contract debits the free
origin inventory once. The planner reduces the snapshot's remaining budgets
as it emits plans. Publication appends a validated quote with an ID, without
a second inventory or demand debit. Deliveries enter stock at the receiving
site and are excluded from the undelivered portion of contract commitments.

If stock, route availability or unmet demand shrinks, the reconciler
retires unavailable listings. Older valid offers keep priority. Expired
listings release their budgets. A market event changes the revision
captured by subsequently published offers. Old accepted orders never
participate in that reconciliation.

## Eligibility

The game adapter uses configurable market reference capacity, equipment and
licenses when generating and quoting. The default reference fleet covers
the supported surface freight equipment and licenses. Player purchases
and reputation are checked by the existing acceptance action. A cold-chain
order can therefore appear even when the player currently has no refrigerator.
The world still supplies InventoryResupply through the existing economic
solver. The market does not simulate additional demand providers.

## Diagnostics and verification

`GenerateDetailed` reports planning results and counts route, stock,
service and capacity constraints. It also distinguishes a quiet market from
invalid input or configuration. The runtime exposes this report per origin,
including quote rejections and the number published. The command-line tool
runs the same C++ core and returns a version 2 shipment plan batch. Consumers
must read `plans[].planningId` and `diagnostics`. Version 1 used
`offers[].contractId` for what was already a provisional identifier.

```sh
node Tools/FreightMarket/generate-contracts.mjs
node Tools/FreightMarket/test-contract-generator.mjs
node Tools/EconomyLab/test-model.mjs
node Tools/EconomyLab/test-network.mjs
node Tools/EconomyLab/test-simulation.mjs
```

The portable tests covered seven diagnostic outcomes, same-epoch scheduling
and identity replay across a saved counter, and 100, 1,000 and 10,000 planned
offers. The existing 103 quotation vectors, network fixture and 70,000
simulated draws also ran successfully. The schema validator checked the
actual CLI output. Unreal journal replay, market publication and
specialized offer visibility have native automation coverage. UE 5.8.4
was unavailable to compile or run those tests.

The stage uses the existing terminal UI. The dedicated player interface,
a public quotation/eligibility endpoint and shared NPC/player offer
acceptance are later stages.
