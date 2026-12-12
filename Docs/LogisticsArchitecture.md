# Logistics Phase II architecture

The runtime owns a contract registry, cargo custody, the player wallet, inventories
and transport legs. It consumes data from the existing FreightCatalog and the
Survey vessel. The F terminal invokes the shared runtime. The N navigation book
shows active contracts, the manifest, tracking, completed contracts and recent
ledger entries.

## Data and contracts

- The configured starter is inserted through the same quote builder and state
  machine as all market offers. Existing regional freight sites register exact
  IDs for dispatch, pickup, loading, delivery, inspection, storage, service,
  transfer and checkpoints. Site descriptors are independent of streamed
  facility actors. A point transform resolves relative to its identified
  frame. Player interactions require the existing loaded terminal check.
- Regional node profiles match available production categories and local
  demand. Offers use the existing tier and service weights after filtering
  for compatible cargo, capacity, eligible equipment and available stock.
  A saved seed, node ID and market epoch reproduce a board from the same
  inputs. Opening a board again in the same epoch preserves it. Reservation
  decrements source stock, cancellation releases the uncollected units, and
  receiving a shipment adds destination stock. Abstract production restores
  depleted stock over market epochs.
- The principal lifecycle is Generated → Available → Accepted → Reserved →
  PickedUp → InTransit → Delivered → Inspected → Settled. Acceptance and
  reservation are atomic. Pickup and entry into transit are atomic. Expiry,
  full late forfeiture, cancellation, rejection and return are legal pathways.
  Completed transactions are retained. Available offers can expire and leave
  the market.
- Each physical unit has a stable package ID. A migrated Phase I lot keeps
  its original ID, even when it represents more than one unit. Pickup fees
  are charged once at the first successful load. A retry specifies the exact
  package IDs and is rejected if the holder has changed. Partial drops keep
  the remaining order active. Critical and Dedicated deliveries require the
  full remaining quantity at one handover.
- Proposed payouts, accepted deadlines, direct fees and insurance terms are
  stored with the contract. Scheduled service uses a delivery window.
  Simulated damage records a cause, a reduction in condition, and liability.
  An inspection can reject a materially damaged package and require a return.
  The ledger debits liability and records insurer compensation as coverage of
  the cargo loss. Successful deliveries and reputation advance the configured
  career levels. Regional hubs offer persistent equipment and license purchases.

## Flight legs and clocks

A leg starts on the first observed airborne tick and closes on landing. A
terminal ties the leg to its existing freight site when the vessel is parked
in range. The calculator evaluates base, time, manual distance and jump costs
once on the closed leg. Each participating contract receives a share proportional
to the loaded package fraction of its chargeable mass. Chargeable mass is the
larger of physical mass and volume converted to mass at the configured density.
Cumulative cent rounding gives the last share the exact remainder. Direct
handling, mass and insurance charges belong to the contract. Empty legs are
recorded independently for calibration.

| Clock | Ordinary play and waiting | Navigation or terminal panel | Game pause and reload |
| --- | --- | --- | --- |
| World | Simulation delta | Continues | Pauses and resumes from checkpoint |
| Contract | World elapsed since acceptance | Deadline continues | Pauses with World |
| Operating | Airborne activity in a transport leg | Stops with vessel movement | Pauses and restores leg totals |
| Real play | Application frame elapsed while the game ticks | Continues | Pauses and resumes saved totals |

Manual distance comes from solved movement inside the vessel's current
reference frame. Orbital offsets applied outside the flight step do not
become transport distance. The adapter observes drive control and the transition
into quantum travel. Flight and collision solvers remain responsible for
movement. Export includes recorded pickup and handover clocks, loading span,
approach and landing observations, operating and non-operating time, jump counts,
the shared-cost components, and a known subsequent empty return when one exists.

## Checkpoints

The existing two-generation journal now carries the economy schema, the whole
contract and cargo registry, custody history, purchased upgrades, ledgers,
inventories, market epoch, tracked contract and active or completed legs. Older
saves without logistics create an empty wallet with the configured initial
balance. Phase I saves preserve accepted terms, cargo identity, wallet and
ledger entries. Older loaded cargo resumes with its accrued leg and retains its
original holder. A completed Aster contract is imported as completed. Both
journal generations validate against ledger totals and cost allocations.

## Boundaries

The registered world market uses Meridian surface terminals. Existing orbital
facilities have no freight entries in the catalog. A local point can follow a
supplied frame when an orbital freight node is added. Storage, transfer, service
and checkpoint point types are registered for extension. Dispatch, pickup,
loading, inspection and delivery drive this gameplay flow. Damage comes from
the runtime's simulated-event interface. Empty flights contribute calibration
telemetry without posting a separate purchase or delivery charge.
