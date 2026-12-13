# Freight Gameplay Step 02 · Contract Market Runtime

Run the modules from the repository root with Node.js 24:

```sh
node --test Tools/MarketRuntimeLab/*.test.mjs
node --expose-gc Tools/MarketRuntimeLab/benchmark.mjs Tools/MarketRuntimeLab/validation-results.json
python -m http.server 8765
```

Open `http://localhost:8765/Tools/MarketRuntimeLab/` after starting the server. Fixture Mode uses seeded, synthetic data. Connected Mode expects a host bridge that provides the same market facade and identifies its data source. The lab keeps its controls and diagnostic views in the development tool.

## Runtime and integration

`market.mjs` stores offers, active allocations, supply exposure, recent events and announcements. `scheduler.mjs` orders events by integer world seconds, event class and insertion order. At a shared timestamp, the order is world changes, expiry, market review, NPC assignment, then archival. The host calls `advanceTo` with a monotonic clock and submits ordered external changes through `enqueueWorldEvent`. A periodic review reconciles the active offers and regenerates supported unmet demand. Offer and quote changes each use their own version counter.

The generator is called as `generator(demandBalance, worldTime)` and returns candidate objects. A candidate supplies `schemaVersion: 1`, `contractId`, `demandId`, `originNodeId`, `destinationNodeId`, `cargoLines`, `serviceType`, `transportMode`, `difficulty`, `quotedReward`, `referenceCost` and `expiresAt`. Each cargo line has a `cargoId` and a positive integer `quantity` in packaging units. The scheduler uses absolute seconds for `expiresAt`. Currency is CR, unit mass is kg, and unit volume is m³. An issued contract ID stays retired after archival so a replay cannot republish it.

| Authority call | Contract |
| --- | --- |
| `node(id)`, `cargo(id)` | Resolve facility and cargo identities. Nodes can be closed and carry origin region and planet. Cargo items supply unit `massKg` and `volumeM3`, with optional category and tier. |
| `demand(id)`, `demandIds()` | Provide the destination and current demand lines with integer total, reserved, in transit, delivered and cancelled quantities. `demandIds` is optional and drives periodic generation. |
| `available(originId, cargoId)` | Return actual unreserved units. The market deducts its own offer exposure for publication checks. |
| `route(originId, destinationId, mode)` | Return `available` and an optional rejection `reason`. |
| `applyEvent(event, time)` | Optionally apply a sequenced change and return impacted `demandIds`, `nodeIds` and `contractIds`. Include all impacted offers when a shared route or price changes. |
| `quotation(offer, time)`, `npcCarrier(offer, time)` | Optionally supply updated approved prices and choose a candidate NPC. |
| `prepare(transaction, time)` | Reserve the physical stock and demand for the assignment ID. Recheck carrier capacity, time and current world constraints in the authority. |
| `commit(assignmentId, time)`, `abort(assignmentId, time)`, `transaction(assignmentId)` | Commit an authoritative shipment once, undo an uncommitted reservation, and read its durable status. From the market's perspective `Committed` must mean that the shipment exists. Calling `abort` for a prepared or absent transaction must be safe to repeat. |
| `hasReferences(contractId)`, `offerReleased(notification)` | Keep records linked to jobs, shipments or external state. The release notification is optional. |

Authority and generator calls are synchronous. For each demand/cargo pair, total equals unassigned plus offered plus the authority's reserved, in transit, delivered and cancelled quantities. Available offers expose supply without decrementing inventory. During preparation the offer is temporarily unavailable and the authority owns the reservation. An abort releases the reservation and revalidates the reopened offer, which may expire or be withdrawn. A commit freezes the awarded terms and leaves delivery and stock posting to the transport authority. Recoverable errors enter diagnostics. If reservation status is uncertain, the offer stays pending until `abortAssignment` or recovery reconciles it with the authority.

`requestAssignment` combines prepare and commit and accepts the expected contract and quote versions plus an idempotency key. `validateAssignment`, `prepareAssignment`, `commitAssignment` and `abortAssignment` expose the individual operations. Request keys are scoped to this market, and successful results are repeated while the offer and its references are retained. The host must persist authority state coherently with market state, especially for in-flight transactions.

## Queries and persistence

The read facade exposes `getOffer`, `getOfferHistory`, `getMarketEvents`, `getMarketSnapshot`, `getMarketStatistics` and `queryOffers`, including origin, destination, demand or cargo shortcuts. Queries support status, origin planet and region, facility, cargo identity/category/tier, service and transport type, difficulty and numeric ranges. Sort uses an explicit direction, followed by contract ID in ascending order for ties. Pages return total matches, the market version and world time. Use `status: 'Archived'` for retained archived offers. Queries return copies. Performance counters are process-local diagnostics and are excluded from replay snapshots.

`save()` returns a versioned snapshot with the world clock, seeded random state, ID ledger, event queue, versions, allocation sources and pending metadata. Restore with the same configuration, generator and matching authority state. Indices and exposure rebuild from the saved offer ledger. A restored pending assignment is reconciled as committed or aborted against the authority, and duplicate assignment calls use their existing recorded result. Event and archive views are bounded, while published ID tombstones stay available for replay. A host should checkpoint the authority and market together at a world-clock boundary.

## Freight system boundaries

The upstream baseline lacked the freight code required by the supplied patches. The integration branch applies the Phase III prerequisite series and preserves separate commits for Step 01 generator, Step 02 native registry, Step 03 terminal and snapshot, Step 04 acceptance, and Step 05 active jobs. The JavaScript development runtime and tests under `Tools/MarketRuntimeLab` follow the native patch series. The Unreal gameplay entry points stay in the native freight runtime.

- Planet and regional economy own production, consumption, stock and demand. Background NPC freight carries routine loads. The Meridian M1 model remains a batch research tool for fleet capacity, supply stability and market tuning.
- The logistics network owns lanes, feasibility and transport constraints. The Step 01 generator turns outstanding demand, origin stock and eligible lanes into shipment plans. The quote builder and Step 02 registry publish offers and preserve locked terms.
- Step 03 reads the market and exports snapshots. Step 04 owns actual stock reservation, job creation and retry-safe acceptance. Step 05 projects the active freight job, its next objective and its pickup/delivery plan. The native freight and custody runtime owns loading, delivery and settlement. Planning cannot move physical stock.
- Player deliveries serve local demand. Economy stability without players remains an independent regional validation target. The Step 02 stress and horizon tests use synthetic data for market invariants.

## Planner import and live host

The detached `planner-adapter.mjs` supports schema 1 generator offers and schema 2 shipment plans. Create it with `createPlannerPublisher({market, resolvePlan, quote})`. The resolver maps plan identities onto runtime authority IDs and the quote callback returns approved terms. `publish(batch)` reports successes and rejections. Pair its `save()` result with the market and authority snapshots. Give each publisher a distinct ID prefix if several publish into one registry. The browser can mount a host session with `registerConnectedSource` and render host-published changes immediately through `refreshConnectedSource()`.

Fixture Mode supplies temporary authority implementations. The detached adapter and native snapshot tools make their data available to standalone tools. A live Unreal feed for Connected Mode and native/JS event-by-event parity remain unverified. A Win64 editor build with Unreal 5.8.4 stopped at SDK detection because Windows SDK 10.0.19041.0 was unavailable. Unreal automation, packaging and in-game save/delivery checks remain pending.

## Integrated verification

| Check | Result on Windows |
| --- | --- |
| `node --test Tools/MarketRuntimeLab/*.test.mjs` | 18 tests passed. A separate run supplied live output from `Tools/FreightMarket/generate-contracts.mjs` through `STAR_PLANNER_BATCH` and checked publication and exposure for the actual C++ planner batch. The CLI input and quote authority in that run were fixtures. |
| `node --expose-gc Tools/MarketRuntimeLab/benchmark.mjs` | 1, 7, 30, 90 and 365 synthetic days and 100, 1,000 and 10,000 simultaneous offers. At 365 days, 3,650 offers were published, 2,628 went to NPCs and zero transactions remained pending. The 10,000-offer run took about 203 ms for batch repricing and 114 ms to restore. Timings and save sizes are in `validation-results.json`. |
| `node Tools/FreightMarket/test-contract-generator.mjs` | Passed planner and registry replay, demand, stock, packaging, timing and route gates plus all three fixture sizes. |
| `node --test Tools/EconomyLab/test-*.mjs` | Model vectors matched in 103 C++/JS cases. Network, industry and simulation checks passed, including 70,000 synthetic offers. |
| `python Tools/ContractAcceptanceLab/lab.py --verify` | Passed all eight checkpoints and three deterministic request stress cases. The 10,000-request case had zero orphan reservations and zero invariant violations. |
| `python Tools/ActiveJobsLab/lab.py --verify` | Passed objective/DAG, planning, 13 fixture scenarios and two deterministic 1,000-event replays. |
| Freight Market and Active Jobs browser checks in Edge | Passed on the integrated tree. The standalone Market Runtime Lab also passed fixture and connected host-adapter browser checks. |

The portable C++ checks used Zig's C++17 frontend in an unoptimized Windows configuration, with assertions enabled. The integrated browser and economy-model test harnesses recognize Windows file URLs and CRLF output.
